#include "sub0squad/policy.hpp"

#include "json_util.hpp"

#include "sub0squad/node.hpp"

namespace sub0squad {

void DecisionContext::setWork(Work work) { persona = std::string{workWord(work)}; }

const char* toString(Action a)
{
    switch (a) { case Action::retry: return "retry"; case Action::escalate: return "escalate"; case Action::fail: return "fail"; case Action::sections: return "sections"; case Action::decompose: return "decompose"; case Action::reviseTests: return "reviseTests"; case Action::rearchitect: return "rearchitect"; case Action::think: return "think"; case Action::failover: return "failover"; case Action::pause: return "pause"; }
    return "?";
}

std::string toJson(const DecisionContext& c, const Decision& d)
{
    json::Writer w;
    w.beginObject().kv("action", toString(d.action)).kv("tier", d.tier);
    if (!d.targetEngine.empty()) w.kv("targetEngine", d.targetEngine);
    w.kv("confidence", d.confidence);
    w.key("reasons").beginArray();
    for (const auto& r : d.reasons) w.str(r);
    w.endArray().key("inputs").beginObject().kv("workflow", c.workflow).kv("item", c.item).kv("attempt", c.attempt)
        .kv("localAttempts", c.localAttempts).kv("frontierAttempts", c.frontierAttempts).kv("failedRole", c.failedRole)
        .kv("failure", c.failure).kv("complexity", c.complexity).kv("frontier", toString(c.frontier))
        .kv("maxLocalAttempts", c.maxLocalAttempts).kv("maxFrontierAttempts", c.maxFrontierAttempts).kv("depth", c.depth).kv("totalAttempts", c.totalAttempts)
        .kv("persona", c.persona).kvBool("divideBySections", c.divideBySections).kvBool("sectionsTried", c.sectionsTried).kvBool("splittable", c.splittable).kvBool("hasTesterDep", c.hasTesterDep).kvBool("decomposeTried", c.decomposeTried).kvBool("reviseTried", c.reviseTried)
        .kvBool("rearchitectTried", c.rearchitectTried);
    // The rungs this workflow's process does not have: written only when there are any, so a decision says why the ladder skipped a rung.
    const std::pair<const char*, bool> rungs[] = {{"decompose", c.allowDecompose}, {"sections", c.allowSections}, {"reviseTests", c.allowReviseTests}, {"rearchitect", c.allowRearchitect}, {"escalate", c.allowEscalate}, {"thinkFirst", c.allowThinkFirst}};
    bool lacks = false;
    for (const auto& [name, allowed] : rungs) lacks = lacks || !allowed;
    if (c.forked) w.kvBool("forked", true);   // written only when it holds, like `processLacks`
    if (c.testsNeverFailed) w.kvBool("testsNeverFailed", true);
    if (c.stuckNearPass) w.kvBool("stuckNearPass", true).kvBool("thinkTried", c.thinkTried);
    if (c.unacceptedSection) w.kvBool("unacceptedSection", true).kvBool("unacceptedBefore", c.unacceptedBefore).kvBool("thinkTried", c.thinkTried);
    if (c.failureClass.has_value()) w.kv("failureClass", toString(*c.failureClass)).kv("providerHops", c.providerHops);
    if (lacks) { w.key("processLacks").beginArray(); for (const auto& [name, allowed] : rungs) if (!allowed) w.str(name); w.endArray(); }
    w.endObject().endObject();
    return w.take();
}

int chooseLeaseSlot(int cap, const std::set<int>& used, int preferred)
{
    if (preferred >= 0 && preferred < cap && !used.count(preferred)) return preferred;
    int i = 0;
    while (used.count(i) && i < cap) ++i;
    return i;
}

bool isStructuralJob(std::string_view workflow, std::string_view role) { return !workflow.empty() && !role.empty() && role != "agent"; }

bool admitsJob(bool structuralUnleased, int activeNormal, int activeReserved, int maxJobs)
{
    const int overflow = std::max(0, activeReserved - kStructuralReserve);   // structural jobs beyond their reserve take ordinary slots
    if (structuralUnleased && activeReserved < kStructuralReserve) return true;
    return activeNormal + overflow < maxJobs;
}

bool shouldDivide(long estimate, long softBudget, long ceiling, int idleSlots, int totalSlots, long divisionCost)
{
    if (softBudget <= 0) return false;
    if (estimate > ceiling) return true;
    if (estimate <= softBudget) return false;
    const int parallelism = (totalSlots <= 1 || idleSlots < 0) ? 1 : std::clamp(idleSlots + 1, 1, 4);
    const double saved = static_cast<double>(estimate) * (1.0 - 1.0 / parallelism);
    return saved > static_cast<double>(divisionCost);
}

Decision RulePolicy::decide(const DecisionContext& c) const
{
    Decision d;
    const std::string what = "item '" + c.item + "' attempt " + std::to_string(c.attempt) + " failed in its " + c.failedRole;
    d.reasons.push_back(what);
    if (c.failureClass.has_value()) {
        const FailureCategory cat = failureCategory(*c.failureClass);
        if (cat == FailureCategory::harness) {
            d.action = Action::pause;
            d.reasons.push_back("harness defect (" + std::string{toString(*c.failureClass)} + "): pausing instead of retrying or escalating");
            return d;
        }
        if (cat == FailureCategory::provider) {
            if (!c.nextSiblingEngine.empty() && c.providerHops < c.maxProviderHops) {
                d.action = Action::failover;
                d.tier = "local";
                d.targetEngine = c.nextSiblingEngine;
                d.reasons.push_back("provider fault (" + std::string{toString(*c.failureClass)} + "): failing over horizontally to '" + c.nextSiblingEngine + "' without consuming a task attempt");
                return d;
            }
            d.action = Action::pause;
            d.reasons.push_back("provider fault (" + std::string{toString(*c.failureClass)} + "): " + (c.nextSiblingEngine.empty() ? "no healthy/authorized sibling engine available" : "provider hop budget exhausted") + ", pausing workflow");
            return d;
        }
    }
    if (c.totalAttempts >= c.maxTotalAttempts) {
        d.action = Action::fail;
        d.reasons.push_back("attempt budget exhausted (" + std::to_string(c.maxTotalAttempts) + " attempts, divisions and rewrites included)");
        return d;
    }
    if (c.stuckNearPass && !c.thinkTried && c.allowThinkFirst) {
        // Before anything else on the ladder: the repair left the same files, so a plain retry repeats it; and nearly all tests pass, so the tests and
        // the card are the least likely cause. Thinking is the cheapest change of approach that keeps both.
        d.action = Action::think;
        d.tier = "local";
        d.reasons.push_back("stuck near pass: this attempt ended on the same files as the one before it, with at most 15 % of the tests failing; another plain repair would end the same way");
        d.reasons.push_back("tests of which nearly all pass are probably right: the manager applies strategy 'think' first (reasoning on), before the tests are sent back or the card is rewritten");
        return d;
    }
    if (c.unacceptedSection && c.allowThinkFirst && !c.thinkTried) {
        // The first cause is ONE section; nothing about the whole file (its tests, its card, its division) is in question yet.
        if (!c.unacceptedBefore) {
            d.action = Action::retry;
            d.tier = "local";
            d.reasons.push_back("first cause: a section of the file was never accepted, so its stub stands in the file and the other errors are consequences; the next attempt resumes the canvas and writes only that section");
            return d;
        }
        d.action = Action::think;
        d.tier = "local";
        d.reasons.push_back("first cause: the same section was left unaccepted by two attempts running; the manager applies strategy 'think' (reasoning on) to it before any whole-file rung");
        return d;
    }
    if (c.concernDisputesTests && c.hasTesterDep && !c.reviseTried && c.allowReviseTests) {
        d.action = Action::reviseTests;
        d.tier = "local";
        d.reasons.push_back("a worker of this item reported that the tests are wrong and named a test file: the tests are suspect before another attempt is spent; send them back to the tester");
        return d;
    }
    if (c.repeatedFailure && c.hasTesterDep && !c.reviseTried && c.allowReviseTests) {
        d.action = Action::reviseTests;
        d.tier = "local";
        d.reasons.push_back("the same tests failed with the same messages twice: repairing does not change the outcome, so the tests are suspect; send them back to the tester");
        return d;
    }
    if (c.interfaceGap && !c.rearchitectTried && c.allowRearchitect) {
        // Widen before retrying: a missing export or symbol is a gap between two modules' contracts, which a second attempt at one file cannot close.
        d.action = Action::rearchitect;
        d.tier = "local";
        d.reasons.push_back("interface mismatch (a name the tests need is not provided): the contract is incomplete or the tests overreach, so the next scope up rewrites the card to name every export before another attempt at the file");
        return d;
    }
    const bool developer = c.developerItem();   // a tester's item is never divided (row 44)
    if (c.oversize && developer && c.divideBySections && !c.sectionsTried && !c.forked && c.allowSections) {
        d.action = Action::sections;
        d.tier = "local";
        d.reasons.push_back("plan phase: the item is estimated too big for one reply; this platform divides by sections of a file, so the next attempt writes it as forked sections (a skeleton, then one function per session)");
        return d;
    }
    if (c.oversize && developer && !c.divideBySections && !c.decomposeTried && c.splittable && c.depth < c.maxDepth && c.allowDecompose) {
        d.action = Action::decompose;
        d.tier = "local";
        d.reasons.push_back("plan phase: the item is estimated too big for one attempt, so it is divided before any code is written");
        return d;
    }
    if (c.localAttempts < c.maxLocalAttempts) {
        d.action = Action::retry;
        d.tier = "local";
        d.reasons.push_back("local attempts " + std::to_string(c.localAttempts) + " of " + std::to_string(c.maxLocalAttempts) + " used: retry locally");
        return d;
    }
    if (c.nearPass && c.localAttempts < c.maxLocalAttempts + c.maxNearPassRepairs) {
        d.action = Action::retry;
        d.tier = "local";
        d.reasons.push_back("near pass (at most 15 % of the tests fail): repair the best code so far instead of dividing the item");
        return d;
    }
    d.reasons.push_back("local attempts exhausted (" + std::to_string(c.localAttempts) + ")");
    if (developer && c.divideBySections && !c.sectionsTried && c.forked && c.allowSections) d.reasons.push_back("the failed attempt already ran as forked sections: the `sections` rung would repeat it, so it is skipped");
    if (developer && c.divideBySections && !c.sectionsTried && !c.forked && c.allowSections) {
        d.action = Action::sections;
        d.tier = "local";
        d.reasons.push_back("first rung: this platform divides by sections of a file (a new module would need a header no item owns), so the next attempt writes the item as forked sections");
        return d;
    }
    if (developer && !c.divideBySections && !c.decomposeTried && c.splittable && c.depth < c.maxDepth && c.allowDecompose) {
        d.action = Action::decompose;
        d.tier = "local";
        d.reasons.push_back("first rung: let the model decide how to divide the item into smaller work packages");
        return d;
    }
    if (!c.reviseTried && c.hasTesterDep && c.allowReviseTests && c.testsNeverFailed)
        d.reasons.push_back("no test of this item has failed yet (every failure came before the tests ran): nothing speaks against the tests, so they are not sent back");
    if (!c.reviseTried && c.hasTesterDep && c.allowReviseTests && !c.testsNeverFailed) {
        d.action = Action::reviseTests;
        d.tier = "local";
        d.reasons.push_back("send back to the producer: the tests this item is graded by may be wrong, so the tester revises them from this failure");
        return d;
    }
    if (!c.rearchitectTried && c.allowRearchitect) {
        d.action = Action::rearchitect;
        d.tier = "local";
        d.reasons.push_back("a dedicated job rewrites the work card, shorter and focused on the failures");
        return d;
    }
    if (c.frontier == OffMachinePolicy::stub && c.frontierAttempts < c.maxFrontierAttempts && c.frontierHasReference && c.allowEscalate) {
        d.action = Action::escalate;
        d.tier = "frontier-stub";
        d.reasons.push_back("every local rung was tried: escalate once to the frontier tier (stub: nothing leaves the machine)");
        return d;
    }
    d.action = Action::fail;
    d.reasons.push_back(c.frontier == OffMachinePolicy::off ? "frontier mode is off: no escalation allowed" : !c.allowEscalate ? "this process has no escalation rung" : !c.frontierHasReference ? "the frontier stub has no reference for this item, so escalating would only repeat the failure" : "frontier attempts exhausted");
    return d;
}

}  // namespace sub0squad
