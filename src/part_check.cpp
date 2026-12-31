#include "part_check.hpp"
#include "sub0platform/file.hpp"
#include "sub0platform/proc.hpp"
#include "sub0squad/kit_gate.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/run_artefacts.hpp"

#include <set>
#include <stdexcept>

namespace sub0squad {
namespace fs = std::filesystem;
PartPackage checkLibraryPart(const fs::path& root, const PartPackage& draft, const PartMount& mount)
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
    // Only the transitive prerequisites of this revision are visible during its own check.
    std::set<std::string> seen;
    const auto add = [&](auto& self, const PartRevision& parent) -> void {
        for (const auto& [name, _] : parent.dependencies) {
            if (!seen.insert(name).second) continue;
            const auto& dep = mount.selected.at(name);
            self(self, dep.revision);
            for (const auto& [path, file] : dep.revision.files)
                if (file.role == "source") plan.base.push_back({path, dep.contents.at(path)});
        }
    };
    add(add, p);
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
    if (p.tests > 0) {
        if (result.verdict.tests != p.tests) throw std::runtime_error("producer test count changed for " + p.ref.str());
        return draft;
    }
    auto checked = capturePart(stage.path, item.id, p.ref, p.licence, {});
    if (checked.contents != draft.contents) throw std::runtime_error("checked bytes differ from submitted draft");
    checked.revision.origin = "in-house";
    return checked;
}

} // namespace sub0squad
