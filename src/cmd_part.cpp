#include "cmd_part.hpp"
#include "cli_impl.hpp"
#include "part_detail.hpp"

#include "json_util.hpp"
#include "sub0canvas/memory_source.hpp"
#include "sub0canvas/outline.hpp"
#include "sub0platform/file.hpp"
#include "sub0platform/proc.hpp"
#include "part_check.hpp"
#include "sub0squad/kit.hpp"
#include "sub0squad/part.hpp"
#include "sub0squad/part_workflow.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/run_folder.hpp"

#include <algorithm>
#include <print>
#include <stdexcept>

namespace sub0squad {
namespace {
namespace fs = std::filesystem;

int usage()
{
    std::println(stderr,
        "usage: sub0squad part capture WF NODE --name [OWNER/]NAME[@VERSION] [--licence TEXT] [--dependency NODE=REF]...\n"
        "       sub0squad part import DIR --project ID --in-house | check REF --project ID --in-house\n"
        "       sub0squad part create OWNER/NAME@VERSION --module src/FILE.js --contract TEXT --request TEXT --test FILE [--submit WF]\n"
        "       sub0squad part develop REF --mode refine|improve|extend|fork|replace --name OWNER/NAME@VERSION --request TEXT --test FILE\n"
        "               [--contract TEXT --migration TEXT] [--submit WF | --workflow-dir DIR | --project ID]\n"
        "       sub0squad part diff OLD NEW | consumers REF --workflow-dir DIR [--workflow-dir DIR ...]\n"
        "       sub0squad part list [--kit KIT] [--target T] [--task T] [--theme T] [--query TEXT] [--helpers]\n"
        "       sub0squad part show REF [--fold] | verify REF | promote REF --project ID --personal\n"
        "       All accept --json. Select --project ID for project scope, --drafts for unproven imports.\n"
        "       create and develop print a plan unless --submit names a workflow waiting for one.");
    return 2;
}

std::string fold(const PartPackage& package)
{
    sub0canvas::MemorySource::Files files;
    for (const auto& [path, f] : package.revision.files)
        if (f.role == "source" || f.role == "test") files.emplace(path, package.contents.at(path));
    sub0canvas::MemorySource source(files);
    sub0canvas::FoldSpec spec;
    spec.level = sub0canvas::FoldLevel::declarations;
    for (const auto& [path, _] : files)
        spec.requests.push_back(sub0canvas::foldSetting({sub0canvas::kWorktreeRevision, path}, "", spec.level));
    return sub0canvas::renderFoldView(sub0canvas::foldProject(source, sub0canvas::kWorktreeRevision, "", spec).view);
}

void show(const PartRevision& p, const std::string& scope, bool asJson, std::string_view folded = {})
{
    if (asJson) {
        json::Writer w;
        w.beginObject().kv("scope", scope).kv("sha256", p.digest()).kvRaw("manifest", p.manifest());
        if (!folded.empty()) w.kv("fold", folded);
        std::println("{}", w.endObject().take());
    } else {
        std::println("{}  {}  {}\n{}\n{}\n{}  {} tests  licence {}\n{}", p.ref.str(), scope, p.digest(), p.purpose,
                     p.contract, p.kit, p.tests, p.licence, p.origin);
        if (!p.change.mode.empty()) std::println("  {} {} {}\n  {}", p.change.mode, p.change.parent, p.change.sha256, p.change.reason);
        if (!p.change.migration.empty()) std::println("  migration  {}", p.change.migration);
        for (const auto& [path, f] : p.files) std::println("  {}  {}  {} bytes", path, f.role, f.bytes);
        for (const auto& [name, digest] : p.dependencies) std::println("  needs {}  {}", name, digest);
        if (!folded.empty()) std::print("{}", folded);
    }
}


/// Hand a normal plan to the daemon, or print it for review. No writing to the catalogue.
int propose(const std::vector<std::string>& args)
{
    using parts::require;
    const bool create = args.front() == "create";
    if (args.size() < 3) return usage();
    std::map<std::string, std::string> flags;
    bool asJson = false;
    for (std::size_t i = 2; i < args.size(); ++i) {
        const auto& key = args[i];
        if (key == "--json" && !asJson) { asJson = true; continue; }
        if (key != "--request" && key != "--contract" && key != "--test" && key != "--submit" &&
            (create ? key != "--module" : key != "--mode" && key != "--name" && key != "--migration" &&
                                          key != "--project" && key != "--workflow-dir")) return usage();
        if (++i == args.size() || args[i].empty() || args[i].starts_with("--") || !flags.emplace(key, args[i]).second) return usage();
    }
    const auto& id = flags["--submit"];
    const auto& project = flags["--project"];
    auto& workflow = flags["--workflow-dir"];
    const auto& request = flags["--request"];
    const auto& output = create ? args[1] : flags["--name"];
    if (request.empty() || output.empty() || flags["--test"].empty() || (!id.empty() && (!workflow.empty() || !project.empty())) ||
        (!project.empty() && !workflow.empty())) return usage();
    const auto home = RuntimePaths::fromEnvironment();
    if (!id.empty()) {
        const auto folder = runFolder(home, id);
        if (!folder) throw std::runtime_error(folder.error());
        workflow = folder->string();
    }
    const auto target = PartRef::parse(output);
    require(target.str() == output, "use owner/name@version for the proposed release");
    Plan plan;
    plan.kit = "web/library@1";
    plan.task = request;
    plan.project = target.name;
    auto& item = plan.items.emplace_back();
    item.id = "component";
    item.title = target.name;
    item.goal = request;
    auto& choice = item.parts.emplace_back();
    choice.outputRef = output;
    choice.reason = request;
    choice.contract = flags["--contract"];
    choice.migration = flags["--migration"];
    const auto test = fs::absolute(flags["--test"]);
    choice.test = "tests/" + test.filename().string();
    require(choice.test.ends_with(".test.mjs"), "supply a Node .test.mjs file");
    plan.given.push_back({choice.test, parts::read(test.parent_path(), test.filename().string())});
    if (create) {
        choice.origin = "project";
        choice.decision = "create";
        choice.module = flags["--module"];
        require(choice.module.starts_with("src/") && (choice.module.ends_with(".js") || choice.module.ends_with(".mjs")),
                "create needs --module src/FILE.js or src/FILE.mjs");
        item.files.push_back(choice.module);
    } else {
        const auto catalogue = workflow.empty() ? LocalParts(home.stateDir / "parts", project) : frozenParts(workflow);
        const auto parent = catalogue.fetch(PartRef::parse(args[1])).revision;
        require(parent.kit == plan.kit && parent.dependencies.empty(), "develop a self-contained web/library@1 release");
        require(!parent.files.contains(choice.test), "supply a new test filename for the change");
        choice.origin = "local";
        choice.decision = flags["--mode"];
        choice.ref = parent.ref.str();
        choice.sha256 = parent.digest();
        if (choice.contract.empty()) choice.contract = parent.contract;
        require(choice.contract == parent.contract || !choice.migration.empty(), "a changed contract needs --migration");
        choice.examples = parent.examples;
        for (const auto& [path, file] : parent.files) if (file.role == "source") item.files.push_back(path);
        require(!item.files.empty(), "no editable predecessor source");
        choice.module = item.files.front();
        item.card.acceptance = parent.acceptance;
    }
    item.gate.tests = {choice.test};
    item.card.include = item.gate.tests;
    item.card.examples = choice.examples;
    item.card.contract = choice.contract;
    item.card.acceptance.push_back("Pass the supplied change test " + choice.test);
    if (auto valid = plan.validate(); !valid) throw std::runtime_error(valid.error().text);
    if (!id.empty()) return cli::submitProjectPlan(home, id, plan.toJson(), asJson);
    std::println("{}", plan.toJson());
    return 0;
}

/// Compare verified content and interface evidence. Passing tests do not imply downstream compatibility.
void compare(const PartRevision& a, const PartRevision& b, bool asJson)
{
    const bool direct = b.change.parent == a.ref.str() && b.change.sha256 == a.digest();
    const bool same = a.contract == b.contract && a.examples == b.examples;
    json::Writer w;
    w.beginObject().kvRaw("old", a.manifest()).kvRaw("new", b.manifest()).kvBool("directPredecessor", direct)
        .kvBool("interfaceChanged", !same).kvBool("dependenciesChanged", a.dependencies != b.dependencies)
        .kvBool("licenceChanged", a.licence != b.licence).kv("consumers", "unverified").key("files").beginArray();
    if (!asJson) {
        std::println("{} -> {}  {}\n{} -> {} tests  licence {} -> {}", a.ref.str(), b.ref.str(),
                     direct ? b.change.mode : "independent comparison", a.tests, b.tests, a.licence, b.licence);
        std::println("Interface {}  dependencies {}  consumers unverified", same ? "unchanged" : "changed",
                     a.dependencies == b.dependencies ? "unchanged" : "changed");
        if (!same) std::println("{}\n-> {}", a.contract, b.contract);
        if (!b.change.migration.empty()) std::println("Migration  {}", b.change.migration);
    }
    const auto change = [&](const std::string& path, std::string_view kind) {
        w.beginObject().kv("path", path).kv("change", kind).endObject();
        if (!asJson) std::println("  {}  {}", kind, path);
    };
    for (const auto& [path, file] : a.files) {
        const auto found = b.files.find(path);
        if (found == b.files.end()) change(path, "removed");
        else if (found->second.sha256 != file.sha256 || found->second.role != file.role) change(path, "modified");
    }
    for (const auto& [path, _] : b.files) if (!a.files.contains(path)) change(path, "added");
    if (asJson) std::println("{}", w.endArray().endObject().take());
}

/// Inspect only explicitly named workflow locks, including transitive requirements.
int consumers(const std::vector<std::string>& args)
{
    if (args.size() < 4) return usage();
    const auto ref = PartRef::parse(args[1]).str();
    bool asJson = false;
    std::map<std::string, std::string> matches;
    for (std::size_t i = 2; i < args.size(); ++i) {
        if (args[i] == "--json" && !asJson) { asJson = true; continue; }
        if (args[i] != "--workflow-dir" || ++i == args.size() || args[i].starts_with("--")) return usage();
        const auto& dir = args[i];
        const auto plan = Plan::fromJson(readArtefact(dir, artefact::plan, {}));
        if (!plan) throw std::runtime_error(plan.error());
        const auto mount = resolveParts(dir, *plan);
        if (!mount) throw std::runtime_error(mount.error());
        if (auto it = mount->selected.find(ref); it != mount->selected.end()) matches.emplace(dir, it->second.revision.digest());
    }
    json::Writer w;
    w.beginArray();
    for (const auto& [dir, sha] : matches) {
        if (asJson) w.beginObject().kv("workflow", dir).kv("ref", ref).kv("sha256", sha).endObject();
        else std::println("{}  {}  {}", dir, ref, sha);
    }
    if (asJson) std::println("{}", w.endArray().take());
    return 0;
}

int command(const std::vector<std::string>& args)
{
    if (args.empty()) return usage();
    const auto& action = args.front();
    if (action == "create" || action == "develop") return propose(args);
    if (action == "consumers") return consumers(args);
    const bool list = action == "list", capture = action == "capture", checking = action == "check", importing = action == "import";
    const std::size_t n = list ? 1 : capture || action == "diff" ? 3 : 2;
    if (args.size() < n) return usage();
    bool asJson = false, personal = false, inHouse = false, helpers = false, drafts = false, folded = false;
    std::string name, project, licence, workflow;
    PartQuery query;
    std::map<std::string, std::string> bindings;
    for (std::size_t i = n; i < args.size(); ++i) {
        const auto& flag = args[i];
        if (flag == "--json" && !asJson) asJson = true;
        else if (flag == "--personal" && action == "promote" && !personal) personal = true;
        else if (flag == "--in-house" && (importing || checking) && !inHouse) inHouse = true;
        else if (flag == "--drafts" && (list || action == "verify" || action == "show") && !drafts) drafts = true;
        else if (flag == "--helpers" && list && !helpers) helpers = true;
        else if (flag == "--fold" && action == "show" && !folded) folded = true;
        else {
            if (++i >= args.size() || args[i].empty() || args[i].starts_with("--")) return usage();
            const auto& value = args[i];
            if (flag == "--project" && project.empty()) project = value;
            else if (flag == "--workflow-dir" && workflow.empty() && (list || action == "show" || action == "verify")) workflow = value;
            else if (flag == "--name" && capture && name.empty()) name = value;
            else if (flag == "--licence" && capture && licence.empty()) licence = value;
            else if (flag == "--dependency" && capture) {
                const auto eq = value.find('=');
                if (eq == value.npos || !bindings.emplace(value.substr(0, eq), value.substr(eq+1)).second) return usage();
            } else if (flag == "--kit" && list && query.kit.empty()) query.kit = value;
            else if (flag == "--task" && list && query.task.empty()) query.task = value;
            else if (flag == "--target" && list && query.target.empty()) query.target = value;
            else if (flag == "--theme" && list && query.theme.empty()) query.theme = value;
            else if (flag == "--query" && list && query.text.empty()) query.text = value;
            else return usage();
        }
    }
    if ((checking || importing) && !inHouse) return usage();
    if ((checking || importing || drafts || personal) && project.empty()) return usage();
    const auto home = RuntimePaths::fromEnvironment();
    const auto root = home.stateDir / "parts";
    if (capture) {
        if (name.empty()) return usage();
        const auto dir = runFolder(home, args[1]);
        if (!dir) throw std::runtime_error(dir.error());
        if (project.empty()) project = dir->filename().string();
        LocalParts catalogue(root, project);
        std::map<std::string, PartPackage> deps;
        for (const auto& [id, pin] : bindings) deps.emplace(id, catalogue.fetch(PartRef::parse(pin)));
        auto package = capturePart(*dir, args[2], PartRef::parse(name), licence.empty() ? "unspecified" : licence, deps);
        catalogue.retain(package);
        show(package.revision, project, asJson);
        return 0;
    }
    if (!workflow.empty() && (!project.empty() || drafts || helpers)) return usage();
    LocalParts catalogue = workflow.empty() ? LocalParts(root, project, drafts || importing) : frozenParts(workflow);
    const std::string scope = workflow.empty() ? (project.empty() ? "personal" : project) + (drafts || importing ? "/drafts" : "") : "workflow";
    if (list) {
        json::Writer rows;
        rows.beginArray();
        if (helpers) {
            if (drafts || !project.empty() || !query.kit.empty() || !query.theme.empty() || !query.task.empty() || !query.target.empty()) return usage();
            for (const auto& [key, _] : kitParts()) {
                if (!key.contains(query.text)) continue;
                if (asJson) rows.beginObject().kv("kind", "kit-helper").kv("name", key).endObject();
                else std::println("{}  kit helper", key);
            }
        } else {
            for (const auto& p : catalogue.search(query)) {
                if (asJson) rows.beginObject().kv("kind", "project").kv("ref", p.ref.str()).kv("sha256", p.digest())
                                .kv("kit", p.kit).kv("purpose", p.purpose).endObject();
                else std::println("{}  {}  {}  {}", p.ref.str(), p.kit, p.digest(), p.purpose);
            }
        }
        if (asJson) std::println("{}", rows.endArray().take());
        return 0;
    }
    if (importing) {
        auto package = importPart(args[1]);
        catalogue.retain(package);
        show(package.revision, scope, asJson);
        return 0;
    }
    const auto ref = PartRef::parse(args[1]);
    if (action == "diff") {
        compare(catalogue.fetch(ref).revision, catalogue.fetch(PartRef::parse(args[2])).revision, asJson);
    } else if (checking) {
        auto package = checkLibraryPart(root, LocalParts(root, project, true).fetch(ref), {});
        catalogue.retain(package);
        show(package.revision, scope, asJson);
    } else if (personal) {
        catalogue.promote(ref);
        show(catalogue.inspect(ref), "personal", asJson);
    } else if (action == "show" || action == "verify") {
        if (folded || action == "verify") {
            const auto package = catalogue.fetch(ref);
            show(package.revision, scope, asJson, folded ? fold(package) : "");
        } else show(catalogue.inspect(ref), scope, asJson);
    } else return usage();
    return 0;
}
} // namespace

int runPartCommand(const std::vector<std::string>& args)
{
    try { return command(args); }
    catch (const std::exception& e) {
        std::println(stderr, "part: {}", e.what());
        return 1;
    }
}
} // namespace sub0squad
