#include "cmd_part.hpp"

#include "json_util.hpp"
#include "sub0canvas/memory_source.hpp"
#include "sub0canvas/outline.hpp"
#include "sub0platform/file.hpp"
#include "sub0platform/proc.hpp"
#include "sub0squad/kit_gate.hpp"
#include "sub0squad/part.hpp"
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
        "       sub0squad part list [--kit KIT] [--target T] [--task T] [--theme T] [--query TEXT] [--helpers]\n"
        "       sub0squad part show REF [--fold] | verify REF | promote REF --project ID --personal\n"
        "       All accept --json. Select --project ID for project scope, --drafts for unproven imports.");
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
        for (const auto& [path, f] : p.files) std::println("  {}  {}  {} bytes", path, f.role, f.bytes);
        for (const auto& [name, digest] : p.dependencies) std::println("  needs {}  {}", name, digest);
        if (!folded.empty()) std::print("{}", folded);
    }
}

/// Only an explicit operator check may execute trusted in-house source. Give it an ordinary, fresh kit workspace.
PartPackage checkDraft(const fs::path& root, const PartPackage& draft)
{
    const auto& p = draft.revision;
    const auto* kit = builtinKits().find(p.kit);
    if (!kit || kit->contentHash != p.kitHash || p.kit != "web/library@1")
        throw std::runtime_error("draft checking requires the matching built-in web/library@1 kit");
    if (sub0platform::getEnvironment("SUB0SQUAD_WEB_NETWORK") == "1")
        throw std::runtime_error("disable SUB0SQUAD_WEB_NETWORK before checking a local draft");
    PartStage stage(root);
    Plan plan;
    plan.task = p.purpose;
    plan.project = p.ref.name;
    plan.kit = p.kit;
    auto& item = plan.items.emplace_back();
    item.id = "component";
    item.title = item.goal = p.purpose;
    item.card.contract = p.contract;
    item.card.acceptance = {"Pass the supplied contract tests."};
    for (const auto& [path, file] : p.files) {
        const auto& text = draft.contents.at(path);
        if (file.role == "test") {
            plan.given.push_back({path, text});
            item.gate.tests.push_back(path);
        } else {
            item.files.push_back(path);
            if (!sub0platform::writeFile(WorkflowLayout{stage.path}.passDir(item.id, 1) / "out" / path, text))
                throw std::runtime_error("cannot stage " + path);
        }
    }
    if (auto wrote = writeKitDir(*kit, kitSnapshotDir(stage.path) / p.kit); !wrote) throw std::runtime_error(wrote.error());
    if (auto wrote = writeArtefact(stage.path, artefact::plan, {}, plan.toJson(), "operator"); !wrote) throw std::runtime_error(wrote.error());
    GateRequest req;
    req.workflowDir = stage.path;
    req.itemId = item.id;
    const auto result = runGate(req);
    if (result.verdict.outcome != Outcome::pass) throw std::runtime_error("draft remains unproven: " + result.verdict.forWorker);
    auto checked = capturePart(stage.path, item.id, p.ref, p.licence, {});
    if (checked.contents != draft.contents) throw std::runtime_error("checked bytes differ from submitted draft");
    checked.revision.origin = "in-house";
    return checked;
}

int command(const std::vector<std::string>& args)
{
    if (args.empty()) return usage();
    const auto& action = args.front();
    const bool list = action == "list", capture = action == "capture", checking = action == "check", importing = action == "import";
    const std::size_t n = list ? 1 : capture ? 3 : 2;
    if (args.size() < n) return usage();
    bool asJson = false, personal = false, inHouse = false, helpers = false, drafts = false, folded = false;
    std::string name, project, licence;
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
    LocalParts catalogue(root, project, drafts || importing);
    const std::string scope = (project.empty() ? "personal" : project) + (drafts || importing ? "/drafts" : "");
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
    if (checking) {
        auto package = checkDraft(root, LocalParts(root, project, true).fetch(ref));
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
