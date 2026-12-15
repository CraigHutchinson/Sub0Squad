#pragma once
/// @file termination.hpp
/// The termination rules of the loop (docs/architecture/loop-core.md section 5.8) as one pure function of a node's history. After every critique of a passing
/// gate the engine asks `stopRule`; the first rule that holds overrides whatever the agents proposed and is recorded as a decision with its reasons. A rule
/// that is off in the process (`stop.converged`, `stop.oscillation` 0, `stop.diminishing` false) never holds.

#include "sub0squad/budget.hpp"
#include "sub0squad/loop_process.hpp"

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// What one pass of a node did, as the engine reads it from the decisions and reviews of that pass.
struct PassRecord
{
    int pass = 0;
    bool gatePassed = false;
    int statementsMet = 0;                      ///< statements met after the pass
    int nowOpen = 0;                            ///< `now` findings open after the guard
    int nowResolved = 0;                        ///< `now` findings of the pass before that this pass resolved
    int maxResolvedValue = 0;                   ///< the greatest value among them (0: none)
    std::vector<std::string> raised, resolved;  ///< fingerprints of the findings this pass raised and resolved
    double tokens = 0;                          ///< tokens the pass spent
    std::string artefact;                       ///< content id of the pass's output tree
    bool continueAsked = false;                 ///< the review asked to continue, with a reason (rule 5)
    bool operator==(const PassRecord&) const = default;
};

enum class StopKind { none, done, budget, converged, oscillation, diminishing, held };
[[nodiscard]] std::string_view toString(StopKind kind);

struct StopVerdict
{
    StopKind kind = StopKind::none;
    bool continued = false;                     ///< rule 5 held and the review's one `continue` was granted: the node goes on, and the engine records the `continue`
    std::vector<std::string> reasons;           ///< what made the rule hold, for the decision record
    bool operator==(const StopVerdict&) const = default;
};

/// Everything `stopRule` reads (the design listed it as eight positional parameters; a struct says which is which).
struct StopInput
{
    std::span<const PassRecord> history;        ///< this node's passes, oldest first
    StopParams stop;                            ///< the process's switches
    Envelope envelope;                          ///< the node's
    Spend spent;                                ///< over its subtree, as of now
    bool held = false;                          ///< an open blocking request is in scope
    bool floorMet = false;                      ///< `floorOf(...).met`
    bool continueUsed = false;                  ///< the node already had its one `continue` of rule 5
    bool ceilingGranted = false;                ///< an arbitrator's `continue` lets the passes reach `envelope.ceiling`
};

/// The first rule that holds, in this order:
///  held        an open blocking request: wait, decide nothing (the design listed it last; nothing can be accepted while it is open, so it is first)
///  1 done      the floor is met and no `now` finding is open
///  2 budget    passes used up (the envelope's, or its ceiling once granted), or tokens, cost or wall time at 100 % of the envelope
///  3 converged `stop.converged` passes in a row with the same count of met statements and no `now` finding resolved
///  4 oscillation  a fingerprint resolved at pass k raised again within `stop.oscillation` passes, or the pass's output the same as an earlier pass's
///                 other than the one before
///  5 diminishing  `stop.diminishing` and the last pass resolved only value-1 findings, or spent more than twice the tokens of the pass before for fewer
///                 resolved findings: stop, unless the review asked to continue and that has not been granted before (then `continued`)
[[nodiscard]] StopVerdict stopRule(const StopInput& in);

/// What the engine does with a verdict.
enum class StopAction
{
    proceed,                ///< no rule holds (or the `continue` was granted): the node's next pass
    accept,                 ///< accept; the floor's deficiencies stay recorded
    acceptWithDeficiency,   ///< accept and record `deficiencyOf(kind)` (rules 3 and 4 without an arbitrator)
    arbitrate,              ///< an `arbitrate` job decides (`converged` or `oscillation`)
    wait                    ///< held
};
/// `arbitrator` is the process's `decide.arbitrator`: without one rules 3 and 4 accept with the deficiency `converged` or `oscillating`.
[[nodiscard]] StopAction actionOf(const StopVerdict& verdict, bool arbitrator);
/// The deficiency a rule records when it ends a node without full acceptance: `budget-spent`, `converged`, `oscillating`; "" for the others.
[[nodiscard]] std::string_view deficiencyOf(StopKind kind);

}  // namespace sub0squad
