#include "sub0squad/moves.hpp"

#include <algorithm>
#include <array>
#include <string>
#include <utility>

namespace sub0squad {

namespace {

/// A guard answers whether its move is taken. It gets the decision so far: when it holds it sets the action and tier and adds its reasons; when it does not it
/// may still add a note that explains why the ladder went past it (a rung is never skipped silently).
using Guard = bool (*)(const DecisionContext&, Decision&);

bool take(Decision& d, Action action, const char* tier, std::string reason)
{
    d.action = action;
    d.tier = tier;
    d.reasons.push_back(std::move(reason));
    return true;
}

bool developerItem(const DecisionContext& c) { return c.persona == "developer"; }   // a tester's item is never divided (catalogue row 44)

bool guardPauseHarness(const DecisionContext& c, Decision& d)
{
    if (!c.failureClass.has_value() || failureCategory(*c.failureClass) != FailureCategory::harness) return false;
    d.action = Action::pause;
    d.reasons.push_back("harness defect (" + std::string{toString(*c.failureClass)} + "): pausing instead of retrying or escalating");
    return true;
}

bool guardFailoverProvider(const DecisionContext& c, Decision& d)
{
    if (!c.failureClass.has_value() || failureCategory(*c.failureClass) != FailureCategory::provider) return false;
    if (!c.nextSiblingEngine.empty() && c.providerHops < c.maxProviderHops) {
        d.action = Action::failover;
        d.tier = "local";
        d.targetEngine = c.nextSiblingEngine;
        d.reasons.push_back("provider fault (" + std::string{toString(*c.failureClass)} + "): failing over horizontally to '" + c.nextSiblingEngine + "' without consuming a task attempt");
        return true;
    }
    d.action = Action::pause;
    d.reasons.push_back("provider fault (" + std::string{toString(*c.failureClass)} + "): " + (c.nextSiblingEngine.empty() ? "no healthy/authorized sibling engine available" : "provider hop budget exhausted") + ", pausing workflow");
    return true;
}

bool guardBudgetSpent(const DecisionContext& c, Decision& d)
{
    if (c.totalAttempts < c.maxTotalAttempts) return false;
    d.action = Action::fail;
    d.reasons.push_back("attempt budget exhausted (" + std::to_string(c.maxTotalAttempts) + " attempts, divisions and rewrites included)");
    return true;
}

bool guardThinkIfStuck(const DecisionContext& c, Decision& d)
{
    if (!c.stuckNearPass || c.thinkTried) return false;
    // Before anything else on the ladder: the repair left the same files, so a plain retry repeats it; and nearly all tests pass, so the tests and the card
    // are the least likely cause. Thinking is the cheapest change of approach that keeps both.
    d.action = Action::think;
    d.tier = "local";
    d.reasons.push_back("stuck near pass: this attempt ended on the same files as the one before it, with at most 15 % of the tests failing; another plain repair would end the same way");
    d.reasons.push_back("tests of which nearly all pass are probably right: the manager applies strategy 'think' first (reasoning on), before the tests are sent back or the card is rewritten");
    return true;
}

bool guardResumeSection(const DecisionContext& c, Decision& d)
{
    if (!c.unacceptedSection || c.thinkTried) return false;
    // The first cause is ONE section; nothing about the whole file (its tests, its card, its division) is in question yet.
    if (!c.unacceptedBefore)
        return take(d, Action::retry, "local", "first cause: a section of the file was never accepted, so its stub stands in the file and the other errors are consequences; the next attempt resumes the canvas and writes only that section");
    return take(d, Action::think, "local", "first cause: the same section was left unaccepted by two attempts running; the manager applies strategy 'think' (reasoning on) to it before any whole-file rung");
}

bool guardTestsDisputed(const DecisionContext& c, Decision& d)
{
    if (!c.concernDisputesTests || !c.hasTesterDep || c.reviseTried) return false;
    return take(d, Action::reviseTests, "local", "a worker of this item reported that the tests are wrong and named a test file: the tests are suspect before another attempt is spent; send them back to the tester");
}

bool guardTestsRepeat(const DecisionContext& c, Decision& d)
{
    if (!c.repeatedFailure || !c.hasTesterDep || c.reviseTried) return false;
    return take(d, Action::reviseTests, "local", "the same tests failed with the same messages twice: repairing does not change the outcome, so the tests are suspect; send them back to the tester");
}

bool guardInterfaceGap(const DecisionContext& c, Decision& d)
{
    if (!c.interfaceGap || c.rearchitectTried) return false;
    // Widen before retrying: a missing export or symbol is a gap between two modules' contracts, which a second attempt at one file cannot close.
    return take(d, Action::rearchitect, "local", "interface mismatch (a name the tests need is not provided): the contract is incomplete or the tests overreach, so the next scope up rewrites the card to name every export before another attempt at the file");
}

bool guardSectionsIfOversize(const DecisionContext& c, Decision& d)
{
    if (!(c.oversize && developerItem(c) && c.divideBySections && !c.sectionsTried && !c.forked)) return false;
    return take(d, Action::sections, "local", "plan phase: the item is estimated too big for one reply; this platform divides by sections of a file, so the next attempt writes it as forked sections (a skeleton, then one function per session)");
}

bool guardDivideIfOversize(const DecisionContext& c, Decision& d)
{
    if (!(c.oversize && developerItem(c) && !c.divideBySections && !c.decomposeTried && c.splittable && c.depth < c.maxDepth)) return false;
    return take(d, Action::decompose, "local", "plan phase: the item is estimated too big for one attempt, so it is divided before any code is written");
}

bool guardRetry(const DecisionContext& c, Decision& d)
{
    if (c.localAttempts >= c.maxLocalAttempts) return false;
    return take(d, Action::retry, "local", "local attempts " + std::to_string(c.localAttempts) + " of " + std::to_string(c.maxLocalAttempts) + " used: retry locally");
}

bool guardNearPassRetry(const DecisionContext& c, Decision& d)
{
    if (!c.nearPass || c.localAttempts >= c.maxLocalAttempts + c.maxNearPassRepairs) return false;
    return take(d, Action::retry, "local", "near pass (at most 15 % of the tests fail): repair the best code so far instead of dividing the item");
}

bool guardSections(const DecisionContext& c, Decision& d)
{
    if (!developerItem(c) || !c.divideBySections || c.sectionsTried) return false;
    if (c.forked) {
        d.reasons.push_back("the failed attempt already ran as forked sections: the `sections` rung would repeat it, so it is skipped");
        return false;
    }
    return take(d, Action::sections, "local", "first rung: this platform divides by sections of a file (a new module would need a header no item owns), so the next attempt writes the item as forked sections");
}

bool guardDivide(const DecisionContext& c, Decision& d)
{
    if (!(developerItem(c) && !c.divideBySections && !c.decomposeTried && c.splittable && c.depth < c.maxDepth)) return false;
    return take(d, Action::decompose, "local", "first rung: let the model decide how to divide the item into smaller work packages");
}

bool guardReviseTests(const DecisionContext& c, Decision& d)
{
    if (c.reviseTried || !c.hasTesterDep) return false;
    if (c.testsNeverFailed) {
        d.reasons.push_back("no test of this item has failed yet (every failure came before the tests ran): nothing speaks against the tests, so they are not sent back");
        return false;
    }
    return take(d, Action::reviseTests, "local", "send back to the producer: the tests this item is graded by may be wrong, so the tester revises them from this failure");
}

bool guardRearchitect(const DecisionContext& c, Decision& d)
{
    if (c.rearchitectTried) return false;
    return take(d, Action::rearchitect, "local", "a dedicated job rewrites the work card, shorter and focused on the failures");
}

bool guardEscalate(const DecisionContext& c, Decision& d)
{
    if (!(c.frontier == OffMachinePolicy::stub && c.frontierAttempts < c.maxFrontierAttempts && c.frontierHasReference)) return false;
    return take(d, Action::escalate, "frontier-stub", "every local rung was tried: escalate once to the frontier tier (stub: nothing leaves the machine)");
}

/// One row of the table that IS the ladder: the move, its name in a process file, its guard, whether it belongs to the SPENT part of the ladder (after the
/// local attempts: the reason "local attempts exhausted" comes before the first of these), and the switch that removes it.
struct Row
{
    Move move;
    std::string_view name;
    Guard guard;
    bool spent;
    bool MoveAllows::*allow;   ///< nullptr: never removed
};

constexpr std::array<Row, 17> kRows{{
    {Move::pauseHarness, "pause-harness", guardPauseHarness, false, nullptr},
    {Move::failoverProvider, "failover-provider", guardFailoverProvider, false, nullptr},
    {Move::budgetSpent, "budget-spent", guardBudgetSpent, false, nullptr},
    {Move::thinkIfStuck, "think-if-stuck", guardThinkIfStuck, false, &MoveAllows::thinkFirst},
    {Move::resumeSection, "resume-section", guardResumeSection, false, &MoveAllows::thinkFirst},
    {Move::testsDisputed, "tests-disputed", guardTestsDisputed, false, &MoveAllows::reviseTests},
    {Move::testsRepeat, "tests-repeat", guardTestsRepeat, false, &MoveAllows::reviseTests},
    {Move::interfaceGap, "interface-gap", guardInterfaceGap, false, &MoveAllows::rearchitect},
    {Move::sectionsIfOversize, "sections-if-oversize", guardSectionsIfOversize, false, &MoveAllows::sections},
    {Move::divideIfOversize, "divide-if-oversize", guardDivideIfOversize, false, &MoveAllows::decompose},
    {Move::retry, "retry", guardRetry, false, nullptr},
    {Move::nearPassRetry, "near-pass-retry", guardNearPassRetry, false, &MoveAllows::nearPassRepair},
    {Move::sections, "sections", guardSections, true, &MoveAllows::sections},
    {Move::divide, "divide", guardDivide, true, &MoveAllows::decompose},
    {Move::reviseTests, "revise-tests", guardReviseTests, true, &MoveAllows::reviseTests},
    {Move::rearchitect, "rearchitect", guardRearchitect, true, &MoveAllows::rearchitect},
    {Move::escalate, "escalate", guardEscalate, true, &MoveAllows::escalate},
}};

static_assert([] {
    for (std::size_t i = 0; i < kRows.size(); ++i) if (static_cast<std::size_t>(kRows[i].move) != i) return false;
    return true;
}(), "the table of moves must be in the order of the enum");

const Row& rowOf(Move m) { return kRows[static_cast<std::size_t>(m)]; }

}  // namespace

std::optional<Move> parseMove(std::string_view name)
{
    for (const Row& r : kRows) if (r.name == name) return r.move;
    return std::nullopt;
}

std::string_view toString(Move m) { return rowOf(m).name; }

const std::vector<Move>& allMoves()
{
    static const std::vector<Move> all = [] {
        std::vector<Move> v;
        for (const Row& r : kRows) v.push_back(r.move);
        return v;
    }();
    return all;
}

std::string moveNames()
{
    std::string names;
    for (const Row& r : kRows) names += (names.empty() ? "" : ", ") + std::string{r.name};
    return names;
}

std::vector<Move> movesOf(const MoveAllows& allows)
{
    std::vector<Move> v;
    for (const Row& r : kRows) if (r.allow == nullptr || allows.*r.allow) v.push_back(r.move);
    return v;
}

Decision chooseMove(const DecisionContext& c, std::span<const Move> order)
{
    Decision d;
    d.reasons.push_back("item '" + c.item + "' attempt " + std::to_string(c.attempt) + " failed in its " + c.failedRole);
    bool noted = false;
    // Once the local attempts are used up the decision says so, before the first rung that comes after them (and before `fail` when none is left).
    const auto noteSpent = [&] {
        if (noted || c.localAttempts < c.maxLocalAttempts) return;
        noted = true;
        d.reasons.push_back("local attempts exhausted (" + std::to_string(c.localAttempts) + ")");
    };
    for (const Move m : order) {
        const Row& row = rowOf(m);
        if (row.spent) noteSpent();
        if (row.guard(c, d)) return d;
    }
    noteSpent();
    const bool escalates = std::find(order.begin(), order.end(), Move::escalate) != order.end();
    d.action = Action::fail;
    d.reasons.push_back(c.frontier == OffMachinePolicy::off ? "frontier mode is off: no escalation allowed" : !escalates ? "this process has no escalation rung" : !c.frontierHasReference ? "the frontier stub has no reference for this item, so escalating would only repeat the failure" : "frontier attempts exhausted");
    return d;
}

std::vector<std::string> lacksOf(std::span<const Move> order)
{
    struct Rung { const char* name; bool MoveAllows::*allow; };
    static constexpr Rung rungs[] = {{"decompose", &MoveAllows::decompose}, {"sections", &MoveAllows::sections}, {"reviseTests", &MoveAllows::reviseTests},
                                     {"rearchitect", &MoveAllows::rearchitect}, {"escalate", &MoveAllows::escalate}, {"thinkFirst", &MoveAllows::thinkFirst}};
    std::vector<std::string> lacks;
    for (const Rung& rung : rungs) {
        const bool present = std::any_of(kRows.begin(), kRows.end(), [&](const Row& r) {
            return r.allow == rung.allow && std::find(order.begin(), order.end(), r.move) != order.end();
        });
        if (!present) lacks.emplace_back(rung.name);
    }
    return lacks;
}

}  // namespace sub0squad
