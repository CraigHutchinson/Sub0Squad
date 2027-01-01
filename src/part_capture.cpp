#include "sub0squad/part.hpp"

#include "part_detail.hpp"
#include "sub0canvas/content_id.hpp"
#include "sub0squad/division.hpp"
#include "sub0squad/kit_snapshot.hpp"
#include "sub0squad/last_verdict.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/part_workflow.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0squad/stubs.hpp"

#include <algorithm>
#include <regex>

namespace sub0squad {
namespace fs = std::filesystem;
using parts::require;

namespace {
/// Skip whitespace and comments between an ES module keyword and its specifier.
std::string_view afterKeyword(std::string_view rest)
{
    while (true) {
        const auto first = rest.find_first_not_of(" \t\r\n\f\v");
        if (first == rest.npos) return {};
        rest.remove_prefix(first);
        if (rest.starts_with("/*")) {
            const auto end = rest.find("*/", 2);
            require(end != rest.npos, "incomplete import comment");
            rest.remove_prefix(end + 2);
        } else if (rest.starts_with("//")) {
            const auto end = rest.find_first_of("\r\n");
            if (end == rest.npos) return {};
            rest.remove_prefix(end);
        } else return rest;
    }
}

/// In addition to named imports, check default, side-effect and re-export paths.
template<class Includes>
void checkModule(const std::string& path, const std::string& text, Includes included)
{
    static const std::regex keyword(R"(\b(from|import)\b)");
    for (std::sregex_iterator it(text.begin(), text.end(), keyword), end; it != end; ++it) {
        const auto tail = afterKeyword(std::string_view(text).substr(it->position() + it->length()));
        if (tail.empty()) continue;
        require(!tail.starts_with('(') || it->str() != "import", "dynamic import needs a declared binding: " + path);
        if (!tail.starts_with('\'') && !tail.starts_with('"')) continue;
        const auto close = tail.find(tail.front(), 1);
        require(close != tail.npos, "incomplete import in " + path);
        const auto module = tail.substr(1, close - 1);
        if (module.starts_with("node:")) continue;
        require(module.starts_with('.') && !module.contains('\\'), "unpackaged import: " + std::string(module));
        const auto file = (fs::path(path).parent_path() / module).lexically_normal().generic_string();
        require(included(file), "unpackaged import: " + file);
    }
}

struct Accepted
{
    ProjectTexts files;
    std::map<std::string, std::string> testIds, inputIds;
    int pass = 0, tests = 0;
};

/// Cross-check the current canvas against the producing gate, including work taken back after a pass.
Accepted acceptedAtGate(const fs::path& dir, const Plan& plan, const WorkItem& item, const KitManifest& kit)
{
    require(item.region.empty(), "capture a whole item, not a region: " + item.id);
    const auto record = readArtefact(dir, artefact::acceptance, {item.id});
    require(!record.empty() && hasAccepted(dir, item.id), "no current acceptance for " + item.id);
    Accepted out;
    out.files = acceptedTexts(dir, item.id);
    std::string hash, node;
    int failed = -1;
    std::vector<std::string> judged;
    std::map<std::string, std::string> ids;
    parts::fields(record, [&](const auto& k, auto&& v) {
        if (k == "item") node = json::toString(v);
        else if (k == "attempt") out.pass = static_cast<int>(v.get_int64().value());
        else if (k == "tests") out.tests = static_cast<int>(v.get_int64().value());
        else if (k == "failing") failed = static_cast<int>(v.get_int64().value());
        else if (k == "kitHash") hash = json::toString(v);
        else if (k == "testFiles") judged = parts::strings(v);
        else if (k == "files") {
            for (auto f : v.get_array()) {
                auto path = json::toString(f["path"]);
                ids.emplace(path, json::toString(f["textId"]));
            }
        }
    });
    const bool tester = workOf(item) == Work::tests;
    require(node == item.id && hash == kit.contentHash && out.pass > 0 && failed >= 0 && (tester || failed == 0) && out.tests >= item.gate.minTests &&
            judged == item.gate.tests, "acceptance no longer matches the kit or tests: " + item.id);
    require(ids.size() == item.files.size() && out.files.size() == ids.size(), "incomplete acceptance: " + item.id);
    for (const auto& path : item.files)
        require(out.files.contains(path) && ids[path] == sub0canvas::contentId(out.files.at(path)), "changed accepted file: " + path);
    const auto gate = ItemVerdicts(dir, item.id).at(out.pass);
    require(gate.current() && gate.passed(), "missing or stale gate verdict for " + item.id + " " + gate.changed);
    std::string outcome, kitId, contractId, role;
    node.clear();
    hash.clear();
    int attempt = -1, tests = -1, failures = -1;
    parts::fields(readArtefact(dir, artefact::verdict, {item.id, out.pass}), [&](const auto& k, auto&& v) {
        if (k == "outcome") outcome = json::toString(v);
        else if (k == "item") node = json::toString(v);
        else if (k == "kitHash") hash = json::toString(v);
        else if (k == "kit") kitId = json::toString(v);
        else if (k == "role") role = json::toString(v);
        else if (k == "contractId") contractId = json::toString(v);
        else if (k == "attempt") attempt = static_cast<int>(v.get_int64().value());
        else if (k == "tests") tests = static_cast<int>(v.get_int64().value());
        else if (k == "failed") failures = static_cast<int>(v.get_int64().value());
        else if (k == "inputIds" || k == "testIds") {
            auto& target = k == "testIds" ? out.testIds : out.inputIds;
            for (auto id : v.get_object()) {
                const std::string path{json::keyOf(id)};
                require(target.emplace(path, json::toString(id.value())).second, "duplicate verdict input " + path);
            }
        }
    });
    require(outcome == "pass" && node == item.id && hash == kit.contentHash && kitId == kit.id.str() &&
            role == (tester ? "tests" : workOf(item) == Work::compose ? "compose" : "code") &&
            attempt == out.pass && tests == out.tests && failures == failed,
            "gate record does not confirm acceptance: " + item.id);
    require(contractId == judgedContractId(plan, item), "missing or stale contract evidence, re-run gate for " + item.id);
    for (const auto& [path, id] : ids)
        require(out.inputIds[path] == id, "accepted bytes differ from judged inputs: " + path);
    return out;
}
} // namespace

PartPackage capturePart(const fs::path& dir, const std::string& node, const PartRef& ref,
                        const std::string& licence, const std::map<std::string, PartPackage>& dependencies)
{
    const auto plan = Plan::fromJson(readArtefact(dir, artefact::plan, {}));
    if (!plan) throw std::runtime_error(plan.error());
    if (usesParts(*plan)) {
        auto mount = resolveParts(dir, *plan, PartAction::verify, {}, node);
        if (!mount) throw std::runtime_error(mount.error());
        require(mount->selected.empty(), "capture of a consuming item needs its locked bindings preserved");
    }
    const auto* root = plan->find(node);
    require(root && writesCode(workOf(*root)) && !root->card.contract.empty(), "need a code or asset node with a contract: " + node);
    require(plan->base.empty(), "capture requires a self-contained item without an unpinned base");
    auto closure = plan->dependencyClosure(node);
    require(closure.insert(node).second, "cyclic dependency");
    std::map<std::string, KitManifest> kits;
    std::map<std::string, Accepted> records;
    std::size_t used = 0;
    for (const auto& id : closure) {
        const auto* item = plan->find(id);
        require(item != nullptr, "unknown dependency: " + id);
        auto kit = kitOfItem(dir, *plan, id);
        if (!kit) throw std::runtime_error(kit.error());
        records.emplace(id, acceptedAtGate(dir, *plan, *item, *kit));
        kits.emplace(id, std::move(*kit));
        if (id == node || !writesCode(workOf(*item))) continue;
        require(dependencies.contains(id), "missing --dependency " + id + "=REF");
        ++used;
    }
    require(used == dependencies.size(), "unexpected dependency binding");

    // Reconstruct each pin from this run. Matching just its contract and source could import
    // additional files, different tests or a different dependency closure.
    const auto assemble = [&](const WorkItem& item, const PartRef& name, const std::string& terms) {
        const auto& kit = kits.at(item.id);
        const auto& accepted = records.at(item.id);
        PartPackage out;
        auto& p = out.revision;
        p.ref = name;
        p.kit = kit.id.str();
        p.kitHash = kit.contentHash;
        p.contract = item.card.contract;
        p.purpose = item.title;
        p.acceptance = item.card.acceptance;
        p.examples = item.card.examples;
        p.targets = kit.targets;
        p.tasks = kit.tasks;
        p.themes = kit.themes;
        p.limits = kit.cannot;
        p.origin = "accepted";
        p.licence = terms;
        for (const auto& choice : item.parts) {
            if (choice.outputRef.empty()) continue;
            require(choice.outputRef == name.str(), "capture must use the proposed outputRef");
            const auto exports = exportsOfModule(accepted.files.at(choice.module));
            require(!exports.named.empty() || exports.isDefault, "part has no exports: " + choice.module);
            p.change = {choice.decision, choice.ref, choice.sha256, choice.reason, choice.migration};
            p.change.validate(name);
            if (!choice.ref.empty()) {
                const auto parent = frozenParts(dir).inspect(PartRef::parse(choice.ref));
                require(parent.digest() == choice.sha256, "changed predecessor");
                require(terms == "unspecified" || terms == parent.licence, "cannot change the predecessor licence");
                p.licence = parent.licence;
            }
        }
        p.tests = accepted.tests;
        for (const auto& [path, text] : accepted.files)
            out.add(path, isTestPath(path) ? "test" : "source", text);

        ProjectTexts tests;
        for (const auto& test : plan->given) tests.emplace(test.path, test.content);
        const auto deps = plan->dependencyClosure(item.id);
        for (const auto& id : deps) {
            const auto& source = records.at(id);
            for (const auto& [path, text] : source.files)
                require(accepted.inputIds.contains(path) && accepted.inputIds.at(path) == sub0canvas::contentId(text),
                        "stale dependency, re-run gate for " + item.id + ": " + path);
            if (workOf(*plan->find(id)) == Work::tests) {
                for (const auto& [path, text] : source.files) tests[path] = text;
            } else if (dependencies.contains(id)) {
                const auto& pin = dependencies.at(id).revision;
                require(p.dependencies.emplace(pin.ref.str(), pin.digest()).second, "duplicate pin for " + id);
            }
        }
        require(!item.gate.tests.empty(), "no tests to package");
        for (const auto& path : item.gate.tests) {
            if (out.contents.contains(path)) continue;
            require(tests.contains(path) && accepted.testIds.contains(path) && accepted.testIds.at(path) == sub0canvas::contentId(tests.at(path)),
                    "missing or changed test: " + path);
            out.add(path, "test", tests.at(path));
        }
        if (kit.runner == "blender-mesh") {
            ProjectTexts scaffold;
            for (const auto& file : plan->scaffold) scaffold[file.path] = file.content;
            require(item.gate.tests.size() == 1 && out.contents.contains("src/asset.mesh.json"), "need one mesh recipe and contract");
            parts::attachMesh(out, dir, out.contents.at("src/asset.mesh.json"), out.contents.at(item.gate.tests.front()), scaffold);
        } else {
            const auto included = [&](const std::string& path) {
                return out.contents.contains(path) || kit.file(path) || std::ranges::any_of(deps, [&](const auto& id) {
                    return dependencies.contains(id) && records.at(id).files.contains(path);
                });
            };
            for (const auto& f : plan->scaffold)
                require(included(f.path) || std::ranges::any_of(plan->items, [&](const auto& other) { return std::ranges::contains(other.files, f.path); }),
                        "unowned scaffold input: " + f.path);
            for (const auto& [path, text] : out.contents) {
                for (const auto& line : importsOf(kit, path, text))
                    if (line.module.starts_with('.'))
                        require(std::ranges::any_of(line.paths, included), "unpackaged import: " + line.module);
                if (path.ends_with(".js") || path.ends_with(".mjs")) checkModule(path, text, included);
            }
        }
        return out;
    };
    auto package = assemble(*root, ref, licence);
    for (const auto& [id, pin] : dependencies) {
        const auto& p = pin.revision;
        auto expected = assemble(*plan->find(id), p.ref, p.licence);
        require(expected.revision.digest() == p.digest(), "dependency differs from accepted revision: " + id);
    }
    return package;
}

} // namespace sub0squad
