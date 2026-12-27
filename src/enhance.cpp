#include "job_args.hpp"
#include "sub0squad/enhance.hpp"

#include "sub0squad/gate_records.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/review.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0squad/stance.hpp"

#include "file_util.hpp"
#include "json_util.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <print>

namespace sub0squad {

namespace fs = std::filesystem;

namespace {

constexpr std::string_view kBegin = "<!-- sub0squad:enhancements -->";
constexpr std::string_view kEnd = "<!-- /sub0squad:enhancements -->";
constexpr std::string_view kAsk = "Improve what the review registered for later, keeping the contract and every passing behaviour:";
/// What a worker's concern may take of a node's guidance (`nextRound`'s 4000): half, so the review's own findings still fit beside it.
constexpr std::size_t kConcernRoom = 2000;
/// A concern is worth more than a finding a review rated 1: a worker stopped short of what it was asked for it, or proposed better.
constexpr int kConcernValue = 2;

/// The node a concern of `raiser` goes to: "whoever owns what you name" (the CONCERN syntax), the first node of the plan whose file it names, else the raiser.
[[nodiscard]] std::string concernOwner(const Plan* plan, const std::string& raiser, std::string_view text)
{
    if (plan)
        for (const WorkItem& item : plan->items)
            if (item.id != raiser && std::ranges::any_of(item.files, [&](const std::string& file) { return text.contains(file); })) return item.id;
    return raiser;
}

/// The files of `plan` that `text` names, by path or by file name as a whole word.
[[nodiscard]] std::set<std::string> filesNamed(const Plan* plan, std::string_view text)
{
    const auto part = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '-'; };
    std::set<std::string> out;
    if (!plan) return out;
    for (const WorkItem& item : plan->items)
        for (const std::string& file : item.files) {
            const std::string name = file.substr(file.rfind('/') + 1);
            for (std::size_t at = text.find(name); at != std::string_view::npos; at = text.find(name, at + 1))
                if ((at == 0 || !part(text[at - 1])) && (at + name.size() == text.size() || !part(text[at + name.size()]))) { out.insert(file); break; }
        }
    return out;
}

/// What `taken` keys named is held against the nodes of `reopened` for which `putBack` holds: asked for, and not landed.
void keepUnlanded(Enhancement& record, const std::set<std::string>& taken, const std::function<bool(const std::string&)>& putBack)
{
    for (const RegisteredFinding& f : record.registered)
        if (taken.contains(f.key) && putBack(f.node)) record.unlanded[f.node].insert(f.files.begin(), f.files.end());
}

}  // namespace

std::string Enhancement::toJson() const
{
    json::Writer w;
    w.beginObject().kv("schema", "enhancement-1").kv("round", static_cast<std::int64_t>(round));
    w.key("registered").beginArray();
    for (const RegisteredFinding& f : registered)
    {
        w.beginObject().kv("node", f.node).kv("key", f.key).kv("value", static_cast<std::int64_t>(f.value)).kv("text", f.text).kv("anchor", f.anchor);
        if (!f.from.empty()) w.kv("from", f.from);
        if (!f.files.empty()) {
            w.key("files").beginArray();
            for (const std::string& file : f.files) w.str(file);
            w.endArray();
        }
        if (f.elsewhere) w.kvBool("elsewhere", true);
        w.endObject();
    }
    w.endArray().key("taken").beginArray();
    for (const std::string& k : taken) w.str(k);
    w.endArray().key("latest").beginArray();
    for (const std::string& k : latest) w.str(k);
    w.endArray().key("rolledBack").beginArray();
    for (const std::string& k : rolledBack) w.str(k);
    w.endArray().key("pending").beginObject();
    for (const auto& [node, guidance] : pending) w.kv(node, guidance);
    w.endObject().key("reopened").beginObject();
    for (const auto& [node, pass] : reopened) w.kv(node, pass);
    w.endObject().key("unlanded").beginObject();
    for (const auto& [node, files] : unlanded) {
        w.key(node).beginArray();
        for (const std::string& file : files) w.str(file);
        w.endArray();
    }
    w.endObject().kvBool("ended", ended).endObject();
    return w.take() + "\n";
}

Enhancement Enhancement::fromJson(const std::string& text)
{
    Enhancement out;
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string_view key = json::keyOf(f);
                if (key == "round") out.round = static_cast<int>(static_cast<std::int64_t>(f.value().get_int64()));
                else if (key == "taken") { for (auto k : f.value().get_array()) out.taken.insert(json::toString(k.value())); }
                else if (key == "latest") { for (auto k : f.value().get_array()) out.latest.insert(json::toString(k.value())); }
                else if (key == "rolledBack") { for (auto k : f.value().get_array()) out.rolledBack.insert(json::toString(k.value())); }
                else if (key == "pending") { for (auto entry : f.value().get_object()) out.pending[std::string{json::keyOf(entry)}] = json::toString(entry.value()); }
                else if (key == "reopened") { for (auto entry : f.value().get_object()) { const std::string node{json::keyOf(entry)}; out.reopened[node] = static_cast<int>(static_cast<std::int64_t>(entry.value().get_int64())); } }
                else if (key == "unlanded") {
                    for (auto entry : f.value().get_object()) {
                        std::set<std::string>& files = out.unlanded[std::string{json::keyOf(entry)}];
                        for (auto file : entry.value().get_array()) files.insert(json::toString(file.value()));
                    }
                }
                else if (key == "ended") out.ended = f.value().get_bool();
                else if (key == "registered") {
                    for (auto row : f.value().get_array()) {
                        RegisteredFinding r;
                        for (auto part : row.get_object()) {
                            const std::string_view k = json::keyOf(part);
                            if (k == "node") r.node = json::toString(part.value());
                            else if (k == "key") r.key = json::toString(part.value());
                            else if (k == "text") r.text = json::toString(part.value());
                            else if (k == "anchor") r.anchor = json::toString(part.value());
                            else if (k == "from") r.from = json::toString(part.value());
                            else if (k == "files") { for (auto file : part.value().get_array()) r.files.insert(json::toString(file.value())); }
                            else if (k == "elsewhere") r.elsewhere = part.value().get_bool();
                            else if (k == "value") r.value = static_cast<int>(static_cast<std::int64_t>(part.value().get_int64()));
                        }
                        out.registered.push_back(std::move(r));
                    }
                }
            }
        });
    } catch (const simdjson::simdjson_error&) { return {}; }
    return out;
}

std::vector<RegisteredFinding> registeredFindings(const fs::path& sandbox)
{
    std::vector<RegisteredFinding> out;
    std::set<std::string> seen;
    const auto plan = Plan::fromJson(readArtefact(sandbox, artefact::plan, {}));
    const RunArtefacts record = RunArtefacts::load(sandbox);
    std::set<std::string> repaired;   // the accepted files that are now as the validation left them
    if (plan)
        for (const WorkItem& item : plan->items)
            for (const auto& [path, by] : acceptedBy(sandbox, item.id))
                if (by == "validator") repaired.insert(path);
    const auto add = [&](RegisteredFinding found, const ArtefactPlace& raisedAt, bool concern) {
        const int accepted = acceptedPassIn(record.text(artefact::acceptance, {raisedAt.node}));
        found.elsewhere = accepted > 0 && raisedAt.pass != accepted;
        found.files = filesNamed(plan ? &*plan : nullptr, found.text + " " + found.anchor);
        if (concern && !found.files.empty() && std::ranges::includes(repaired, found.files)) found.elsewhere = true;
        // Said on several passes, it is of the accepted one when any of them is.
        if (seen.insert(found.key).second) out.push_back(std::move(found));
        else if (!found.elsewhere) std::ranges::find(out, found.key, &RegisteredFinding::key)->elsewhere = false;
    };
    for (const ArtefactRevision& held : record.everything(artefact::review)) {
        const auto review = reviewFromJson(held.text);
        if (!review) continue;
        if (!record.latest(artefact::acceptance, {review->node})) continue;
        const WorkItem* item = plan ? plan->find(review->node) : nullptr;
        for (const Finding& f : review->findings) {
            // A finding that needs another's files is that owner's to act on, whatever was proposed: it never re-opens the node it was found on.
            const auto owner = item ? findingOwner(*plan, *item, f) : std::nullopt;
            if (!owner && f.proposed != Disposition::registered) continue;
            const std::string node = owner ? *owner : review->node;
            const std::string key = node + "|" + (f.fingerprint.empty() ? f.text : f.fingerprint);
            add({node, key, f.text, f.anchor, f.value, owner ? review->node : std::string{}}, {review->node, held.place.pass}, false);
        }
    }
    // What workers raised on accepted nodes: a concern answered only on a revise or an arbitration would otherwise reach nobody once its node is accepted.
    for (const ArtefactRevision& held : record.everything(artefact::concerns)) {
        const std::string& raiser = held.place.node;
        if (!record.latest(artefact::acceptance, {raiser})) continue;
        for (const Concern& c : recordedConcerns(held.text)) {
            const std::string node = concernOwner(plan ? &*plan : nullptr, raiser, c.text);
            const std::string key = node + "|concern-" + fingerprintOf(c.text, "");
            const std::string text = "a worker's concern (" + (c.kind.empty() ? std::string{"no kind"} : c.kind) + "): " + fitText(c.text, kConcernRoom);
            add({node, key, text, "", kConcernValue, node == raiser ? std::string{} : raiser}, held.place, true);
        }
    }
    std::ranges::sort(out, [](const RegisteredFinding& a, const RegisteredFinding& b) { return a.value != b.value ? a.value > b.value : a.key < b.key; });
    return out;
}

Enhancement settledRound(Enhancement record, const std::function<int(const std::string&)>& acceptedPass)
{
    const auto putBack = [&](const std::string& node) {
        const auto was = record.reopened.find(node);
        return was != record.reopened.end() && was->second > 0 && acceptedPass(node) == was->second;
    };
    if (record.reopened.empty() || !record.pending.empty()) return record;   // none to judge, or not applied yet
    keepUnlanded(record, record.latest, putBack);
    record.ended = record.ended || std::ranges::all_of(record.reopened, [&](const auto& entry) { return putBack(entry.first); });
    record.reopened.clear();
    return record;
}

Enhancement nextRound(const Enhancement& previous, const std::vector<RegisteredFinding>& found, int rounds, int minValue, std::size_t limit)
{
    Enhancement next;
    next.round = previous.round;
    next.taken = previous.taken;
    next.rolledBack = previous.rolledBack;
    next.unlanded = previous.unlanded;
    next.ended = previous.ended;
    next.registered = found;
    for (const RegisteredFinding& f : previous.registered)   // what a rebuilt node's fresh reviews no longer repeat is still on record
        if (std::ranges::none_of(found, [&](const RegisteredFinding& g) { return g.key == f.key; })) next.registered.push_back(f);
    if (previous.ended || previous.round >= rounds) return next;
    const auto triedBefore = [&](const RegisteredFinding& f) {   // nothing it names is new to what this node was asked for and could not land
        const auto tried = next.unlanded.find(f.node);
        return tried != next.unlanded.end() && std::ranges::includes(tried->second, f.files);
    };
    for (const RegisteredFinding& f : found) {
        if (f.node.empty() || f.elsewhere || f.value < minValue || next.taken.contains(f.key) || triedBefore(f)) continue;   // no node owns what it needs: reported, never taken
        std::string& guidance = next.pending[f.node];
        const std::string line = "\n- " + f.text + (f.anchor.empty() ? std::string{} : " (" + f.anchor + ")");
        const std::size_t head = guidance.empty() ? kAsk.size() : guidance.size();
        if (head + line.size() > limit) continue;
        if (guidance.empty()) guidance = kAsk;
        guidance += line;
        next.taken.insert(f.key);
        next.latest.insert(f.key);
    }
    std::erase_if(next.pending, [](const auto& entry) { return entry.second.empty(); });
    if (!next.pending.empty()) ++next.round;
    return next;
}

std::string withEnhancementSection(const std::string& report, const Enhancement& record)
{
    std::string out = report;
    const auto from = out.find(kBegin);
    if (from != std::string::npos) {
        const auto to = out.find(kEnd, from);
        out.erase(from, to == std::string::npos ? std::string::npos : to + kEnd.size() + 1 - from);
    }
    if (record.registered.empty()) return out;
    if (!out.empty() && out.back() != '\n') out += '\n';
    out += std::string{kBegin} + "\n## Registered findings\n\nWhat reviews kept for later, and whether the enhancement stage took it up (" + std::to_string(record.round) + " round(s)).\n\n";
    for (const RegisteredFinding& f : record.registered)
        out += std::format("- [{}] {} (value {}{}): {}\n", record.rolledBack.contains(f.key) ? "rolled back" : record.taken.contains(f.key) ? "taken up" : f.elsewhere ? "not of the accepted work" : "open",
                           f.node.empty() ? std::string{"no node owns it"} : f.node, f.value, f.from.empty() ? std::string{} : ", raised on " + f.from, f.text);
    out += std::string{kEnd} + "\n";
    return out;
}

void noteEnhancementRolledBack(const fs::path& sandbox)
{
    Enhancement record = Enhancement::fromJson(readArtefact(sandbox, artefact::enhancement, {}));
    if (record.latest.empty()) return;
    keepUnlanded(record, record.latest, [](const std::string&) { return true; });
    record.rolledBack.merge(record.latest);
    record.latest.clear();
    record.reopened.clear();
    record.ended = true;
    (void)keepArtefact(sandbox, artefact::enhancement, {}, record.toJson(), "gate");
    if (std::error_code ec; fs::exists(sandbox / "report.md", ec)) files::writeFile(sandbox / "report.md", withEnhancementSection(files::slurp(sandbox / "report.md"), record));
}

int runEnhance(const std::vector<std::string>& args)
{
    const fs::path sandbox = jobArg(args, "workflow-dir", "");
    if (sandbox.empty()) { std::println(stderr, "usage: enhance --workflow-dir DIR [--rounds N] [--min-value N]"); return 64; }
    const int rounds = std::min(scopeLevel(jobArg(args, "scope-level", "")).enhanceRounds, std::max(0, std::atoi(jobArg(args, "rounds", "1").c_str())));
    const int minValue = std::max(1, std::atoi(jobArg(args, "min-value", "1").c_str()));
    const auto acceptedPass = [&](const std::string& node) { return acceptedPassIn(readArtefact(sandbox, artefact::acceptance, {node})); };
    Enhancement next = nextRound(settledRound(Enhancement::fromJson(readArtefact(sandbox, artefact::enhancement, {})), acceptedPass), registeredFindings(sandbox), rounds, minValue);
    for (const auto& [node, guidance] : next.pending) next.reopened[node] = acceptedPass(node);
    if (!keepArtefact(sandbox, artefact::enhancement, {}, next.toJson(), "enhance")) return 1;
    if (std::error_code ec; fs::exists(sandbox / "report.md", ec)) files::writeFile(sandbox / "report.md", withEnhancementSection(files::slurp(sandbox / "report.md"), next));
    std::println("enhance: {} registered, {} node(s) to improve (round {} of {})", next.registered.size(), next.pending.size(), next.round, rounds);
    return 0;
}

}  // namespace sub0squad
