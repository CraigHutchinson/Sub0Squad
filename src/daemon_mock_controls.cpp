/// @file daemon_mock_controls.cpp
/// Synthetic operator controls. Only the embedding test harness can supply the fixture and confirmation callback.
#include "daemon_impl.hpp"

#include <algorithm>
#include <limits>

namespace sub0squad {

void Daemon::Impl::registerMockScope(const WorkflowRecord& wf)
{
    if (!opts.confirmMockControl || !opts.mockAdapter.is_absolute() || wf.spec.dataClass != "synthetic" ||
        wf.spec.agent != "llm" || !wf.spec.ladder || wf.spec.engines.empty()) return;
    for (const auto& raw : wf.spec.engines) {
        const auto profile = EngineProfile::parse(raw);
        if (!profile || profile->kind != "cli-adapter" || profile->endpoint != opts.mockAdapter.string()) return;
    }
    mockScopes.try_emplace(wf.id);
}

std::string Daemon::Impl::mockControl(const Request& req)
{
    const auto scope = mockScopes.find(req.id);
    const auto* wf = wfStore.find(req.id);
    if (!journalOk || !opts.confirmMockControl || scope == mockScopes.end() || !wf || wf->cancelRequested ||
        (wf->state != WorkflowState::running && wf->state != WorkflowState::awaitingPlan))
        return errorReply("mock controls unavailable for this workflow");

    MockControl control;
    control.workflow = req.id;
    control.command = req.cmd;
    const bool arm = req.cmd == "engine.arm";
    const bool disarm = req.cmd == "engine.disarm";
    bool valid = true;
    std::set<std::string> keys;
    try {
        json::withObject(req.specJson, [&](simdjson::ondemand::object& obj) {
            for (auto field : obj) {
                const auto key = json::keyOf(field);
                if (!keys.emplace(key).second) valid = false;
                if (!disarm && key == "engine") control.engine = json::toString(field.value());
                else if (arm && key == "maxCalls") {
                    const std::int64_t cap = field.value().get_int64();
                    if (cap < 1 || cap > std::numeric_limits<int>::max()) valid = false;
                    else control.maxCalls = static_cast<int>(cap);
                } else valid = false;
            }
        });
    } catch (const simdjson::simdjson_error&) { valid = false; }
    if (!valid || (arm && !control.maxCalls) || (!disarm && control.engine.empty()))
        return errorReply("invalid synthetic engine proposal");

    if (!disarm) {
        // Breaker state is shared by engine ID. Never mutate an engine shared with a non-fixture workflow.
        for (const auto& other : wfStore.workflows()) {
            for (const auto& raw : other.spec.engines) {
                const auto profile = EngineProfile::parse(raw);
                if (!profile || profile->name != control.engine) continue;
                if (!arm && !mockScopes.contains(other.id)) return errorReply("engine shared outside the mock fixture");
                if (arm && (other.id != req.id || !profile->leavesMachine())) continue;
                control.affectedWorkflows.push_back(other.id);
            }
        }
        if (std::ranges::find(control.affectedWorkflows, req.id) == control.affectedWorkflows.end())
            return errorReply("engine outside this synthetic scope");
    } else control.affectedWorkflows.push_back(req.id);

    if (!opts.confirmMockControl(control)) return errorReply("independent mock confirmation refused");
    json::Writer audit;
    audit.beginObject().kv("workflow", req.id).kv("command", req.cmd).kv("engineId", control.engine)
        .kv("dataClass", "synthetic").kv("maxCalls", control.maxCalls).key("affectedWorkflows").beginArray();
    for (const auto& id : control.affectedWorkflows) audit.str(id);
    audit.endArray().endObject();
    if (!record("mock.control", audit.take())) return errorReply("failed to journal mock proposal");

    if (arm || disarm) {
        // A replacement grant cannot revive a queued invocation from a previous grant.
        for (const auto& job : store.jobs()) if (job.spec.workflow == req.id) mockTickets.erase(job.id);
        scope->second = arm ? OffMachineAuthorization{OffMachinePolicy::ownerApprovedRun, {control.engine}, {"synthetic"}, control.maxCalls, req.id}
                            : OffMachineAuthorization{};
    } else if (req.cmd == "engine.disable") {
        if (!record("engine.disabled", enginebody::disabled(control.engine, "mock operator"))) return errorReply("disable failed");
    } else if (req.cmd == "engine.reset") {
        if (!record("engine.recovered", enginebody::recovered(control.engine))) return errorReply("reset failed");
    } else return errorReply("unknown mock command");
    return R"({"ok":true,"synthetic":true})";
}

bool Daemon::Impl::mockLaunchPermitted(const JobRecord& job) const
{
    const auto& spec = job.spec;
    const auto scope = mockScopes.find(spec.workflow);
    const auto* wf = wfStore.find(spec.workflow);
    if (!journalOk || !wf || wf->state != WorkflowState::running || wf->cancelRequested ||
        scope == mockScopes.end() || !mockTickets.contains(job.id) || !spec.leaseResource.starts_with("engine:") ||
        spec.role != "agent" || spec.tool != "cli-agent" || spec.argv.size() < 6 ||
        spec.argv[0] != opts.exe.string() || spec.argv[1] != "cli-agent" || spec.argv[2] != "--backend" ||
        spec.argv[3] != "adapter" || spec.argv[4] != "--adapter-cmd" || spec.argv[5] != opts.mockAdapter.string()) return false;
    const auto engine = std::string_view{spec.leaseResource}.substr(7);
    int prior = 0;
    for (const auto& submitted : store.jobs()) {
        if (submitted.id == job.id) return scope->second.permits(engine, true, wf->spec.dataClass, prior);
        if (submitted.spec.workflow == spec.workflow && submitted.spec.reservesOffMachineCall) ++prior;
    }
    return false;
}

}  // namespace sub0squad
