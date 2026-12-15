// The decision rules as pure functions: the ladder (near pass, testers, sections, oversize, interface gap, repeated failure, the stub), capacity classes,
// when a division pays, slot affinity.
#include "sub0squad/fixtures.hpp"
#include "workflow_sim.hpp"
#include "sub0squad/runner.hpp"
#include <sstream>
#include <filesystem>
#include <fstream>
#include "sub0squad/briefing.hpp"
#include "sub0squad/canvas.hpp"
#include "sub0squad/division.hpp"
#include "sub0squad/edits.hpp"
#include "sub0squad/outline.hpp"
#include "sub0squad/overseer.hpp"
#include "sub0squad/qa.hpp"
#include "sub0squad/recall.hpp"
#include "sub0squad/triage.hpp"
#include "sub0squad/mends.hpp"
#include "sub0squad/moves.hpp"
#include "sub0squad/workflow.hpp"

int main()
{
    sub0squad::registerBuiltinRunners();   // the registry starts empty: this program is its own composition root
    { RulePolicy policy; // Near pass: a gate failure with few failing tests is repaired (extra local attempts), not divided; a bad failure still climbs the ladder.
        DecisionContext c; c.workflow = "w"; c.item = "engine"; c.attempt = 2; c.localAttempts = 2; c.failedRole = "gate"; c.splittable = true; c.nearPass = true;
        c.totalAttempts = 2;
        CHECK(policy.decide(c).action == Action::retry);
        c.localAttempts = 4;                       // the repair allowance is used up
        CHECK(policy.decide(c).action == Action::decompose);
        c.localAttempts = 2; c.nearPass = false;   // not a near pass: the ladder starts at decompose
        CHECK(policy.decide(c).action == Action::decompose);
    }
    { RulePolicy policy; // Row 44: only a developer's item is ever divided. A tester that fails goes retry, then the card is rewritten, then escalation or fail.
        DecisionContext c; c.persona = "tester"; c.localAttempts = 2; c.maxLocalAttempts = 2; c.totalAttempts = 2; c.splittable = true; c.frontier = OffMachinePolicy::off;
        CHECK(policy.decide(c).action == Action::rearchitect);
        c.oversize = true;
        CHECK(policy.decide(c).action == Action::rearchitect);
        c.rearchitectTried = true;
        CHECK(policy.decide(c).action == Action::fail);
        c.persona = "developer"; c.oversize = false; c.rearchitectTried = false;
        CHECK(policy.decide(c).action == Action::decompose);                                   // the same context for a developer divides
        // The validator says the same of a fragment: a tester's item is not divided, least of all into implementation work.
        Plan base = Plan::fromJson(findFixture("calculator-web")->plan).value();
        Plan frag; frag.task = "x"; frag.kit = "web/app@1";
        WorkItem d1; d1.id = "dev-calc"; d1.persona = "developer"; d1.files = {"src/x.js"};
        WorkItem d2; d2.id = "dev-cli"; d2.persona = "developer"; d2.files = {"src/y.js"};
        frag.items = {d1, d2};
        const auto refused = Plan::amended(base, "test-engine", frag);
        CHECK(!refused.has_value() && refused.error().find("is a tester's item and cannot be divided into implementation work (part 'dev-calc' is a developer's)") != std::string::npos);
    }
    { RulePolicy policy; // Row 45: where the platform divides by sections of a file, the ladder never asks for a division into new modules; it writes the item as forked sections, once.
        DecisionContext c; c.divideBySections = true; c.localAttempts = 2; c.maxLocalAttempts = 2; c.totalAttempts = 2; c.splittable = true;
        CHECK(policy.decide(c).action == Action::sections);
        c.sectionsTried = true; c.hasTesterDep = true;
        CHECK(policy.decide(c).action == Action::reviseTests);                                 // then the ladder goes on, never to decompose
        // Row 73: a rung never repeats what just failed. An item that already ran as forked sections is not offered `sections`; the ladder goes on, and
        // the decision says why (and records `forked` among its inputs only when it holds).
        DecisionContext f; f.divideBySections = true; f.localAttempts = 2; f.maxLocalAttempts = 2; f.totalAttempts = 2; f.splittable = true; f.hasTesterDep = true; f.forked = true;
        const Decision fd = policy.decide(f);
        CHECK(fd.action == Action::reviseTests);
        CHECK(std::find(fd.reasons.begin(), fd.reasons.end(), "the failed attempt already ran as forked sections: the `sections` rung would repeat it, so it is skipped") != fd.reasons.end());
        CHECK(toJson(f, fd).find("\"forked\":true") != std::string::npos && toJson(c, policy.decide(c)).find("forked") == std::string::npos);
        f.oversize = true; f.localAttempts = 1; f.totalAttempts = 1;
        CHECK(policy.decide(f).action == Action::retry);                                       // "too big for one reply" cannot ask for sections either: it already is sections
        DecisionContext o; o.divideBySections = true; o.oversize = true; o.localAttempts = 1; o.totalAttempts = 1;
        CHECK(policy.decide(o).action == Action::sections);                                    // too big for one reply: sections at once, even for one file
        o.persona = "tester";
        CHECK(policy.decide(o).action == Action::retry);
        CHECK(std::string(toString(Action::sections)) == "sections");
    }
    { RulePolicy policy; // Plan phase: an oversize verdict divides at once, before any local retry; at the depth limit it does not.
        DecisionContext c; c.workflow = "w"; c.item = "engine"; c.attempt = 1; c.localAttempts = 1; c.failedRole = "agent"; c.splittable = true; c.oversize = true; c.totalAttempts = 1;
        CHECK(policy.decide(c).action == Action::decompose);
        c.depth = c.maxDepth;
        CHECK(policy.decide(c).action == Action::retry);
        c.depth = 0; c.decomposeTried = true;
        CHECK(policy.decide(c).action == Action::retry);
    }
    { RulePolicy policy; // Interface mismatch (gate exit 6): go up a scope at once (the card is rewritten to name every export), not another leaf attempt; once only.
        DecisionContext c; c.workflow = "w"; c.item = "functions"; c.attempt = 1; c.localAttempts = 1; c.failedRole = "gate"; c.hasTesterDep = true; c.interfaceGap = true; c.totalAttempts = 1;
        CHECK(policy.decide(c).action == Action::rearchitect);
        c.rearchitectTried = true;
        CHECK(policy.decide(c).action == Action::retry);
    }
    { RulePolicy policy; // Repeated identical failure: the tests are sent back at once, once; afterwards the ordinary ladder applies.
        DecisionContext c; c.workflow = "w"; c.item = "lexer"; c.attempt = 2; c.localAttempts = 2; c.failedRole = "gate"; c.hasTesterDep = true; c.repeatedFailure = true; c.nearPass = true; c.totalAttempts = 2;
        CHECK(policy.decide(c).action == Action::reviseTests);
        c.reviseTried = true;
        CHECK(policy.decide(c).action != Action::reviseTests);
    }
    { RulePolicy policy; // The 35B run of 2026-11-17 (w-000001, dev-engine): every attempt failed before its tests ran (a compile error, an interface
        // mismatch, replies that never compiled), yet the spent ladder sent the tester's ACCEPTED tests back with an empty failure list. When the gates
        // said whether the tests ran and none ever failed, nothing speaks against the tests: the rung is skipped, and the decision says why.
        DecisionContext c; c.workflow = "w"; c.item = "dev-engine"; c.attempt = 4; c.localAttempts = 2; c.maxLocalAttempts = 2; c.totalAttempts = 3; c.failedRole = "agent";
        c.hasTesterDep = true; c.splittable = true; c.divideBySections = true; c.forked = true; c.rearchitectTried = true;
        CHECK(policy.decide(c).action == Action::reviseTests);                     // gates that do not say (older records): the ladder as it was
        c.testsNeverFailed = true;
        const Decision d = policy.decide(c);
        CHECK(d.action != Action::reviseTests);
        CHECK(std::find_if(d.reasons.begin(), d.reasons.end(), [](const std::string& r) { return r.starts_with("no test of this item has failed yet"); }) != d.reasons.end());
        CHECK(toJson(c, d).find("\"testsNeverFailed\":true") != std::string::npos);
        c.testsNeverFailed = false;
        CHECK(toJson(c, policy.decide(c)).find("testsNeverFailed") == std::string::npos);   // written only when it holds: the goldens keep their bytes
    }
    { RulePolicy policy; // A STUCK near pass (gate exit 7: a near pass on the same files as the attempt before) thinks FIRST: before another plain
        // repair, before the tests are sent back (even when the item is graded by a tester's tests) and before the card is rewritten. Once.
        DecisionContext c; c.workflow = "w"; c.item = "engine"; c.attempt = 2; c.localAttempts = 2; c.totalAttempts = 2; c.failedRole = "gate";
        c.nearPass = c.stuckNearPass = true; c.hasTesterDep = true; c.splittable = true; c.divideBySections = true; c.forked = true;
        const Decision first = policy.decide(c);
        CHECK(first.action == Action::think && first.tier == "local");
        CHECK(toJson(c, first).find("\"stuckNearPass\":true,\"thinkTried\":false") != std::string::npos);
        c.localAttempts = 1;   // a local attempt is still free: thinking still comes first (a plain repair has just changed nothing)
        CHECK(policy.decide(c).action == Action::think);
        c.repeatedFailure = true;   // even the "tests suspect" signal does not send the tests back before thinking
        CHECK(policy.decide(c).action == Action::think);
        c.repeatedFailure = false; c.localAttempts = 3; c.thinkTried = true;   // thought once: the near-pass allowance, then the ordinary ladder
        CHECK(policy.decide(c).action == Action::retry);
        c.localAttempts = 4;
        CHECK(policy.decide(c).action == Action::reviseTests);
        c.thinkTried = false; c.allowThinkFirst = false;   // a process without the rung: the ladder as before, and the record says the rung is lacking
        const Decision without = policy.decide(c);
        CHECK(without.action == Action::reviseTests);
        CHECK(toJson(c, without).find("\"processLacks\":[\"thinkFirst\"]") != std::string::npos);
        DecisionContext plain; plain.workflow = "w"; plain.item = "engine"; plain.attempt = 2; plain.localAttempts = 2; plain.totalAttempts = 2; plain.failedRole = "gate"; plain.nearPass = true;
        CHECK(policy.decide(plain).action == Action::retry);   // an ordinary near pass (the files changed) is repaired as before
        CHECK(toJson(plain, policy.decide(plain)).find("stuckNearPass") == std::string::npos);   // written only when it holds: the goldens keep their bytes
    }
    { RulePolicy policy; // Row 75: a fork attempt that left a section UNACCEPTED (gate exit 8). That section is the first cause: the ladder retries
        // (the fork resumes and writes only it) whatever else the context says, then thinks once when the next attempt ends the same way; no
        // whole-file rung (sections, reviseTests, rearchitect) comes before those two.
        DecisionContext c; c.workflow = "w"; c.item = "engine"; c.attempt = 1; c.localAttempts = 2; c.totalAttempts = 2; c.failedRole = "gate";
        c.unacceptedSection = true; c.hasTesterDep = true; c.repeatedFailure = true; c.interfaceGap = true; c.splittable = true; c.divideBySections = true; c.forked = true;
        const Decision first = policy.decide(c);
        CHECK(first.action == Action::retry && first.reasons.back().find("first cause: a section of the file was never accepted") == 0);
        CHECK(toJson(c, first).find("\"unacceptedSection\":true,\"unacceptedBefore\":false") != std::string::npos);
        c.unacceptedBefore = true;
        CHECK(policy.decide(c).action == Action::think);
        c.thinkTried = true;   // thought already: the ordinary ladder, which here sends the tests back (the repeated-failure signal)
        CHECK(policy.decide(c).action == Action::reviseTests);
        c.thinkTried = false; c.allowThinkFirst = false;   // a process without the rung
        CHECK(policy.decide(c).action == Action::reviseTests);
    }
    { RulePolicy policy; // The frontier stub is only used when it has a reference; a repeated failure disputes the tests only when it is a near pass.
        DecisionContext c; c.workflow = "w"; c.item = "lexer"; c.attempt = 6; c.localAttempts = 2; c.failedRole = "gate"; c.totalAttempts = 6;
        c.decomposeTried = c.reviseTried = c.rearchitectTried = true; c.splittable = true;
        CHECK(policy.decide(c).action == Action::escalate);
        c.frontierHasReference = false;
        CHECK(policy.decide(c).action == Action::fail);
        DecisionContext r; r.workflow = "w"; r.item = "ui-js"; r.attempt = 2; r.localAttempts = 2; r.failedRole = "gate"; r.hasTesterDep = true; r.splittable = true; r.totalAttempts = 2;
        r.repeatedFailure = false;  // 3 of 7 failing twice is not a near pass, so the gate does not flag it: the ordinary ladder applies
        CHECK(policy.decide(r).action == Action::decompose);
    }
    {   // Row 19: capacity classes. A structural job without a lease has a reserve of its own; everything else shares --max-jobs; overflow of the reserve
        // takes ordinary slots.
        CHECK(isStructuralJob("w-000001", "gate") && isStructuralJob("w-000001", "planner") && isStructuralJob("w-000001", "decompose") && isStructuralJob("w-000001", "integrator"));
        CHECK(!isStructuralJob("w-000001", "agent") && !isStructuralJob("", "gate") && !isStructuralJob("w-000001", ""));   // an attempt is a worker; a plain job is nobody's structure
        CHECK(!admitsJob(false, 2, 0, 2));                     // workers hold both slots: another worker waits
        CHECK(admitsJob(true, 2, 0, 2) && admitsJob(true, 2, 1, 2));   // ... a gate does not: it has the reserve
        CHECK(!admitsJob(true, 2, kStructuralReserve, 2));     // the reserve is full and so are the ordinary slots
        CHECK(admitsJob(true, 1, kStructuralReserve, 2));      // the reserve is full, an ordinary slot is free: it takes that
        CHECK(!admitsJob(false, 1, kStructuralReserve + 1, 2)); // a structural job beyond the reserve occupies an ordinary slot
        CHECK(admitsJob(false, 1, kStructuralReserve, 2) && admitsJob(false, 0, 0, 1));
    }
    { // Divide only when it pays: over the ceiling always, under the soft budget never, in between only when the saving beats the division's cost.
        CHECK(shouldDivide(3000, 1800, 2800, 7, 8));                 // cannot fit one attempt: divide whatever it costs
        CHECK(!shouldDivide(1500, 1800, 2800, 7, 8));                // under the soft budget: never
        CHECK(!shouldDivide(2400, 1800, 2800, 7, 8));                // 2400 x (1 - 1/4) = 1800 saved, less than the 2700 the division costs
        CHECK(shouldDivide(2400, 1800, 2800, 7, 8, 1000));           // a fast engine (a cheap division): worth it
        CHECK(!shouldDivide(2400, 1800, 2800, 0, 8, 1000));          // no spare slots: nothing runs beside it, so nothing is saved
        CHECK(!shouldDivide(2400, 1800, 2800, -1, 0, 1000));         // unknown engine state counts as no spare capacity
        CHECK(!shouldDivide(9000, 0, 2800, 8, 8));                   // size splitting off (budget 0) stays off
    }
    { // Slot affinity: a node's retry returns to its earlier slot when it is free; otherwise the lowest free slot.
        CHECK_EQ(chooseLeaseSlot(8, {}, -1), 0);
        CHECK_EQ(chooseLeaseSlot(8, {0, 1}, -1), 2);
        CHECK_EQ(chooseLeaseSlot(8, {0, 1, 5}, 5), 2);   // preferred is taken: lowest free
        CHECK_EQ(chooseLeaseSlot(8, {0, 1}, 5), 5);      // preferred is free: kept, so the prompt cache hits
        CHECK_EQ(chooseLeaseSlot(4, {0}, 9), 1);         // preferred beyond the cap is ignored
    }
    {   // The ladder as a list of moves decides EXACTLY as `RulePolicy` does (loop-core.md section 11.2): the action, the tier, the target engine, the confidence and
        // every reason, in order, over a grid: three base contexts for each persona, each boolean of the context flipped once from each base, the local attempts
        // 0 to 3, the total attempts 0, 9 and 10, no failure class, a harness one and a provider one with and without a sibling engine, and each of the seven
        // switches off (the six `allow*` flags, and the near-pass allowance that the engine sets to 0 repairs).
        using Flag = bool DecisionContext::*;
        const Flag flags[] = {&DecisionContext::splittable, &DecisionContext::hasTesterDep, &DecisionContext::concernDisputesTests, &DecisionContext::repeatedFailure, &DecisionContext::oversize,
                              &DecisionContext::frontierHasReference, &DecisionContext::interfaceGap, &DecisionContext::nearPass, &DecisionContext::stuckNearPass, &DecisionContext::thinkTried,
                              &DecisionContext::unacceptedSection, &DecisionContext::unacceptedBefore, &DecisionContext::decomposeTried, &DecisionContext::reviseTried,
                              &DecisionContext::rearchitectTried, &DecisionContext::testsNeverFailed, &DecisionContext::divideBySections, &DecisionContext::sectionsTried, &DecisionContext::forked};
        std::vector<DecisionContext> bases;
        for (const char* persona : {"developer", "tester"}) {
            DecisionContext plain; plain.persona = persona; plain.workflow = "w"; plain.item = "engine"; plain.attempt = 2; plain.failedRole = "gate";
            DecisionContext tested = plain; tested.hasTesterDep = true; tested.splittable = true; tested.divideBySections = true; tested.oversize = true; tested.depth = 1;
            DecisionContext stuck = plain; stuck.nearPass = true; stuck.splittable = true; stuck.forked = true; stuck.unacceptedSection = true; stuck.frontier = OffMachinePolicy::off; stuck.depth = 2;
            bases.insert(bases.end(), {plain, tested, stuck});
        }
        std::vector<DecisionContext> contexts;
        for (const DecisionContext& base : bases) {
            contexts.push_back(base);
            for (const Flag f : flags) { DecisionContext flipped = base; flipped.*f = !(base.*f); contexts.push_back(flipped); }
        }
        const std::optional<FailureClass> classes[] = {std::nullopt, FailureClass::harnessDefect, FailureClass::engineUnavailable};
        long compared = 0, differing = 0;
        std::set<Action> reached;   // the actions the grid decides: it is not vacuous
        for (const DecisionContext& flipped : contexts)
            for (int local = 0; local <= 3; ++local)
                for (const int total : {0, 9, 10})
                    for (const auto& cls : classes)
                        for (const std::string& sibling : {std::string{}, std::string{"sibling"}})
                            for (int off = -1; off < 7; ++off) {   // -1: every switch on
                                DecisionContext c = flipped;
                                c.localAttempts = local; c.totalAttempts = total; c.failureClass = cls; c.nextSiblingEngine = sibling;
                                MoveAllows allows;
                                bool* const switches[] = {&allows.decompose, &allows.sections, &allows.reviseTests, &allows.rearchitect, &allows.escalate, &allows.thinkFirst, &allows.nearPassRepair};
                                if (off >= 0) *switches[off] = false;
                                c.allowDecompose = allows.decompose; c.allowSections = allows.sections; c.allowReviseTests = allows.reviseTests;
                                c.allowRearchitect = allows.rearchitect; c.allowEscalate = allows.escalate; c.allowThinkFirst = allows.thinkFirst;
                                if (!allows.nearPassRepair) c.maxNearPassRepairs = 0;   // what the engine does for `leaf.allow.nearPassRepair: false`
                                const Decision expected = RulePolicy{}.decide(c);
                                const Decision got = chooseMove(c, movesOf(allows));
                                ++compared;
                                reached.insert(expected.action);
                                const bool same = got.action == expected.action && got.tier == expected.tier && got.targetEngine == expected.targetEngine && got.confidence == expected.confidence && got.reasons == expected.reasons;
                                if (!same && ++differing <= 3) std::fprintf(stderr, "ladder differs: RulePolicy %s '%s', moves %s '%s' (local %d total %d switch %d)\n", toString(expected.action), expected.reasons.back().c_str(), toString(got.action), got.reasons.back().c_str(), local, total, off);
                                CHECK(same);
                                CHECK_EQ(toJson(c, got), toJson(c, expected));
                            }
        CHECK(compared > 20000);
        // Every action is decided by some context of the grid, and the policy object is the function.
        for (const Action a : {Action::retry, Action::escalate, Action::fail, Action::decompose, Action::reviseTests, Action::rearchitect, Action::sections, Action::think, Action::failover, Action::pause}) {
            if (!reached.contains(a)) std::fprintf(stderr, "the grid never reaches '%s'\n", toString(a));
            CHECK(reached.contains(a));
        }
        DecisionContext c = bases[1]; c.localAttempts = 2;
        CHECK(MovePolicy{allMoves()}.decide(c).action == RulePolicy{}.decide(c).action && std::string{MovePolicy{allMoves()}.name()} == "moves-1");
    }
    return finish();
}
