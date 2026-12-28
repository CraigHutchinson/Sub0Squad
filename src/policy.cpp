#include "sub0squad/policy.hpp"

#include "json_util.hpp"

namespace sub0squad {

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
        .kv("work", c.work).kvBool("divideBySections", c.divideBySections).kvBool("sectionsTried", c.sectionsTried).kvBool("splittable", c.splittable).kvBool("hasTestDep", c.hasTestDep).kvBool("decomposeTried", c.decomposeTried).kvBool("reviseTried", c.reviseTried)
        .kvBool("rearchitectTried", c.rearchitectTried);
    if (c.testsRewritten) w.kvBool("testsRewritten", true);
    if (c.forked) w.kvBool("forked", true);   // written only when it holds, like `processLacks`
    if (c.testsAllPass) w.kvBool("testsAllPass", true);
    if (c.testsNeverFailed) w.kvBool("testsNeverFailed", true);
    if (c.stuckNearPass) w.kvBool("stuckNearPass", true).kvBool("thinkTried", c.thinkTried);
    if (c.interfaceGap) w.kvBool("interfaceGap", true).kvBool("interfaceGapBefore", c.interfaceGapBefore);
    if (c.unacceptedSection) w.kvBool("unacceptedSection", true).kvBool("unacceptedBefore", c.unacceptedBefore).kvBool("thinkTried", c.thinkTried);
    if (c.failureClass.has_value()) w.kv("failureClass", toString(*c.failureClass)).kv("providerHops", c.providerHops);
    // The rungs this workflow's process does not have: written only when there are any, so a decision says why the ladder skipped a rung.
    if (!c.processLacks.empty()) { w.key("processLacks").beginArray(); for (const auto& name : c.processLacks) w.str(name); w.endArray(); }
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

}  // namespace sub0squad
