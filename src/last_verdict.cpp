#include "sub0squad/last_verdict.hpp"

#include "file_util.hpp"
#include "json_util.hpp"
#include "sub0canvas/content_id.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0squad/verdict.hpp"

#include <algorithm>
#include <optional>

namespace sub0squad {

namespace {

/// The `testIds` of a verdict; nullopt when it names none (nothing was judged by a test, or the pass has no verdict).
[[nodiscard]] std::optional<std::map<std::string, std::string>> testIdsIn(const std::string& verdict)
{
    std::optional<std::map<std::string, std::string>> out;
    if (verdict.empty()) return out;
    try {
        json::withObject(verdict, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                if (json::keyOf(f) != "testIds") continue;
                out.emplace();
                for (auto id : f.value().get_object()) {
                    const std::string path{json::keyOf(id)};
                    (*out)[path] = json::toString(id.value());
                }
            }
        });
    } catch (const simdjson::simdjson_error&) { return std::nullopt; }
    return out;
}

}  // namespace

std::string GateVerdict::told() const
{
    if (current() || text.empty()) return text;
    return renderPrompt("worker/superseded-verdict", {{"pass", std::to_string(pass)}, {"changed", changed}}) + "\n" + text;
}

int GateVerdict::rank() const
{
    constexpr int kOldTests = 1 << 20, kNotRun = 1 << 29;
    const int failing = gateTestCounts(text).first;
    return failing < 0 ? kNotRun : failing + (current() ? 0 : kOldTests);
}

ItemVerdicts::ItemVerdicts(const std::filesystem::path& workflowDir, const std::string& item)
    : item_(item), record_(RunArtefacts::load(workflowDir, item))
{
    const auto plan = Plan::fromJson(readArtefact(workflowDir, artefact::plan, {}));
    const WorkItem* judged = plan ? plan->find(item) : nullptr;
    if (!judged) return;
    planned_ = true;
    for (const auto& test : judged->gate.tests) {
        const bool own = std::ranges::contains(judged->files, test);
        gateTests_[test] = own;
        if (own) continue;
        const auto idOf = [](const std::string& text) { return text.empty() ? std::string{} : sub0canvas::contentId(text); };
        for (const auto& given : plan->given)
            if (given.path == test) now_[test] = idOf(given.content);
        for (const auto& owner : plan->items) {
            if (!std::ranges::contains(owner.files, test)) continue;
            const auto accepted = acceptedText(workflowDir, owner.id, test);
            if (accepted || !now_.contains(test)) now_[test] = idOf(accepted.value_or(std::string{}));
        }
    }
}

std::string ItemVerdicts::changedSince(int pass) const
{
    if (!planned_) return {};
    const auto then = testIdsIn(record_.text(artefact::verdict, {item_, pass}));
    if (!then) return {};
    std::string out;
    const auto say = [&](const std::string& path, std::string_view what) { out += (out.empty() ? "" : "; ") + path + " " + std::string{what}; };
    for (const auto& [path, id] : *then) {
        const auto now = now_.find(path);
        if (!gateTests_.contains(path)) say(path, "no longer judges it");
        else if (now != now_.end() && now->second.empty()) say(path, "is being written again");
        else if (now != now_.end() && now->second != id) say(path, "has changed");
    }
    for (const auto& [path, own] : gateTests_)
        if (!own && !then->contains(path)) say(path, "judges it too");
    return out;
}

GateVerdict ItemVerdicts::at(int pass) const
{
    GateVerdict out;
    out.text = record_.text(artefact::gateText, {item_, pass});
    if (out.text.empty()) return out;
    out.pass = pass;
    out.changed = changedSince(pass);
    return out;
}

GateVerdict ItemVerdicts::last(int before, bool failed) const
{
    for (int pass = before - 1; pass >= 1; --pass)
        if (GateVerdict said = at(pass); said.pass != 0 && !(failed && said.passed())) return said;
    return {};
}

std::string judgedContractId(const Plan& plan, const WorkItem& item)
{
    Plan subset;
    subset.scaffold = plan.scaffold;
    subset.base = plan.base;
    subset.items.push_back(item);
    const auto deps = plan.dependencyClosure(item.id);
    for (const auto& dep : plan.items)
        if (deps.contains(dep.id)) subset.items.push_back(dep);
    return sub0canvas::contentId(subset.toJson());
}

std::map<std::string, std::string> judgedTestIds(const WorkItem& item, const std::filesystem::path& ws)
{
    std::map<std::string, std::string> out;
    for (const auto& test : item.gate.tests)
        if (!std::ranges::contains(item.files, test))
            if (const std::string text = files::slurp(ws / test); !text.empty()) out[test] = sub0canvas::contentId(text);
    return out;
}

}  // namespace sub0squad
