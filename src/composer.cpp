#include "sub0squad/composer.hpp"

#include "json_util.hpp"
#include "sub0squad/engine.hpp"

#include <algorithm>
#include <numeric>

namespace sub0squad {

Composed compose(std::vector<Section> sections, std::size_t budget, const TokenCount& count)
{
    Composed out;
    std::vector<std::size_t> cost;
    for (const Section& s : sections) {
        out.record.push_back({s.id, s.text.size(), s.text.size(), s.revision});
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
