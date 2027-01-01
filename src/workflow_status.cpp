#include "sub0squad/work_findings.hpp"
#include "sub0squad/workflow_status.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/paths.hpp"

#include "json_util.hpp"
#include "sub0squad/attempt_failure.hpp"
#include "sub0squad/harness_diagnostics.hpp"
#include "sub0squad/loop_engine.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/referee.hpp"
#include "sub0squad/workflow_jobs.hpp"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace sub0squad {

namespace {

/// A file's text, "" when it is missing or empty (the status readers below treat both as "no record").
std::string fileText(const std::filesystem::path& file)
{
    std::ifstream in(file, std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

/// What a fork attempt's `fork.json` says in numbers (GW26 item 2: the run reported no counts of sections): how many sections there were and how many were
/// committed, refused turns, concerns, why it stopped. "" when the attempt has no fork record (it was not a fork attempt, or has not written it yet).
std::string forkSummaryJson(const std::filesystem::path& attemptDir)
{
    const std::string text = fileText(attemptDir / "fork.json");
    if (text.empty()) return {};
    std::int64_t sections = 0, committed = 0, refused = 0, concerns = 0;
    std::string failure, finishes;
    bool passed = false;
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string_view k = f.unescaped_key();
                auto v = f.value();
                if (k == "passed") passed = v.get_bool();
                else if (k == "failure") failure = json::toString(v);
                else if (k == "skeletonFinishes") finishes = json::toString(v);
                else if (k == "refused") refused = v.get_int64();
                else if (k == "concerns") concerns = v.get_int64();
                else if (k == "sections") {
                    for (auto s : v.get_array()) {
                        ++sections;
                        for (auto sf : s.get_object()) {
                            const std::string_view sk = sf.unescaped_key();
                            if (sk == "committed" && sf.value().get_bool().value()) ++committed;
                        }
                    }
                }
            }
        });
    } catch (const simdjson::simdjson_error&) { return {}; }
    json::Writer w;
    w.beginObject().kv("sections", sections).kv("committed", committed).kv("refused", refused).kv("concerns", concerns).kv("failure", failure).kv("skeletonFinishes", finishes).kvBool("passed", passed).endObject();
    return w.take();
}

/// What an accepted item's `accepted.json` says about what checked it (GW26 item 8: no one could tell how much accepted work had no test behind it): the gate
/// kind, how many tests ran, and the tests set aside for it, on whichever pass. "" when the item has no such record.
std::string checkedByJson(const std::filesystem::path& workflowDir, const Plan* plan, const std::string& item)
{
    const std::string text = readArtefact(workflowDir, artefact::acceptance, {item});
    if (text.empty()) return {};
    std::string gate;
    std::int64_t tests = 0;
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string_view k = f.unescaped_key();
                auto v = f.value();
                if (k == "gate") gate = json::toString(v);
                else if (k == "tests") tests = v.get_int64();
            }
        });
    } catch (const simdjson::simdjson_error&) { return {}; }
    json::Writer w;
    w.beginObject().kv("gate", gate).kv("tests", tests);
    if (const auto gaps = plan ? openGaps(workflowDir, *plan, item) : std::vector<SetAside>{}; !gaps.empty()) {
        w.kv("gapCount", static_cast<std::int64_t>(gaps.size())).key("setAside").beginArray();
        for (const SetAside& gap : gaps) w.beginObject().kv("file", gap.file).kv("name", gap.name).kv("why", gap.why).endObject();
        w.endArray();
    }
    w.endObject();
    return w.take();
}

/// How many concerns the workers of an attempt raised (GW26 item 4: where a developer's concern goes was not visible): `concerns` in the attempt's `agent.json`
/// (session and canvas agents) or its `fork.json`. 0 when neither says.
std::int64_t concernsOf(const std::filesystem::path& attemptDir)
{
    for (const char* name : {"agent.json", "fork.json"}) {
        const std::string text = fileText(attemptDir / name);
        if (text.empty()) continue;
        std::int64_t n = 0;
        try {
            json::withObject(text, [&](simdjson::ondemand::object& obj) {
                for (auto f : obj) {
                    const std::string_view k = f.unescaped_key();
                    auto v = f.value();
                    if (k == "concerns") n = v.get_int64();
                }
            });
        } catch (const simdjson::simdjson_error&) { continue; }
        return n;
    }
    return 0;
}

/// Reports the stored circuit-breaker state and current eligibility of the workflow's engines.
void writeEngineHealth(json::Writer& w, const WorkflowSpec& spec, const EngineHealthStore& health, double now)
{
    std::set<std::string> seen;
    w.key("engineHealth").beginObject();
    for (const auto& raw : spec.engines) {
        const auto profile = EngineProfile::parse(raw);
        if (!profile || !seen.insert(profile->name).second) continue;
        const auto state = health.stateOf(profile->name).value_or(EngineHealthEntry{});
        w.key(profile->name).beginObject()
            .kv("status", toString(state.status))
            .kv("consecutiveFaults", state.consecutiveFaults)
            .kv("untilSec", state.untilSec)
            .kvBool("eligible", health.isEligible(profile->name, now))
            .key("lastFault");
        if (state.consecutiveFaults > 0) w.str(toString(state.lastFault));
        else w.null();
        w.kv("retryCount", state.retryCount).kv("incidentStartedAt", state.incidentStartedAt).kv("updatedAt", state.updatedAt).endObject();
    }
    w.endObject();
    if (health.skippedFaults() > 0) w.kv("engineHealthSkipped", health.skippedFaults());
}

/// The rung an active agent job runs on: the first rung from its attempt's own (`ladderRung`) upward, then downward, that names its engine, as
/// `resolveEngine` searched them.
const LadderRung* activeRung(const WorkflowRecord& wf, std::string_view role, const std::string& item, int attempt, std::string_view engineId)
{
    const auto* rungs = wf.spec.ladder ? wf.spec.ladder->rungsOf(role) : nullptr;
    if (!rungs || rungs->empty()) return nullptr;
    const std::size_t from = ladderRung(wf, role, item, attempt);
    const auto names = [engineId](const LadderRung& rung) { return std::ranges::find(rung.candidates, engineId) != rung.candidates.end(); };
    for (std::size_t i = from; i < rungs->size(); ++i) if (names((*rungs)[i])) return &(*rungs)[i];
    for (std::size_t i = from; i-- > 0;) if (names((*rungs)[i])) return &(*rungs)[i];
    return nullptr;
}

}  // namespace

/// The settings a run was given, one name and value each: its process, the levers each step's tool is passed (rounds, polish), the review of passing
/// work and the pass limits. Read by the portal's Settings table.
void writeSettings(json::Writer& w, const WorkflowSpec& spec)
{
    w.key("settings").beginArray();
    const auto row = [&](const std::string& name, const std::string& value) { w.beginObject().kv("name", name).kv("value", value).endObject(); };
    row("process", spec.processName() + "@" + std::to_string(spec.processVersion()));
    for (const RootStep& step : spec.process.root) {
        std::string levers;
        const std::vector<std::string>& args = step.job.args;
        for (std::size_t k = 0; k < args.size(); ++k) {
            if (!args[k].starts_with("--")) continue;
            const bool valued = k + 1 < args.size() && !args[k + 1].starts_with("--");
            if (valued && args[k + 1].starts_with("$")) continue;   // the run's own inputs, not a setting
            levers += (levers.empty() ? "" : ", ") + args[k].substr(2) + (valued ? "=" + args[k + 1] : std::string{});
        }
        if (!levers.empty()) row(step.name, levers);
    }
    row("review of passing work", spec.process.critique.reviewer);
    if (spec.harnessDiagnostics) row("harness diagnostics", "on");
    row("passes (leaf, branch, root)", std::to_string(spec.process.budget.leafPasses) + ", " + std::to_string(spec.process.budget.branchPasses) + ", " + std::to_string(spec.process.budget.rootPasses));
    // Which engines each role runs on: a route names one; a ladder's rungs are climbed in order (a role with none of its own takes the planner's, if it
    // completes chat, else the default ones).
    for (const auto& [role, engine] : spec.route) row("engine of " + role, engine);
    if (spec.ladder)
        for (const auto& [role, rungs] : spec.ladder->roles) {
            std::string climb;
            for (std::size_t i = 0; i < rungs.size(); ++i) {
                const LadderRung& rung = rungs[i];
                std::string names;
                for (const auto& candidate : rung.candidates) names += (names.empty() ? "" : ", ") + candidate;
                climb += (climb.empty() ? "" : " → ") + std::string{"L"} + std::to_string(rung.level) + (rung.name.empty() ? "" : " " + rung.name) + ": " + names +
                         (rung.requiresOffMachine ? " (off-machine)" : "") + (i + 1 < rungs.size() ? " ×" + std::to_string(rung.maxTaskAttempts) : "");
            }
            row("engines of " + role, climb);
        }
    w.endArray();
}

std::string workflowStatusJson(const WorkflowStore& workflows, const JobStore& jobs,
                               const std::string& onlyId, const char* source, const EngineHealthStore* engineHealth,
                               const OffMachineAuthorization* authorization,
                               const std::map<std::string, OffMachineAuthorization>* mockScopes,
                               bool compact, const std::vector<LedgerRecord>* cachedLedger)
{
    using namespace std::chrono;
    const double now = duration<double>(system_clock::now().time_since_epoch()).count();
    std::vector<LedgerRecord> diskLedger;
    if (!cachedLedger) {
        for (const auto& wf : workflows.workflows()) {   // each workflow's store holds its ledger (`bench` items); there is no ledger file
            if (!onlyId.empty() && wf.id != onlyId) continue;
            for (auto& r : readStoreLedger(std::filesystem::path{wf.spec.sandboxDir} / "store")) diskLedger.push_back(std::move(r));
        }
    }
    const auto& ledger = cachedLedger ? *cachedLedger : diskLedger;
    std::set<std::pair<std::string_view, int>> historicalVoids;
    for (const auto& job : jobs.jobs()) if (voidsTaskAttempt(job)) historicalVoids.emplace(job.id, job.run);
    json::Writer w;
    w.beginObject().kvBool("ok", true).kv("asOf", now).kv("source", source).key("workflows").beginArray();
    for (const auto& wf : workflows.workflows()) {
        if (!onlyId.empty() && wf.id != onlyId) continue;
        w.beginObject().kv("id", wf.id).kv("task", wf.spec.task).kv("taskText", wf.spec.taskText).kv("seed", "").kv("state", toString(wf.state)).kv("note", wf.note).kv("sandbox", wf.spec.sandboxDir)
            .kv("firstCause", firstCause(wf))
            .kv("process", wf.spec.processName() + "@" + std::to_string(wf.spec.processVersion())).kv("submittedAt", wf.submittedAt).kv("finishedAt", wf.finishedAt);
        w.key("engines").beginArray();
        for (const auto& e : wf.spec.engines) w.str(e);
        w.endArray();
        writeSettings(w, wf.spec);
        if (wf.spec.parts) w.kv("partsId", wf.spec.partsId);
        if (!wf.spec.partsProject.empty()) w.kv("partsProject", wf.spec.partsProject);
        if (!wf.spec.localPartsProject.empty()) w.kv("localPartsProject", wf.spec.localPartsProject);
        if (wf.spec.harnessDiagnostics) {   // the developer option (harness_diagnostics.hpp): how much was reported, and what more than one call reported
            const std::filesystem::path sandbox{wf.spec.sandboxDir};
            const auto groups = harnessReportGroups(sandbox);
            std::int64_t reports = 0;
            for (const auto& g : groups) reports += g.calls;
            w.key("harnessDiagnostics").beginObject().kv("reports", reports).kv("groups", static_cast<std::int64_t>(groups.size()))
                .kv("file", (sandbox / "harness-diagnostics.md").string()).key("recurring").beginArray();
            for (const auto& g : groups)
                if (g.calls > 1) w.beginObject().kv("category", g.category).kv("subject", g.subject).kv("calls", g.calls).kv("source", g.source).endObject();
            w.endArray().endObject();
        }
        if (engineHealth) writeEngineHealth(w, wf.spec, *engineHealth, now);
        w.key("requests").beginArray();
        for (const auto& r : wf.requests) {
            w.beginObject().kv("id", r.id).kv("kind", r.kind).kv("from", r.from).kv("title", r.title).kv("detail", r.detail).kv("attempt", r.attempt).kvBool("blocking", r.blocking)
                .kv("status", r.status).kv("triage", r.triage).kv("analysis", r.analysis).kv("answer", r.answer).kv("resolution", r.resolution).kv("answeredBy", r.answeredBy).kv("raisedAt", r.raisedAt).kv("answeredAt", r.answeredAt);
            w.key("scope").beginArray();
            for (const auto& x : r.scope) w.str(x);
            w.endArray().key("options").beginArray();
            for (const auto& x : r.options) w.str(x);
            // What choosing each option sends (`resolutionOf`), so that a page offers them as buttons without knowing the words; and whether one must be chosen.
            w.endArray().kvBool("needsResolution", needsResolution(r)).key("choices").beginArray();
            for (const auto& x : r.options) w.beginObject().kv("option", x).kv("resolution", resolutionOf(x)).endObject();
            w.endArray().endObject();
        }
        w.endArray();
        if (!compact) {
            w.key("reasons").beginArray();
            if (wf.plan) for (const auto& r : wf.plan->reasons) w.str(r);
            w.endArray();
        }
        int jobsTotal = 0, jobsActive = 0, reservedCalls = 0;
        std::map<std::string_view, std::pair<std::string_view, int>> activeAgentEngines;   // item: the engine and attempt of its active agent job
        constexpr std::string_view engineLeasePrefix = "engine:";
        for (const auto& j : jobs.jobs()) {
            if (j.spec.workflow != wf.id) continue;
            ++jobsTotal;
            if (j.spec.reservesOffMachineCall) ++reservedCalls;
            if (isTerminal(j.state)) continue;
            ++jobsActive;
            if (wf.spec.ladder && j.spec.role == "agent" && j.spec.leaseResource.starts_with(engineLeasePrefix))
                activeAgentEngines.insert_or_assign(j.spec.item, std::pair{std::string_view{j.spec.leaseResource}.substr(engineLeasePrefix.size()), j.spec.attempt});
        }
        if (authorization && !wf.spec.engines.empty()) {
            const bool mock = mockScopes && mockScopes->contains(wf.id);
            const auto scope = (mock ? mockScopes->at(wf.id) : *authorization).forWorkflow(wf.id);
            if (mock && !wf.cancelRequested && (wf.state == WorkflowState::running || wf.state == WorkflowState::awaitingPlan))
                w.kvBool("ownerControls", true);
            w.key("offMachineBudget").beginObject().kv("policy", toString(scope.policy))
                .kv("maxCalls", scope.maxCalls).kv("reservedCalls", reservedCalls).endObject();
        }
        w.kv("jobs", jobsTotal).kv("jobsActive", jobsActive);
        w.key("stages").beginArray();   // the process's stages as derived now: which is active, and the condition a waiting one waits on
        for (const auto& st : stageStatuses(wf, jobs)) w.beginObject().kv("name", st.name).kv("kind", st.kind).kv("state", st.state).kv("waitingOn", st.waitingOn).endObject();
        w.endArray();
        w.key("items").beginArray();
        for (const auto& it : itemStatuses(wf, jobs)) {
            const WorkItem* pi = wf.plan ? wf.plan->find(it.id) : nullptr;
            double tin = 0, tout = 0, dur = 0;
            std::string engine;
            if (!compact) for (const auto& r : ledger) if (r.workflow == wf.id && r.item == it.id) { tin += r.tokensIn; tout += r.tokensOut; dur += r.durationSec; if (!r.engine.empty()) engine = r.engine; }
            const auto dot = it.id.rfind('.');
            w.beginObject().kv("id", it.id).kv("title", it.title).kv("status", it.status).kv("attempts", it.taskAttempts).kv("rawAttempt", it.attempts).kv("voidedAttempts", it.voidedAttempts).kv("tier", it.tier)
                .kv("builtBy", it.status != "accepted" ? std::string{} : it.tier == "frontier-stub" ? std::string{"stub"} : pi && workOf(*pi) == Work::compose ? std::string{"parts"} : wf.spec.agent == "mock" ? std::string{"mock"} : std::string{"model"})
                .kv("work", pi ? std::string{toString(workOf(*pi))} : std::string{}).kv("parent", dot == std::string::npos ? std::string{} : it.id.substr(0, dot))
                .kv("tokensIn", tin).kv("tokensOut", tout).kv("durationSec", dur).kv("engine", engine);
            if (pi && !pi->parts.empty()) w.kvRaw("parts", partUsesJson(pi->parts));
            w.key("activeLadderRung");
            const auto active = activeAgentEngines.find(it.id);
            const LadderRung* rung = active != activeAgentEngines.end() && pi
                ? activeRung(wf, workRoute(wf, *pi), it.id, active->second.second, active->second.first) : nullptr;
            if (rung) w.beginObject().kv("level", rung->level).kv("name", rung->name).kv("engineId", active->second.first).endObject();
            else w.null();
            if (compact) {
                if (it.status == "accepted")
                    if (const std::string by = checkedByJson(wf.spec.sandboxDir, wf.plan ? &*wf.plan : nullptr, it.id); !by.empty()) w.key("checkedBy").raw(by);
                w.endObject();
                continue;
            }
            // Mends the harness applied to this item (mends.hpp): `mends` as they were decided; `healed` once the item is accepted after them.
            w.key("mends").beginArray();
            for (const auto& d : wf.decisions) if (d.item == it.id && d.action == "mend") w.str(d.tier);
            // Why the latest attempt failed (catalogue row 72): the record its agent, its gate or the daemon left in the attempt's directory.
            // It is the latest attempt that HAS a record: while attempt N+1 runs, what an observer wants is why attempt N failed.
            std::string why;
            int whyAttempt = 0;
            if (it.status != "accepted")
                for (int n = it.attempts; n >= 1 && why.empty(); --n) { why = attemptFailureJson(WorkflowLayout{std::filesystem::path{wf.spec.sandboxDir}}.passDir(it.id, n)); whyAttempt = n; }
            if (!why.empty()) w.endArray().kv("lastFailureAttempt", whyAttempt).kvRaw("lastFailure", why).key("healed").beginArray();
            else w.endArray().key("healed").beginArray();
            if (it.status == "accepted") for (const auto& d : wf.decisions) if (d.item == it.id && d.action == "mend") w.str(d.tier);
            w.endArray();
            if (it.attempts >= 1)
                if (const std::string fork = forkSummaryJson(WorkflowLayout{std::filesystem::path{wf.spec.sandboxDir}}.passDir(it.id, it.attempts)); !fork.empty()) w.key("fork").raw(fork);
            if (it.attempts >= 1) {   // every pass's: a concern of an earlier pass is not answered by the item's acceptance (calc-haiku-3)
                std::int64_t concerns = 0;
                for (int n = 1; n <= it.attempts; ++n) concerns += concernsOf(WorkflowLayout{std::filesystem::path{wf.spec.sandboxDir}}.passDir(it.id, n));
                w.kv("concerns", concerns);
            }
            if (it.status == "accepted")
                if (const std::string by = checkedByJson(wf.spec.sandboxDir, wf.plan ? &*wf.plan : nullptr, it.id); !by.empty()) w.key("checkedBy").raw(by);
            w.key("deps").beginArray();
            if (pi) for (const auto& d : pi->deps) w.str(d);
            w.endArray().endObject();
        }
        w.endArray();
        {   // the node tree of the loop (docs/architecture/loop-core.md 4): the root first, then every plan item with its pass, stage, revision, staleness and deficiencies
            WorkflowSettings spend;
            std::vector<LedgerRecord> own;
            for (const auto& r : ledger) if (r.workflow == wf.id) own.push_back(r);
            spend.ledger = own;
            w.key("nodes").beginArray();
            for (const auto& n : nodeStatuses(wf, jobs, spend)) {
                w.beginObject().kv("id", n.id).kv("parent", n.parent).kv("work", n.work).kv("stage", n.stage).kv("state", n.state).kv("outcome", n.outcome).kv("waitingOn", n.waitingOn)
                    .kv("pass", n.pass).kv("rawPass", n.rawPass ? n.rawPass : n.pass).kv("voidedAttempts", n.voidedAttempts).kv("passBudget", n.passBudget).kv("rev", n.contractRev).kvBool("stale", n.stale)
                    .kv("tokens", n.tokens).kv("costUnits", n.costUnits).kv("wallSeconds", n.wallSeconds).key("deficiencies").beginArray();
                for (const auto& d : n.deficiencies) w.str(d);
                w.endArray().endObject();
            }
            w.endArray();
        }
        if (!compact) {
            w.key("decisions").beginArray();
            for (const auto& d : wf.decisions) w.raw(d.json);
            w.endArray();
        }
        double tokensIn = 0, tokensOut = 0;
        for (const auto& record : ledger) if (record.workflow == wf.id) { tokensIn += record.tokensIn; tokensOut += record.tokensOut; }
        w.kv("tokensIn", tokensIn).kv("tokensOut", tokensOut);
        const LedgerSummary s = summarise(ledger, wf.id, historicalVoids);
        w.key("ledger").beginObject().key("byTier").beginObject();
        for (const auto& [tier, t] : s.byTier)
            w.key(tier).beginObject().kv("attempts", t.attempts).kv("voidedAttempts", t.voidedAttempts).kv("tokensIn", t.tokensIn).kv("tokensOut", t.tokensOut).kv("costUnits", t.costUnits).kv("durationSec", t.durationSec).endObject();
        w.endObject().key("byEngine").beginObject();
        for (const auto& [name, e] : s.byEngine)
            w.key(name).beginObject().kv("attempts", e.attempts).kv("voidedAttempts", e.voidedAttempts).kv("tokensIn", e.tokensIn).kv("tokensOut", e.tokensOut)
                .kv("tokensCached", e.tokensCached).kv("tokensCacheWrite", e.tokensCacheWrite).kv("costUsd", e.costUsd).kv("calls", e.calls).kv("cutOff", e.cutOff)
                .kv("refused", e.refused).kv("decodeTps", e.decodeSamples ? e.decodeTpsSum / e.decodeSamples : 0.0).kvBool("offMachine", e.offMachine).endObject();
        w.endObject().kv("frontierTokenShare", s.frontierTokenShare).kv("workRatio", s.workRatio).kv("totalTokens", s.totalTokens)
            .kv("acceptedWorkTokens", s.acceptedWorkTokens).kv("reworkTokens", s.reworkTokens).kv("promptOverheadTokens", s.promptOverheadTokens)
            .kv("harnessBytes", s.harnessBytes).kvBool("stub", true).endObject();
        w.endObject();
    }
    w.endArray().endObject();
    return w.take();
}

namespace {
constexpr std::string_view kStatusOpen = "<!-- finish-status -->", kStatusClose = "<!-- /finish-status -->";
constexpr std::string_view kOutcomeMark = "NOT DELIVERED: ", kOutcomeEnd = " \xE2\x80\x96 ";   // the end of a stamp is U+2016, which a note never carries (it is replaced)

std::string jsonEscaped(const std::string& s)
{
    std::string out;
    for (const unsigned char c : s) {
        if (c == '"' || c == '\\') { out += '\\'; out += static_cast<char>(c); }
        else if (c == '\n') out += "\\n";
        else if (c < 0x20) out += ' ';
        else out += static_cast<char>(c);
    }
    return out;
}
/// Written beside and renamed over the file: a reader never sees half a report, and a failed write leaves the old one.
void writeAtomic(const std::filesystem::path& p, const std::string& text)
{
    const std::filesystem::path tmp = p.string() + ".tmp";
    { std::ofstream out(tmp, std::ios::binary | std::ios::trunc); out << text; if (!out) return; }
    std::error_code ec;
    std::filesystem::rename(tmp, p, ec);
    if (ec) std::filesystem::remove(tmp, ec);
}
std::string slurp(const std::filesystem::path& p) { std::ifstream in(p, std::ios::binary); std::ostringstream o; o << in.rdbuf(); return o.str(); }
}  // namespace

std::vector<std::string> failingChecks(const std::string& validationReport)
{
    std::vector<std::string> out;
    std::istringstream in{validationReport};
    std::string heading;
    bool fenced = false;
    for (std::string line; std::getline(in, line);) {
        const auto first = line.find_first_not_of(" \t");
        if (first == std::string::npos) continue;
        if (line.compare(first, 3, "```") == 0) { fenced = !fenced; continue; }
        if (fenced) continue;   // raw runner, drive and summary output: its '#' and FAIL lines are not the report's
        if (line[first] == '#') {
            const auto text = line.find_first_not_of("# \t", first);
            if (text != std::string::npos) heading = line.substr(text);
            continue;
        }
        // The validator's own verdicts: `- **FAIL**` and `- **UNRESOLVED** ...`. (`Initial run: FAIL` is a round that was later repaired; it is not an outcome.)
        if (line.find("**FAIL**") == std::string::npos && line.find("**UNRESOLVED**") == std::string::npos) continue;
        out.push_back((heading.empty() ? std::string{} : heading + ": ") + line.substr(line.find_first_not_of(" -\t")));
    }
    return out;
}

std::string finishStatusBlock(const FinishFacts& f)
{
    std::string b{kStatusOpen};
    b += "\n> **Workflow " + f.id + " finished: " + f.state + "**" + (f.note.empty() ? std::string{} : " — " + f.note) + "\n>\n";
    b += "> Items: " + std::to_string(f.accepted) + " accepted of " + std::to_string(f.items) + (f.failedItems ? ", " + std::to_string(f.failedItems) + " failed" : std::string{}) +
         ". Open blocking requests: " + std::to_string(f.openBlocking) + ".";
    if (!f.failedChecks.empty()) {
        b += " Failing checks in `validation-report.md`: " + std::to_string(f.failedChecks.size()) + ".\n";
        for (const auto& c : f.failedChecks) b += ">   - " + c + "\n";
    } else b += "\n";
    if (f.takenBack) b += ">\n> An enhancement was taken back: what is delivered is the version validated before it (see `Enhancement taken back` below).\n";
    if (f.state != "succeeded" && f.hasBody)
        b += ">\n> The sections below were written when the build integrated, before this outcome: they describe what was built, not that it works.\n";
    b += kStatusClose;
    b += "\n\n";
    return b;
}

std::string withFinishStatus(const std::string& report, const std::string& block)
{
    std::string rest = report;
    if (const auto at = rest.find(kStatusOpen); at != std::string::npos)
        if (const auto end = rest.find(kStatusClose, at); end != std::string::npos) {
            std::size_t stop = end + kStatusClose.size();
            for (int k = 0; k < 2 && stop < rest.size() && rest[stop] == '\n'; ++k) ++stop;   // the blank line the block added, no more: the body stays as written
            rest.erase(at, stop - at);
        }
    return block + rest;
}

std::string deliverablesWithOutcome(const std::string& json, const FinishFacts& f)
{
    const std::string key = "\"summary\":\"";
    const auto at = json.find(key);
    if (at == std::string::npos) return json;
    const std::size_t from = at + key.size();
    std::size_t end = from;
    while (end < json.size() && json[end] != '"') end += json[end] == '\\' ? 2 : 1;
    if (end >= json.size()) return json;   // not a summary this function wrote: left as it is
    std::string summary = json.substr(from, end - from);
    const std::string mark = jsonEscaped(std::string{kOutcomeMark});
    if (summary.starts_with(mark)) {   // an earlier stamp: its own text ends at the first " | "
        const auto bar = summary.find(kOutcomeEnd);
        summary = bar == std::string::npos ? std::string{} : summary.substr(bar + kOutcomeEnd.size());
    }
    if (f.state != "succeeded") {
        std::string note = jsonEscaped(f.note);   // escaped first: a control character beside the separator must not turn into one
        for (auto at = note.find(kOutcomeEnd); at != std::string::npos; at = note.find(kOutcomeEnd, at)) note.replace(at, kOutcomeEnd.size(), " / ");
        summary = mark + "workflow " + f.state + (note.empty() ? std::string{} : " (" + note + ")") + std::string{kOutcomeEnd} + summary;
    }
    return json.substr(0, from) + summary + json.substr(end);
}

void stampFinishStatus(const WorkflowRecord& wf, const JobStore& jobs)
{
    const std::filesystem::path dir = wf.spec.sandboxDir;
    std::error_code ec;
    if (dir.empty() || !std::filesystem::is_directory(dir, ec)) return;
    FinishFacts f;
    f.id = wf.id; f.state = toString(wf.state); f.note = wf.note;
    for (const auto& is : itemStatuses(wf, jobs)) { ++f.items; if (is.status == "accepted") ++f.accepted; else if (is.status == "failed") ++f.failedItems; }
    for (const auto& r : wf.requests) if (r.blocking && r.status == "open") ++f.openBlocking;
    const std::string validation = readArtefact(dir, artefact::validationReport, {});
    f.failedChecks = failingChecks(validation);
    f.takenBack = validation.contains("\n## Enhancement taken back\n");
    const std::string body = slurp(dir / "report.md");
    if (body.empty() && std::filesystem::exists(dir / "report.md", ec) && std::filesystem::file_size(dir / "report.md", ec) > 0) return;   // unreadable: never replace a report we could not read
    f.hasBody = !body.empty();
    const std::string stamped = withFinishStatus(body, finishStatusBlock(f));   // read BEFORE anything is opened for writing (opening truncates)
    writeAtomic(dir / "report.md", stamped);
    if (std::filesystem::exists(dir / "deliverables.json", ec)) {
        const std::string current = slurp(dir / "deliverables.json");
        const std::string next = deliverablesWithOutcome(current, f);
        if (next != current) writeAtomic(dir / "deliverables.json", next);
    }
}

void clearFinishStatus(const WorkflowRecord& wf)
{
    const std::filesystem::path dir = wf.spec.sandboxDir;
    std::error_code ec;
    if (dir.empty() || !std::filesystem::is_directory(dir, ec)) return;
    if (std::filesystem::exists(dir / "report.md", ec)) {
        const std::string body = slurp(dir / "report.md");
        const std::string cleared = withFinishStatus(body, "");
        if (cleared != body) { if (cleared.empty()) std::filesystem::remove(dir / "report.md", ec); else writeAtomic(dir / "report.md", cleared); }
    }
    if (std::filesystem::exists(dir / "deliverables.json", ec)) {
        FinishFacts f; f.state = "succeeded";
        const std::string current = slurp(dir / "deliverables.json"), next = deliverablesWithOutcome(current, f);
        if (next != current) writeAtomic(dir / "deliverables.json", next);
    }
}

}  // namespace sub0squad
