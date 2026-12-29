#pragma once
/// @file budget.hpp
/// Budgets as pure functions (docs/architecture/loop-core.md section 5.9). A node's ENVELOPE comes from the process, the run's flags and the plan: the root's
/// envelope is divided down the tree and a node's own `budget` can only narrow its share (C2). Its SPEND is read from the ledger records and the jobs the daemon
/// hands the engine (never from a file, so `advance` stays pure) and from the node's pass count; a daemon restart reads the same records and so never resets one.
/// Spend is known only when a job has finished: a pass can overshoot an envelope, and a decision records by how much.

#include "sub0squad/ledger.hpp"
#include "sub0squad/loop_process.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/job_store.hpp"
#include "sub0squad/predicate.hpp"

#include <span>
#include <string>
#include <string_view>

namespace sub0squad {

/// True when `item` is `node` or lies below it (ids are dotted paths); every item lies below the root, "".
[[nodiscard]] bool inSubtree(std::string_view node, std::string_view item);

/// What a node may use. 0: unlimited. Passes are per node kind and never divided; tokens, cost and wall time are divided among children.
struct Envelope
{
    int passes = 0;
    /// Passes beyond `passes` up to here need an arbitrator's `continue` (0: none). Leaves only, and never past a limit the node narrowed itself.
    int ceiling = 0;
    double tokens = 0, costUnits = 0, wallSeconds = 0;
    /// The passes a leaf may be charged in all, whatever briefs it is given: a dispute or an enhancement gives it `passes` again, never more life (0: no cap).
    int lifetime = 0;
    bool operator==(const Envelope&) const = default;
};

/// What a node has used, over its whole subtree.
struct Spend
{
    int passes = 0;     ///< those made to the present brief
    double tokens = 0, costUnits = 0, wallSeconds = 0;
    int lifetime = 0;   ///< the passes of every brief
    bool operator==(const Spend&) const = default;
};

/// The envelope of `node` (`""`: the root). `root` overrides the process's `budget.tokens`, `costUnits` and `wallSeconds` where it is not 0 (the run's
/// `--budget-*` flags; its `passes` and `ceiling` are not read). Each parent keeps `reservePercent` of its envelope for its own integration and critique and
/// divides the rest among its children in proportion to their `complexity`; a node's own `budget` narrows its share and never widens it; 0 stays unlimited
/// all the way down unless a node limits itself. Passes: `budget.passes.root`, `.branch` for a node with children, `.leaf` otherwise, narrowed by the node's own.
/// A leaf's lifetime is the process's leaf passes `kLifetimeBriefs` times over (its ceiling, when that is more), however little it narrowed itself to.
/// A node the plan does not have gets the leaf passes and no other limit.
inline constexpr int kLifetimeBriefs = 2;   ///< the work that was asked for, and as much again for all that is asked of it later
[[nodiscard]] Envelope envelopeOf(const LoopProcess& process, const Plan& plan, std::string_view node, const Envelope& root);

/// "" or the first node whose own budget is wider than its share (C2), naming the node and the limit.
[[nodiscard]] std::string budgetProblem(const LoopProcess& process, const Plan& plan, const Envelope& root);

/// The spend of `node`'s subtree: the tokens (in plus out) and cost units of the ledger records whose `item` is the node or starts with `node + "."` (the root:
/// every record), the wall time of the finished jobs of those items (`finishedAt - startedAt`), and `passes` and
/// `lifetime` as the caller counted them (`NodeView::briefAttempts`, `taskAttempts`).
[[nodiscard]] Spend spendOf(std::string_view node, std::span<const LedgerRecord> ledger, std::span<const JobRecord* const> jobs, int passes, int lifetime = 0);

/// Percent of the envelope left, 0 to 100 (100 when that limit is unlimited, 0 when it is used up or over). `kind`: `NodeFacts::passes`, `tokens`, `costUnits`
/// or `wallSeconds`. Rounded down, so 100 means nothing is spent.
[[nodiscard]] int leftPercent(const Envelope& envelope, const Spend& spent, NodeFacts::Budget kind);
/// The same by the name the predicate language uses (`passes`, `tokens`, `costUnits`, `wallSeconds`); -1 for any other word.
[[nodiscard]] int leftPercent(const Envelope& envelope, const Spend& spent, std::string_view kind);

}  // namespace sub0squad
