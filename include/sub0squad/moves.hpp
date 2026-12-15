#pragma once
/// @file moves.hpp
/// The escalation ladder as DATA (docs/architecture/loop-core.md section 9). `RulePolicy` (policy.hpp) walks a fixed order of rungs and a process could only
/// switch whole rungs off with six flags. Here the ladder is an ORDERED LIST of named moves: a process says which moves its decide stage may take and in
/// what order, and `chooseMove` takes the first whose guard holds. A guard is C++ (it reads some twenty facts of the failed attempt and its history, which
/// the closed predicate language cannot express) and each one holds today's condition and reason text verbatim, so the ladder over the full list is
/// byte for byte what `RulePolicy` decides (test_policy proves it over a grid of contexts).
///
/// A new move is one enum value, one guard function and one row of the table in moves.cpp.

#include "sub0squad/policy.hpp"

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// The moves, in the order of today's ladder (`allMoves()`).
enum class Move
{
    pauseHarness,       ///< a harness defect: pause
    failoverProvider,   ///< a provider fault: the next sibling engine, else pause
    budgetSpent,        ///< the attempt budget is used up: fail
    thinkIfStuck,       ///< a stuck near pass: the `think` strategy
    resumeSection,      ///< a fork left a section unaccepted: resume it, then think
    testsDisputed,      ///< a worker's concern disputes the tests: send them back
    testsRepeat,        ///< the same failures twice: send the tests back
    interfaceGap,       ///< a name the tests need is missing: rewrite the card
    sectionsIfOversize, ///< too big for one reply, a platform that divides by sections: forked sections
    divideIfOversize,   ///< too big for one attempt: divide into modules
    retry,              ///< a local attempt is left
    nearPassRetry,      ///< a near pass: a repair beyond the local attempts
    sections,           ///< first rung of a spent ladder where the platform divides by sections
    divide,             ///< first rung of a spent ladder where it does not
    reviseTests,        ///< send the tests back to their producer
    rearchitect,        ///< a dedicated job rewrites the card
    escalate            ///< the frontier stub, once
};

/// The move called `name` (`pause-harness`, `failover-provider`, `budget-spent`, `think-if-stuck`, `resume-section`, `tests-disputed`, `tests-repeat`,
/// `interface-gap`, `sections-if-oversize`, `divide-if-oversize`, `retry`, `near-pass-retry`, `sections`, `divide`, `revise-tests`, `rearchitect`,
/// `escalate`), or nothing.
[[nodiscard]] std::optional<Move> parseMove(std::string_view name);
[[nodiscard]] std::string_view toString(Move m);
/// Every move in today's order.
[[nodiscard]] const std::vector<Move>& allMoves();
/// The names of every move, comma separated, for an error message.
[[nodiscard]] std::string moveNames();

/// The switches of a process that remove moves (today's `leaf.allow.*` of a process-1 file). `movesOf` is the move list they mean.
struct MoveAllows
{
    bool decompose = true;        ///< `divide-if-oversize`, `divide`
    bool sections = true;         ///< `sections-if-oversize`, `sections`
    bool reviseTests = true;      ///< `tests-disputed`, `tests-repeat`, `revise-tests`
    bool rearchitect = true;      ///< `interface-gap`, `rearchitect`
    bool escalate = true;         ///< `escalate`
    bool thinkFirst = true;       ///< `think-if-stuck`, `resume-section`
    bool nearPassRepair = true;   ///< `near-pass-retry`
};
/// `allMoves()` without the moves a switch removes. `pause-harness`, `failover-provider`, `budget-spent` and `retry` are never removed.
[[nodiscard]] std::vector<Move> movesOf(const MoveAllows& allows);

/// The ladder: the first move in `order` whose guard holds, else `fail` (with today's reason). The reasons of the decision are `RulePolicy`'s, in the same
/// order; the `ctx.allow*` flags are NOT read (the order says which rungs exist), `ctx.maxDepth` is (until the flip, section 9 of the design).
[[nodiscard]] Decision chooseMove(const DecisionContext& ctx, std::span<const Move> order);

/// The rungs a move list lacks (none of the rung's moves is in it), in the names `processLacks` writes in a decision: decompose, sections, reviseTests,
/// rearchitect, escalate, thinkFirst.
[[nodiscard]] std::vector<std::string> lacksOf(std::span<const Move> order);

/// `chooseMove` as a decision policy over a fixed move list.
class MovePolicy final : public IDecisionPolicy
{
public:
    explicit MovePolicy(std::vector<Move> order) : order_(std::move(order)) {}
    [[nodiscard]] Decision decide(const DecisionContext& ctx) const override { return chooseMove(ctx, order_); }
    [[nodiscard]] const char* name() const override { return "moves-1"; }

private:
    std::vector<Move> order_;
};

}  // namespace sub0squad
