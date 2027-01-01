#pragma once
/// @file daemon_impl.hpp
/// Private definition of the daemon's implementation struct, shared by the daemon_*.cpp units: reactor and IPC (daemon.cpp), job lifecycle and
/// scheduling (daemon_jobs.cpp), workflow execution (daemon_workflow.cpp) and governance (daemon_governance.cpp). Not part of the public API.

#include "sub0squad/work_findings.hpp"
#include "sub0squad/workflow_jobs.hpp"
#include "sub0squad/daemon.hpp"

#include "json_util.hpp"
#include "sub0squad/frame.hpp"
#include "sub0squad/job_store.hpp"
#include "sub0squad/footprint.hpp"
#include "sub0squad/host_guard.hpp"
#include "sub0squad/journal.hpp"
#include "sub0squad/ledger.hpp"
#include "sub0squad/triage.hpp"
#include "sub0squad/briefing.hpp"
#include "sub0squad/build_id.hpp"
#include "sub0squad/engine_health.hpp"
#include "sub0squad/orchestration_layer.hpp"
#include "sub0squad/overseer.hpp"
#include "sub0squad/recall.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/run_document.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0squad/progress.hpp"
#include "sub0squad/workflow.hpp"
#include "sub0squad/workflow_status.hpp"
#include "sub0platform/proc.hpp"
#include "sub0squad/status.hpp"
#include "sub0squad/supervisor.hpp"
#include "sub0platform/file.hpp"
#include "sub0platform/ipc.hpp"
#include "sub0platform/wait.hpp"
#include "sub0pipeline/sub0pipeline.hpp"
#include <cerrno>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <deque>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <thread>

namespace sub0squad {

namespace daemon_detail {

/// What a Waiter tag stands for: the kind in the top byte, the socket or the shim's process id below it.
enum Kind : std::uint64_t { kListen = 1, kClient, kShimExit, kStop, kServedExit };
constexpr std::uint64_t kTagValueMask = (std::uint64_t{1} << 56) - 1;
constexpr std::uint64_t tag(Kind k, std::int64_t value) { return (static_cast<std::uint64_t>(k) << 56) | (static_cast<std::uint64_t>(value) & kTagValueMask); }

inline void logf(const char* fmt, ...)
{
    std::va_list ap;
    va_start(ap, fmt);
    std::fputs("sub0squad: ", stderr);
    std::vfprintf(stderr, fmt, ap);
    std::fputc('\n', stderr);
    va_end(ap);
}

/// Hands a node something beside its card, on the record (run_artefacts.hpp); what could not be recorded is logged.
inline void handOver(const std::filesystem::path& workflowDir, const ArtefactKind& kind, const ArtefactPlace& place, const std::string& text)
{
    if (const auto done = writeArtefact(workflowDir, kind, place, text, "daemon"); !done) logf("workflow %s: %s", workflowDir.filename().c_str(), done.error().c_str());
}

inline std::map<std::string, std::string> currentSquadSwitches()
{
    std::map<std::string, std::string> out;
#ifdef _WIN32
    for (char** v = _environ; v && *v; ++v) {
#else
    for (char** v = environ; v && *v; ++v) {
#endif
        const std::string_view entry{*v};
        const auto eq = entry.find('=');
        if (eq != std::string_view::npos && entry.starts_with("SUB0SQUAD_"))
            out.emplace(std::string{entry.substr(0, eq)}, std::string{entry.substr(eq + 1)});
    }
    return out;
}

inline std::string errorReply(std::string_view message)
{
    json::Writer w;
    w.beginObject().kvBool("ok", false).kv("error", message).endObject();
    return w.take();
}

struct Request
{
    int version = 0;
    std::string cmd, id, specJson;
    std::string build;                 ///< the build id of the program that sent the request (submits only); "" when it did not say
    bool allowBuildMismatch = false;   ///< the sender knows its build differs from the daemon's and submits anyway
};

inline std::expected<Request, std::string> parseRequest(std::string_view text)
{
    Request r;
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string_view k = f.unescaped_key();
                auto v = f.value();
                if (k == "v") r.version = static_cast<int>(v.get_int64());
                else if (k == "cmd") r.cmd = json::toString(v);
                else if (k == "id") r.id = json::toString(v);
                else if (k == "spec") { std::string_view raw = v.raw_json(); r.specJson.assign(raw); }
                else if (k == "build") r.build = json::toString(v);
                else if (k == "allowBuildMismatch") r.allowBuildMismatch = v.get_bool();
            }
        });
    } catch (const simdjson::simdjson_error& e) {
        return std::unexpected(std::string{"malformed request: "} + e.what());
    }
    return r;
}

}  // namespace daemon_detail

using namespace daemon_detail;

struct Daemon::Impl
{
    struct Client
    {
        sub0platform::SocketStream stream;
        std::string owner;   ///< who connected ("uid:1000"), read when it was accepted
        FrameBuffer in;
        std::string out;
        std::set<std::string> waits;
        bool watchingWrite = false;   ///< the waiter reports when there is room to write (a reply is waiting in `out`)
    };
    struct Running
    {
        std::string id;
        int run = 1;
        sub0platform::ProcessId shimPid = 0;
        bool finalized = false;
        bool hasPipeline = false;
        int leaseIndex = -1;           ///< slot of the job's lease (0..cap-1), passed to the job as SUB0SQUAD_LEASE_INDEX; -1 = none or adopted
        std::string leaseResource;
        sub0pipeline::Completion done;
        std::jthread runner;
    };
    DaemonOptions opts;
    sub0platform::FileLock instanceLock;      ///< one daemon per state directory
    sub0platform::SocketListener listener;    ///< the control socket
    std::uint64_t exitWithStart = 0;      ///< the start stamp of opts.exitWith, so a reused process id is not taken for it
    bool exitWithPolled = false;          ///< the waiter could not watch opts.exitWith: the loop checks it once a second instead
    sub0platform::Waiter waiter;              ///< the reactor: the listener, the clients, the shims' exits, posts (wake) and stop requests
    Journal journal;
    JobStore store;
    WorkflowStore wfStore;
    EngineHealthStore engineHealth;
    // Entry membership is trusted configuration. Grants and launch tickets are never restored from the journal.
    std::map<std::string, OffMachineAuthorization> mockScopes;
    std::set<std::string> mockTickets;
    /// Register only synthetic workflows whose entire ladder uses the pinned local fixture.
    void registerMockScope(const WorkflowRecord& wf);
    /// Independently authorize an operator proposal and apply it on the reactor thread.
    [[nodiscard]] std::string mockControl(const Request& req);
    /// Arm one ordinary, separately authorised half-open trial after an owner has restored engine access.
    [[nodiscard]] std::string recheckEngine(const Request& req);
    /// Validate the reservation immediately before shim launch.
    /// Whether a hosted worker may start now: a CLI engine job, approved for this workflow by the owner (or inside the mock
    /// fixture), running the approved program, within the approved data class and call count.
    [[nodiscard]] bool hostedLaunchPermitted(const JobRecord& job) const;
    [[nodiscard]] std::string partsRefusal(const WorkflowRecord& wf) const;
    bool inAdvance = false;
    bool journalOk = true;
    bool stopping = false;
    std::map<sub0platform::NativeSocket, Client> clients;
    std::map<std::string, std::unique_ptr<Running>> running;
    std::map<sub0platform::ProcessId, std::string> shimToJob;   ///< the shims whose exit is watched (by the waiter, or by polling below)
    std::map<sub0platform::ProcessId, std::uint64_t> polledShims;   ///< shims the waiter could not watch (its limit, no pidfd): their start stamp, checked each second
    void checkPolledShims();
    void onServedExit();   ///< the process named by --exit-with ended: stop as on SIGTERM
    std::mutex postMutex;
    std::deque<std::move_only_function<void()>> posted;
    sub0pipeline::PriorityExecutor executor{{.threadCount = 2}};
    /// Set once the loop has ended: what is posted after that is never run, and is dropped at once.
    bool postsClosed = false;
    ~Impl()
    {
        // A queued post may hold a pipeline's Completion (a job that had not reached the loop when it was asked to stop). Nothing runs it now:
        // dropping it releases that pipeline, else its runner is joined below for ever, with the stop signals still blocked.
        {
            std::deque<std::move_only_function<void()>> dropped;
            const std::lock_guard lock(postMutex);
            postsClosed = true;
            dropped.swap(posted);
        }
        for (auto& [id, r] : running) { r->done.succeed(); }  // release any pipeline still waiting; the shims keep running
        running.clear();                                       // joins the runner threads; the clients' sockets close with the map
    }
    // ---- reactor plumbing ------------------------------------------------------------------------------------------
    void post(std::move_only_function<void()> fn);
    /// Watch a shim's exit; false when it is already gone. One the waiter refuses while it lives is polled instead (checkPolledShims).
    bool watchShim(const std::string& id, sub0platform::ProcessId shim);
    // ---- journal ---------------------------------------------------------------------------------------------------
    bool record(std::string_view type, const std::string& body);
    // ---- startup reconciliation ------------------------------------------------------------------------------------
    void reconcileAtStart();
    void adopt(const JobRecord& job);
    // ---- scheduling: one one-node Sub0Pipeline graph per job -------------------------------------------------------
    int activeCount() const;
    // ---- memory pressure: shed work before the kernel kills something that matters ---------------------------------------------------
    // Jobs and servers run with a high oom_score_adj (shim), so the kernel's last resort picks them before the owner's session; this is the
    // controlled first line: cancel the newest job when available memory falls below the reserve, servers only after every job, and admit nothing new.
    std::int64_t availableMiB() const;
    /// Sample the daemon's and every job's footprint, log new warnings and write `footprint.json` in the state directory.
    void sampleFootprint();
    bool underPressure() const { return room.threadsShort() || (opts.memShedMiB > 0 && availableMiB() < opts.memShedMiB + 512); }  // admission stops 512 MiB before shedding starts
    bool hasWorkToWatch() const;
    void shedIfPressured();
    std::map<std::string, int> lastSlot;  ///< "workflow/item" -> the lease slot its latest job took (slot affinity for the server-side prompt cache)
    std::map<std::string, std::string> shedNote;  ///< jobs cancelled by the memory guard: the reason recorded when they finish
    std::chrono::steady_clock::time_point lastMemCheck{};
    int watchMs = 5000;
    FootprintMonitor footprint;                                  ///< processes, threads and memory of the daemon and every job; warnings go to the log and `footprint.json`
    std::map<std::string, std::set<sub0platform::ProcessId>> jobSessions;   ///< the sessions each job's processes lead, kept after it ends until none of them is left alive
    HostRoom room;                                               ///< the host's room at the last sample
    std::chrono::steady_clock::time_point lastSample{};
    /// Reading every process costs more than an idle daemon may spend: often only while something is short or warned about.
    bool sampleDue() const
    {
        const bool watchful = !footprint.standing().empty() || (room.threadLimit > 0 && room.threadLimit - room.userThreads < room.threadLimit / 5) || (room.totalMiB > 0 && room.availableMiB < room.totalMiB / 5);
        return std::chrono::steady_clock::now() - lastSample >= std::chrono::seconds(watchful ? 5 : 30);
    }
    void scheduleQueued();
    void startRun(const JobRecord& job, int leaseIndex = -1);
    void onShimStart(const std::string& id, int run, sub0pipeline::Completion done);
    void onRunnerDone(const std::string& id) { running.erase(id); }
    void onShimExit(sub0platform::ProcessId shim);
    void finalizeWith(const std::string& id, JobState state, const std::string& exitJson, const std::string& note);
    // ---- workflows and the ledger ---------------------------------------------------------------------------------
    struct DaemonWorkflowStore
    {
        std::filesystem::path storeDir;
        std::unique_ptr<RunStoreWriter> orchWriter;
        std::uint64_t lastJournalSeq = 0;
        RunStoreFrontiers externalFrontiers;
        sub0canvas::Frontier lastInboxFrontier;
    };
    std::map<std::string, DaemonWorkflowStore> wfStores;
    std::map<std::string, std::unique_ptr<RunDocument>> wfDocs;
    [[nodiscard]] RunDocument* docForWorkflow(const std::string& wfId, const std::string& docPath, const std::optional<std::string>& seedIfMissing,
                                              std::string& errorOut);
    [[nodiscard]] std::string doDocCommand(std::string_view cmd, const Request& req);
    [[nodiscard]] std::string workflowIdForJournalRecord(std::string_view type, std::string_view body) const;
    void syncWorkflowProjection(const std::string& wfId, std::uint64_t seq = 0);
    void consumeWorkflowInbox(const std::string& wfId);
    void ledgerFor(const std::string& id);
    /// The `ledger-1` record of a job that has finished (tokens and cost from its progress metrics), not yet written anywhere.
    [[nodiscard]] LedgerRecord ledgerRecordOf(const JobRecord& job) const;
    /// A loop-core workflow's ledger in memory (loop-core.md 5.9): loaded from its store the first time it is asked for, with a record written for every finished job
    /// that has none. The vector stays where it is while the workflow runs; callers use it at once, never across a call that can add a record.
    [[nodiscard]] std::vector<LedgerRecord>& ledgerCache(const WorkflowRecord& wf);
    /// How the work of `wf` stands with its findings, told up to the journal's last record (work_findings.hpp); told again only when the journal has grown.
    [[nodiscard]] const WorkStanding& standingOf(const WorkflowRecord& wf);
    struct ToldWork { std::uint64_t upTo = 0; WorkStanding standing; };
    std::map<std::string, ToldWork> wfStandings;   ///< by workflow id; dropped when the workflow is no longer running
    std::map<std::string, std::vector<LedgerRecord>> wfLedgers;   ///< by workflow id; dropped when the workflow is no longer running
    void executeWorkflowAction(const std::string& wfId, const WorkflowAction& a);
    void advanceWorkflows();
    /// A workflow that ended (not one paused): its report and deliverables say how it ended (G1b).
    void stampFinished(const std::string& workflowId);
    std::string doWorkflowSubmit(const std::string& specJson);
    std::string doWorkflowPlan(const std::string& id, const std::string& planJson);
    // ---- requests: what nodes, the engine or the owner raise, and the owner's or architect's answers ------------------------------------
    // Guidance reaches the nodes in scope as the feedback of their next attempt; for a requirement or clarification the nodes that were already
    // accepted are voided too, so they redo their work under the new words (impact on dependents follows the scope the owner chose).
    void applyGuidance(const WorkflowRecord& wf, const std::vector<std::string>& scope, const std::string& text, bool voidAccepted, const std::string& source);
    // The first responder: analyse an escalation's evidence before the owner is asked. Guidance is answered at once (at most twice per item, so
    // a loop cannot form); a fatal fault or a real decision stays open for the owner, with the analysis attached so the question is already framed.
    void firstResponder(const std::string& wfId, const std::string& rid);
    // Record an answer and hand its text to the nodes in scope as guidance. Returns an error text, empty when it took.
    std::string answerRequest(const std::string& wfId, const std::string& rid, const std::string& answer, const std::string& resolution, const std::string& by);
    std::string raiseRequest(const std::string& wfId, RequestRecord r);
    std::string doRequestRaise(const std::string& wfId, const std::string& specJson);
    std::string doRequestAnswer(const std::string& wfId, const std::string& specJson);
    std::string doWorkflowCancel(const std::string& id);
    std::string doWorkflowPause(const std::string& id);
    std::string doWorkflowResume(const std::string& id, const std::string& specJson);
    /// The owner says go on: each engine of the workflow that is used up gets one trial again.
    void recheckExhausted(const WorkflowRecord& wf);
    /// `harness`: the daemon itself re-opens nodes of a running workflow (the enhancement stage), so the verb's state table does not apply and the guidance is the harness's.
    std::string doWorkflowRetry(const std::string& id, const std::string& specJson, bool harness = false);
    /// Take up what the enhancement stage wrote (enhance.hpp): when its job has succeeded and guidance is pending, re-open those nodes with it.
    void applyEnhancement(const std::string& id);
    void notifyWaiters(const std::string& id);
    // ---- requests --------------------------------------------------------------------------------------------------
    void send(Client& c, const std::string& payload);
    void flush(Client& c);
    std::string doCancel(const std::string& id);
    std::string doResume(const std::string& id);
    void handle(Client& c, const std::string& text);
    void closeClient(sub0platform::NativeSocket socket);
    void onClient(const sub0platform::WaitEvent& event);
    void onAccept();
    void drainPosts();
    int loop();
};

}  // namespace sub0squad
