#pragma once
/// @file moves.hpp
/// The escalation ladder as DATA (docs/architecture/loop-core.md section 9): an ORDERED LIST of named moves. A process says which moves its decide stage may take
/// and in what order, and `chooseMove` takes the first whose guard holds. A guard is C++ (it reads some twenty facts of the failed attempt and its history, which
/// the closed predicate language cannot express) and each one holds its condition and its reason text verbatim (test_policy proves the full list over a grid of
/// contexts, and the golden action logs hold every decision it writes).
///
/// A new move is one enum value, one guard function and one row of the table in moves.cpp.

#include "sub0squad/policy.hpp"

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// The moves, in the order of today's ladder (`allMoves()`: the default ladder, which leaves out the opt-in ones at the end).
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
    escalate,           ///< the frontier stub, once
    repairNearPass,     ///< opt-in: a near pass is repaired while passes remain, listed before the rungs that would divide or rewrite it
    acceptNearPass,     ///< opt-in: a near pass with nothing left to try is accepted, its failing tests set aside and declared
    adaptiveRepair      ///< opt-in: ask for a scoped diagnosis on repeated unresolved failed gates
};

/// The move called `name` (`pause-harness`, `failover-provider`, `budget-spent`, `think-if-stuck`, `resume-section`, `tests-disputed`, `tests-repeat`,
/// `interface-gap`, `sections-if-oversize`, `divide-if-oversize`, `retry`, `near-pass-retry`, `sections`, `divide`, `revise-tests`, `rearchitect`,
/// `escalate`, `repair-near-pass`, `accept-near-pass`), or nothing.
[[nodiscard]] std::optional<Move> parseMove(std::string_view name);
[[nodiscard]] std::string_view toString(Move m);
/// Every move in today's order.
[[nodiscard]] const std::vector<Move>& allMoves();
/// The names of every move, comma separated, for an error message.
[[nodiscard]] std::string moveNames();

/// The ladder: the first move in `order` whose guard holds, else `fail` with its reason. `ctx.processLacks` is not read (the order says which rungs exist; the
/// engine writes `lacksOf(order)` into the context), `ctx.maxDepth` is.
[[nodiscard]] Decision chooseMove(const DecisionContext& ctx, std::span<const Move> order);

/// The rungs a move list lacks (none of the rung's moves is in it), in the names `processLacks` writes in a decision: decompose, sections, reviseTests,
/// rearchitect, escalate, thinkFirst.
[[nodiscard]] std::vector<std::string> lacksOf(std::span<const Move> order);

}  // namespace sub0squad
