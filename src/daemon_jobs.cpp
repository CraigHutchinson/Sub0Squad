/// @file daemon_jobs.cpp
/// Daemon: job lifecycle and scheduling (journal records, adoption, memory shedding, leases, shim start, finalisation, cancel, resume).

#include "daemon_impl.hpp"

#include "sub0squad/call_usage.hpp"
#include "sub0squad/attempt_failure.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/workflow_jobs.hpp"
#include "sub0platform/file.hpp"

#include <format>
#include <system_error>
#include <limits>
#include <print>

namespace sub0squad {

bool Daemon::Impl::record(std::string_view type, const std::string& body)
{
    auto r = journal.append(type, body, true);
    if (!r) {
        if (journalOk) logf("JOURNAL FAILURE (%s): refusing new work, still supervising", r.error().c_str());
        journalOk = false;
        return false;
    }
    const auto& rec = journal.records().back();
    store.apply(rec);
    wfStore.apply(rec);
    engineHealth.apply(rec);
    const std::string wfId = workflowIdForJournalRecord(type, body);
    if (!wfId.empty()) syncWorkflowProjection(wfId, rec.seq);
    return true;
}

void Daemon::Impl::reconcileAtStart()
{
    for (const auto& snapshot : std::vector<JobRecord>(store.jobs())) {
        if (snapshot.state != JobState::running && snapshot.state != JobState::cancelling) continue;
        const Effective eff = reconcile(opts.paths, snapshot);
        if (eff.state == JobState::running || eff.state == JobState::cancelling) {
            adopt(snapshot);
        } else {
            record("jobFinished", journalbody::finished(snapshot.id, snapshot.run, eff.state, eff.exitJson, eff.note));
            ledgerFor(snapshot.id);
            logf("job %s reconciled at start: %s (%s)", snapshot.id.c_str(), std::string{toString(eff.state)}.c_str(), eff.note.c_str());
        }
    }
}

void Daemon::Impl::adopt(const JobRecord& job)
{
    if (!watchShim(job.id, job.shimPid)) {
        record("jobFinished", journalbody::finished(job.id, job.run, JobState::lost, "", "supervisor vanished while adopting"));
        return;
    }
    auto r = std::make_unique<Running>();
    r->id = job.id;
    r->run = job.run;
    r->shimPid = job.shimPid;
    running[job.id] = std::move(r);
    logf("adopted running job %s (shim %lld)", job.id.c_str(), static_cast<long long>(job.shimPid));
}

int Daemon::Impl::activeCount() const
{
    int n = 0;
    for (const auto& [id, r] : running) {
        if (r->finalized) continue;
        const JobRecord* jr = store.find(id);
        if (!jr || !jr->spec.service) ++n;  // services (engines) hold memory, not a job slot
    }
    return n;
}

std::int64_t Daemon::Impl::availableMiB() const
{
    if (const char* f = std::getenv("SUB0SQUAD_FAKE_MEMAVAILABLE_FILE"); f && *f) {  // tests inject the number
        std::ifstream in(f);
        std::int64_t v = 0;
        if (in >> v) return v;
    }
    return readHostMemory().availableMiB;
}

bool Daemon::Impl::hasWorkToWatch() const
{
    if (activeCount() > 0 || !jobSessions.empty()) return true;   // running jobs to watch, or processes a finished job left behind
    for (const auto& j : store.jobs()) if (j.state == JobState::queued) return true;
    return false;
}

void Daemon::Impl::sampleFootprint()
{
    lastSample = std::chrono::steady_clock::now();
    const std::vector<ProcessRow> all = readProcesses();
    if (all.empty()) { jobSessions.clear(); return; }
    room = readHostRoom(all);
    std::map<std::string, Usage> subjects;
    const auto self = sub0platform::currentProcess();
    std::vector<ProcessRow> own;
    for (const ProcessRow& p : all) if (p.id == self) own.push_back(p);
    subjects[FootprintMonitor::kDaemon] = usageOf(own);
    for (const auto& [id, r] : running) {
        if (r->finalized || r->shimPid == 0) continue;
        const std::vector<ProcessRow> tree = processTree(all, static_cast<std::int64_t>(r->shimPid));
        subjects[id] = usageOf(tree);
        for (const ProcessRow& p : tree)
            if (p.session == p.id) jobSessions[id].insert(p.id);
    }
    for (auto it = jobSessions.begin(); it != jobSessions.end();) {
        const auto live = running.find(it->first);
        if (live != running.end() && !live->second->finalized) { ++it; continue; }
        std::vector<ProcessRow> left;
        for (const ProcessRow& p : all) if (it->second.contains(p.session)) left.push_back(p);
        if (left.empty()) { it = jobSessions.erase(it); continue; }
        subjects["left:" + it->first] = usageOf(left);
        ++it;
    }
    for (const FootprintWarning& warning : footprint.observe(room, subjects))
        logf("WARNING footprint [%s] %s: %s", warning.kind.c_str(), warning.subject.c_str(), warning.message.c_str());
    (void)sub0platform::writeFileAtomic(opts.paths.stateDir / "footprint.json", footprint.json(room, subjects) + "\n");
}

void Daemon::Impl::shedIfPressured()
{
    if (opts.memShedMiB <= 0 || stopping) return;
    const std::int64_t avail = availableMiB();
    watchMs = avail < 2 * static_cast<std::int64_t>(opts.memShedMiB) ? 1000 : 5000;  // quiet: a check every 5 s (idle stays near zero wake-ups); close to the reserve: every second
    if (avail >= opts.memShedMiB) return;
    const JobRecord* victim = nullptr;
    for (bool services : {false, true}) {  // every plain job before any server
        for (const auto& [id, r] : running) {
            const JobRecord* jr = store.find(id);
            if (r->finalized || !jr || jr->state == JobState::cancelling || jr->spec.service != services) continue;
            if (services && avail >= opts.memShedMiB / 2) continue;  // servers are only shed when memory is critically low
            if (!victim || jr->startedAt > victim->startedAt) victim = jr;
        }
        if (victim) break;
    }
    if (!victim) return;
    shedNote[victim->id] = "shed: memory pressure (" + std::to_string(avail) + " MiB available, reserve " + std::to_string(opts.memShedMiB) + " MiB)";
    logf("memory pressure: %lld MiB available, shedding %s%s", static_cast<long long>(avail), victim->id.c_str(), victim->spec.service ? " (a server)" : "");
    (void)doCancel(victim->id);  // one per tick: give the kernel time to reclaim before shedding more
}

void Daemon::Impl::scheduleQueued()
{
    if (stopping || !journalOk) return;
    if (std::chrono::steady_clock::now() - lastSample >= std::chrono::seconds(5) && std::ranges::any_of(store.jobs(), [](const JobRecord& q) { return q.state == JobState::queued; }))
        sampleFootprint();   // admit on a current picture of the host
    if (underPressure()) return;  // admit nothing while memory or threads are short; the periodic check retries
    // An engine can trip after the scheduler has queued several authors. Re-route unlaunched
    // ladder jobs if another eligible engine exists; otherwise keep them held for the half-open trial.
    // No provider call was made, so this is a voided infrastructure job, not another engine fault.
    const double routingNow = std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
    std::map<std::string, int> reservations;
    for (const auto& job : store.jobs()) if (job.spec.reservesOffMachineCall) ++reservations[job.spec.workflow];
    std::vector<std::string> reroute;
    for (const auto& job : store.jobs()) {
        if (job.state != JobState::queued || job.spec.role != "agent" || running.contains(job.id)) continue;
        const auto engine = engineNameOf(job.spec);
        if (engine.empty() || engineHealth.isEligible(engine, routingNow)) continue;
        const auto* wf = wfStore.find(job.spec.workflow);
        if (!wf || wf->state != WorkflowState::running || !wf->spec.ladder || !wf->plan) continue;
        const auto* item = wf->plan->find(job.spec.item);
        if (!item) continue;
        WorkflowSettings settings;
        settings.exe = opts.exe.string();
        const auto scope = mockScopes.find(wf->id);
        settings.offMachine = (scope == mockScopes.end() ? opts.offMachine : scope->second).forWorkflow(wf->id);
        settings.engineHealth = &engineHealth;
        settings.nowSec = routingNow;
        settings.reservedCalls = reservations[wf->id];
        const auto rules = rulesOf(wf->spec.process);
        const auto replacement = agentJob(*wf, settings, *item, job.spec.attempt, job.spec.tier, rules.author, rules.wall);
        if (replacement && engineNameOf(*replacement) != engine && engineHealth.isEligible(engineNameOf(*replacement), routingNow))
            reroute.push_back(job.id);
    }
    for (const auto& id : reroute) if (const auto* job = store.find(id)) {
        (void)record("jobFinished", journalbody::finished(id, job->run, JobState::failed,
            R"({"result":{"failureClass":"engine_unavailable"}})", "engine unavailable before launch; rerouting without spending a work pass"));
        notifyWaiters(id);
    }
    if (!reroute.empty()) { advanceWorkflows(); return; }
    for (;;) {
        // Capacity classes (row 19, policy.hpp): structural jobs without an engine lease have a small reserve of their own beyond --max-jobs.
        const auto reservedClass = [](const JobSpec& s) { return isStructuralJob(s.workflow, s.role) && s.leaseResource.empty(); };
        int activeReserved = 0;
        for (const auto& [id, r] : running) if (!r->finalized) if (const JobRecord* jr = store.find(id); jr && !jr->spec.service && reservedClass(jr->spec)) ++activeReserved;
        const int activeNormal = activeCount() - activeReserved;
        // Lease occupancy of the jobs that are running now: a queued job whose shared resource (an engine's slots) is full waits
        // without blocking later jobs that need nothing or a different resource.
        std::map<std::string, std::int64_t> held, engineHeld;
        const double nowSec = std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
        std::map<std::string, std::set<int>> usedIndex;
        for (const auto& [id, r] : running)
            if (!r->finalized) if (const JobRecord* jr = store.find(id)) {
                if (const auto engine = engineNameOf(jr->spec); !engine.empty()) ++engineHeld[engine];
                if (!jr->spec.leaseResource.empty()) {
                    ++held[jr->spec.leaseResource];
                    if (r->leaseIndex >= 0) usedIndex[jr->spec.leaseResource].insert(r->leaseIndex);
                }
            }
        // Conflicting profiles for one endpoint share the most restrictive configured cap.
        std::map<std::string, std::int64_t> caps;
        for (const auto& j : store.jobs()) {
            if ((j.state != JobState::queued && j.state != JobState::running && j.state != JobState::cancelling) || j.spec.leaseResource.empty()) continue;
            const auto cap = std::max<std::int64_t>(1, j.spec.leaseCap);
            auto [it, inserted] = caps.emplace(j.spec.leaseResource, cap);
            if (!inserted) it->second = std::min(it->second, cap);
        }
        for (auto& [resource, cap] : caps) {
            if (cap <= 1) continue;
            if (!resource.starts_with("http://") && !resource.starts_with("https://")) continue;
            const bool eligibleQueued = std::ranges::any_of(store.jobs(), [&](const JobRecord& j) {
                return j.state == JobState::queued && j.spec.leaseResource == resource && engineHealth.isEligible(engineNameOf(j.spec), nowSec);
            });
            if (!eligibleQueued) continue;
            EngineProfile engine;
            engine.endpoint = resource;
            const auto slots = engineSlots(engine);
            cap = slots ? std::min<std::int64_t>(cap, slots->total) : 1;
        }
        const JobRecord* next = nullptr;
        for (const auto& j : store.jobs()) {
            if (j.state != JobState::queued || running.count(j.id)) continue;
            if (const auto* wf = wfStore.find(j.spec.workflow); wf && wf->state == WorkflowState::paused) continue;
            if (!j.spec.leaseResource.empty() && held[j.spec.leaseResource] >= caps[j.spec.leaseResource]) continue;
            if (const auto engine = engineNameOf(j.spec); !engine.empty()
                && engineHeld[engine] >= engineHealth.admissionLimit(engine, nowSec, std::numeric_limits<int>::max())) continue;
            if (!j.spec.service && !admitsJob(reservedClass(j.spec), activeNormal, activeReserved, opts.maxJobs)) continue;
            const bool structural = isStructuralJob(j.spec.workflow, j.spec.role), nextStructural = next && isStructuralJob(next->spec.workflow, next->spec.role);
            if (!next || (structural && !nextStructural) || (structural == nextStructural && j.submittedAt < next->submittedAt)) next = &j;
        }
        if (!next) return;
        int idx = -1;
        if (!next->spec.leaseResource.empty()) {
            const std::string key = next->spec.workflow + "/" + next->spec.item;
            const auto prev = lastSlot.find(key);
            idx = chooseLeaseSlot(static_cast<int>(caps[next->spec.leaseResource]), usedIndex[next->spec.leaseResource], prev == lastSlot.end() ? -1 : prev->second);
            if (!next->spec.item.empty()) lastSlot[key] = idx;  // a node's next attempt goes back to the slot that already holds its prompt
        }
        startRun(*next, idx);
    }
}

void Daemon::Impl::startRun(const JobRecord& job, int leaseIndex)
{
    const auto runDir = opts.paths.runDir(job.id, job.run);
    std::error_code ec;
    std::filesystem::create_directories(runDir, ec);
    JobSpec spec = job.spec;
    if (leaseIndex >= 0) spec.env["SUB0SQUAD_LEASE_INDEX"] = std::to_string(leaseIndex);
    {
        auto envMap = currentSquadSwitches();
        const auto absRunDir = std::filesystem::absolute(runDir, ec);
        envMap["SUB0SQUAD_RUN_DIR"] = ec ? runDir.string() : absRunDir.string();
        for (const auto& [k, v] : spec.env)
            if (k.starts_with("SUB0SQUAD_")) envMap[k] = v;
        json::Writer ew;
        ew.beginObject().kv("schema", "job-env-1").kv("job", job.id).kv("run", job.run).key("switches").beginObject();
        for (const auto& [k, v] : envMap) ew.kv(k, v);
        ew.endObject().endObject();
        (void)sub0platform::writeFileAtomic(runDir / "env.json", ew.take() + "\n");
    }
    auto entry = std::make_unique<Running>();
    entry->id = job.id;
    entry->run = job.run;
    entry->hasPipeline = true;
    entry->leaseIndex = leaseIndex;
    entry->leaseResource = job.spec.leaseResource;
    auto pipe = std::make_shared<sub0pipeline::Pipeline>();
    auto node = pipe->emplaceDeferred([this, id = job.id, run = job.run](sub0pipeline::Completion done) {
        // A test holds the launch back, to have the daemon asked to stop before the job reaches its loop (test_e2e).
        if (const char* hold = std::getenv("SUB0SQUAD_TEST_LAUNCH_DELAY_MS")) std::this_thread::sleep_for(std::chrono::milliseconds(std::atoi(hold)));
        post([this, id, run, d = std::move(done)]() mutable { onShimStart(id, run, std::move(d)); });
    });
    (void)node;
    // A host out of threads (a process limit, too many workers) must fail this job, not end the daemon and every other job with it.
    try {
        // A test forces the refusal for a job whose command holds the variable's text (row 146): no test can bring it about on a healthy host.
        if (const char* refused = std::getenv("SUB0SQUAD_TEST_REFUSE_RUNNER");
            refused != nullptr && std::ranges::any_of(job.spec.argv, [&](const std::string& word) { return word.find(refused) != std::string::npos; }))
            throw std::system_error(std::make_error_code(std::errc::resource_unavailable_try_again));
        entry->runner = std::jthread([this, pipe, id = job.id] {
            std::string err;
            try {
                (void)pipe->run(executor);
                pipe->joinOrphans();
            } catch (const std::system_error& e) {
                err = e.what();
                std::println(stderr, "sub0squad: job {}: the runner could not start a thread: {}", id, err);
            }
            post([this, id, err = std::move(err)] {
                if (!err.empty()) {
                    if (const JobRecord* cur = store.find(id); cur && (cur->state == JobState::queued || cur->state == JobState::running))
                        finalizeWith(id, JobState::failed, R"({"result":{"failureClass":"harness_defect"}})", "the runner could not start a thread: " + err);
                }
                onRunnerDone(id);
            });
        });
    } catch (const std::system_error& e) {
        finalizeWith(job.id, JobState::failed, R"({"result":{"failureClass":"harness_defect"}})", std::string{"the host refused a new thread: "} + e.what());
        return;
    }
    running[job.id] = std::move(entry);
}

bool Daemon::Impl::hostedLaunchPermitted(const JobRecord& job) const
{
    const auto& spec = job.spec;
    const auto* wf = wfStore.find(spec.workflow);
    // One launch shape for every hosted worker: `cli-agent`, which speaks engine-adapter-1 or drives a known vendor CLI.
    if (!journalOk || !wf || wf->state != WorkflowState::running || wf->cancelRequested || !spec.leaseResource.starts_with("engine:") ||
        spec.role != "agent" || spec.tool != "cli-agent" || spec.argv.size() < 6 || spec.argv[0] != opts.exe.string() ||
        spec.argv[1] != "cli-agent" || spec.argv[2] != "--backend" ||
        !((spec.argv[3] == "adapter" && spec.argv[4] == "--adapter-cmd") || (spec.argv[3] == "claude" && spec.argv[4] == "--claude-exe"))) return false;
    const auto engine = std::string_view{spec.leaseResource}.substr(7);
    const std::string& program = spec.argv[5];
    if (!wf->spec.partsProject.empty()) {
        // Reconstruct the entire worker command from the journal. Extra flags could change the
        // adapter, workspace, prompt, write permissions or which item is sent to the provider.
        const auto* item = wf->plan ? wf->plan->find(spec.item) : nullptr;
        if (!item || mockScopes.contains(wf->id)) return false;
        WorkflowSettings settings;
        settings.exe = opts.exe.string();
        settings.offMachine = opts.offMachine.forWorkflow(wf->id);
        const auto rules = rulesOf(wf->spec.process);
        const auto expected = agentJob(*wf, settings, *item, spec.attempt, spec.tier, rules.author, rules.wall);
        if (!expected || !expected->reservesOffMachineCall || expected->leaseResource != spec.leaseResource ||
            expected->argv != spec.argv) return false;
    }
    OffMachineAuthorization auth;
    if (const auto scope = mockScopes.find(spec.workflow); scope != mockScopes.end()) {
        if (!mockTickets.contains(job.id) || spec.argv[3] != "adapter" || program != opts.mockAdapter.string()) return false;
        auth = scope->second;
    } else {
        auth = opts.offMachine.forWorkflow(spec.workflow);
        if (!auth.bindsTo(engine, program)) return false;
    }
    int prior = 0;
    for (const auto& submitted : store.jobs()) {
        if (submitted.id == job.id) return auth.permits(engine, true, wf->spec.dataClass, prior);
        if (submitted.spec.workflow == spec.workflow && submitted.spec.reservesOffMachineCall) ++prior;
    }
    return false;
}

void Daemon::Impl::onShimStart(const std::string& id, int run, sub0pipeline::Completion done)
{
    auto it = running.find(id);
    if (it == running.end()) { done.succeed(); return; }
    Running& r = *it->second;
    const JobRecord* job = store.find(id);
    // A job cancelled (or already moved on) while its deferred launch was in flight must never spawn or resurrect to running.
    if (!job || job->state != JobState::queued || job->run != run) {
        done.succeed();
        return;
    }
    r.done = std::move(done);
    // A queued or replayed job can outlive the engine policy under which it was submitted.
    if (job && job->spec.role == "agent" && job->spec.leaseResource.starts_with("engine:")) {
        const std::string_view engineId = std::string_view{job->spec.leaseResource}.substr(7);
        const auto health = engineHealth.stateOf(engineId);
        if (health && health->status == EngineHealthStatus::disabled) {
            finalizeWith(id, JobState::failed, R"({"result":{"failureClass":"engine_unavailable"}})", "engine " + std::string{engineId} + " is explicitly disabled");
            return;
        }
    }
    if (const auto* wf = wfStore.find(job->spec.workflow); wf && wf->spec.parts) {
        if (const auto why = partsRefusal(*wf); !why.empty() ||
            (!wf->spec.partsProject.empty() && (job->spec.role == "agent" || job->spec.tool == "cli-agent") && !job->spec.reservesOffMachineCall)) {
            finalizeWith(id, JobState::failed, R"({"result":{"failureClass":"harness_defect"}})",
                         why.empty() ? "missing hosted worker reservation" : why);
            return;
        }
    }
    if (job->spec.reservesOffMachineCall && (run > 1 || !hostedLaunchPermitted(*job))) {
        finalizeWith(id, JobState::failed, R"({"result":{"failureClass":"harness_defect"}})", run > 1 ? "hosted jobs cannot be resumed" :
                     "hosted job launch is not approved for this workflow, engine, program, data class or call count");
        return;
    }
    const auto runDir = opts.paths.runDir(id, run);
    // The shim reads this file. Never fall through to an old or partially written launch.
    JobSpec spec = job->spec;
    if (r.leaseIndex >= 0) spec.env["SUB0SQUAD_LEASE_INDEX"] = std::to_string(r.leaseIndex);
    if (run > 1 && !spec.resumeArgv.empty()) spec.argv = spec.resumeArgv;
    if (!sub0platform::writeFileAtomic(runDir / "spec.json", spec.toJson())) {
        finalizeWith(id, JobState::failed, R"({"result":{"failureClass":"harness_defect"}})", "cannot write shim launch specification");
        return;
    }
    auto pid = spawnShim(opts.exe, runDir);
    if (!pid) {
        logf("job %s: %s", id.c_str(), pid.error().c_str());
        finalizeWith(id, JobState::failed, "", pid.error());
        return;
    }
    r.shimPid = *pid;
    const auto ticks = sub0platform::processStart(*pid).value_or(0);
    record("jobStarted", journalbody::started(id, run, *pid, ticks));
    // A shim already gone (it failed at once) ends the run now, as its exit would have.
    if (!watchShim(id, *pid)) post([this, shim = *pid, id] { shimToJob[shim] = id; onShimExit(shim); });
    logf("job %s run %d started (shim %lld)", id.c_str(), run, static_cast<long long>(*pid));
}

void Daemon::Impl::onShimExit(sub0platform::ProcessId shim)
{
    auto it = shimToJob.find(shim);   // the waiter reaped it when it was our child
    if (it == shimToJob.end()) return;
    const std::string id = it->second;
    shimToJob.erase(it);
    if (!running.contains(id)) return;
    const JobRecord* job = store.find(id);
    if (!job) return;
    const Effective eff = reconcile(opts.paths, *job);
    // The shim is gone, so reconcile returns either its recorded outcome or `lost`.
    finalizeWith(id, eff.state == JobState::running || eff.state == JobState::cancelling ? JobState::lost : eff.state, eff.exitJson, eff.note);
}

void Daemon::Impl::finalizeWith(const std::string& id, JobState state, const std::string& exitJson, const std::string& note)
{
    const JobRecord* job = store.find(id);
    std::string finalNote = note;
    if (auto sn = shedNote.find(id); sn != shedNote.end()) { finalNote = sn->second; shedNote.erase(sn); }
    if (job) record("jobFinished", journalbody::finished(id, job->run, state, exitJson, finalNote));
    // Every failed attempt says why, in its own directory (catalogue row 72). The agent or the gate wrote the record when it could; when the job ended
    // without one of its own (killed at its wall, lost, a tool that records nothing), the daemon writes what the exit record says.
    if (job && state != JobState::succeeded && !job->spec.workflow.empty() && !job->spec.item.empty() && job->spec.attempt > 0)
        if (const WorkflowRecord* wf = wfStore.find(job->spec.workflow)) {
            const std::filesystem::path attemptDir = WorkflowLayout{std::filesystem::path{wf->spec.sandboxDir}}.passDir(job->spec.item, job->spec.attempt);
            const std::string have = attemptFailureJson(attemptDir);
            const std::string& role = job->spec.role;
            const bool ofAttempt = role == "agent" || role == "gate";   // a judge or architect that fails says nothing of why the attempt did
            if (ofAttempt ? !have.contains("\"role\":\"" + role + "\"") : have.empty())
                recordAttemptExit(attemptDir, role, std::string{toString(state)} + (finalNote.empty() ? std::string{} : ": " + finalNote) + " (" + job->spec.tool + ")");
        }
    if (job && !job->spec.workflow.empty()) {
        const std::string engineId = engineNameOf(job->spec);
        if (!engineId.empty()) {
            if (state == JobState::succeeded) {
                if (const auto st = engineHealth.stateOf(engineId);
                    st && st->status != EngineHealthStatus::healthy && st->status != EngineHealthStatus::disabled && job->startedAt >= st->updatedAt)
                    record("engine.recovered", enginebody::recovered(engineId));
            } else if (const auto fc = jobFailureClass(*job); fc && failureCategory(*fc) == FailureCategory::provider) {
                // The typed terminal result is durable. Retain any provider retry hint from the adapter outcome below.
                double retryAfterSec = 0.0;
                if (const auto* wf = wfStore.find(job->spec.workflow); wf && !job->spec.item.empty() && job->spec.attempt > 0) {
                    const auto attemptDir = WorkflowLayout{std::filesystem::path{wf->spec.sandboxDir}}.passDir(job->spec.item, job->spec.attempt);
                    try {
                        json::withObject(sub0platform::readFileText(attemptDir / "outcome.json"), [&](simdjson::ondemand::object& obj) {
                            for (auto f : obj) {
                                if (json::keyOf(f) != "retryAfterSec") continue;
                                auto value = f.value();
                                if (value.type().value() == simdjson::ondemand::json_type::number) retryAfterSec = value.get_double();
                            }
                        });
                    } catch (const simdjson::simdjson_error&) {}
                }
                record("engine.fault", enginebody::fault(engineId, *fc, finalNote, retryAfterSec, job->startedAt));
            } else if (const WorkflowRecord* wf = wfStore.find(job->spec.workflow); wf && !jobFailureClass(*job) && !job->spec.item.empty() && job->spec.attempt > 0) {
                const std::filesystem::path attemptDir = WorkflowLayout{std::filesystem::path{wf->spec.sandboxDir}}.passDir(job->spec.item, job->spec.attempt);
                std::string kind, reason;
                double retryAfterSec = 0.0;
                const std::string failureText = attemptFailureJson(attemptDir);
                if (!failureText.empty()) {
                    try {
                        json::withObject(failureText, [&](simdjson::ondemand::object& obj) {
                            for (auto f : obj) {
                                const std::string_view k = f.unescaped_key();
                                auto v = f.value();
                                if (k == "kind" && v.type().value() == simdjson::ondemand::json_type::string) kind = json::toString(v);
                                else if (k == "reason" && v.type().value() == simdjson::ondemand::json_type::string) reason = json::toString(v);
                            }
                        });
                    } catch (const simdjson::simdjson_error&) {}
                }
                const std::string outcomeText = sub0platform::readFileText(attemptDir / "outcome.json");
                if (!outcomeText.empty()) {
                    try {
                        json::withObject(outcomeText, [&](simdjson::ondemand::object& obj) {
                            for (auto f : obj) {
                                const std::string_view k = f.unescaped_key();
                                auto v = f.value();
                                if (kind.empty() && k == "failureClass" && v.type().value() == simdjson::ondemand::json_type::string) kind = json::toString(v);
                                else if (k == "retryAfterSec" && v.type().value() == simdjson::ondemand::json_type::number) retryAfterSec = v.get_double();
                            }
                        });
                    } catch (const simdjson::simdjson_error&) {}
                }
                const std::optional<FailureClass> fc = parseFailureClass(kind);
                if (fc.has_value() && failureCategory(*fc) == FailureCategory::provider)
                    record("engine.fault", enginebody::fault(engineId, *fc, reason.empty() ? finalNote : reason, retryAfterSec, job->startedAt));
            }
        }
    }
    logf("job %s finished: %s (%s)", id.c_str(), std::string{toString(state)}.c_str(), note.c_str());
    auto it = running.find(id);
    if (it != running.end()) {
        it->second->finalized = true;
        if (const Usage peak = footprint.peak(id); peak.processes > 0)
            (void)sub0platform::writeFile(opts.paths.runDir(id, it->second->run) / "footprint.json", std::format(R"({{"schema":"job-footprint-1","peakProcesses":{},"peakThreads":{},"peakRssMiB":{}}})", peak.processes, peak.threads, peak.rssMiB) + "\n");
        if (it->second->hasPipeline) it->second->done.succeed();  // ends the one-node graph; onRunnerDone erases the entry
        else running.erase(it);
    }
    notifyWaiters(id);
    if (job) ledgerFor(id);
    advanceWorkflows();
    scheduleQueued();
}

LedgerRecord Daemon::Impl::ledgerRecordOf(const JobRecord& job) const
{
    LedgerRecord r;
    r.ts = job.finishedAt;
    r.workflow = job.spec.workflow; r.item = job.spec.item; r.role = job.spec.role; r.job = job.id;
    r.tier = job.spec.tier; r.attempt = static_cast<int>(job.spec.attempt); r.run = job.run;
    r.stub = true;  // unless the engine is a hosted one (below)
    r.outcome = std::string{toString(job.state)};
    r.voided = voidsTaskAttempt(job);
    r.durationSec = job.startedAt > 0 ? job.finishedAt - job.startedAt : 0.0;
    const Progress pr = readProgress(opts.paths.runDir(job.id, job.run), job.spec.adapter, job.spec.cwd);
    auto metric = [&](std::string_view name) { auto it = pr.metrics.find(std::string{name}); return it == pr.metrics.end() ? 0.0 : it->second; };
    r.tokensIn = metric(usage_metric::tokensIn); r.tokensOut = metric(usage_metric::tokensOut);
    r.tokensCached = metric(usage_metric::tokensCached); r.tokensCacheWrite = metric(usage_metric::tokensCacheWrite); r.costUsd = metric(usage_metric::costUsd);
    r.calls = metric(usage_metric::calls); r.cutOff = metric(usage_metric::cutOff); r.refused = metric(usage_metric::refused); r.replayed = metric(usage_metric::replayed);
    r.tokensSystem = metric("tokens.system"); r.tokensCard = metric("tokens.card"); r.tokensFeedback = metric("tokens.feedback");
    r.tokensWork = metric("tokens.work"); r.harnessBytes = metric("harness.bytes"); r.decodeTps = metric("engine.decode_tps"); r.offMachine = metric("engine.off_machine") > 0;
    // Provenance comes from the engine's own profile, not from what the job chose to report: the `--engine` a completion job was given, or for a command-line
    // worker the workflow's profile of the engine whose lease it held. The mock fixture's adapter sends nothing anywhere and stays a stand-in.
    std::optional<EngineProfile> engine;
    for (std::size_t i = 0; i + 1 < job.spec.argv.size(); ++i)
        if (job.spec.argv[i] == "--engine") {
            r.engine = job.spec.argv[i + 1].substr(0, job.spec.argv[i + 1].find('='));
            if (auto parsed = EngineProfile::parse(job.spec.argv[i + 1])) engine = std::move(*parsed);
        }
    if (const auto* wf = wfStore.find(job.spec.workflow); !engine && wf && job.spec.leaseResource.starts_with("engine:")) {
        for (const auto& raw : wf->spec.engines)
            if (auto parsed = EngineProfile::parse(raw); parsed && parsed->name == job.spec.leaseResource.substr(7)) {
                r.engine = parsed->name;
                if (job.spec.reservesOffMachineCall) parsed->offMachine = true;   // a ladder rung may require it of a profile that does not say so
                engine = std::move(*parsed);
            }
    }
    const bool mock = job.spec.tool.starts_with("mock-") || (engine && !opts.mockAdapter.empty() && engine->endpoint == opts.mockAdapter.string());
    if (engine && engine->leavesMachine() && !mock) {
        r.tier = "hosted";
        r.stub = false;
        r.offMachine = true;
    }
    r.costUnits = notionalCost(r.tier, r.tokensIn, r.tokensOut);
    return r;
}

std::vector<LedgerRecord>& Daemon::Impl::ledgerCache(const WorkflowRecord& wf)
{
    const auto known = wfLedgers.find(wf.id);
    if (known != wfLedgers.end()) return known->second;
    // First use since the daemon started: what the store holds, then a record for every finished job of the workflow that has none (a crash between `jobFinished`
    // and `ledgerFor`). The entry exists before the fill, so `ledgerFor` below finds it and does not read the store again.
    auto& cache = wfLedgers[wf.id];
    if (!wf.spec.sandboxDir.empty()) cache = readStoreLedger(std::filesystem::path{wf.spec.sandboxDir} / "store");
    std::vector<std::string> missing;
    for (const auto& job : store.jobs()) {
        if (job.spec.workflow != wf.id || !isTerminal(job.state) || job.startedAt <= 0) continue;   // a job that never started spent nothing
        const bool recorded = std::any_of(cache.begin(), cache.end(), [&](const LedgerRecord& r) { return r.job == job.id && r.run == job.run; });
        if (!recorded) missing.push_back(job.id);
    }
    for (const auto& id : missing) ledgerFor(id);
    return cache;
}

void Daemon::Impl::ledgerFor(const std::string& id)
{
    const JobRecord* job = store.find(id);
    if (!job || job->spec.workflow.empty()) return;
    const WorkflowRecord* wf = wfStore.find(job->spec.workflow);
    // Under the loop core the budgets read this workflow's records from memory (loop-core.md 5.9): load them (and fill the gaps) before a record is added, and
    // never write one twice. Today's engine reads no ledger, so its workflows' stores are written as they always were.
    std::vector<LedgerRecord>* cache = wf ? &ledgerCache(*wf) : nullptr;
    if (cache && std::any_of(cache->begin(), cache->end(), [&](const LedgerRecord& r) { return r.job == job->id && r.run == job->run; })) return;
    const LedgerRecord r = ledgerRecordOf(*job);
    if (!wf || wf->spec.sandboxDir.empty()) return;
    const std::filesystem::path storeDir = std::filesystem::path{wf->spec.sandboxDir} / "store";
    RunStoreWriter writer(RunStoreWriter::segmentPath(storeDir, "ledger"),
                          std::filesystem::path{wf->spec.sandboxDir}.filename().string(),
                          "daemon-ledger");
    sub0canvas::ItemInput in;
    in.item = {"bench", 0, "ledger",
               r.job + ": " + r.role + (r.item.empty() ? "" : " " + r.item),
               r.outcome + " (a" + std::to_string(r.attempt) + " r" + std::to_string(r.run) + ")",
               {}, "ledger/" + r.job + "/r" + std::to_string(r.run)};
    in.data = toJson(r);
    if (auto put = writer.putItem("bench", "daemon-ledger", in); !put)
        logf("cannot record ledger item for %s: %s", r.job.c_str(), put.error().c_str());
    if (cache) cache->push_back(r);   // a map entry's vector: the pointer taken above is still good after the gap fill
}

std::string Daemon::Impl::doCancel(const std::string& id)
{
    const JobRecord* job = store.find(id);
    if (!job) return errorReply("no such job: " + id);
    if (isTerminal(job->state)) return errorReply("job " + id + " is already " + std::string{toString(job->state)});
    const int run = job->run;
    const bool wasQueued = job->state == JobState::queued;
    const sub0platform::ProcessId shim = job->shimPid;
    const std::uint64_t ticks = job->shimStartTicks;
    record("jobCancelRequested", journalbody::cancelRequested(id, run));
    if (!wasQueued && shim > 0 && sub0platform::isAlive(shim, ticks)) (void)sub0platform::terminateProcess(shim);
    json::Writer w;
    w.beginObject().kvBool("ok", true).kv("id", id).kv("state", toString(store.find(id)->state)).endObject();
    if (wasQueued) { notifyWaiters(id); }
    return w.take();
}

std::string Daemon::Impl::doResume(const std::string& id)
{
    const JobRecord* job = store.find(id);
    if (!job) return errorReply("no such job: " + id);
    if (job->state != JobState::cancelled && job->state != JobState::lost && job->state != JobState::failed)
        return errorReply("job " + id + " is " + std::string{toString(job->state)} + "; only cancelled, lost or failed jobs can be resumed");
    if (job->spec.reservesOffMachineCall) return errorReply("hosted jobs cannot be resumed");
    if (job->spec.resumeArgv.empty()) return errorReply("job " + id + " declares no resume command");
    if (!journalOk) return errorReply("journal is failing: not accepting work");
    record("jobResumed", journalbody::resumed(id, job->run + 1));
    scheduleQueued();
    json::Writer w;
    w.beginObject().kvBool("ok", true).kv("id", id).kv("run", store.find(id)->run).endObject();
    return w.take();
}

}  // namespace sub0squad
