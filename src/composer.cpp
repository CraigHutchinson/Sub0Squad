#include "sub0squad/composer.hpp"

#include "json_util.hpp"
#include "sub0squad/engine.hpp"

#include <algorithm>
#include <numeric>

namespace sub0squad {

namespace {

constexpr std::string_view kSaidBefore = "(as said above)\n";

/// `text` without what stands under a heading of it and `earlier` holds byte for byte; the headings are added to `left`. What is no longer than the note that
/// takes its place stays.
std::string saidOnce(const std::string& text, const std::vector<std::string>& earlier, std::vector<std::string>& left)
{
    std::string out;
    for (std::size_t at = 0; at < text.size();) {
        const std::size_t line = std::min(text.find('\n', at), text.size() - 1) + 1;
        const std::string_view heading = std::string_view{text}.substr(at, line - at);
        out += heading;
        at = line;
        if (!heading.starts_with("# ") && !heading.starts_with("## ")) continue;
        std::size_t end = at;
        while (end < text.size() && !std::string_view{text}.substr(end).starts_with("# ") && !std::string_view{text}.substr(end).starts_with("## "))
            end = std::min(text.find('\n', end), text.size() - 1) + 1;
        std::string_view body = std::string_view{text}.substr(at, end - at);
        const std::size_t from = body.find_first_not_of("\r\n"), to = body.find_last_not_of("\r\n");
        if (from == std::string_view::npos) continue;
        const std::string_view said = body.substr(from, to + 1 - from);
        const auto whole = [&](const std::string& in) {   // whole lines of it, never the middle of one
            for (std::size_t found = in.find(said); found != std::string::npos; found = in.find(said, found + 1))
                if ((found == 0 || in[found - 1] == '\n') && (found + said.size() == in.size() || in[found + said.size()] == '\n')) return true;
            return false;
        };
        if (said.size() <= kSaidBefore.size() || std::ranges::none_of(earlier, whole)) continue;
        left.emplace_back(heading.substr(0, heading.find_last_not_of("\r\n") + 1));
        out += kSaidBefore;
        out += body.substr(to + 1 + (to + 1 < body.size() ? 1 : 0));   // the blank lines after it
        at = end;
    }
    return out;
}

}  // namespace

Composed compose(std::vector<Section> sections, std::size_t budget, const TokenCount& count)
{
    Composed out;
    std::vector<std::size_t> cost;
    std::vector<std::string> given;
    const bool documents = std::ranges::any_of(sections, &Section::document);
    for (Section& s : sections) {
        SectionRecord& record = out.record.emplace_back(SectionRecord{s.id, s.text.size(), s.text.size(), s.revision, {}});
        if (documents) given.push_back(s.text);
        if (s.document) s.text = saidOnce(s.text, std::vector<std::string>(given.begin(), given.end() - 1), record.saidBefore);
        record.sent = s.text.size();
        cost.push_back(count(s.text));
    }
    std::vector<std::size_t> order(sections.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::ranges::stable_sort(order, {}, [&](std::size_t i) { return sections[i].priority; });
    out.tokens = std::accumulate(cost.begin(), cost.end(), std::size_t{0});
    for (const std::size_t i : order) {
        if (out.tokens <= budget) break;
        Section& s = sections[i];
        if (!s.fit || cost[i] <= s.floor) continue;
        const std::size_t excess = out.tokens - budget;
        const std::size_t room = std::max(s.floor, cost[i] > excess ? cost[i] - excess : std::size_t{0});
        std::string fitted = s.fit(room);
        const std::size_t fittedCost = count(fitted);
        if (fittedCost >= cost[i]) continue;   // it has no smaller form
        out.tokens -= cost[i] - fittedCost;
        cost[i] = fittedCost;
        s.text = std::move(fitted);
        out.record[i].sent = s.text.size();
    }
    out.over = out.tokens > budget ? out.tokens - budget : 0;
    for (Section& s : sections) out.texts.push_back(std::move(s.text));
    return out;
}

std::string composeLine(int turn, const std::vector<SectionRecord>& sections, const std::string& focus, std::size_t budget, std::size_t over,
                        std::size_t overStep)
{
    json::Writer w;
    w.beginObject().kv("turn", static_cast<std::int64_t>(turn)).kv("focus", focus).kv("budget", static_cast<std::int64_t>(budget)).kv("over", static_cast<std::int64_t>(over));
    if (overStep > 0) w.kv("overStep", static_cast<std::int64_t>(overStep));
    w.key("sections").beginArray();
    for (const SectionRecord& s : sections) {
        w.beginObject().kv("id", s.id).kv("full", static_cast<std::int64_t>(s.full)).kv("sent", static_cast<std::int64_t>(s.sent));
        if (s.revision > 0) w.kv("revision", static_cast<std::int64_t>(s.revision));
        if (!s.saidBefore.empty()) {
            w.key("saidBefore").beginArray();
            for (const std::string& heading : s.saidBefore) w.str(heading);
            w.endArray();
        }
        w.endObject();
    }
    w.endArray().endObject();
    return w.take();
}

std::size_t turnBudget(int contextTokens, int replyTokens)
{
    const int margin = std::max(256, contextTokens / 32);
    return static_cast<std::size_t>(std::max(0, contextTokens - replyTokens - margin));
}

std::size_t turnBudget(const EngineProfile& engine, int replyTokens)
{
    const std::size_t window = turnBudget(engine.contextTokens, replyTokens);
    return engine.priceStepTokens > 0 ? std::min(window, turnBudget(engine.priceStepTokens, 0)) : window;
}

}  // namespace sub0squad
