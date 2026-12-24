#include "job_args.hpp"
#include "sub0squad/enhance.hpp"

#include "sub0squad/plan.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/review.hpp"
#include "sub0squad/stance.hpp"

#include "file_util.hpp"
#include "json_util.hpp"

#include <algorithm>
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
    w.endObject().endObject();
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
    const auto plan = Plan::fromJson(files::slurp(sandbox / "plan.json"));
    std::error_code ec;
    for (fs::recursive_directory_iterator it(sandbox / "nodes", ec), end; !ec && it != end; it.increment(ec)) {
        if (it->path().filename() != "review.json") continue;
        const auto review = reviewFromJson(files::slurp(it->path()));
        if (!review) continue;
        if (!fs::exists(sandbox / "nodes" / review->node / "accepted.json", ec)) continue;
        const WorkItem* item = plan ? plan->find(review->node) : nullptr;
        for (const Finding& f : review->findings) {
            // A finding that needs another's files is that owner's to act on, whatever was proposed: it never re-opens the node it was found on.
            const auto owner = item ? findingOwner(*plan, *item, f) : std::nullopt;
            if (!owner && f.proposed != Disposition::registered) continue;
            const std::string node = owner ? *owner : review->node;
            const std::string key = node + "|" + (f.fingerprint.empty() ? f.text : f.fingerprint);
            if (seen.insert(key).second) out.push_back({node, key, f.text, f.anchor, f.value, owner ? review->node : std::string{}});
        }
    }
    // What workers raised on accepted nodes: a concern answered only on a revise or an arbitration would otherwise reach nobody once its node is accepted.
    for (fs::recursive_directory_iterator it(sandbox / "nodes", ec), end; !ec && it != end; it.increment(ec)) {
        if (it->path().filename() != "concerns.md") continue;
        const std::string raiser = fs::relative(it->path(), sandbox / "nodes", ec).begin()->string();
        if (!fs::exists(sandbox / "nodes" / raiser / "accepted.json", ec)) continue;
        for (const Concern& c : recordedConcerns(files::slurp(it->path()))) {
            const std::string node = concernOwner(plan ? &*plan : nullptr, raiser, c.text);
            const std::string key = node + "|concern-" + fingerprintOf(c.text, "");
            const std::string text = "a worker's concern (" + (c.kind.empty() ? std::string{"no kind"} : c.kind) + "): " + fitText(c.text, kConcernRoom);
            if (seen.insert(key).second) out.push_back({node, key, text, "", kConcernValue, node == raiser ? std::string{} : raiser});
        }
    }
    std::ranges::sort(out, [](const RegisteredFinding& a, const RegisteredFinding& b) { return a.value != b.value ? a.value > b.value : a.key < b.key; });
    return out;
}

Enhancement nextRound(const Enhancement& previous, const std::vector<RegisteredFinding>& found, int rounds, int minValue, std::size_t limit)
{
    Enhancement next;
    next.round = previous.round;
    next.taken = previous.taken;
    next.rolledBack = previous.rolledBack;
    next.registered = found;
    for (const RegisteredFinding& f : previous.registered)   // what a rebuilt node's fresh reviews no longer repeat is still on record
        if (std::ranges::none_of(found, [&](const RegisteredFinding& g) { return g.key == f.key; })) next.registered.push_back(f);
    if (previous.round >= rounds) return next;
    for (const RegisteredFinding& f : found) {
        if (f.node.empty() || f.value < minValue || next.taken.contains(f.key)) continue;   // no node owns what it needs: reported, never taken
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
        out += std::format("- [{}] {} (value {}{}): {}\n", record.rolledBack.contains(f.key) ? "rolled back" : record.taken.contains(f.key) ? "taken up" : "open",
                           f.node.empty() ? std::string{"no node owns it"} : f.node, f.value, f.from.empty() ? std::string{} : ", raised on " + f.from, f.text);
    out += std::string{kEnd} + "\n";
    return out;
}

void noteEnhancementRolledBack(const fs::path& sandbox)
{
    Enhancement record = Enhancement::fromJson(files::slurp(sandbox / "enhancement.json"));
    if (record.latest.empty()) return;
    record.rolledBack.merge(record.latest);
    record.latest.clear();
    files::writeFile(sandbox / "enhancement.json", record.toJson());
    if (std::error_code ec; fs::exists(sandbox / "report.md", ec)) files::writeFile(sandbox / "report.md", withEnhancementSection(files::slurp(sandbox / "report.md"), record));
}

int runEnhance(const std::vector<std::string>& args)
{
    const fs::path sandbox = jobArg(args, "workflow-dir", "");
    if (sandbox.empty()) { std::println(stderr, "usage: enhance --workflow-dir DIR [--rounds N] [--min-value N]"); return 64; }
    const int rounds = std::min(scopeLevel(jobArg(args, "scope-level", "")).enhanceRounds, std::max(0, std::atoi(jobArg(args, "rounds", "1").c_str())));
    const int minValue = std::max(1, std::atoi(jobArg(args, "min-value", "1").c_str()));
    const Enhancement next = nextRound(Enhancement::fromJson(files::slurp(sandbox / "enhancement.json")), registeredFindings(sandbox), rounds, minValue);
    files::writeFile(sandbox / "enhancement.json", next.toJson());
    if (std::error_code ec; fs::exists(sandbox / "report.md", ec)) files::writeFile(sandbox / "report.md", withEnhancementSection(files::slurp(sandbox / "report.md"), next));
    std::println("enhance: {} registered, {} node(s) to improve (round {} of {})", next.registered.size(), next.pending.size(), next.round, rounds);
    return 0;
}

}  // namespace sub0squad
