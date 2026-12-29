#include "sub0squad/budget.hpp"

#include <algorithm>
#include <cmath>
#include <format>

namespace sub0squad {

namespace {

/// What a node's parent hands it before the node's own budget narrows it.
struct Share { double tokens = 0, costUnits = 0, wallSeconds = 0; };

/// `parent` keeps `reservePercent` and divides the rest among `item` and its siblings in proportion to `complexity`; 0 stays 0 (unlimited).
Share shareOf(const LoopProcess& process, const Plan& plan, const WorkItem& item, const Envelope& parent)
{
    int total = 0;
    for (const WorkItem* sibling : childrenOf(plan, parentOf(item.id))) total += std::max(1, sibling->complexity);
    if (total <= 0) total = std::max(1, item.complexity);
    const double kept = (100.0 - process.budget.reservePercent) / 100.0;
    const double mine = std::max(1, item.complexity);
    const auto part = [&](double whole) { return whole * kept * mine / total; };
    return {part(parent.tokens), part(parent.costUnits), part(parent.wallSeconds)};
}

/// A limit narrowed by the node's own: the smaller of the two, whichever exists.
double narrowed(double share, double own) { return own <= 0 ? share : share <= 0 ? own : std::min(share, own); }

Envelope rootOf(const LoopProcess& process, const Envelope& root)
{
    Envelope e;
    e.passes = process.budget.rootPasses;
    e.tokens = root.tokens > 0 ? root.tokens : static_cast<double>(process.budget.tokens);
    e.costUnits = root.costUnits > 0 ? root.costUnits : process.budget.costUnits;
    e.wallSeconds = root.wallSeconds > 0 ? root.wallSeconds : static_cast<double>(process.budget.wallSeconds);
    return e;
}

}  // namespace

bool inSubtree(std::string_view node, std::string_view item)
{
    return node.empty() || item == node || (item.size() > node.size() && item.starts_with(node) && item[node.size()] == '.');
}

Envelope envelopeOf(const LoopProcess& process, const Plan& plan, std::string_view node, const Envelope& root)
{
    Envelope env = rootOf(process, root);
    if (node.empty()) return env;
    std::vector<std::string> chain = ancestorsOf(node);   // nearest first, ending with the root
    std::ranges::reverse(chain);
    chain.erase(chain.begin());                           // the root itself is `env`
    chain.emplace_back(node);
    for (const auto& id : chain) {
        const WorkItem* item = plan.find(id);
        if (!item) return Envelope{.passes = process.budget.leafPasses};
        const Share share = shareOf(process, plan, *item, env);
        const bool branch = !childrenOf(plan, id).empty();
        const int kind = branch ? process.budget.branchPasses : process.budget.leafPasses;
        const int own = item->budget.passes;
        const bool narrowedPasses = own > 0 && own < kind;
        env.passes = narrowedPasses ? own : kind;
        // passes beyond the limit need an arbitrator, and only a leaf that did not narrow itself may ask for them
        env.ceiling = !branch && !narrowedPasses && process.budget.ceiling > env.passes ? process.budget.ceiling : 0;
        env.lifetime = branch ? 0 : std::max(process.budget.ceiling, kLifetimeBriefs * process.budget.leafPasses);
        env.tokens = narrowed(share.tokens, static_cast<double>(item->budget.tokens));
        env.costUnits = narrowed(share.costUnits, item->budget.costUnits);
        env.wallSeconds = narrowed(share.wallSeconds, static_cast<double>(item->budget.wallSeconds));
    }
    return env;
}

std::string budgetProblem(const LoopProcess& process, const Plan& plan, const Envelope& root)
{
    for (const WorkItem& it : plan.items) {
        if (!it.budget.any()) continue;
        const Envelope parent = envelopeOf(process, plan, parentOf(it.id), root);
        const Share share = shareOf(process, plan, it, parent);
        const auto over = [&](const char* what, double own, double allowed) -> std::string {
            return own > 0 && allowed > 0 && own > allowed
                ? std::format("item '{}': its {} budget of {} is over its share of {:.0f} (a node may narrow its share, never widen it)", it.id, what, own, allowed)
                : std::string{};
        };
        for (auto p : {over("token", static_cast<double>(it.budget.tokens), share.tokens), over("cost", it.budget.costUnits, share.costUnits),
                       over("wall-time", static_cast<double>(it.budget.wallSeconds), share.wallSeconds)})
            if (!p.empty()) return p;
    }
    return {};
}

Spend spendOf(std::string_view node, std::span<const LedgerRecord> ledger, std::span<const JobRecord* const> jobs, int passes, int lifetime)
{
    Spend s;
    s.passes = passes;
    s.lifetime = lifetime;
    for (const LedgerRecord& r : ledger)
        if (inSubtree(node, r.item)) { s.tokens += r.tokensIn + r.tokensOut; s.costUnits += r.costUnits; }
    for (const JobRecord* j : jobs)
        if (j && inSubtree(node, j->spec.item) && j->finishedAt > j->startedAt && j->startedAt > 0) s.wallSeconds += j->finishedAt - j->startedAt;
    return s;
}

int leftPercent(const Envelope& e, const Spend& s, NodeFacts::Budget kind)
{
    double limit = 0, used = 0;
    switch (kind) {
        case NodeFacts::passes: limit = e.passes; used = s.passes; break;
        case NodeFacts::tokens: limit = e.tokens; used = s.tokens; break;
        case NodeFacts::costUnits: limit = e.costUnits; used = s.costUnits; break;
        case NodeFacts::wallSeconds: limit = e.wallSeconds; used = s.wallSeconds; break;
        case NodeFacts::budgetKinds: break;
    }
    if (limit <= 0) return 100;
    const double left = std::floor((limit - used) * 100.0 / limit + 1e-9);
    return static_cast<int>(std::clamp(left, 0.0, 100.0));
}

int leftPercent(const Envelope& e, const Spend& s, std::string_view kind)
{
    if (kind == "passes") return leftPercent(e, s, NodeFacts::passes);
    if (kind == "tokens") return leftPercent(e, s, NodeFacts::tokens);
    if (kind == "costUnits") return leftPercent(e, s, NodeFacts::costUnits);
    if (kind == "wallSeconds") return leftPercent(e, s, NodeFacts::wallSeconds);
    return -1;
}

}  // namespace sub0squad
