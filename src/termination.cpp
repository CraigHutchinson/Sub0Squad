#include "sub0squad/termination.hpp"

#include <algorithm>
#include <format>

namespace sub0squad {

std::string_view toString(StopKind kind)
{
    switch (kind) {
        case StopKind::none: return "none";
        case StopKind::done: return "done";
        case StopKind::budget: return "budget-spent";
        case StopKind::converged: return "converged";
        case StopKind::oscillation: return "oscillation";
        case StopKind::diminishing: return "diminishing";
        case StopKind::held: return "held";
    }
    return "none";
}

namespace {

StopVerdict verdict(StopKind kind, std::string reason)
{
    StopVerdict v;
    v.kind = kind;
    v.reasons.push_back(std::move(reason));
    return v;
}

bool contains(const std::vector<std::string>& list, const std::string& s) { return std::ranges::find(list, s) != list.end(); }

/// "" or what ended the budget: passes, or the first of tokens, cost and wall time at 100 % of the envelope.
std::string budgetReason(const StopInput& in)
{
    const int limit = in.ceilingGranted && in.envelope.ceiling > in.envelope.passes ? in.envelope.ceiling : in.envelope.passes;
    if (limit > 0 && in.spent.passes >= limit) return std::format("passes {} of {}", in.spent.passes, limit);
    if (in.envelope.lifetime > 0 && in.spent.lifetime >= in.envelope.lifetime) return std::format("passes {} of {} over every brief", in.spent.lifetime, in.envelope.lifetime);
    if (in.envelope.tokens > 0 && in.spent.tokens >= in.envelope.tokens) return std::format("tokens {:.0f} of {:.0f}", in.spent.tokens, in.envelope.tokens);
    if (in.envelope.costUnits > 0 && in.spent.costUnits >= in.envelope.costUnits) return std::format("cost {:.4f} of {:.4f}", in.spent.costUnits, in.envelope.costUnits);
    if (in.envelope.wallSeconds > 0 && in.spent.wallSeconds >= in.envelope.wallSeconds) return std::format("wall time {:.0f} s of {:.0f} s", in.spent.wallSeconds, in.envelope.wallSeconds);
    return {};
}

/// "" or what makes the last pass a repeat of an earlier one.
std::string oscillationReason(const StopInput& in)
{
    const auto& h = in.history;
    if (in.stop.oscillation <= 0 || h.size() < 2) return {};
    const PassRecord& last = h.back();
    for (std::size_t i = 0; i + 1 < h.size(); ++i) {
        if (last.pass - h[i].pass > in.stop.oscillation) continue;
        for (const auto& fp : h[i].resolved)
            if (contains(last.raised, fp)) return std::format("finding {} was resolved at pass {} and raised again at pass {}", fp, h[i].pass, last.pass);
    }
    if (!last.artefact.empty())
        for (std::size_t i = 0; i + 2 < h.size(); ++i)   // not the pass before: a pass that changes nothing is `converged`'s
            if (h[i].artefact == last.artefact) return std::format("the output of pass {} is the output of pass {}", last.pass, h[i].pass);
    return {};
}

}  // namespace

StopVerdict stopRule(const StopInput& in)
{
    if (in.held) return verdict(StopKind::held, "an open blocking request holds the node");
    const auto& h = in.history;
    const PassRecord* last = h.empty() ? nullptr : &h.back();
    if (in.floorMet && last && last->nowOpen == 0) return verdict(StopKind::done, "the acceptance floor is met and no finding must be taken now");
    if (const std::string spent = budgetReason(in); !spent.empty()) return verdict(StopKind::budget, "the budget is spent: " + spent);
    // A pass that handed back the files the pass before was reviewed on changed nothing: whatever the reviewer finds now, another pass will not take it.
    if (in.stop.converged > 0 && h.size() >= 2 && h.back().nowOpen > 0 && !h.back().artefact.empty() && h.back().artefact == h[h.size() - 2].artefact)
        return verdict(StopKind::converged, "the last pass changed nothing");
    if (in.stop.converged > 0 && h.size() >= static_cast<std::size_t>(in.stop.converged)) {
        const auto window = h.last(static_cast<std::size_t>(in.stop.converged));
        if (std::ranges::all_of(window, [&](const PassRecord& p) { return p.nowResolved == 0 && p.statementsMet == window.front().statementsMet; }))
            return verdict(StopKind::converged, std::format("{} passes in a row met {} statements and resolved no finding", in.stop.converged, window.front().statementsMet));
    }
    if (const std::string repeated = oscillationReason(in); !repeated.empty()) return verdict(StopKind::oscillation, repeated);
    if (in.stop.diminishing && last) {
        const PassRecord* before = h.size() >= 2 ? &h[h.size() - 2] : nullptr;
        const bool onlySmall = !last->resolved.empty() && last->maxResolvedValue <= 1;
        const bool dearer = before && before->tokens > 0 && last->tokens > 2 * before->tokens && last->resolved.size() < before->resolved.size();
        if (onlySmall || dearer) {
            std::string why = onlySmall ? "the last pass resolved only findings worth 1"
                                        : std::format("the last pass spent {:.0f} tokens against {:.0f} before and resolved fewer findings", last->tokens, before->tokens);
            if (last->continueAsked && !in.continueUsed) {
                StopVerdict v = verdict(StopKind::none, why + ", but the review asked to continue (granted once)");
                v.continued = true;
                return v;
            }
            return verdict(StopKind::diminishing, "diminishing returns: " + why);
        }
    }
    return {};
}

StopAction actionOf(const StopVerdict& v, bool arbitrator)
{
    switch (v.kind) {
        case StopKind::none: return StopAction::proceed;
        case StopKind::done:
        case StopKind::budget:
        case StopKind::diminishing: return StopAction::accept;
        case StopKind::converged:
        case StopKind::oscillation: return arbitrator ? StopAction::arbitrate : StopAction::acceptWithDeficiency;
        case StopKind::held: return StopAction::wait;
    }
    return StopAction::proceed;
}

std::string_view deficiencyOf(StopKind kind)
{
    switch (kind) {
        case StopKind::budget: return "budget-spent";
        case StopKind::converged: return "converged";
        case StopKind::oscillation: return "oscillating";
        default: return {};
    }
}

}  // namespace sub0squad
