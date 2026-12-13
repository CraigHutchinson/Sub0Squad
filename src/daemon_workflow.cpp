/// @file daemon_workflow.cpp
/// Daemon: executing workflow actions, advancing workflows, submitting, planning and cancelling them.

#include "daemon_impl.hpp"
#include "sub0squad/engine.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0platform/file.hpp"

namespace sub0squad {

void Daemon::Impl::executeWorkflowAction(const std::string& wfId, const WorkflowAction& a)
{
    switch (a.kind) {
        case WorkflowAction::Kind::startJob: {
            const std::string id = store.nextId();
            record("jobSubmitted", journalbody::submitted(id, a.job));
            logf("workflow %s: queued %s job %s (item '%s', attempt %d, tier %s)", wfId.c_str(), a.job.role.c_str(), id.c_str(), a.job.item.c_str(), static_cast<int>(a.job.attempt), a.job.tier.c_str());
            break;
        }
        case WorkflowAction::Kind::recordDecision:
            record("workflowDecision", wfbody::decision(wfId, a.item, a.attempt, a.decisionAction, a.decisionTier, a.decisionJson));
            logf("workflow %s: decision for '%s' attempt %d: %s %s", wfId.c_str(), a.item.c_str(), a.attempt, a.decisionAction.c_str(), a.decisionTier.c_str());
            break;
        case WorkflowAction::Kind::cancelJob: (void)doCancel(a.jobId); break;
        case WorkflowAction::Kind::loadPlan: {
            const WorkflowRecord* wf = wfStore.find(wfId);
            if (!wf) break;
            std::ifstream in(std::filesystem::path{wf->spec.sandboxDir} / "plan.json");
            std::stringstream ss;
            ss << in.rdbuf();
            auto plan = Plan::fromJson(ss.str());
            if (plan) {
                record("workflowPlanned", wfbody::planned(wfId, *plan));
                logf("workflow %s: plan accepted, %zu item(s)", wfId.c_str(), plan->items.size());
            } else {
                record("workflowFinished", wfbody::finished(wfId, WorkflowState::failed, "plan rejected: " + plan.error()));
                logf("workflow %s: plan rejected: %s", wfId.c_str(), plan.error().c_str());
            }
            break;
        }
        case WorkflowAction::Kind::settleBrief: {
            // The planning stage (clarify.hpp): the questions its job wrote are asked once, as one blocking clarification; the brief is recorded when
            // nothing is open (any more), and what the owner answered is remembered in the project's record.
            const WorkflowRecord* wf = wfStore.find(wfId);
            if (!wf) break;
            const std::filesystem::path sandbox{wf->spec.sandboxDir};
            std::ifstream in(sandbox / "questions.json");
            std::stringstream ss;
            ss << in.rdbuf();
            const auto questions = ClarifyPlan::fromJson(ss.str());
            BriefStep step;
            if (!questions) { step.kind = BriefStep::Kind::error; step.error = questions.error(); }
            else step = nextBriefStep(*wf, *questions);
            if (step.kind == BriefStep::Kind::ask) (void)raiseRequest(wfId, step.request);
            else if (step.kind == BriefStep::Kind::brief) {
                (void)sub0platform::writeFile(sandbox / "brief.json", step.brief.toJson() + "\n");
                if (const auto keep = step.brief.toRemember(); !keep.empty()) {
                    std::ifstream had(opts.paths.projectAnswersFile());
                    std::stringstream hs;
                    hs << had.rdbuf();
                    auto answers = parseProjectAnswers(hs.str());
                    for (const auto& [k, v] : keep) answers[k] = v;
                    (void)sub0platform::writeFile(opts.paths.projectAnswersFile(), projectAnswersJson(answers) + "\n");
                }
                record("workflowBriefed", wfbody::briefed(wfId, step.brief.task, step.brief.executor, step.brief.toJson()));
                logf("workflow %s: brief recorded: task '%s', executor '%s'", wfId.c_str(), step.brief.task.c_str(), step.brief.executor.c_str());
            } else if (step.kind == BriefStep::Kind::error) {
                record("workflowFinished", wfbody::finished(wfId, WorkflowState::failed, "the planning questions could not be settled: " + step.error));
                logf("workflow %s: brief rejected: %s", wfId.c_str(), step.error.c_str());
            }
            break;
        }
        case WorkflowAction::Kind::amendPlan: {
            const WorkflowRecord* wf = wfStore.find(wfId);
            if (!wf || !wf->plan) break;
            const std::filesystem::path sandbox{wf->spec.sandboxDir};
            const std::filesystem::path frag = sandbox / "items" / a.item / ("attempt-" + std::to_string(a.attempt)) / "fragment.json";
            std::ifstream in(frag);
            std::stringstream ss;
            ss << in.rdbuf();
            std::string reason;
            auto fragment = Plan::fromJson(ss.str());
            if (!fragment) reason = "fragment invalid: " + fragment.error();
            else if (auto merged = Plan::amended(*wf->plan, a.item, *fragment)) {
                (void)sub0platform::writeFile(sandbox / "plan.json", merged->toJson());
                const std::size_t before = wf->plan->items.size();
                record("workflowPlanAmended", wfbody::planAmended(wfId, a.item, *merged));
                logf("workflow %s: item '%s' divided into %zu items", wfId.c_str(), a.item.c_str(), merged->items.size() - before + 1);
                break;
            } else reason = merged.error();
            record("workflowAmendRejected", wfbody::amendRejected(wfId, a.item, a.attempt, reason));
            logf("workflow %s: division of '%s' rejected: %s", wfId.c_str(), a.item.c_str(), reason.c_str());
            break;
        }
        case WorkflowAction::Kind::writeDispute: {
            const WorkflowRecord* wf = wfStore.find(wfId);
            if (!wf) break;
            const std::filesystem::path sandbox{wf->spec.sandboxDir};
            // The failures to quote: the latest attempt whose gate ran the tests and saw some fail. The attempt that triggered the dispute may have failed
            // in its agent (no gate ran) or before the tests (a compile error): quoting it would hand the tester an empty or irrelevant list.
            std::string failures;
            int from = 0;
            for (int n = static_cast<int>(a.attempt); n >= 1 && failures.empty(); --n) {
                std::string gate = sub0platform::readFileText(sandbox / "items" / a.fromItem / ("attempt-" + std::to_string(n)) / "gate.txt");
                if (gate.find(" tests failed") != std::string::npos) { failures = std::move(gate); from = n; }
            }
            const std::string quoted = failures.empty() ? std::string{"(no attempt of '" + a.fromItem + "' reached the tests: there are no failing tests to quote)\n"}
                                                        : "From attempt " + std::to_string(from) + ":\n" + failures;
            const std::filesystem::path disputePath = sandbox / "items" / a.item / "dispute.txt";
            archiveExistingFile(disputePath, "dispute-prev-");
            (void)sub0platform::writeFile(disputePath,
                                      "Item '" + a.fromItem + "' is graded by your tests and failed them even after several attempts. Some of your tests may contradict the contract. Failures reported:\n" +
                                          quoted + "Check each failing test against the contract and fix the tests that are wrong; keep the ones that are right.\n");
            break;
        }
        case WorkflowAction::Kind::raiseRequest: raiseRequest(wfId, a.request); break;
        case WorkflowAction::Kind::answerRequest:
            if (const std::string err = answerRequest(wfId, a.request.id, a.request.answer, "", "planner"); !err.empty())
                logf("workflow %s: the planner's answer to %s was not recorded: %s", wfId.c_str(), a.request.id.c_str(), err.c_str());
            break;
        case WorkflowAction::Kind::setStrategy: {
            // what the manager decided for this item, read by its next attempt: reasoning on and a bigger budget; the engine switch is made when the job is built
            const WorkflowRecord* wf = wfStore.find(wfId);
            if (!wf) break;
            bool think = a.note == "think", engine = a.note == "engine";
            for (const auto& dd : wf->decisions) if (dd.item == a.item && dd.action == "strategy") { think = think || dd.tier == "think"; engine = engine || dd.tier == "engine"; }
            const std::filesystem::path f = std::filesystem::path{wf->spec.sandboxDir} / "items" / a.item / "strategy.json";
            (void)sub0platform::writeFile(f, std::string{"{\"think\":"} + (think || engine ? "true" : "false") + ",\"engine\":" + (engine ? "true" : "false") + ",\"latest\":\"" + a.note + "\"}\n");
            logf("workflow %s: manager strategy '%s' for '%s'", wfId.c_str(), a.note.c_str(), a.item.c_str());
            break;
        }
        case WorkflowAction::Kind::sendDown: {
            // Pick the part the failed integration points at (a part whose file names appear in the failure; otherwise the most complex one),
            // give it the failure as its feedback, and void its acceptance so it is redone and the coordinator integrates again.
            const WorkflowRecord* wf = wfStore.find(wfId);
            if (!wf || !wf->plan) break;
            const std::filesystem::path sandbox{wf->spec.sandboxDir};
            std::ifstream in(sandbox / "items" / a.item / ("attempt-" + std::to_string(a.attempt)) / "gate.txt");
            std::stringstream ss;
            ss << in.rdbuf();
            const std::string failure = ss.str();
            const WorkItem* coordinatorItem = wf->plan->find(a.item);
            const WorkItem* pick = nullptr;
            int bestScore = -1;
            for (const auto& d : coordinatorItem ? coordinatorItem->deps : std::vector<std::string>{}) {
                for (const auto& it : wf->plan->items) {   // the part and every part below it (a part may itself have been divided)
                    if (it.persona != "developer" || (it.id != d && it.id.rfind(d + ".", 0) != 0)) continue;
                    int score = 0;
                    for (const auto& f : it.files) {
                        if (failure.find(f) != std::string::npos) score += 10;
                        const auto slash = f.rfind('/');
                        if (failure.find(slash == std::string::npos ? f : f.substr(slash + 1)) != std::string::npos) score += 5;
                    }
                    score = score * 10 + it.complexity;
                    if (score > bestScore) { bestScore = score; pick = &it; }
                }
            }
            if (!pick) break;
            int childAttempt = 1;
            for (const auto& j : store.jobs()) if (j.spec.workflow == wfId && j.spec.item == pick->id) childAttempt = std::max<int>(childAttempt, static_cast<int>(j.spec.attempt));
            const std::filesystem::path disputePath = sandbox / "items" / pick->id / "dispute.txt";
            archiveExistingFile(disputePath, "dispute-prev-");
            (void)sub0platform::writeFile(disputePath,
                                      "Your part of '" + a.item + "' passed its own tests, but the integration of '" + a.item + "' (its tests over all the parts together) failed. Failures reported:\n" +
                                          failure + "Fix your part so the combined result passes; keep what already works.\n");
            json::Writer w;
            w.beginObject().kv("action", "disputed").key("reasons").beginArray().str("integration of '" + a.item + "' failed and points at '" + pick->id + "': it is redone").endArray()
                .key("inputs").beginObject().kv("item", pick->id).kv("attempt", childAttempt).kv("from", a.item).endObject().endObject();
            record("workflowDecision", wfbody::decision(wfId, pick->id, childAttempt, "disputed", "local", w.take()));
            logf("workflow %s: integration of '%s' failed: sent down to '%s' (attempt %d redone)", wfId.c_str(), a.item.c_str(), pick->id.c_str(), childAttempt + 1);
            break;
        }
        case WorkflowAction::Kind::finish:
            record("workflowFinished", wfbody::finished(wfId, a.finalState, a.note));
            logf("workflow %s finished: %s (%s)", wfId.c_str(), toString(a.finalState), a.note.c_str());
            break;
    }
}

void Daemon::Impl::advanceWorkflows()
{
    if (inAdvance || stopping) return;
    inAdvance = true;
    WorkflowSettings settings;
    settings.exe = opts.exe.string();
    settings.frontier = opts.frontier;
    for (int round = 0; round < 16; ++round) {
        bool acted = false;
        std::vector<std::string> ids;
        for (const auto& wf : wfStore.workflows()) if (wf.state == WorkflowState::running) ids.push_back(wf.id);
        for (const auto& id : ids) {
            const WorkflowRecord* wf = wfStore.find(id);
            if (!wf || wf->state != WorkflowState::running) continue;
            const auto actions = advance(*wf, store, settings, policy);  // copies what it needs: the store is mutated below
            for (const auto& a : actions) { executeWorkflowAction(id, a); acted = true; }
        }
        if (!acted) break;
    }
    inAdvance = false;
    scheduleQueued();
}

std::string Daemon::Impl::doWorkflowSubmit(const std::string& specJson)
{
    if (!journalOk) return errorReply("journal is failing: not accepting new work");
    auto spec = WorkflowSpec::fromJson(specJson);
    if (!spec) return errorReply(spec.error());
    const std::string id = wfStore.nextId();
    if (spec->sandboxDir.empty()) spec->sandboxDir = std::filesystem::absolute(opts.paths.workflowsDir() / id).string();
    std::error_code ec;
    std::filesystem::create_directories(spec->sandboxDir, ec);
    if (ec) return errorReply("cannot create the sandbox " + spec->sandboxDir + ": " + ec.message());
    if (!spec->mends.empty()) (void)sub0platform::writeFile(std::filesystem::path{spec->sandboxDir} / "mends.json", spec->mends + "\n");   // the gate reads the workflow's own mends from its sandbox
    if (storeEnabled()) {
        // Traceability T8-rest: full engine identity, resolved defaults, and switches in `<sandbox>/store/manifest.json`.
        using namespace std::chrono;
        const auto nowMs = duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
        json::Writer mw;
        mw.beginObject().kv("schema", "run-manifest-1").kv("workflow", id).kv("build", buildId())
            .kv("createdAtMs", static_cast<std::int64_t>(nowMs)).kv("task", spec->task)
            .kv("agent", spec->agent).kv("executor", spec->executor).kv("process", spec->process.name)
            .kv("frontier", opts.frontier == FrontierMode::off ? "off" : "stub")
            .key("switches").beginObject();
        for (const auto& [k, val] : currentSquadSwitches()) mw.kv(k, val);
        mw.endObject().key("engines").beginArray();
        for (const auto& rawEngine : spec->engines) {
            mw.beginObject().kv("raw", rawEngine);
            if (const auto ep = EngineProfile::parse(rawEngine)) {
                mw.kv("name", ep->name).kv("kind", ep->kind).kv("endpoint", ep->endpoint).kv("model", ep->model)
                    .kv("contextTokens", ep->contextTokens).kv("maxConcurrent", ep->maxConcurrent)
                    .kvBool("thinking", ep->thinking)
                    .kv("effectiveTemperature", ep->effectiveTemperature())
                    .kv("effectiveTopP", ep->effectiveTopP())
                    .kv("effectiveTopK", ep->effectiveTopK())
                    .kv("minP", ep->minP).kv("presencePenalty", ep->presencePenalty)
                    .kv("seed", static_cast<std::int64_t>(ep->seed))
                    .kvBool("cachePrompt", ep->cachePrompt)
                    .kv("replyTokens", ep->replyTokens).kv("reasoningBudget", ep->reasoningBudget)
                    .kv("reasoningEffort", ep->reasoningEffort)
                    .kvBool("offMachine", ep->leavesMachine());
            }
            mw.endObject();
        }
        mw.endArray().key("route").beginObject();
        for (const auto& [persona, eng] : spec->route) mw.kv(persona, eng);
        mw.endObject();
        if (!spec->fallbackEngine.empty()) mw.kv("fallbackEngine", spec->fallbackEngine);
        mw.endObject();
        const std::filesystem::path storeDir = std::filesystem::path{spec->sandboxDir} / "store";
        std::filesystem::create_directories(storeDir, ec);
        (void)sub0platform::writeFileAtomic(storeDir / "manifest.json", mw.take() + "\n");
    }
    // A process with a planning stage: what is known about the request, for its `plan-questions` job (the facts are data in the sandbox, so the job
    // is a pure function of a file; the project's remembered answers are among them).
    if (std::any_of(spec->process.stages.begin(), spec->process.stages.end(), [](const Stage& s) { return s.kind == StageKind::job && s.job.accept == "brief"; })) {
        ClarifyFacts facts;
        facts.taskText = spec->taskText; facts.task = spec->task; facts.agent = spec->agent; facts.executor = spec->executor; facts.acceptDefaults = spec->defaults;
        std::ifstream had(opts.paths.projectAnswersFile());
        std::stringstream hs;
        hs << had.rdbuf();
        facts.remembered = parseProjectAnswers(hs.str());
        (void)sub0platform::writeFile(std::filesystem::path{spec->sandboxDir} / "clarify-input.json", facts.toJson() + "\n");
    }
    record("workflowSubmitted", wfbody::submitted(id, *spec));
    logf("workflow %s submitted: task '%s', sandbox %s", id.c_str(), spec->task.c_str(), spec->sandboxDir.c_str());
    const Stage* planStage = spec->process.stage("plan");
    const bool plannedByModel = planStage && planStage->job.tool == "llm-planner";
    if (!plannedByModel && !isKnownTask(spec->task) && spec->process.producesPlan()) {  // the process plans, and no blueprint exists: the architect role is deferred as a file handoff
        TriageResult t = triage(spec->taskText.empty() ? spec->task : spec->taskText);
        const std::filesystem::path packet = std::filesystem::path{spec->sandboxDir} / "needs-plan.md";
        (void)sub0platform::writeFile(packet, needsPlanPacket(spec->taskText.empty() ? spec->task : spec->taskText, t, id));
        record("workflowAwaitingPlan", wfbody::awaitingPlan(id, packet.string()));
        logf("workflow %s awaits a plan: %s", id.c_str(), packet.c_str());
    }
    advanceWorkflows();
    json::Writer w;
    w.beginObject().kvBool("ok", true).kv("id", id).kv("sandbox", spec->sandboxDir).endObject();
    return w.take();
}

std::string Daemon::Impl::doWorkflowPlan(const std::string& id, const std::string& planJson)
{
    const WorkflowRecord* wf = wfStore.find(id);
    if (!wf) return errorReply("no such workflow: " + id);
    if (wf->state != WorkflowState::awaitingPlan) return errorReply("workflow " + id + " is " + toString(wf->state) + ", not awaiting a plan");
    auto plan = Plan::fromJson(planJson);
    if (!plan) return errorReply("plan rejected: " + plan.error());
    (void)sub0platform::writeFile(std::filesystem::path{wf->spec.sandboxDir} / "plan.json", plan->toJson());
    record("workflowPlanned", wfbody::planned(id, *plan));
    logf("workflow %s: plan supplied, %zu item(s)", id.c_str(), plan->items.size());
    advanceWorkflows();
    json::Writer w;
    w.beginObject().kvBool("ok", true).kv("id", id).kv("items", static_cast<std::int64_t>(plan->items.size())).endObject();
    return w.take();
}

std::string Daemon::Impl::doWorkflowCancel(const std::string& id)
{
    const WorkflowRecord* wf = wfStore.find(id);
    if (!wf) return errorReply("no such workflow: " + id);
    if (wf->state != WorkflowState::running && wf->state != WorkflowState::awaitingPlan) return errorReply("workflow " + id + " is already " + toString(wf->state));
    if (wf->state == WorkflowState::awaitingPlan) {
        record("workflowFinished", wfbody::finished(id, WorkflowState::cancelled, "cancelled while awaiting a plan"));
        json::Writer w;
        w.beginObject().kvBool("ok", true).kv("id", id).endObject();
        return w.take();
    }
    record("workflowCancelRequested", wfbody::cancelRequested(id));
    advanceWorkflows();
    json::Writer w;
    w.beginObject().kvBool("ok", true).kv("id", id).endObject();
    return w.take();
}

}  // namespace sub0squad
