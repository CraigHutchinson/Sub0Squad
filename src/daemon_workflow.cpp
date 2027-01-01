/// @file daemon_workflow.cpp
/// Daemon: executing workflow actions, advancing workflows, submitting, planning and cancelling them.

#include "sub0squad/brief_amend.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0squad/workflow_status.hpp"
#include "daemon_impl.hpp"
#include "sub0squad/predicate.hpp"
#include "sub0squad/prompts.hpp"
#include "file_util.hpp"
#include "sub0squad/enhance.hpp"
#include "sub0squad/referee.hpp"
#include "sub0squad/division.hpp"
#include "sub0squad/plan_scaffold.hpp"
#include "sub0squad/part_workflow.hpp"
#include "sub0squad/kit_snapshot.hpp"
#include "sub0squad/kit_gate.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/engine.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/review.hpp"
#include "sub0squad/last_verdict.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/stance.hpp"
#include "sub0squad/work_findings.hpp"
#include "sub0squad/workflow_jobs.hpp"
#include "sub0platform/file.hpp"

namespace sub0squad {

namespace {

/// "" once `text` is on disk at `path`, else why not: a write the daemon acts on is never assumed to have happened.
[[nodiscard]] std::string writeRefusal(const std::filesystem::path& path, std::string_view text)
{
    const auto done = sub0platform::writeFile(path, text);
    return done ? std::string{} : "cannot write " + path.string() + ": " + done.error().what();
}

/// "" once `plan` is the run's latest plan revision and its working copy, else why not: every plan the daemon changes is recorded as the planner's are.
[[nodiscard]] std::string writePlanRefusal(const std::filesystem::path& workflowDir, const Plan& plan)
{
    if (auto checked = resolveParts(workflowDir, plan); !checked) return checked.error();
    const auto done = writeArtefact(workflowDir, artefact::plan, {}, plan.toJson(), "daemon");
    return done ? std::string{} : done.error();
}

/// `canRun` (plan_scaffold.hpp) by the kits of the workflow's snapshot: what every plan the daemon starts a run from is held to, whoever made it.
[[nodiscard]] std::expected<void, std::string> canRunHere(Plan& plan, const WorkflowSpec& spec)
{
    const auto& workflowDir = spec.sandboxDir;
    if (usesParts(plan) && (!spec.parts || spec.partsId.empty())) return std::unexpected("part decisions require --parts at submission");
    if (developsParts(plan) && !spec.partsProject.empty()) return std::unexpected("part development requires a local workflow");
    if (auto prepared = preparePartOutputs(workflowDir, plan, spec.partsId); !prepared) return prepared;
    const auto kits = KitCatalogue::readSnapshot(kitSnapshotDir(workflowDir));
    if (!kits) return std::unexpected(kits.error());
    const auto projected = projectParts(workflowDir, plan, spec.partsId);
    if (!projected) return std::unexpected(projected.error());
    if (const auto ok = canRun(*projected, *kits); !ok) return std::unexpected(toText(ok.error()));
    if (auto mount = resolveParts(workflowDir, plan, PartAction::adopt, spec.partsId); !mount) return std::unexpected(mount.error());
    return {};
}

/// Only the daemon can arm an exact project snapshot. A journal entry alone never grants access.
std::string partsPolicyRefusal(const WorkflowSpec& spec, const OffMachineAuthorization& auth)
{
    if (spec.partsProject.empty()) {
        if (!auth.partPins.empty()) return "this workflow has part approvals and requires --parts-from";
        if (!spec.parts) return {};
        for (const auto& raw : spec.engines)
            if (!localPartsEngine(*EngineProfile::parse(raw))) return "personal parts require local engines without adapters or hosted bridges";
        if (spec.ladder)
            for (const auto& [_, rungs] : spec.ladder->roles)
                for (const auto& rung : rungs)
                    if (rung.requiresOffMachine) return "personal parts cannot leave the machine through a ladder";
        return {};
    }
    if (!spec.parts || spec.agent != "llm" || (spec.dataClass != "public" && spec.dataClass != "synthetic"))
        return "--parts-from needs --parts, an llm worker and public or synthetic data";
    if (spec.task != "custom" || !spec.startFrom.empty() || !spec.loopScript.empty() || spec.ladder || spec.engines.size() != 1 ||
        spec.process.toJson() != builtinProcess("standard").toJson())
        return "hosted parts require a fresh custom task, the standard process and one approved adapter without a ladder";
    if (auth.policy != OffMachinePolicy::ownerApprovedRun || auth.partProject != spec.partsProject || auth.partPins.empty())
        return "missing owner approval for project parts";
    const auto engine = EngineProfile::parse(spec.engines.front());
    if (!engine || engine->kind != "cli-adapter" || !engine->offMachine) return "hosted parts require a cli-adapter with offmachine=1";
    if (!auth.bindsTo(engine->name, engine->endpoint) || !auth.permits(engine->name, true, spec.dataClass, 0))
        return "hosted parts require the approved worker and data class";
    if (!spec.partsId.empty() && spec.partsId != partsCatalogueId(auth.partPins))
        return "part approvals differ from the frozen snapshot";
    return {};
}
}  // namespace

/// Fail before charging a pass or moving existing work on retry.
std::string Daemon::Impl::partsRefusal(const WorkflowRecord& wf) const
{
    if (!wf.spec.parts) return {};
    if (auto why = partsPolicyRefusal(wf.spec, opts.offMachine.forWorkflow(wf.id)); !why.empty()) return why;
    if (wf.spec.partsId.empty()) return "missing catalogue identity";
    if (!wf.plan) {
        try { (void)frozenParts(wf.spec.sandboxDir, wf.spec.partsId); }
        catch (const std::exception& e) { return e.what(); }
    } else {
        const auto recorded = Plan::fromJson(readArtefact(wf.spec.sandboxDir, artefact::plan, {}));
        if (!recorded) return recorded.error();
        if (!wf.spec.partsProject.empty() && (developsParts(*wf.plan) || developsParts(*recorded)))
            return "part development requires a local workflow";
        for (const Plan* plan : {&*wf.plan, &*recorded})
            if (auto mount = resolveParts(wf.spec.sandboxDir, *plan, PartAction::verify, wf.spec.partsId); !mount)
                return mount.error();
    }
    return {};
}

void Daemon::Impl::executeWorkflowAction(const std::string& wfId, const WorkflowAction& a)
{
    switch (a.kind) {
        case WorkflowAction::Kind::startJob: {
            const std::string id = store.nextId();
            if (!record("jobSubmitted", journalbody::submitted(id, a.job))) break;
            if (a.job.reservesOffMachineCall && mockScopes.contains(wfId)) mockTickets.insert(id);
            logf("workflow %s: queued %s job %s (item '%s', attempt %d, tier %s)", wfId.c_str(), a.job.role.c_str(), id.c_str(), a.job.item.c_str(), static_cast<int>(a.job.attempt), a.job.tier.c_str());
            break;
        }
        case WorkflowAction::Kind::recordDecision:
            if (const auto* wf = wfStore.find(wfId)) {
                if (!a.note.empty()) handOver(wf->spec.sandboxDir, artefact::repairGuidance, {a.item, a.attempt}, a.note);
                if (a.reviewSettlement)
                    if (const auto recorded = recordSettledReview(wf->spec.sandboxDir, *a.reviewSettlement); !recorded)
                        logf("workflow %s: settled review for '%s' pass %d not recorded on desk: %s", wfId.c_str(), a.item.c_str(), a.attempt, recorded.error().c_str());
            }
            record("workflowDecision", wfbody::decision(wfId, a.item, a.attempt, a.decisionAction, a.decisionTier, a.decisionJson));
            logf("workflow %s: decision for '%s' attempt %d: %s %s", wfId.c_str(), a.item.c_str(), a.attempt, a.decisionAction.c_str(), a.decisionTier.c_str());
            break;
        case WorkflowAction::Kind::cancelJob: (void)doCancel(a.jobId); break;
        case WorkflowAction::Kind::loadPlan: {
            const WorkflowRecord* wf = wfStore.find(wfId);
            if (!wf) break;
            auto plan = Plan::fromJson(readArtefact(wf->spec.sandboxDir, artefact::plan, {}));
            if (plan) {
                if (const auto ok = canRunHere(*plan, wf->spec); !ok) plan = std::unexpected(ok.error());
                else if (developsParts(*plan)) {
                    const auto why = writePlanRefusal(wf->spec.sandboxDir, *plan);
                    if (!why.empty()) plan = std::unexpected(why);
                }
            }
            if (plan) {
                record("workflowPlanned", wfbody::planned(wfId, *plan));
                logf("workflow %s: plan accepted, %zu item(s)", wfId.c_str(), plan->items.size());
            } else {
                record("workflowFinished", wfbody::finished(wfId, WorkflowState::failed, "plan rejected: " + plan.error()));
                stampFinished(wfId);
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
            const auto questions = ClarifyPlan::fromJson(readArtefact(sandbox, artefact::questions, {}));
            BriefStep step;
            if (!questions) { step.kind = BriefStep::Kind::error; step.error = questions.error(); }
            else step = nextBriefStep(*wf, *questions);
            if (step.kind == BriefStep::Kind::ask) (void)raiseRequest(wfId, step.request);
            else if (step.kind == BriefStep::Kind::brief) {
                handOver(sandbox, artefact::brief, {}, step.brief.toJson() + "\n");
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
                stampFinished(wfId);
                logf("workflow %s: brief rejected: %s", wfId.c_str(), step.error.c_str());
            }
            break;
        }
        case WorkflowAction::Kind::amendPlan: {
            const WorkflowRecord* wf = wfStore.find(wfId);
            if (!wf || !wf->plan) break;
            const std::filesystem::path sandbox{wf->spec.sandboxDir};
            std::string reason;
            auto fragment = Plan::fromJson(readArtefact(sandbox, artefact::fragment, {a.item, a.attempt}));
            const bool flexible = wf->spec.process.delegate && wf->spec.process.delegate->flexibleDivision;
            std::set<std::string> accepted;
            if (flexible) for (const auto& item : itemStatuses(*wf, store)) if (item.status == "accepted") accepted.insert(item.id);
            const int maxDepth = wf->spec.process.delegate ? wf->spec.process.delegate->maxDepth : 0;   // the process's own cap (`delegate.maxDepth`), the one the ladder divides under
            if (!fragment) reason = "fragment invalid: " + fragment.error();
            else if (static_cast<int>(std::count(a.item.begin(), a.item.end(), '.')) >= maxDepth) reason = "item '" + a.item + "' is already at the maximum division depth (" + std::to_string(maxDepth) + ")";
            else if (auto merged = flexible ? amendFlexibleDivision(*wf->plan, a.item, *fragment, sandbox,
                readArtefact(sandbox, artefact::divisionEvidence, {a.item, a.attempt}), &accepted) : Plan::amended(*wf->plan, a.item, *fragment)) {
                if (const auto ok = validateAgainstSnapshot(*merged, sandbox); !ok) {
                    record("workflowAmendRejected", wfbody::amendRejected(wfId, a.item, a.attempt, ok.error()));
                    logf("workflow %s: division of '%s' rejected: %s", wfId.c_str(), a.item.c_str(), ok.error().c_str());
                    break;
                }
                if (flexible && !wf->plan->scaffold.empty()) {
                    const auto kit = kitOfItem(sandbox, *merged, a.item);
                    const auto view = projectParts(sandbox, *merged);
                    const std::string bad = !view ? view.error() : kit ? toText(checkPlanScaffold(*kit, *view)) : kit.error();
                    if (!bad.empty()) {
                        record("workflowAmendRejected", wfbody::amendRejected(wfId, a.item, a.attempt, bad));
                        logf("workflow %s: division of '%s' rejected: %s", wfId.c_str(), a.item.c_str(), bad.c_str());
                        break;
                    }
                }
                if (const std::string refused = writePlanRefusal(sandbox, *merged); !refused.empty()) {
                    record("workflowAmendRejected", wfbody::amendRejected(wfId, a.item, a.attempt, refused));
                    logf("workflow %s: division of '%s' not applied: %s", wfId.c_str(), a.item.c_str(), refused.c_str());
                    break;
                }
                const std::size_t before = wf->plan->items.size();
                record("workflowPlanAmended", wfbody::planAmended(wfId, a.item, *merged));
                logf("workflow %s: item '%s' divided into %zu items", wfId.c_str(), a.item.c_str(), merged->items.size() - before + 1);
                break;
            } else reason = merged.error();
            record("workflowAmendRejected", wfbody::amendRejected(wfId, a.item, a.attempt, reason));
            logf("workflow %s: division of '%s' rejected: %s", wfId.c_str(), a.item.c_str(), reason.c_str());
            break;
        }
        case WorkflowAction::Kind::addWaits: {
            const WorkflowRecord* wf = wfStore.find(wfId);
            if (!wf || !wf->plan) break;
            Plan next = *wf->plan;
            std::istringstream ids{a.note};
            for (std::string dep; std::getline(ids, dep, ',');)
                for (auto& item : next.items) if (item.id == a.item) item.deps.push_back(dep);
            if (const std::string refused = writePlanRefusal(std::filesystem::path{wf->spec.sandboxDir}, next); !refused.empty()) {
                // Not recorded, the engine would ask for the same wait for ever: the run stops here and says why.
                record("workflowFinished", wfbody::finished(wfId, WorkflowState::paused, "'" + a.item + "' cannot wait for " + a.note + ": " + refused));
                logf("workflow %s paused: %s", wfId.c_str(), refused.c_str());
                break;
            }
            record("workflowPlanWaits", wfbody::planAmended(wfId, a.item, next));
            logf("workflow %s: '%s' now waits for %s, which its tests import", wfId.c_str(), a.item.c_str(), a.note.c_str());
            break;
        }
        case WorkflowAction::Kind::setAside:
        case WorkflowAction::Kind::amendTests:
            if (const auto* wf = wfStore.find(wfId))
                for (const std::string& line : a.kind == WorkflowAction::Kind::setAside ? applySetAside(wf->spec.sandboxDir, a.item, a.fromItem, a.attempt, a.note)
                                                                                       : applyRulings(wf->spec.sandboxDir, a.item, a.fromItem, a.attempt))
                    logf("workflow %s: %s", wfId.c_str(), line.c_str());
            break;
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
            handOver(wf->spec.sandboxDir, artefact::strategy, {a.item}, std::string{"{\"think\":"} + (think || engine ? "true" : "false") + ",\"engine\":" + (engine ? "true" : "false") + ",\"latest\":\"" + a.note + "\"}\n");
            logf("workflow %s: manager strategy '%s' for '%s'", wfId.c_str(), a.note.c_str(), a.item.c_str());
            break;
        }
        case WorkflowAction::Kind::sendDown: {
            // Pick the part the failed integration points at (a part whose file names appear in the failure; otherwise the most complex one),
            // and void its acceptance so it is redone and the coordinator integrates again.
            const WorkflowRecord* wf = wfStore.find(wfId);
            if (!wf || !wf->plan) break;
            const std::filesystem::path sandbox{wf->spec.sandboxDir};
            const std::string failure = readArtefact(sandbox, artefact::gateText, {a.item, a.attempt});
            const WorkItem* pick = nullptr;
            int bestScore = -1000000;
            std::string lowFail = failure;
            for (char& ch : lowFail) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            const std::string prefix = a.item + ".";
            for (const auto& it : wf->plan->items) {   // every code-writing descendant of this coordinator (even chained parts like A.state -> A.physics -> A.physics.collisions)
                if (!writesCode(workOf(it)) || !it.id.starts_with(prefix)) continue;
                int score = 0;
                for (const auto& f : it.files) {
                    if (failure.find(f) != std::string::npos) score += 10;
                    const auto slash = f.rfind('/');
                    if (failure.find(slash == std::string::npos ? f : f.substr(slash + 1)) != std::string::npos) score += 5;
                }
                // Match meaningful stem tokens from the leaf id (e.g. "collision" in "dev-collisions") against the failure text.
                const auto dot = it.id.rfind('.');
                std::string tail = dot == std::string::npos ? it.id : it.id.substr(dot + 1);
                if (tail.starts_with("dev-")) tail = tail.substr(4);
                if (tail.size() >= 4) {
                    const std::string stem = tail.ends_with('s') ? tail.substr(0, tail.size() - 1) : tail;
                    if (lowFail.find(stem) != std::string::npos) score += 4;
                }
                int priorDisputes = 0;
                for (const auto& dd : wf->decisions) if (dd.item == it.id && dd.action == "disputed") ++priorDisputes;
                score = score * 10 + it.complexity - priorDisputes * 25;
                if (score > bestScore) { bestScore = score; pick = &it; }
            }
            if (!pick) break;
            int childAttempt = 1;
            for (const auto& j : store.jobs()) if (j.spec.workflow == wfId && j.spec.item == pick->id) childAttempt = std::max<int>(childAttempt, static_cast<int>(j.spec.attempt));
            record("workflowDecision", wfbody::decision(wfId, pick->id, childAttempt, "disputed", "local",
                                                        disputedDecision(pick->id, childAttempt, "integration of '" + a.item + "' failed and points at '" + pick->id + "': it is redone", a.item)));
            logf("workflow %s: integration of '%s' failed: sent down to '%s' (attempt %d redone)", wfId.c_str(), a.item.c_str(), pick->id.c_str(), childAttempt + 1);
            break;
        }
        case WorkflowAction::Kind::reviseContract: {
            // A parent's `revise` job decided a child's contract request (`contract.json`, contract-1), or a judge or an architect changed a card: the change is made with
            // `revisedPlan` (which raises the revision: a contract changes in one way only), the whole new plan is checked as a division is, written to plan.json and journalled with the reason. A refusal is
            // recorded as a rejected amendment, which the engine reads as a declined request.
            const WorkflowRecord* wf = wfStore.find(wfId);
            if (!wf || !wf->plan) break;
            const std::filesystem::path sandbox{wf->spec.sandboxDir};
            std::string reason;
            const WorkItem* before = wf->plan->find(a.item);
            auto change = contractChangeFromJson(readArtefact(sandbox, artefact::contract, {a.item, a.attempt}));
            if (!before) reason = "no such node: '" + a.item + "'";
            else if (!change) reason = "contract.json: " + change.error();
            else if (change->decision != "revised") reason = "the request was declined";
            else if (auto made = revisedPlan(*wf->plan, a.item, *change, ruledOnTests(sandbox, a.item, a.attempt, *change))) {
                const Plan& next = *made;
                const WorkItem* revised = next.find(a.item);
                if (const auto bad = next.validate(); !bad) reason = bad.error().text;
                else if (const std::string narrower = narrowingProblem(*before, *revised, wf->spec.process.mayNarrow); !narrower.empty()) reason = narrower;
                else if (const auto ok = validateAgainstSnapshot(next, sandbox); !ok) reason = ok.error();
                else if (const std::string refused = writePlanRefusal(sandbox, next); !refused.empty()) reason = refused;
                else {
                    std::string by = "architect";
                    for (const auto& j : store.jobs()) if (j.spec.workflow == wfId && j.spec.role == "revise" && j.spec.item == a.item && j.spec.attempt == a.attempt) by = actorOf(j.spec);
                    record("workflowContractRevised", wfbody::contractRevised(wfId, a.item, revised->rev, change->answer, by, next));
                    logf("workflow %s: the contract of '%s' is revision %d (%s)", wfId.c_str(), a.item.c_str(), revised->rev, by.c_str());
                    break;
                }
            } else reason = made.error();
            record("workflowAmendRejected", wfbody::amendRejected(wfId, a.item, a.attempt, reason));
            logf("workflow %s: the revision of '%s' was refused: %s", wfId.c_str(), a.item.c_str(), reason.c_str());
            break;
        }
        case WorkflowAction::Kind::finish:
            // A run that ends without validating its enhancement delivers what had passed, not what nobody judged (a validator that erred or was killed).
            if (a.finalState == WorkflowState::failed || a.finalState == WorkflowState::cancelled)
                if (const WorkflowRecord* ending = wfStore.find(wfId); ending && ending->plan)
                    if (const auto restored = restoreValidated(ending->spec.sandboxDir, *ending->plan, "unvalidated-product"); !restored)
                        logf("workflow %s: the unvalidated enhancement could not be taken back: %s", wfId.c_str(), restored.error().c_str());
            record("workflowFinished", wfbody::finished(wfId, a.finalState, a.note));
            stampFinished(wfId);
            logf("workflow %s finished: %s (%s)", wfId.c_str(), toString(a.finalState), a.note.c_str());
            break;
    }
}

void Daemon::Impl::stampFinished(const std::string& workflowId)
{
    if (const WorkflowRecord* done = wfStore.find(workflowId); done && done->state != WorkflowState::paused && done->state != WorkflowState::running) stampFinishStatus(*done, store);   // a pause (a checkpoint, a fault, a request) is not an end
}

const WorkStanding& Daemon::Impl::standingOf(const WorkflowRecord& wf)
{
    const std::uint64_t last = journal.records().empty() ? 0 : journal.records().back().seq;
    ToldWork& told = wfStandings[wf.id];
    if (told.upTo != last || !told.standing.problem.empty()) {
        const std::string before = told.standing.problem;
        told = {last, tellWork(wf, journal.records())};
        if (!told.standing.problem.empty() && told.standing.problem != before) logf("workflow %s: the findings of its work: %s", wf.id.c_str(), told.standing.problem.c_str());
    }
    return told.standing;
}

void Daemon::Impl::advanceWorkflows()
{
    if (inAdvance || stopping) return;
    inAdvance = true;
    WorkflowSettings settings;
    settings.exe = opts.exe.string();
    settings.engineHealth = &engineHealth;
    settings.nowSec = std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
    for (int round = 0; round < 16; ++round) {
        bool acted = false;
        std::vector<std::string> ids;
        for (const auto& wf : wfStore.workflows()) if (wf.state == WorkflowState::running) ids.push_back(wf.id);
        std::erase_if(wfStandings, [&](const auto& entry) { return std::find(ids.begin(), ids.end(), entry.first) == ids.end(); });
        std::erase_if(wfLedgers, [&](const auto& entry) { return std::find(ids.begin(), ids.end(), entry.first) == ids.end(); });   // a ledger is kept only while its workflow runs
        for (const auto& id : ids) {
            consumeWorkflowInbox(id);
            applyEnhancement(id);
            const WorkflowRecord* wf = wfStore.find(id);
            if (!wf || wf->state != WorkflowState::running) continue;
            if (wf->spec.parts) {
                if (auto why = partsPolicyRefusal(wf->spec, opts.offMachine.forWorkflow(id)); !why.empty()) {
                    record("workflowFinished", wfbody::finished(id, WorkflowState::paused, why));
                    continue;
                }
            }
            const auto scope = mockScopes.find(id);
            settings.offMachine = scope == mockScopes.end() ? opts.offMachine : scope->second;
            settings.ledger = std::span<const LedgerRecord>{ledgerCache(*wf)};   // the budgets' spend (loop-core.md B7); advance only reads it
            settings.work = &standingOf(*wf);
            const auto actions = advance(*wf, store, settings);  // copies what it needs: the store is mutated below
            settings.ledger = {};
            settings.work = nullptr;
            if (wf->spec.parts && std::ranges::any_of(actions, [](const auto& a) { return a.kind == WorkflowAction::Kind::startJob; })) {
                if (const auto why = partsRefusal(*wf); !why.empty()) {
                    record("workflowFinished", wfbody::finished(id, WorkflowState::paused, "restore the frozen parts and resume: " + why));
                    continue;
                }
            }
            for (const auto& a : actions) { executeWorkflowAction(id, a); acted = true; }
        }
        if (!acted) break;
    }
    for (const auto& wf : wfStore.workflows())
        if (wfStores.contains(wf.id)) consumeWorkflowInbox(wf.id);
    // Release open store/document file handles for terminal workflows (re-opened lazily if retried or queried).
    const auto nonTerminal = [&](std::string_view wfId) {
        const WorkflowRecord* wf = wfStore.find(std::string{wfId});
        return wf && (wf->state == WorkflowState::running || wf->state == WorkflowState::awaitingPlan || wf->state == WorkflowState::paused);
    };
    std::erase_if(wfStores, [&](const auto& entry) { return !nonTerminal(entry.first); });
    std::erase_if(wfDocs, [&](const auto& entry) {
        const auto nl = entry.first.find('\n');
        return !nonTerminal(nl == std::string::npos ? std::string_view{entry.first} : std::string_view{entry.first}.substr(0, nl));
    });
    inAdvance = false;
    scheduleQueued();
}

void Daemon::Impl::applyEnhancement(const std::string& id)
{
    const WorkflowRecord* wf = wfStore.find(id);
    if (!wf || wf->state != WorkflowState::running || !wf->plan) return;
    const auto step = std::ranges::find_if(wf->spec.process.root, [](const RootStep& s) { return s.job.accept == "enhance"; });
    if (step == wf->spec.process.root.end()) return;
    const JobRecord* latest = nullptr;
    for (const auto& job : store.jobs())
        if (job.spec.workflow == id && job.spec.item.empty() && job.spec.role == step->job.step) latest = &job;
    if (!latest || latest->state != JobState::succeeded) return;
    Enhancement record = Enhancement::fromJson(readArtefact(wf->spec.sandboxDir, artefact::enhancement, {}));
    std::map<std::string, std::string> pending = std::move(record.pending);
    std::erase_if(pending, [&](const auto& entry) { return !wf->plan->find(entry.first); });   // a node the plan no longer has
    if (pending.empty()) return;
    record.pending.clear();
    // Rewritten tests change what the code built against them must do. Accepted code is judged by them before anyone is asked to write (`retest`, the node
    // loop's re-gate); an item with nothing accepted waits for them as for any dependency.
    std::vector<std::string> retest;
    for (const WorkItem& it : wf->plan->items) {
        if (pending.contains(it.id) || workOf(it) == Work::compose) continue;
        for (const std::string& dep : it.deps)
            if (const WorkItem* on = wf->plan->find(dep); on && pending.contains(dep) && workOf(*on) == Work::tests) {
                if (hasAccepted(wf->spec.sandboxDir, it.id)) retest.push_back(it.id);
                break;
            }
    }
    // What passed so far is kept: an enhancement whose whole does not integrate is taken back (runIntegrate).
    const WorkflowLayout layout{wf->spec.sandboxDir};
    const std::filesystem::path base = std::filesystem::path{wf->spec.sandboxDir} / kEnhancementBase;
    std::error_code ec;
    (void)files::resetDir(base);
    std::vector<std::string> redone = retest;
    for (const auto& [node, guidance] : pending) redone.push_back(node);
    for (const std::string& node : redone) {
        if (!hasAccepted(wf->spec.sandboxDir, node)) continue;   // nothing accepted yet: nothing to take back
        if (!ec) std::filesystem::copy_file(acceptedList(wf->spec.sandboxDir, node), base / node, ec);
    }
    if (ec) {   // without the copy a round that does not integrate could not be taken back: it is not started
        logf("workflow %s: enhancement round %d not applied: what passed cannot be kept in %s: %s", id.c_str(), record.round, base.string().c_str(), ec.message().c_str());
        return;
    }
    // Until it passes validation, what was validated before can be put back (restoreValidated).
    if (const std::string refused = writeRefusal(std::filesystem::path{wf->spec.sandboxDir} / kEnhancementUnproved, "\n"); !refused.empty()) {
        logf("workflow %s: enhancement round %d not applied: %s", id.c_str(), record.round, refused.c_str());
        return;
    }
    // Taken before the reset, so it cannot be applied twice.
    if (const auto taken = writeArtefact(wf->spec.sandboxDir, artefact::enhancement, {}, record.toJson(), "daemon"); !taken) {
        logf("workflow %s: enhancement round %d not applied: %s", id.c_str(), record.round, taken.error().c_str());
        return;
    }
    // An enhancement is a dispute, not a retry: the accepted version stays where it is, and a node whose improved pass cannot be made to work is restored to it.
    // Only the steps over the whole are run again.
    json::Writer w;
    w.beginObject().kvBool("downstream", false).key("nodes").beginArray();
    for (auto s = step; s != wf->spec.process.root.begin(); --s)
        if (std::prev(s)->stage == LoopStage::integrate) w.str("root." + std::prev(s)->name);
    for (auto s = step; s != wf->spec.process.root.end(); ++s) w.str("root." + s->name);
    w.endArray().endObject();
    for (const auto& [node, guidance] : pending)   // disputed first: the reset moves the workflow on at once, and it must not find the node still accepted
        applyGuidance(*wfStore.find(id), {node}, guidance, true, std::string{kEnhancementRequest});
    for (const std::string& node : retest) {
        int attempt = 1;
        for (const auto& j : store.jobs()) if (j.spec.workflow == id && j.spec.item == node) attempt = std::max<int>(attempt, static_cast<int>(j.spec.attempt));
        json::Writer decision;
        decision.beginObject().kv("action", "retest").key("reasons").beginArray().str("the tests '" + node + "' is built against are being rewritten: what it had accepted is judged by them").endArray()
            .key("inputs").beginObject().kv("item", node).kv("attempt", attempt).endObject().endObject();
        this->record("workflowDecision", wfbody::decision(id, node, attempt, "retest", "local", decision.take()));
    }
    const std::string reply = doWorkflowRetry(id, w.take(), true);
    logf("workflow %s: enhancement round %d disputes %zu node(s) and re-tests %zu: %s", id.c_str(), record.round, pending.size(), retest.size(), reply.c_str());
}

std::string Daemon::Impl::recheckEngine(const Request& req)
{
    const auto* wf = wfStore.find(req.id);
    if (!wf) return errorReply("no such workflow: " + req.id);
    std::string name;
    try {
        json::withObject(req.specJson, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) if (json::keyOf(f) == "engine") name = json::toString(f.value());
        });
    } catch (const simdjson::simdjson_error&) { return errorReply("invalid engine name"); }
    const bool configured = !name.empty() && std::ranges::any_of(wf->spec.engines, [&](const std::string& raw) {
        const auto profile = EngineProfile::parse(raw);
        return profile && profile->name == name;
    });
    if (!configured) return errorReply("engine is not configured for this workflow");
    if (const auto health = engineHealth.stateOf(name); health && health->status == EngineHealthStatus::disabled)
        return errorReply("engine is explicitly disabled");
    json::Writer audit;
    audit.beginObject().kv("engineId", name).kv("workflow", wf->id).endObject();
    if (!record("engine.recheck", audit.take())) return errorReply("could not record the engine recheck");
    advanceWorkflows();
    return R"({"ok":true,"note":"one half-open trial armed; normal workflow authorisation still applies"})";
}

std::string Daemon::Impl::doWorkflowSubmit(const std::string& specJson)
{
    if (!journalOk) return errorReply("journal is failing: not accepting new work");
    auto spec = WorkflowSpec::fromJson(specJson);
    if (!spec) return errorReply(spec.error());
    if (!spec->partsId.empty()) return errorReply("a submission cannot supply its own parts snapshot");
    const auto& sourceProject = spec->partsProject.empty() ? spec->localPartsProject : spec->partsProject;
    try { (void)LocalParts({}, sourceProject); }
    catch (const std::exception& e) { return errorReply(e.what()); }
    const std::string id = wfStore.nextId();
    const auto authorization = opts.offMachine.forWorkflow(id);
    if (auto why = partsPolicyRefusal(*spec, authorization); !why.empty()) return errorReply(why);
    if (spec->agent == "llm") {
        if (authorization.policy == OffMachinePolicy::ownerApprovedRun) {
            for (const auto& rawEngine : spec->engines) {
                const auto ep = EngineProfile::parse(rawEngine);
                if (ep && ep->leavesMachine() && authorization.engineEndpoints.contains(ep->name) && !authorization.bindsTo(ep->name, ep->endpoint))
                    return errorReply("engine '" + ep->name + "' was approved for a different program or URL");
            }
        }
        if (!spec->ladder.has_value()) {
            for (const auto& rawEngine : spec->engines) {
                if (const auto ep = EngineProfile::parse(rawEngine); ep && ep->leavesMachine() && !authorization.permits(ep->name, true, spec->dataClass, 0))
                    return errorReply("engine '" + ep->name + "' leaves the machine and off-machine policy is '" + std::string{toString(authorization.policy)} + "'");
            }
        } else {
            std::map<std::string, bool> engineOffMachine;
            for (const auto& rawEngine : spec->engines) {
                if (const auto ep = EngineProfile::parse(rawEngine)) engineOffMachine[ep->name] = ep->leavesMachine();
            }
            bool anyAuthorized = false;
            for (const auto& [role, rungs] : spec->ladder->roles) {
                for (const auto& rung : rungs) {
                    if (engineHealth.selectCandidate(rung, authorization, engineOffMachine, spec->dataClass, 0,
                                                     std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count()).has_value()) {
                        anyAuthorized = true;
                        break;
                    }
                }
                if (anyAuthorized) break;
            }
            if (!anyAuthorized)
                return errorReply("no engine in ladder is permitted under off-machine policy '" + std::string{toString(authorization.policy)} + "'");
        }
    }
    if (spec->sandboxDir.empty()) spec->sandboxDir = std::filesystem::absolute(opts.paths.workflowsDir() / id).string();
    std::error_code ec;
    std::filesystem::create_directories(spec->sandboxDir, ec);
    if (ec) return errorReply("cannot create the sandbox " + spec->sandboxDir + ": " + ec.message());
    if (!spec->partsProject.empty() && (std::filesystem::is_symlink(spec->sandboxDir, ec) || ec ||
                                       !std::filesystem::is_empty(spec->sandboxDir, ec) || ec))
        return errorReply("hosted parts require a fresh empty sandbox");
    {   // an older layout is refused before anything is written into it; a fresh or current one is marked
        const WorkflowLayout layout{spec->sandboxDir};
        if (const std::string refused = layout.checkFormat(); !refused.empty()) return errorReply(refused);
        if (const std::string refused = checkRecorded(layout.dir); !refused.empty()) return errorReply(refused);
        for (const auto* name : {"parts", "parts.lock.json"})
            if (std::filesystem::exists(std::filesystem::symlink_status(layout.dir / name, ec)))
                return errorReply("parts already present, resume or choose a fresh sandbox");
        const auto kits = KitCatalogue::load(opts.paths.stateDir / "kits");
        if (!kits) return errorReply("cannot load the kits: " + kits.error());
        // A refused approval must leave the same default directory available for a corrected submission.
        if (spec->parts) {
            auto taken = freezeParts(LocalParts(opts.paths.stateDir / "parts", sourceProject), layout.dir,
                                     spec->partsProject.empty() ? nullptr : &authorization.partPins);
            if (!taken && !spec->partsProject.empty()) return errorReply("cannot verify approved releases, licences and dependency pins");
            if (!taken) return errorReply("cannot snapshot parts: " + taken.error());
            spec->partsId = *taken;
        }
        if (const std::string failed = layout.stampFormat(); !failed.empty()) return errorReply(failed);
        // Every installed kit, before there is a plan. Gates read these files, never the live catalogue.
        auto taken = snapshotKits(*kits, spec->sandboxDir);
        if (!taken) return errorReply("cannot snapshot the kits: " + taken.error());
        spec->kits = std::move(*taken);
    }
    // The gate reads the workflow's own mends, and the scripted agents the loop script, from the sandbox: a run without them is not the run asked for.
    for (const auto& [name, text] : {std::pair{"mends.json", &spec->mends}, std::pair{"loop-script.json", &spec->loopScript}})
        if (!text->empty())
            if (const std::string refused = writeRefusal(std::filesystem::path{spec->sandboxDir} / name, *text + "\n"); !refused.empty()) return errorReply(refused);
    // Traceability T8-rest: full engine identity, resolved defaults, and switches in `<sandbox>/store/manifest.json`.
    using namespace std::chrono;
    const auto nowMs = duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
    json::Writer mw;
    mw.beginObject().kv("schema", "run-manifest-1").kv("workflow", id).kv("build", buildId())
        .kv("createdAtMs", static_cast<std::int64_t>(nowMs)).kv("task", spec->task)
        .kv("agent", spec->agent).kv("executor", spec->executor).kv("process", spec->processName())
        .kv("frontier", toString(authorization.policy))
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
                .kv("replyTokens", ep->replyTokens).kv("priceStepTokens", ep->priceStepTokens).kv("reasoningBudget", ep->reasoningBudget)
                .kv("reasoningEffort", ep->reasoningEffort)
                .kvBool("offMachine", ep->leavesMachine());
        }
        mw.endObject();
    }
    mw.endArray().key("route").beginObject();
    for (const auto& [role, eng] : spec->route) mw.kv(role, eng);
    mw.endObject();
    mw.kv("offMachinePolicy", toString(authorization.policy));
    if (!spec->partsProject.empty()) mw.kv("partsProject", spec->partsProject).kv("partsId", spec->partsId);
    if (!spec->localPartsProject.empty()) mw.kv("localPartsProject", spec->localPartsProject).kv("partsId", spec->partsId);
    if (spec->ladder) mw.kvRaw("ladder", spec->ladder->toJson());
    mw.endObject();
    const std::filesystem::path storeDir = std::filesystem::path{spec->sandboxDir} / "store";
    std::filesystem::create_directories(storeDir, ec);
    (void)sub0platform::writeFileAtomic(storeDir / "manifest.json", mw.take() + "\n");
    // A process with a planning stage: what is known about the request, for its `plan-questions` job (the facts are data in the sandbox, so the job
    // is a pure function of a file; the project's remembered answers are among them).
    if (spec->asksBrief()) {
        ClarifyFacts facts;
        facts.taskText = spec->taskText; facts.task = spec->task; facts.agent = spec->agent; facts.executor = spec->executor; facts.acceptDefaults = spec->defaults;
        std::ifstream had(opts.paths.projectAnswersFile());
        std::stringstream hs;
        hs << had.rdbuf();
        facts.remembered = parseProjectAnswers(hs.str());
        (void)sub0platform::writeFile(std::filesystem::path{spec->sandboxDir} / "clarify-input.json", facts.toJson() + "\n");
    }
    record("workflowSubmitted", wfbody::submitted(id, *spec));
    if (const auto* submitted = wfStore.find(id)) registerMockScope(*submitted);
    logf("workflow %s submitted: task '%s', sandbox %s", id.c_str(), spec->task.c_str(), spec->sandboxDir.c_str());
    const JobParams* planStep = spec->jobStep("plan");
    const bool plannedByModel = planStep && planStep->tool == "llm-planner";
    bool preloadedPlan = false;
    if (!spec->startFrom.empty()) {
        const std::filesystem::path existingPlan = std::filesystem::path{spec->sandboxDir} / "plan.json";
        if (std::filesystem::is_regular_file(existingPlan, ec)) {
            if (auto plan = Plan::fromJson(sub0platform::readFileText(existingPlan))) {
                if (const auto ok = canRunHere(*plan, *spec); !ok) logf("workflow %s: the plan.json there is not used: %s", id.c_str(), ok.error().c_str());
                else {
                    // The file is what the owner hands over here, edited or not: it becomes the run's recorded plan.
                    if (const std::string refused = writePlanRefusal(spec->sandboxDir, *plan); !refused.empty()) return errorReply(refused);
                    record("workflowPlanned", wfbody::planned(id, *plan));
                    preloadedPlan = true;
                    logf("workflow %s preloaded existing plan.json for --start-from %s", id.c_str(), spec->startFrom.c_str());
                }
            }
        }
    }
    if (!preloadedPlan && !plannedByModel && !isKnownTask(spec->task) && spec->producesPlan()) {  // the process plans, and no blueprint exists: the architect role is deferred as a file handoff
        // The request is sorted, and the handoff written, over the kits of the workflow's snapshot.
        const auto snapshot = KitCatalogue::readSnapshot(kitSnapshotDir(spec->sandboxDir));
        if (!snapshot) return errorReply("cannot read the kit snapshot: " + snapshot.error());
        TriageResult t = triage(spec->taskText.empty() ? spec->task : spec->taskText, *snapshot);
        const std::filesystem::path packet = std::filesystem::path{spec->sandboxDir} / "needs-plan.md";
        std::string brief = needsPlanPacket(spec->taskText.empty() ? spec->task : spec->taskText, t, id, *snapshot);
        try { brief += partBrief(spec->sandboxDir, spec->partsId, spec->partsProject.empty()); }
        catch (const std::exception& e) { return errorReply(e.what()); }
        (void)sub0platform::writeFile(packet, brief);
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
    if (wf->spec.parts)
        if (auto why = partsRefusal(*wf); !why.empty()) return errorReply(why);
    auto plan = Plan::fromJson(planJson);
    if (!plan) return errorReply("plan rejected: " + plan.error());
    if (const auto ok = canRunHere(*plan, wf->spec); !ok)
        return errorReply("plan rejected: " + ok.error());
    if (const std::string refused = writePlanRefusal(std::filesystem::path{wf->spec.sandboxDir}, *plan); !refused.empty()) return errorReply(refused);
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
    if (const auto refusal = verbRefusal(id, wf->state, WorkflowVerb::cancel); !refusal.empty()) return errorReply(refusal);
    if (wf->state == WorkflowState::awaitingPlan || wf->state == WorkflowState::paused) {
        record("workflowFinished", wfbody::finished(id, WorkflowState::cancelled, wf->state == WorkflowState::paused ? "cancelled while paused" : "cancelled while awaiting a plan"));
        stampFinished(id);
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

std::string Daemon::Impl::doWorkflowPause(const std::string& id)
{
    const WorkflowRecord* wf = wfStore.find(id);
    if (!wf) return errorReply("no such workflow: " + id);
    if (const auto refusal = verbRefusal(id, wf->state, WorkflowVerb::pause); !refusal.empty()) return errorReply(refusal);
    if (wf->cancelRequested) return errorReply("workflow " + id + " is being cancelled; it cannot be paused");
    record("workflowFinished", wfbody::finished(id, WorkflowState::paused, "paused by request (resume with `sub0squad project resume " + id + "`)"));
    json::Writer w;
    w.beginObject().kvBool("ok", true).kv("id", id).endObject();
    return w.take();
}

void Daemon::Impl::recheckExhausted(const WorkflowRecord& wf)
{
    for (const std::string& raw : wf.spec.engines) {
        const auto profile = EngineProfile::parse(raw);
        if (!profile) continue;
        const auto health = engineHealth.stateOf(profile->name);
        if (!health || health->status != EngineHealthStatus::exhausted) continue;
        json::Writer audit;
        audit.beginObject().kv("engineId", profile->name).kv("workflow", wf.id).endObject();
        (void)record("engine.recheck", audit.take());
    }
}

std::string Daemon::Impl::doWorkflowResume(const std::string& id, const std::string& specJson)
{
    const WorkflowRecord* wf = wfStore.find(id);
    if (!wf) return errorReply("no such workflow: " + id);
    if (const auto refusal = verbRefusal(id, wf->state, WorkflowVerb::resume); !refusal.empty()) return errorReply(refusal);
    if (const std::string refused = checkRecorded(wf->spec.sandboxDir); !refused.empty()) return errorReply(refused);
    if (const auto why = partsRefusal(*wf); !why.empty()) return errorReply("restore the frozen parts: " + why);
    if (wf->awaitedPlan && !wf->plan) return errorReply("workflow " + id + " was waiting for a plan that never came; submit it again with its plan (`project plan` only answers an awaiting-plan workflow)");
    std::string stopAfter;
    if (!specJson.empty()) {
        try {
            json::withObject(specJson, [&](simdjson::ondemand::object& obj) {
                for (auto f : obj) if (json::keyOf(f) == "stopAfter") stopAfter = json::toString(f.value());
            });
        } catch (const simdjson::simdjson_error&) {}
    }
    // A pause asked for (`project pause`, `down`) stopped the run mid-way, so its own boundary still stands; a pause AT the boundary (--stop-after) is passed.
    if (stopAfter.empty() && wf->state == WorkflowState::paused && wf->note.starts_with("paused by request")) stopAfter = wf->spec.stopAfter;
    // A root step the harness failed is paused for its repair: resumed, it runs again (else the same faulted job would pause it at once).
    std::vector<std::string> again;
    if (wf->state == WorkflowState::paused) {
        const Mine mine = jobsOf(*wf, store);
        for (const RootStep& step : wf->spec.process.root) {
            const JobRecord* latest = nullptr;
            for (const JobRecord* job : mine.all) if (job->spec.item.empty() && job->spec.role == step.job.step) latest = job;
            if (latest && (faultedByHarness(*latest) || stoppedByProvider(*latest))) again.push_back("root." + step.name);
        }
    }
    recheckExhausted(*wf);
    record("workflowResumed", wfbody::resumed(id, stopAfter, again.empty() || store.jobs().empty() ? std::string{} : store.jobs().back().id, again));
    if (const WorkflowRecord* now = wfStore.find(id)) clearFinishStatus(*now);
    advanceWorkflows();
    json::Writer w;
    w.beginObject().kvBool("ok", true).kv("id", id).kv("stopAfter", stopAfter).endObject();
    return w.take();
}

std::string Daemon::Impl::doWorkflowRetry(const std::string& id, const std::string& specJson, bool harness)
{
    const WorkflowRecord* wf = wfStore.find(id);
    if (!wf) return errorReply("no such workflow: " + id);
    if (const auto refusal = harness ? std::string{} : verbRefusal(id, wf->state, WorkflowVerb::retry); !refusal.empty()) return errorReply(refusal);
    if (const std::string refused = checkRecorded(wf->spec.sandboxDir); !refused.empty()) return errorReply(refused);
    if (const auto why = partsRefusal(*wf); !why.empty()) return errorReply("restore the frozen parts: " + why);
    if (wf->awaitedPlan && !wf->plan) return errorReply("workflow " + id + " was waiting for a plan that never came; submit it again with its plan");
    std::vector<std::string> requested;
    std::map<std::string, std::string> guidance;
    bool downstream = true;
    std::string stopAfter;
    if (!specJson.empty()) {
        try {
            json::withObject(specJson, [&](simdjson::ondemand::object& obj) {
                for (auto f : obj) {
                    const std::string_view k = json::keyOf(f);
                    if (k == "nodes") { for (auto x : f.value().get_array()) requested.push_back(json::toString(x.value())); }
                    else if (k == "downstream") downstream = f.value().get_bool();
                    else if (k == "stopAfter") stopAfter = json::toString(f.value());
                    else if (k == "guidance") {
                        for (auto entry : f.value().get_object())
                            guidance[std::string{json::keyOf(entry)}] = json::toString(entry.value());
                    }
                }
            });
        } catch (const simdjson::simdjson_error&) { return errorReply("invalid retry specification"); }
    }
    // The root's own steps are retryable by their node ids (`root.validate`): their jobs are reset by role, with the later steps when downstream is on.
    std::vector<std::string> rootNodes;
    for (const RootStep& step : wf->spec.process.root) rootNodes.push_back("root." + step.name);
    const auto isRootNode = [&](const std::string& n) { return std::ranges::find(rootNodes, n) != rootNodes.end(); };
    // A step done by the plan or brief that now exists is not re-run by resetting its job; only its own named retry is refused, and the closure leaves it out.
    // Which steps those are is read from their `done` terms: one that asks for more than the plan can be run again.
    Vocabulary vocabulary;
    for (const RootStep& step : wf->spec.process.root) { vocabulary.stages.push_back(step.name); vocabulary.steps.push_back(step.job.step); }
    if (wf->spec.process.delegate) vocabulary.stages.push_back(wf->spec.process.delegate->name);
    const auto doneTerms = [&](const RootStep& step) { return Predicate::parse(step.done, vocabulary); };
    const auto doneByState = [&](const std::string& n) {
        for (const RootStep& step : wf->spec.process.root)
            if ("root." + step.name == n)   // only while the plan or brief it produces exists: a planner that failed has no plan, and resetting its job is what runs it again
                {
                const auto done = doneTerms(step);
                return done && ((wf->plan && done->is("plan.present")) || (!wf->brief.empty() && done->is("brief.present")));
            }
        return false;
    };
    std::set<std::string> resetSet;
    if (!requested.empty()) {
        for (const auto& n : requested) {
            if (!isRootNode(n) && wf->plan && !wf->plan->find(n)) return errorReply("unknown node '" + n + "' in workflow " + id);
            if (doneByState(n)) return errorReply(n + " is done by the plan or brief being present, so a retry cannot run it again; retry the plan's items, or submit the workflow again");
            resetSet.insert(n);
        }
        if (downstream) {
            std::size_t first = rootNodes.size();
            for (std::size_t k = 0; k < rootNodes.size(); ++k) if (resetSet.contains(rootNodes[k])) { first = k; break; }
            for (std::size_t k = first; k < rootNodes.size(); ++k) if (!doneByState(rootNodes[k])) resetSet.insert(rootNodes[k]);
        }
    } else {
        for (const auto& is : itemStatuses(*wf, store)) if (is.status == "failed") resetSet.insert(is.id);
        // A root step whose latest live job (past any reset, as the engine sees the jobs) really failed is a failed node too: a job that was cancelled or lost
        // voids its attempt and is not a failure. It resets with the steps after it.
        const Mine mine = jobsOf(*wf, store);
        for (std::size_t k = 0; k < wf->spec.process.root.size(); ++k) {
            const RootStep& step = wf->spec.process.root[k];
            const JobRecord* latest = nullptr;
            for (const JobRecord* job : mine.all) if (job->spec.item.empty() && job->spec.role == step.job.step) latest = job;
            // A planner or clarifier whose job succeeded but whose plan or brief was rejected left the step undone: it is failed too.
            const auto done = doneTerms(step);
            const bool producedNothing = latest && latest->state == JobState::succeeded && done && ((done->mentions("plan.present") && !wf->plan) || (done->mentions("brief.present") && wf->brief.empty()));
            if (!latest || !isTerminal(latest->state) || (latest->state == JobState::succeeded && !producedNothing) || (!producedNothing && voidsTaskAttempt(*latest) && !faultedByHarness(*latest))) continue;
            for (std::size_t m = k; m < wf->spec.process.root.size(); ++m) if (!doneByState("root." + wf->spec.process.root[m].name)) resetSet.insert("root." + wf->spec.process.root[m].name);
            break;
        }
    }
    if (resetSet.empty()) return errorReply("no failed nodes to retry in workflow " + id + " (pass explicit node IDs to retry specific nodes; a root step is `root.STEP`, as `project status` lists it)");
    for (const auto& [node, text] : guidance) {
        if (!resetSet.contains(node)) return errorReply("retry guidance must name an explicitly retried or failed node: " + node);
        if (isRootNode(node)) return errorReply("retry guidance goes to a plan item's author: " + node + " is a root step, which reads no guidance");
        if (text.empty() || text.size() > 4000) return errorReply("retry guidance must contain 1 to 4000 characters: " + node);
    }
    // Items rebuilt on a finished or failed run must be integrated again, with or without --no-downstream (which only spares the items that depend on them).
    if (std::ranges::any_of(resetSet, [&](const std::string& n) { return !isRootNode(n); }))
        for (const RootStep& step : wf->spec.process.root)
            if (step.stage == LoopStage::integrate) resetSet.insert("root." + step.name);
    if (downstream && wf->plan) {
        bool changed = true;
        while (changed) {
            changed = false;
            for (const auto& it : wf->plan->items) {
                if (resetSet.contains(it.id)) continue;
                for (const auto& d : it.deps) {
                    if (resetSet.contains(d)) { resetSet.insert(it.id); changed = true; break; }
                }
                if (!resetSet.contains(it.id)) {
                    for (const auto& r : resetSet) {
                        if (it.id.size() > r.size() && it.id.starts_with(r + ".")) { resetSet.insert(it.id); changed = true; break; }
                    }
                }
            }
        }
    }
    // A paused workflow can still have queued work from the previous attempt. It must not
    // launch after the retry archives that attempt's files and resets its job watermark.
    std::vector<std::string> superseded;
    const auto resetsJob = [&](const JobRecord& job) {
        if (!job.spec.item.empty()) return resetSet.contains(job.spec.item);
        const auto step = std::ranges::find_if(wf->spec.process.root, [&](const RootStep& r) { return r.job.step == job.spec.role; });
        return step != wf->spec.process.root.end() && resetSet.contains("root." + step->name);
    };
    for (const auto& job : store.jobs()) {
        if (job.spec.workflow != id || !resetsJob(job) || isTerminal(job.state)) continue;
        if (job.state != JobState::queued || running.contains(job.id))
            return errorReply("wait for active job " + job.id + " to finish before retrying " + (job.spec.item.empty() ? job.spec.role : job.spec.item));
        superseded.push_back(job.id);
    }
    for (const auto& job : superseded) (void)doCancel(job);
    std::error_code ec;
    const WorkflowLayout layout{wf->spec.sandboxDir};
    for (const auto& n : resetSet) {
        if (isRootNode(n)) continue;   // a root step keeps no node directory: its jobs are hidden by the watermark
        const auto nd = layout.nodeDir(n);
        if (std::filesystem::is_directory(nd, ec)) {
            int archIdx = 1;
            while (std::filesystem::exists(nd / ("prior-retry-" + std::to_string(archIdx)), ec)) ++archIdx;
            const auto archDir = nd / ("prior-retry-" + std::to_string(archIdx));
            for (const auto& entry : std::filesystem::directory_iterator(nd, ec)) {
                const std::string name = entry.path().filename().string();
                if (name.starts_with("pass-")) {
                    std::filesystem::create_directories(archDir, ec);
                    std::filesystem::rename(entry.path(), archDir / name, ec);
                }
            }
        }
    }
    for (const auto& n : resetSet) {   // its passes begin again from 1: what was found, ruled and handed over before is history (the owner's word stands)
        if (isRootNode(n)) continue;
        if (const auto done = withdrawNode(layout.dir, n, "daemon", "the node is retried"); !done) logf("workflow %s: %s", id.c_str(), done.error().c_str());
        if (const auto cleared = withdrawSettledReviews(layout.dir, n); !cleared) logf("workflow %s: %s", id.c_str(), cleared.error().c_str());
    }
    const std::string afterJobId = store.jobs().empty() ? std::string{} : store.jobs().back().id;
    if (stopAfter.empty() && wf->state == WorkflowState::paused && wf->note.starts_with("paused by request")) stopAfter = wf->spec.stopAfter;   // as in resume
    const std::vector<std::string> resetVec(resetSet.begin(), resetSet.end());
    // What was asked about a node before it was reset is answered by resetting it: an open blocker would go on holding it.
    std::vector<std::string> settled;
    for (const auto& r : wf->requests)
        if (r.status == "open" && (r.kind == "blocker" || r.kind == "escalation") && r.scope.size() == 1 && resetSet.contains(r.scope[0])) settled.push_back(r.id);
    for (const auto& rid : settled)   // recorded as answered only: an answer's guidance would go into the fresh attempt as if the owner had said it
        record("workflowRequestAnswered", wfbody::requestAnswered(id, rid, std::string{kNodeRetried}, "retry", harness ? "harness" : "user"));
    record("workflowResumed", wfbody::resumed(id, stopAfter, afterJobId, resetVec));
    if (const WorkflowRecord* now = wfStore.find(id)) clearFinishStatus(*now);
    // Record scoped owner guidance after archiving the old passes and before any replacement job is admitted.
    for (const auto& [node, text] : guidance) {
        RequestRecord request;
        request.kind = "requirement";
        request.from = harness ? "harness" : "user";
        request.title = (harness ? "Enhancement of " : "Guidance for retry of ") + node;
        request.detail = text;
        request.scope = {node};
        const auto rid = raiseRequest(id, std::move(request));
        if (const auto error = answerRequest(id, rid, text, "retry", harness ? "harness" : "user"); !error.empty())
            return errorReply(error);
    }
    advanceWorkflows();
    json::Writer w;
    w.beginObject().kvBool("ok", true).kv("id", id).key("retried").beginArray();
    for (const auto& n : resetVec) w.str(n);
    w.endArray().endObject();
    return w.take();
}

std::string Daemon::Impl::workflowIdForJournalRecord(std::string_view type, std::string_view body) const
{
    std::string id;
    try {
        json::withObject(body, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                if (json::keyOf(f) == "id") { id = json::toString(f.value()); break; }
            }
        });
    } catch (const simdjson::simdjson_error&) {
        return {};
    }
    if (id.empty()) return {};
    if (type.starts_with("workflow")) return id;
    if (type.starts_with("job")) {
        if (const JobRecord* j = store.find(id)) return j->spec.workflow;
    }
    return {};
}

void Daemon::Impl::syncWorkflowProjection(const std::string& wfId, std::uint64_t seq)
{
    if (wfId.empty()) return;
    const WorkflowRecord* wf = wfStore.find(wfId);
    if (!wf || wf->spec.sandboxDir.empty()) return;
    DaemonWorkflowStore& ws = wfStores[wfId];
    if (!ws.orchWriter) {
        ws.storeDir = std::filesystem::path{wf->spec.sandboxDir} / "store";
        ws.orchWriter = std::make_unique<RunStoreWriter>(ws.storeDir / "orchestration.ndjson", wf->id, "daemon");
        if (!sub0canvas::findSubscription(ws.orchWriter->store(), "daemon-scheduler")) {
            sub0canvas::SubscriptionQuery q;
            q.layers = {"orchestration", "control", "issues", "bench"};
            q.hiddenTagPrefixes.clear();
            (void)sub0canvas::subscribe(ws.orchWriter->store(), "daemon-scheduler", "daemon", q, 0);
        }
    }
    if (seq > 0) ws.lastJournalSeq = std::max(ws.lastJournalSeq, seq);
    else if (ws.lastJournalSeq == 0 && !journal.records().empty()) ws.lastJournalSeq = journal.records().back().seq;
    (void)syncOrchestrationStore(*ws.orchWriter, *wf, store, ws.lastJournalSeq);
}

void Daemon::Impl::consumeWorkflowInbox(const std::string& wfId)
{
    if (wfId.empty()) return;
    if (wfStores.find(wfId) == wfStores.end()) syncWorkflowProjection(wfId, 0);
    auto it = wfStores.find(wfId);
    if (it == wfStores.end() || !it->second.orchWriter) return;
    DaemonWorkflowStore& ws = it->second;

    auto files = runStoreEventFiles(ws.storeDir);
    std::erase(files, ws.storeDir / "orchestration.ndjson");
    const auto external = ws.externalFrontiers.refresh(files);
    auto& canvas = ws.orchWriter->store();
    auto seen = canvas.frontier();
    seen.join(external);
    if (seen == ws.lastInboxFrontier) return;

    // Inbox acknowledgement covers every held event, irrespective of its query.
    // The daemon already holds its own history; read only external writer frontiers.
    const auto* sub = sub0canvas::findSubscription(canvas, "daemon-scheduler");
    if (sub && std::ranges::any_of(seen.writers(), [&](const auto& writer) {
            return writer.second > std::max(sub->cursor, sub->seen.seen(writer.first));
        })) {
        json::Writer payload;
        payload.beginObject().kv("sub", "daemon-scheduler").kvRaw("frontier", seen.toJson()).endObject();
        (void)canvas.emit(std::string{sub0canvas::kAckKind}, "daemon-scheduler", payload.take());
    }
    // The acknowledgement itself advances our writer; avoid acknowledging it repeatedly.
    ws.lastInboxFrontier = canvas.frontier();
    ws.lastInboxFrontier.join(external);
}

RunDocument* Daemon::Impl::docForWorkflow(const std::string& wfId, const std::string& docPath, const std::optional<std::string>& seedIfMissing,
                                          std::string& errorOut)
{
    const WorkflowRecord* wf = wfStore.find(wfId);
    if (!wf) { errorOut = "no such workflow: " + wfId; return nullptr; }
    if (wf->spec.sandboxDir.empty()) { errorOut = "workflow " + wfId + " has no sandbox"; return nullptr; }

    std::string chosen = docPath;
    if (chosen.empty()) {
        if (wf->plan && !wf->plan->scaffold.empty()) chosen = wf->plan->scaffold.front().path;
        else chosen = "page";
    }
    const std::string key = wfId + "\n" + chosen;
    auto it = wfDocs.find(key);
    if (it != wfDocs.end() && it->second) return it->second.get();

    const std::filesystem::path sandbox{wf->spec.sandboxDir};
    auto opened = RunDocument::open(sandbox, wfId, chosen, sandbox / "store", seedIfMissing);
    if (!opened) { errorOut = opened.error(); return nullptr; }
    RunDocument* ptr = opened->get();
    wfDocs.emplace(key, std::move(*opened));
    return ptr;
}

std::string Daemon::Impl::doDocCommand(std::string_view cmd, const Request& req)
{
    if (req.id.empty()) return errorReply("document command requires workflow id");
    std::string path, region, writer, body, text, reason;
    std::optional<std::string> seedText;
    std::optional<std::int64_t> ttl;
    std::int64_t now = 0;
    int from = 0, to = 0;
    bool hasLines = false;
    if (!req.specJson.empty()) {
        try {
            json::withObject(req.specJson, [&](simdjson::ondemand::object& obj) {
                for (auto f : obj) {
                    const std::string_view k = f.unescaped_key();
                    auto v = f.value();
                    if (k == "path") path = json::toString(v);
                    else if (k == "region") region = json::toString(v);
                    else if (k == "writer") writer = json::toString(v);
                    else if (k == "body") body = json::toString(v);
                    else if (k == "text") text = json::toString(v);
                    else if (k == "reason") reason = json::toString(v);
                    else if (k == "initialText") seedText = json::toString(v);
                    else if (k == "ttl") ttl = v.get_int64();
                    else if (k == "now") now = v.get_int64();
                    else if (k == "from") { from = static_cast<int>(v.get_int64()); hasLines = true; }
                    else if (k == "to") { to = static_cast<int>(v.get_int64()); hasLines = true; }
                }
            });
        } catch (const simdjson::simdjson_error& e) {
            return errorReply(std::string{"malformed document spec: "} + e.what());
        }
    }
    if (now <= 0) {
        now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    }

    std::string err;
    RunDocument* doc = docForWorkflow(req.id, path, seedText, err);
    if (!doc) return errorReply(err);

    if (cmd == "docView") {
        const DocumentView v = doc->view(region, now);
        json::Writer w;
        w.beginObject().kvBool("ok", true).kv("revision", v.revision).kv("path", v.path).kv("text", v.text);
        if (v.regionText) w.kv("regionText", *v.regionText);
        w.key("claims").beginArray();
        for (const auto& c : v.claims) {
            w.beginObject().kv("id", c.id).kv("target", c.target).kv("holder", c.holder.writer)
                .kv("expires", static_cast<std::int64_t>(c.expires)).endObject();
        }
        w.endArray().endObject();
        return w.take();
    }
    if (writer.empty() || region.empty()) return errorReply(std::string{cmd} + " requires writer and region");

    if (cmd == "docClaim") {
        auto res = doc->claim(writer, region, now, ttl.value_or(300));
        if (!res) return errorReply(res.error());
        json::Writer w;
        w.beginObject().kvBool("ok", true).kv("claimId", res->id).kv("holder", res->holder.writer)
            .kv("expires", static_cast<std::int64_t>(res->expires)).endObject();
        return w.take();
    }
    if (cmd == "docRenew") {
        auto res = doc->renew(writer, region, now, ttl);
        if (!res) return errorReply(res.error());
        json::Writer w;
        w.beginObject().kvBool("ok", true).kv("claimId", res->id).kv("expires", static_cast<std::int64_t>(res->expires)).endObject();
        return w.take();
    }
    if (cmd == "docRelease") {
        auto res = doc->release(writer, region, now, reason);
        if (!res) return errorReply(res.error());
        json::Writer w;
        w.beginObject().kvBool("ok", true).endObject();
        return w.take();
    }
    if (cmd == "docCommit") {
        auto res = hasLines ? doc->commitRegionLines(writer, region, from, to, text, now) : doc->commitRegion(writer, region, body, now);
        if (!res) return errorReply(res.error());
        const auto lost = doc->checkNoLostCommits();
        json::Writer w;
        w.beginObject().kvBool("ok", true).kv("revision", res->revision)
            .kv("blockCarries", static_cast<std::int64_t>(res->blockCarriesEmitted))
            .kvBool("renewed", res->renewed)
            .key("lostRegions").beginArray();
        for (const auto& l : lost) w.str(l);
        w.endArray().endObject();
        return w.take();
    }
    return errorReply("unknown document command");
}

}  // namespace sub0squad
