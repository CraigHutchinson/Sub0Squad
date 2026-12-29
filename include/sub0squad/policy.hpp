#pragma once
/// @file policy.hpp
/// The decision seam (DESIGN.md section 16 (archived: docs/archive.md)): given what is known about an item that just failed, answer retry, escalate or
/// fail, with reasons and the inputs used so the decision can be audited and replayed offline against a different policy.

#include "sub0squad/failure_class.hpp"
#include "sub0squad/engine_ladder.hpp"

#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

struct DecisionContext
{
    std::string workflow, item;
    int attempt = 0;               ///< the attempt that just failed (1-based)
    int localAttempts = 0;         ///< attempts made on the local tier so far
    int frontierAttempts = 0;      ///< attempts made on the frontier-stub tier so far
    std::string failedRole;        ///< "agent" or "gate"
    std::string failure;           ///< short description (exit code, gate output tail)
    int complexity = 1;            ///< planner estimate 1..5
    OffMachinePolicy frontier = OffMachinePolicy::stub;
    int maxLocalAttempts = 2;
    int maxFrontierAttempts = 1;
    // The escalation ladder (OPTIMIZATION.md (archived: docs/archive.md)): what has been tried for this item, and where it sits in the plan.
    int depth = 0;                 ///< division depth of the item (dots in its id)
    int totalAttempts = 0;         ///< every attempt-like job so far: agent, decompose and rearchitect all count
    int maxTotalAttempts = 10;   // 8 plus the near-pass repair allowance, so repairs never starve the final escalation
    bool splittable = false;       ///< more than one file, or complexity of at least 2
    bool hasTestDep = false;       ///< the node is graded by tests another node (a `tests` node) produced
    bool concernDisputesTests = false;  ///< a worker's concern says the tests are wrong and names a test file (GW29; only with requests on)
    bool testsImpossible = false;  ///< every failing test asks what nobody can do (`OutsideReach::check`), and its trial could neither correct it nor set it aside
    bool repeatedFailure = false;  ///< the same tests failed with the same messages as the previous attempt (gate exit code 5)
    bool oversize = false;         ///< the attempt did not run: the agent measured the item as too big for one attempt (agent exit code 4)
    bool frontierHasReference = true;  ///< the frontier stub can produce this item (a reference exists); false = escalation would only repeat a failure
    bool interfaceGap = false;     ///< the failed gate found a name the tests need that the module does not provide (gate exit code 6): the contract is the next scope up, not another leaf attempt
    bool nearPass = false;         ///< the failed gate had at least 10 tests and at most 15 % of them failing (gate exit code 3)
    int maxNearPassRepairs = 2;    ///< extra local repair attempts granted to a near pass before the ladder moves on
    /// A near pass whose files are byte for byte the previous attempt's (gate exit code 7): the repair changed nothing that stands, so one more plain repair
    /// would end the same way. The ladder goes to the `think` strategy FIRST, once (`thinkTried`), before `reviseTests` and `rearchitect`: tests of which
    /// nearly all pass are probably right, so they are the last thing to dispute.
    bool mostlyPasses = false;     ///< the latest judged attempt fails at most 15 % of 10 tests or more, whatever its class: working code is repaired, not divided
    bool stuckNearPass = false, thinkTried = false;
    /// The attempt was a fork that left a section UNACCEPTED (gate exit code 8; catalogue row 75): that section is the first cause, and every error about
    /// unused code in the file is its consequence. The ladder retries (the fork resumes its canvas and writes only that section, with the hint of a known
    /// diagnostic); when the attempt before it ended the same way (`unacceptedBefore`) it applies `think` once; no whole-file rung comes before these.
    bool unacceptedSection = false, unacceptedBefore = false;
    bool interfaceGapBefore = false;   ///< the attempt before this one also lacked a name the tests need: a first such failure gets one plain retry
    bool decomposeTried = false, reviseTried = false, rearchitectTried = false;
    bool testsRewritten = false;   ///< the tests were sent back once and have been rewritten since: a worker may dispute them directly once more
    /// A worker, or what refused them, says the tests are wrong and may still send them back: once, and once more over tests rewritten since.
    [[nodiscard]] bool disputeStands() const noexcept { return (concernDisputesTests || testsImpossible) && hasTestDep && (!reviseTried || testsRewritten); }
    /// The item's gates said whether its tests ran (`testsRan` in their result), and no test of them has ever failed: every failure was before the tests
    /// (a compile error, a missing file) or in the agent. Nothing then speaks against the tests, so `reviseTests` is skipped (it would dispute accepted
    /// tests with an empty failure list). False when no gate reported, as gates before this field did: the ladder is then as it was.
    bool testsNeverFailed = false;
    /// Every test passed on the attempt that failed: the gate refused what it built when it was driven (`refusedByDrive` in its result), and whatever failed before
    /// is mended. The tests are not sent back for it (calc-haiku-full-9: twice, for a script the page did not load).
    bool testsAllPass = false;
    /// Nothing speaks against the tests, so the ladder does not send them back. A worker that says a test is wrong is still heard.
    [[nodiscard]] bool testsCleared() const noexcept { return testsNeverFailed || testsAllPass; }
    int maxDepth = 2;                   ///< the deepest division (`delegate.maxDepth`); the ladder divides a node only above it
    /// The rungs of the ladder this workflow's PROCESS lacks (`lacksOf(moves)`: decompose, sections, reviseTests, rearchitect, escalate, thinkFirst): the recorded decision
    /// lists them (only when there are any), so it can be explained from its own inputs.
    std::vector<std::string> processLacks;
    /// The node's work kind, as `toString(Work)` (node.hpp) says it: `code`, `tests`, `mixed` or `compose`. Only a node that writes code is ever divided: a `tests` node
    /// writes one test file, and an architect asked to divide it invents implementation work (docs/proving/interventions.md row 44).
    std::string work = "code";
    /// Whether this node writes code (`code` or `mixed`): the only kind the ladder divides.
    [[nodiscard]] bool codeNode() const noexcept { return work == "code" || work == "mixed"; }
    /// The project's harness divides work by SECTIONS of a file, never into new modules (row 45: in a compiled language a new module needs a header that
    /// no item owns). Where the ladder would divide, it writes the item as forked sections instead, once.
    bool divideBySections = false, sectionsTried = false;
    /// The attempt that just failed already ran as forked sections (catalogue row 73): the `sections` rung would repeat the failing attempt's own executor,
    /// so it is skipped. A rung never repeats what just failed.
    bool forked = false;
    /// Classified failure from the execution backend or gate, if available (drives two-axis provider/harness routing).
    std::optional<FailureClass> failureClass;
    /// Horizontal provider failover hops taken so far on the current attempt, and the per-attempt cap.
    int providerHops = 0;
    int maxProviderHops = 3;
    /// Next healthy, authorized sibling engine in the active rung (populated by workflow/health router), or empty if none.
    std::string nextSiblingEngine;
};

/// retry: another local attempt. decompose: ask the model to divide the item. reviseTests: send back to the producer (the tester that wrote
/// the tests this item is graded by). rearchitect: a dedicated job rewrites the work card. escalate: the frontier-stub tier. fail.
/// sections: the next attempt writes the item as forked sections on the canvas (a skeleton, then one function per session).
/// think: the next attempt runs under the manager's `think` strategy (reasoning on, a bigger budget); the workflow records it as that strategy.
/// failover: horizontal failover to a sibling engine on a provider fault without consuming a task attempt.
/// pause: halt item progress on an unrecoverable harness defect or when all sibling engines in a rung are exhausted/in cooldown.
enum class Action { retry, escalate, fail, decompose, reviseTests, rearchitect, sections, think, failover, pause };

struct Decision
{
    Action action = Action::fail;
    std::string tier;                  ///< tier for the next attempt ("local" or "frontier-stub"), empty on fail
    std::string targetEngine;          ///< sibling engine selected when action == Action::failover
    std::vector<std::string> reasons;  ///< ordered, human readable
    double confidence = 1.0;
};

[[nodiscard]] const char* toString(Action a);
[[nodiscard]] std::string toJson(const DecisionContext& ctx, const Decision& d);

/// Divide an item before it is attempted? A division is not free: an architect job writes about 2,700 tokens (10 to 15 minutes at 3 to 5 tok/s on the
/// 9B) before any part starts, plus the parts' own tests and the integration. So: always when the estimate cannot fit one attempt (`ceiling`);
/// never at or under the soft budget; in between only when the time saved on the critical path, `estimate x (1 - 1/parallelism)` with the parallelism the
/// engine's idle slots allow (at most 4), is more than the division costs. On a slow engine this is nearly the ceiling alone; on a fast one it divides
/// more. An unknown engine state counts as no spare capacity.
/// Capacity classes of the daemon's job slots (catalogue row 19). A workflow's STRUCTURAL jobs (everything that is not an agent's attempt: gates, the planner,
/// integration, the architect) decide what the workers do next, and most of them are short and need no engine. Queued behind workers that hold every job
/// slot for an hour each, a ten-second gate kept an accepted item from being accepted and its dependants from starting.
///   * a structural job that holds no engine lease may use one of `kStructuralReserve` slots of its own, beyond `--max-jobs`;
///   * among the jobs that may start, structural ones go first (so the architect gets the next free engine slot), then the oldest.
/// It is a reserve and an order, not strict priority: a running worker is never stopped for a structural job.
/// Decided (lead, 2026-11-14): the reserve stays two slots, and a job that needs the engine (the architect) gets NO reserved engine slot: for it the class
/// is an order only.
inline constexpr int kStructuralReserve = 2;
/// Whether a job is structural: it belongs to a workflow and its step is not an agent's attempt.
[[nodiscard]] bool isStructuralJob(std::string_view workflow, std::string_view role);
/// Whether a queued job may start now. `structuralUnleased`: the candidate is structural and holds no lease. `activeNormal`: running jobs that count against
/// `maxJobs` in the ordinary way; `activeReserved`: running structural jobs without a lease.
[[nodiscard]] bool admitsJob(bool structuralUnleased, int activeNormal, int activeReserved, int maxJobs);

[[nodiscard]] bool shouldDivide(long estimate, long softBudget, long ceiling, int idleSlots, int totalSlots, long divisionCost = 2700);

/// Which slot of a lease a starting job takes: the one its node used last time when it is free (the server keeps that slot's cache, so a retry
/// skips the prefill of the card and tests it shares with the earlier attempt: measured 19 s cold against 4.5 s warm for a 3,000 token prompt on the 9B),
/// otherwise the lowest free one. `used` holds the slots in use; the result is below `cap` whenever one is free.
[[nodiscard]] int chooseLeaseSlot(int cap, const std::set<int>& used, int preferred);

}  // namespace sub0squad
