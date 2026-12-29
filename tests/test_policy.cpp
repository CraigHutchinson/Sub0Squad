// The decision rules as pure functions: the ladder (near pass, testers, sections, oversize, interface gap, repeated failure, the stub), capacity classes,
// when a division pays, slot affinity.
#include "sub0squad/fixtures.hpp"
#include "workflow_sim.hpp"
#include "sub0squad/runner.hpp"
#include <algorithm>
#include <set>
#include <span>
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

/// The ladder over a move list (every move unless a case turns rungs off): the one function that decides (loop-core.md section 9).
static Decision decide(const DecisionContext& c, std::span<const Move> order = allMoves()) { return chooseMove(c, order); }

/// Every move except those named.
static std::vector<Move> movesWithout(std::initializer_list<std::string_view> names)
{
    std::vector<Move> out;
    for (const Move m : allMoves())
        if (std::ranges::find(names, toString(m)) == names.end()) out.push_back(m);
    return out;
}

int main()
{
    sub0squad::registerBuiltinRunners();   // the registry starts empty: this program is its own composition root
    { // Near pass: a gate failure with few failing tests is repaired (extra local attempts), not divided; a bad failure still climbs the ladder.
        DecisionContext c; c.workflow = "w"; c.item = "engine"; c.attempt = 2; c.localAttempts = 2; c.failedRole = "gate"; c.splittable = true; c.nearPass = true;
        c.totalAttempts = 2;
        CHECK(decide(c).action == Action::retry);
        c.localAttempts = 4;                       // the repair allowance is used up
        CHECK(decide(c).action == Action::decompose);
        c.localAttempts = 2; c.nearPass = false;   // not a near pass: the ladder starts at decompose
        CHECK(decide(c).action == Action::decompose);
        // Repeated identical failure (exit 5): routes to reviseTests first, and if already revised, skips decompose (dividing cannot fix a disputed test) and moves to rearchitect.
        c.repeatedFailure = true; c.hasTestDep = true; c.reviseTried = false;
        CHECK(decide(c).action == Action::reviseTests);
        c.reviseTried = true;
        CHECK(decide(c).action == Action::rearchitect);
    }
    { // Row 44: only a developer's item is ever divided. A tester that fails goes retry, then the card is rewritten, then escalation or fail.
        DecisionContext c; c.work = "tests"; c.localAttempts = 2; c.maxLocalAttempts = 2; c.totalAttempts = 2; c.splittable = true; c.frontier = OffMachinePolicy::off;
        CHECK(decide(c).action == Action::rearchitect);
        c.oversize = true;
        CHECK(decide(c).action == Action::rearchitect);
        c.rearchitectTried = true;
        CHECK(decide(c).action == Action::fail);
        c.work = "code"; c.oversize = false; c.rearchitectTried = false;
        CHECK(decide(c).action == Action::decompose);                                   // the same context for a developer divides
        // The validator says the same of a fragment: a tester's item is not divided, least of all into implementation work.
        Plan base = Plan::fromJson(findFixture("calculator-web")->plan).value();
        Plan frag; frag.task = "x"; frag.kit = "web/app@1";
        WorkItem d1; d1.id = "dev-calc"; d1.files = {"src/x.js"};
        WorkItem d2; d2.id = "dev-cli"; d2.files = {"src/y.js"};
        frag.items = {d1, d2};
        const auto refused = Plan::amended(base, "test-engine", frag);
        CHECK(!refused.has_value() && refused.error().find("is a tester's item and cannot be divided into implementation work (part 'dev-calc' is a developer's)") != std::string::npos);
    }
    { // Row 45: where the platform divides by sections of a file, the ladder never asks for a division into new modules; it writes the item as forked sections, once.
        DecisionContext c; c.divideBySections = true; c.localAttempts = 2; c.maxLocalAttempts = 2; c.totalAttempts = 2; c.splittable = true;
        CHECK(decide(c).action == Action::sections);
        c.sectionsTried = true; c.hasTestDep = true;
        CHECK(decide(c).action == Action::reviseTests);                                 // then the ladder goes on, never to decompose
        // Row 73: a rung never repeats what just failed. An item that already ran as forked sections is not offered `sections`; the ladder goes on, and
        // the decision says why (and records `forked` among its inputs only when it holds).
        DecisionContext f; f.divideBySections = true; f.localAttempts = 2; f.maxLocalAttempts = 2; f.totalAttempts = 2; f.splittable = true; f.hasTestDep = true; f.forked = true;
        const Decision fd = decide(f);
        CHECK(fd.action == Action::reviseTests);
        CHECK(std::find(fd.reasons.begin(), fd.reasons.end(), "the failed attempt already ran as forked sections: the `sections` rung would repeat it, so it is skipped") != fd.reasons.end());
        CHECK(toJson(f, fd).find("\"forked\":true") != std::string::npos && toJson(c, decide(c)).find("forked") == std::string::npos);
        f.oversize = true; f.localAttempts = 1; f.totalAttempts = 1;
        CHECK(decide(f).action == Action::retry);                                       // "too big for one reply" cannot ask for sections either: it already is sections
        DecisionContext o; o.divideBySections = true; o.oversize = true; o.localAttempts = 1; o.totalAttempts = 1;
        CHECK(decide(o).action == Action::sections);                                    // too big for one reply: sections at once, even for one file
        o.work = "tests";
        CHECK(decide(o).action == Action::retry);
        CHECK(std::string(toString(Action::sections)) == "sections");
    }
    { // Plan phase: an oversize verdict divides at once, before any local retry; at the depth limit it does not.
        DecisionContext c; c.workflow = "w"; c.item = "engine"; c.attempt = 1; c.localAttempts = 1; c.failedRole = "agent"; c.splittable = true; c.oversize = true; c.totalAttempts = 1;
        CHECK(decide(c).action == Action::decompose);
        c.depth = c.maxDepth;
        CHECK(decide(c).action == Action::retry);
        c.depth = 0; c.decomposeTried = true;
        CHECK(decide(c).action == Action::retry);
    }
    { // Interface mismatch (gate exit 6): one plain retry with the names first; twice running, the card is rewritten to name every export; once only.
        DecisionContext c; c.workflow = "w"; c.item = "functions"; c.attempt = 1; c.localAttempts = 1; c.failedRole = "gate"; c.hasTestDep = true; c.interfaceGap = true; c.totalAttempts = 1;
        CHECK(decide(c).action == Action::retry);
        c.interfaceGapBefore = true;
        CHECK(decide(c).action == Action::rearchitect);
        c.rearchitectTried = true;
        CHECK(decide(c).action == Action::retry);
    }
    { // Repeated identical failure: the tests are sent back at once, once; afterwards the ordinary ladder applies.
        DecisionContext c; c.workflow = "w"; c.item = "lexer"; c.attempt = 2; c.localAttempts = 2; c.failedRole = "gate"; c.hasTestDep = true; c.repeatedFailure = true; c.nearPass = true; c.totalAttempts = 2;
        CHECK(decide(c).action == Action::reviseTests);
        c.reviseTried = true;
        CHECK(decide(c).action != Action::reviseTests);
    }
    { // The 35B run of 2026-11-17 (w-000001, dev-engine): every attempt failed before its tests ran (a compile error, an interface
        // mismatch, replies that never compiled), yet the spent ladder sent the tester's ACCEPTED tests back with an empty failure list. When the gates
        // said whether the tests ran and none ever failed, nothing speaks against the tests: the rung is skipped, and the decision says why.
        DecisionContext c; c.workflow = "w"; c.item = "dev-engine"; c.attempt = 4; c.localAttempts = 2; c.maxLocalAttempts = 2; c.totalAttempts = 3; c.failedRole = "agent";
        c.hasTestDep = true; c.splittable = true; c.divideBySections = true; c.forked = true; c.rearchitectTried = true;
        CHECK(decide(c).action == Action::reviseTests);                     // gates that do not say (older records): the ladder as it was
        c.testsNeverFailed = true;
        const Decision d = decide(c);
        CHECK(d.action != Action::reviseTests);
        CHECK(std::find_if(d.reasons.begin(), d.reasons.end(), [](const std::string& r) { return r.starts_with("no test of this item has failed yet"); }) != d.reasons.end());
        CHECK(toJson(c, d).find("\"testsNeverFailed\":true") != std::string::npos);
        c.testsNeverFailed = false;
        c.testsAllPass = true;   // they failed once and all pass now: what was built is refused by its drive, which speaks against no test (calc-haiku-full-9)
        CHECK(decide(c).action != Action::reviseTests && toJson(c, decide(c)).contains("\"testsAllPass\":true"));
        c.concernDisputesTests = true;
        CHECK(decide(c).action == Action::reviseTests);   // a worker that says a test is wrong is heard
        c.concernDisputesTests = false;
        c.testsImpossible = true;   // ... and so is the helper that says nobody can do what they ask
        CHECK(decide(c).action == Action::reviseTests && decide(c).reasons.back().contains("nobody can do"));
        c.testsImpossible = c.testsAllPass = false;
        CHECK(toJson(c, decide(c)).find("testsNeverFailed") == std::string::npos);   // written only when it holds: the goldens keep their bytes
    }
    { // The adaptive ladder lists repair-near-pass BEFORE revise-tests: a stuck near pass that already thought must still reach the tests, not loop on repairs.
        DecisionContext c; c.workflow = "w"; c.item = "physics"; c.attempt = 9; c.localAttempts = 9; c.totalAttempts = 9; c.failedRole = "gate";
        c.nearPass = c.mostlyPasses = c.stuckNearPass = c.thinkTried = true; c.hasTestDep = true;
        std::vector<Move> adaptive = allMoves();
        adaptive.insert(std::find(adaptive.begin(), adaptive.end(), Move::reviseTests), Move::repairNearPass);
        CHECK(decide(c, adaptive).action == Action::reviseTests);
        c.reviseTried = true;
        CHECK(decide(c, adaptive).action == Action::rearchitect);
        c.rearchitectTried = true;
        CHECK(decide(c, adaptive).action == Action::retry);   // nothing left to try: the remaining passes repair
    }
    { // A STUCK near pass (gate exit 7: a near pass on the same files as the attempt before) thinks FIRST: before another plain
        // repair, before the tests are sent back (even when the item is graded by a tester's tests) and before the card is rewritten. Once.
        DecisionContext c; c.workflow = "w"; c.item = "engine"; c.attempt = 2; c.localAttempts = 2; c.totalAttempts = 2; c.failedRole = "gate";
        c.nearPass = c.stuckNearPass = true; c.hasTestDep = true; c.splittable = true; c.divideBySections = true; c.forked = true;
        const Decision first = decide(c);
        CHECK(first.action == Action::think && first.tier == "local");
        CHECK(toJson(c, first).find("\"stuckNearPass\":true,\"thinkTried\":false") != std::string::npos);
        c.localAttempts = 1;   // a local attempt is still free: thinking still comes first (a plain repair has just changed nothing)
        CHECK(decide(c).action == Action::think);
        c.repeatedFailure = true;   // even the "tests suspect" signal does not send the tests back before thinking
        CHECK(decide(c).action == Action::think);
        c.repeatedFailure = false;
        c.concernDisputesTests = true;   // its author said which test is wrong and why (calc-haiku-11): that goes to the tests' owner at once, and thinking stays for after
        CHECK(decide(c).action == Action::reviseTests);
        c.reviseTried = true;
        CHECK(decide(c).action == Action::think);
        c.testsRewritten = true;   // the tests were written again since: a fault in the new ones is heard too
        CHECK(decide(c).action == Action::reviseTests && toJson(c, decide(c)).contains("\"testsRewritten\":true"));
        c.concernDisputesTests = c.reviseTried = c.testsRewritten = false;
        c.localAttempts = 3; c.thinkTried = true;   // thought once: the near-pass allowance, then the ordinary ladder
        CHECK(decide(c).action == Action::retry);
        c.localAttempts = 4;
        CHECK(decide(c).action == Action::reviseTests);
        c.thinkTried = false;
        const std::vector<Move> noThinking = movesWithout({"think-if-stuck", "resume-section"});   // a process without the rung: the ladder as before, and the record says the rung is lacking
        c.processLacks = lacksOf(noThinking);
        const Decision without = decide(c, noThinking);
        CHECK(without.action == Action::reviseTests);
        CHECK(toJson(c, without).find("\"processLacks\":[\"thinkFirst\"]") != std::string::npos);
        DecisionContext plain; plain.workflow = "w"; plain.item = "engine"; plain.attempt = 2; plain.localAttempts = 2; plain.totalAttempts = 2; plain.failedRole = "gate"; plain.nearPass = true;
        CHECK(decide(plain).action == Action::retry);   // an ordinary near pass (the files changed) is repaired as before
        CHECK(toJson(plain, decide(plain)).find("stuckNearPass") == std::string::npos);   // written only when it holds: the goldens keep their bytes
    }
    { // Row 75: a fork attempt that left a section UNACCEPTED (gate exit 8). That section is the first cause: the ladder retries
        // (the fork resumes and writes only it) whatever else the context says, then thinks once when the next attempt ends the same way; no
        // whole-file rung (sections, reviseTests, rearchitect) comes before those two.
        DecisionContext c; c.workflow = "w"; c.item = "engine"; c.attempt = 1; c.localAttempts = 2; c.totalAttempts = 2; c.failedRole = "gate";
        c.unacceptedSection = true; c.hasTestDep = true; c.repeatedFailure = true; c.interfaceGap = true; c.splittable = true; c.divideBySections = true; c.forked = true;
        const Decision first = decide(c);
        CHECK(first.action == Action::retry && first.reasons.back().find("first cause: a section of the file was never accepted") == 0);
        CHECK(toJson(c, first).find("\"unacceptedSection\":true,\"unacceptedBefore\":false") != std::string::npos);
        c.unacceptedBefore = true;
        CHECK(decide(c).action == Action::think);
        c.thinkTried = true;   // thought already: the ordinary ladder, which here sends the tests back (the repeated-failure signal)
        CHECK(decide(c).action == Action::reviseTests);
        c.thinkTried = false;   // a process without the rung
        CHECK(decide(c, movesWithout({"think-if-stuck", "resume-section"})).action == Action::reviseTests);
    }
    { // The frontier stub is only used when it has a reference; a repeated failure disputes the tests only when it is a near pass.
        DecisionContext c; c.workflow = "w"; c.item = "lexer"; c.attempt = 6; c.localAttempts = 2; c.failedRole = "gate"; c.totalAttempts = 6;
        c.decomposeTried = c.reviseTried = c.rearchitectTried = true; c.splittable = true;
        CHECK(decide(c).action == Action::escalate);
        c.frontierHasReference = false;
        CHECK(decide(c).action == Action::fail);
        DecisionContext r; r.workflow = "w"; r.item = "ui-js"; r.attempt = 2; r.localAttempts = 2; r.failedRole = "gate"; r.hasTestDep = true; r.splittable = true; r.totalAttempts = 2;
        r.repeatedFailure = false;  // 3 of 7 failing twice is not a near pass, so the gate does not flag it: the ordinary ladder applies
        CHECK(decide(r).action == Action::decompose);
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
    {   // The ladder over a grid of contexts (loop-core.md section 11.2): three base contexts for each kind of work, each boolean of the context flipped once from each base,
        // the local attempts 0 to 3, the total attempts 0, 9 and 10, no failure class, a harness one and a provider one with and without a sibling engine, and each of the
        // seven rungs of the process off. What a decision must be over all of it: the same every time it is asked and written down alike, never a rung the process lacks, never a
        // division of a node that writes only tests, and every action decided by some context of the grid (it is not vacuous).
        using Flag = bool DecisionContext::*;
        const Flag flags[] = {&DecisionContext::splittable, &DecisionContext::hasTestDep, &DecisionContext::concernDisputesTests, &DecisionContext::repeatedFailure, &DecisionContext::oversize,
                              &DecisionContext::frontierHasReference, &DecisionContext::interfaceGap, &DecisionContext::nearPass, &DecisionContext::stuckNearPass, &DecisionContext::thinkTried,
                              &DecisionContext::unacceptedSection, &DecisionContext::unacceptedBefore, &DecisionContext::decomposeTried, &DecisionContext::reviseTried,
                              &DecisionContext::testsRewritten, &DecisionContext::rearchitectTried, &DecisionContext::testsNeverFailed, &DecisionContext::testsAllPass, &DecisionContext::divideBySections, &DecisionContext::sectionsTried, &DecisionContext::forked};
        struct Rung { std::initializer_list<std::string_view> moves; Action action; };
        const Rung rungs[] = {{{"divide-if-oversize", "divide"}, Action::decompose}, {{"sections-if-oversize", "sections"}, Action::sections},
                              {{"tests-disputed", "tests-repeat", "revise-tests"}, Action::reviseTests}, {{"interface-gap", "rearchitect"}, Action::rearchitect},
                              {{"escalate"}, Action::escalate}, {{"think-if-stuck", "resume-section"}, Action::think}, {{"near-pass-retry"}, Action::retry}};
        std::vector<DecisionContext> bases;
        for (const char* work : {"code", "tests"}) {
            DecisionContext plain; plain.work = work; plain.workflow = "w"; plain.item = "engine"; plain.attempt = 2; plain.failedRole = "gate";
            DecisionContext tested = plain; tested.hasTestDep = true; tested.splittable = true; tested.divideBySections = true; tested.oversize = true; tested.depth = 1;
            DecisionContext stuck = plain; stuck.nearPass = true; stuck.splittable = true; stuck.forked = true; stuck.unacceptedSection = true; stuck.frontier = OffMachinePolicy::off; stuck.depth = 2;
            bases.insert(bases.end(), {plain, tested, stuck});
        }
        std::vector<DecisionContext> contexts;
        for (const DecisionContext& base : bases) {
            contexts.push_back(base);
            for (const Flag f : flags) { DecisionContext flipped = base; flipped.*f = !(base.*f); contexts.push_back(flipped); }
        }
        const std::optional<FailureClass> classes[] = {std::nullopt, FailureClass::harnessDefect, FailureClass::engineUnavailable};
        long compared = 0;
        std::set<Action> reached;
        for (const DecisionContext& flipped : contexts)
            for (int local = 0; local <= 3; ++local)
                for (const int total : {0, 9, 10})
                    for (const auto& cls : classes)
                        for (const std::string& sibling : {std::string{}, std::string{"sibling"}})
                            for (int off = -1; off < 7; ++off) {   // -1: every rung present
                                DecisionContext c = flipped;
                                c.localAttempts = local; c.totalAttempts = total; c.failureClass = cls; c.nextSiblingEngine = sibling;
                                const std::vector<Move> order = off < 0 ? allMoves() : movesWithout(rungs[off].moves);
                                c.processLacks = lacksOf(order);
                                const Decision got = decide(c, order);
                                ++compared;
                                if (off < 0) reached.insert(got.action);
                                else if (rungs[off].action != Action::retry) CHECK(got.action != rungs[off].action);   // a process without the rung never takes it
                                CHECK_EQ(toJson(c, got), toJson(c, decide(c, order)));
                                if (c.work == "tests") CHECK(got.action != Action::decompose);
                            }
        CHECK(compared > 20000);
        for (const Action a : {Action::retry, Action::escalate, Action::fail, Action::decompose, Action::reviseTests, Action::rearchitect, Action::sections, Action::think, Action::failover, Action::pause}) {
            if (!reached.contains(a)) std::fprintf(stderr, "the grid never reaches '%s'\n", toString(a));
            CHECK(reached.contains(a));
        }
    }
    return finish();
}
