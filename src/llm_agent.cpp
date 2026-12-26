#include "sub0squad/gate_records.hpp"
#include "job_args.hpp"
#include "agent_impl.hpp"
#include "sub0squad/prompts.hpp"
#include "model_calls.hpp"
#include "sub0squad/verdict.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/attempt_failure.hpp"

#include "sub0squad/edits.hpp"
#include "sub0squad/engine.hpp"
#include "sub0squad/event_channel.hpp"
#include "sub0squad/outline.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/policy.hpp"
#include "sub0canvas/turn_control.hpp"
#include "sub0squad/sandbox.hpp"
#include "sub0squad/stance.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/review.hpp"
#include "sub0squad/briefing.hpp"
#include "sub0squad/composer.hpp"

#include <algorithm>
#include <regex>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <thread>
#include <print>

namespace sub0squad {

namespace fs = std::filesystem;
using namespace agent;

static int llmAgent(const std::vector<std::string>& args)
{
    std::setvbuf(stdout, nullptr, _IOLBF, 0);  // a killed job must not lose what it already printed
    const fs::path dir = jobArg(args, "workflow-dir");
    const std::string itemId = jobArg(args, "item"), tier = jobArg(args, "tier", "local");
    const int attempt = std::atoi(jobArg(args, "attempt", "1").c_str());
    int maxTokens = std::atoi(jobArg(args, "max-tokens", "3000").c_str());
    int timeoutSec = std::atoi(jobArg(args, "timeout", "1700").c_str());
    const int repairTurns = std::max(0, std::atoi(jobArg(args, "repair-turns", "0").c_str()));  // extra turns after the first: run the tests, feed failures back, repeat
    const long sizeBudget = std::atol(jobArg(args, "size-budget", "0").c_str());  // plan phase: above this estimate an item with tests is handed back to be divided
    const std::string treatment = jobArg(args, "treatment", "baseline");  // baseline | index | planfirst (the card's shape)
    const std::string stance = jobArg(args, "stance", "baseline");        // baseline | specialist (who the worker is told it is: stance.hpp, docs/proving/experiments.md E1)
    if (!isKnownStance(stance)) { std::println(stderr, "llm-agent: --stance must be baseline or specialist"); return 64; }
    bool strategyThink = false;  // the manager's strategy for this item (written by the daemon): reasoning on and a bigger budget
    strategyThink = readArtefact(jobArg(args, "workflow-dir"), artefact::strategy, {jobArg(args, "item")}).find("\"think\":true") != std::string::npos;
    const auto began = std::chrono::steady_clock::now();

    if (tier == "frontier-stub") {  // no frontier provider exists: the stub tier is the reference implementation, recorded as a stub
        std::vector<std::string> a = {"--workflow-dir", dir.string(), "--item", itemId, "--tier", tier, "--attempt", std::to_string(attempt), "--delay-ms", "50"};
        return runMockAgent(a);
    }
    auto engine = EngineProfile::parse(jobArg(args, "engine"));
    if (!engine) { std::println(stderr, "llm-agent: {}", engine.error()); return 64; }
    if (strategyThink) {  // the manager chose to think harder about this item: reasoning on, room for it, and time for the longer reply
        engine->thinking = true;
        maxTokens = std::max(maxTokens, 6000);
        timeoutSec = std::max(timeoutSec, 3600);
        std::println("manager strategy: thinking on, {} token budget", maxTokens);
    }
    auto plan = Plan::fromJson(readArtefact(dir, artefact::plan, {}));
    if (!plan) { std::println(stderr, "llm-agent: {}", plan.error()); return 1; }
    WorkItem effective;
    if (const WorkItem* found = plan->find(itemId)) effective = *found;
    const WorkItem* item = plan->find(itemId) ? &effective : nullptr;
    if (!item) { std::println(stderr, "llm-agent: no item '{}'", itemId); return 1; }

    // ---- the prompt: a fixed system block, the work card, included files from accepted dependencies, and the previous failure only ----
    const ItemChecks checks{dir, *plan, itemId};
    const std::string system = systemBlock(workOf(*item), checks.brief(), stance);
    long testCount = 0;
    std::ostringstream card;
    card << buildCard(dir, *plan, *item, itemId, treatment, testCount, windowRoom(engine->contextTokens, 2));
    std::string feedback;
    std::map<std::string, std::string> baselineFiles;  // the best earlier version a retry starts from: its edits apply to these
    const std::string disputeText = takeDispute(dir, itemId, attempt);   // guidance for this item (a disputed test, a send-down, the manager): consumed once
    // Progress is never thrown away. Whatever this node's files looked like at their best is handed back, with the failure text, whether this is a retry, a redo after
    // guidance, or the first attempt of a part whose parent already tried (the draft from before the division). An attempt cut off at the token limit or crashing on a
    // syntax error still counts: it is the closest thing there is, and a fix to it is smaller than a rewrite. Edits then apply to these drafts.
    auto bestDraft = [&](const std::string& owner, const std::string& file, GateVerdict& said) -> std::string {
        const ItemVerdicts verdicts{dir, owner};
        int best = 1 << 30;
        std::string bestText;
        for (int k = 1; k <= std::max(12, attempt); ++k) {
            const std::string t = slurp(WorkflowLayout{dir}.passDir(owner, k) / "out" / file);
            if (t.empty()) continue;
            const GateVerdict v = verdicts.at(k);
            // The version that passed is what a dispute or a review sends back to be changed; a repair of it that failed since comes after it.
            if (v.passed()) { best = 1 << 30; bestText = t; said = v; continue; }
            // A draft that did not build ranks below every draft the tests judged (wrong-approach: attempts 6 and 7 once restarted from attempt 1's
            // non-compiling draft because its compiler error said "binding reference of type").
            if (v.rank() <= best) { best = v.rank(); bestText = t; said = v; }   // the latest on a tie, and the latest of those that could not be run
        }
        return bestText;
    };
    GateVerdict draftVerdict;
    std::string origin;
    {
        for (const auto& f : item->files) {
            GateVerdict said;
            std::string text = bestDraft(itemId, f, said);
            if (text.empty()) {   // a part's first attempt: the drafts of the item it was divided from, and of that item's parents
                for (std::string anc = itemId; text.empty() && anc.find('.') != std::string::npos;) {
                    anc = anc.substr(0, anc.rfind('.'));
                    text = bestDraft(anc, f, said);
                    if (!text.empty()) origin = anc;
                }
            }
            if (text.empty()) continue;
            baselineFiles[f] = text;
            if (draftVerdict.pass == 0) draftVerdict = said;
        }
        if (origin.empty()) {
            const DraftStart start = startFrom(checks, dir, itemId, draftVerdict, baselineFiles, attempt, !disputeText.empty());
            if (start.handsOn) {
                pinAccepted(*plan, *item, attempt, dir);
                handOn(dir, itemId, draftVerdict.pass, attempt);
                return 0;
            }
            draftVerdict = start.verdict;
        }
        std::string drafts;
        for (const auto& f : item->files) {
            const auto at = baselineFiles.find(f);
            if (at == baselineFiles.end()) continue;
            const std::string& text = at->second;
            drafts += "=== DRAFT: " + f + " (" + std::to_string(std::count(text.begin(), text.end(), '\n') + 1) + " lines) ===\n" +
                      fileView(f, text, draftVerdict.current() ? draftVerdict.text : std::string{}, windowRoom(engine->contextTokens, 2)) + "=== END DRAFT ===\n";
        }
        if (!drafts.empty())
            feedback = (draftVerdict.passed() ? renderPrompt("worker/accepted-draft") + "\n" :
                        origin.empty() ? std::string{"Your best earlier draft is below. It failed:\n"} : "An earlier draft from before '" + origin + "' was divided is below (it may be incomplete or wrong: keep what is right, fix the rest). It failed:\n") +
                       fitText(draftVerdict.told(), windowRoom(engine->contextTokens, 16)) + "\n" + drafts + "Change only what is needed and keep everything else. " + editSyntax() + "\n";
        else if (attempt > 1) feedback = "Your previous attempt produced nothing usable. Reply in the required file format.\n";
        if (!disputeText.empty()) feedback = disputeText + (feedback.empty() ? std::string{} : "\n" + feedback);
    }
    // A reviewer's findings of the last pass come after the gate's text (loop-core.md section 4.2); the scope block is asked for once per contract revision.
    const std::string findings = reviewFindingsFor(dir, itemId, attempt);
    if (!findings.empty()) feedback += (feedback.empty() ? "" : "\n") + findings;
    const std::string scopeMode = jobArg(args, "scope", "off");
    if (scopeMode != "off" && scopeMode != "echo" && scopeMode != "reviewed") { std::println(stderr, "llm-agent: --scope must be off, echo or reviewed"); return 64; }
    const bool askScope = scopeMode != "off" && [&] { const auto had = latestScope(dir, itemId, attempt - 1); return !had || had->contractRev != item->rev; }();
    if (askScope) feedback += (feedback.empty() ? "" : "\n") + scopeSyntax(*item);
    // ---- plan phase: size the work before writing any of it. Calibrated on the first real run: about 350 tokens plus 30 per test
    // (69 tests came to about 2,400 tokens). Too big for the budget and still divisible: exit 4 hands the item back to be divided.
    const long estimate = std::max(350 + 30 * testCount, 1200L * static_cast<long>(item->files.size()));  // tests-based, with a floor of about 1,200 tokens per file (the 9B wrote an engine of three files past 3,500)
    // Divide only when it pays (shouldDivide): the item cannot fit one attempt, or the time saved by running parts side by side beats the cost of the division.
    std::string capacity;
    bool divide = false;
    if (sizeBudget > 0 && attempt == 1 && feedback.empty() && testCount > 0 && std::count(itemId.begin(), itemId.end(), '.') < 2) {
        int idle = -1, total = 0;
        if (const auto sc = engineSlots(*engine)) { idle = sc->idle; total = sc->total; capacity = std::to_string(sc->idle) + " of " + std::to_string(sc->total) + " engine slots idle"; }
        divide = shouldDivide(estimate, sizeBudget, static_cast<long>(maxTokens) * 8 / 10, idle, total);
    }
    const long budget = sizeBudget;
    if (divide) {
        writeFile(WorkflowLayout{dir}.nodeDir(itemId) / "size.json", "{\"estimateTokens\":" + std::to_string(estimate) + ",\"budget\":" + std::to_string(budget) + ",\"configuredBudget\":" + std::to_string(sizeBudget) + ",\"capacity\":\"" + capacity + "\",\"tests\":" + std::to_string(testCount) + ",\"verdict\":\"split\"}\n");
        const auto told = writeArtefact(dir, artefact::gateText, {itemId, 1}, "PLAN PHASE: not attempted. Estimated " + std::to_string(estimate) + " completion tokens for " + std::to_string(testCount) + " tests, over the budget of " + std::to_string(sizeBudget) + ". Divide the item so each part is small.\n", "agent");
        if (!told) std::println(stderr, "llm-agent: {}", told.error());
        events::note("plan phase: estimated " + std::to_string(estimate) + " tokens against a budget of " + std::to_string(budget) + (capacity.empty() ? std::string{} : " (" + capacity + ")") + ": split before implementing");
        std::println("size verdict: split (estimate {} tokens for {} tests, budget {}; {})", estimate, testCount, budget, capacity.empty() ? "capacity unknown" : capacity);
        recordAttemptFailure(WorkflowLayout{dir}.passDir(itemId, 1), "agent", FailureClass::oversize, "plan phase: not attempted; estimated " + std::to_string(estimate) + " completion tokens against a budget of " + std::to_string(budget));
        return 4;
    }
    const std::string executor = jobArg(args, "executor", "session");
    if (executor != "session" && executor != "canvas") { std::println(stderr, "llm-agent: --executor must be session or canvas (forked sections are the llm-fork command)"); return 64; }
    if (executor == "canvas") {   // docs/architecture/canvas.md slice 0: the attempt runs on a revisioned canvas
        AttemptContext ctx;
        ctx.dir = dir; ctx.itemId = itemId; ctx.tier = tier; ctx.treatment = treatment; ctx.stance = stance;
        ctx.attempt = attempt; ctx.maxTokens = maxTokens; ctx.timeoutSec = timeoutSec; ctx.repairTurns = repairTurns;
        ctx.engine = *engine; ctx.plan = &*plan; ctx.item = item;
        ctx.card = card.str(); ctx.guidance = disputeText + (findings.empty() ? "" : (disputeText.empty() ? "" : "\n") + findings);
        ctx.baselineFiles = baselineFiles; ctx.draftVerdict = draftVerdict; ctx.draftOrigin = origin;
        ctx.began = began;
        return runCanvasAttempt(ctx);
    }
    const std::string user = card.str() + (feedback.empty() ? "" : "\n" + feedback);

    bool est1 = false, est2 = false, est3 = false;
    const long tSystem = countTokens(*engine, system, est1), tCard = countTokens(*engine, card.str(), est2), tFeedback = feedback.empty() ? 0 : countTokens(*engine, feedback, est3);
    events::progress(0, 2, "waiting for the engine");
    events::metric("tokens.system", static_cast<double>(tSystem));
    events::metric("tokens.card", static_cast<double>(tCard));
    events::metric("tokens.feedback", static_cast<double>(tFeedback));

    std::string userFinal = user;
    long extraIn = 0, extraOut = 0;
    if (treatment == "planfirst") {  // a focusing step: a short plan first, then the code written against that plan
        auto plan1 = chatComplete(*engine, system, card.str() + "\nBefore writing any code, reply with a short plan only (at most 120 words, no code): the structure you will use and the tricky cases you must handle.", 300, -1, timeoutSec);
        if (plan1) { userFinal = user + "\nYour plan:\n" + plan1->content + "\nNow write the complete files.\n"; extraIn = plan1->promptTokens; extraOut = plan1->completionTokens; }
    }
    const fs::path attemptDir = WorkflowLayout{dir}.passDir(itemId, attempt);
    pinAccepted(*plan, *item, attempt, dir);
    const fs::path out = attemptDir / "out";
    std::error_code ec;
    fs::remove_all(out, ec);
    fs::create_directories(out, ec);
    std::set<std::string> allowed(item->files.begin(), item->files.end());

    ModelCalls model(dir, "item-" + itemId + "-a" + std::to_string(attempt));
    const fs::path& storeDir = model.storeDir();
    RunStoreWriter* const runStore = model.store();

    // The agent checks its own work: write the files, run the item's tests (the same gate, without publishing), and on failure continue the
    // SAME conversation with the failure excerpt, up to `repairTurns` more times. Only then is it done.
    std::vector<ChatMessage> convo = {{"system", system}, {"user", userFinal}};
    // Keep the conversation flat: the system block, the card, and only the latest reply with its feedback. Older replies are stale copies of the files, and a
    // reply cut off at the token limit is not repeated at all (the first real run overflowed its 8,192 token slot on the second turn).
    auto continueWith = [&](const std::string& assistantText, bool cutOff, const std::string& userText) {
        convo.resize(2);
        convo.push_back({"assistant", cutOff ? std::string{"[your previous reply was cut off at the token limit and is not repeated here]"} : assistantText});
        convo.push_back({"user", userText});
    };
    double totIn = static_cast<double>(extraIn), totOut = static_cast<double>(extraOut), lastWork = 0, decodeTps = 0, prefillTps = 0;
    int turns = 0;
    bool verified = false, haveFiles = false;
    std::string lastFinish, lastGate, previousFiles;
    bool stagnated = false;
    // A refusal recorded; true when it is the same one again, which ends the self-check loop: the ladder decides with that evidence.
    const auto refusedAgain = [&](const ModelCall& call, const RefusedReply& refusal) {
        if (model.refused(call, refusal) < kRefusalsToStop) return false;
        stagnated = true;
        recordVerdictInStore(runStore, storeDir, itemId, "", attempt, call.turn, "stagnated: refused for the same thing again: " + refusal.reason);
        std::println("turn {}: the same refusal again: stopped (stagnated)", call.turn);
        return true;
    };
    std::size_t lastFiles = 0, lastRejected = 0;
    int continuations = 0, aborts = 0, concernCount = 0, concernOnly = 0;
    std::vector<Concern> raised;   // every concern of this attempt: the job's result (stance.hpp)
    ReadAllowance reads;           // what this attempt has read, and what reading it again costs
    std::optional<TokenScale> scale;   // the engine's characters per token, measured once when a view first needs it
    std::string partialReply;                            // a reply cut off at the token limit, so far: the next reply is appended to it
    std::map<std::string, std::string> currentFiles = baselineFiles;  // the files of the latest turn (or the best earlier attempt): what an edit applies to
    int turnLimit = repairTurns;   // continuing a cut-off file does not use up a repair turn
    for (int turn = 0; turn <= turnLimit; ++turn) {
        events::progress(turn, turnLimit + 1, turn == 0 ? "generating" : "repairing");
        EngineProfile turnEngine = *engine;
        if (engine->seed >= 0) {  // a reproducible run: one derived seed per (item, attempt, turn), so retries differ from each other but a rerun replays them
            std::uint64_t h = 1469598103934665603ull ^ static_cast<std::uint64_t>(engine->seed);
            for (const char c : itemId + "#" + std::to_string(attempt) + "#" + std::to_string(turn)) { h ^= static_cast<unsigned char>(c); h *= 1099511628211ull; }
            turnEngine.seed = static_cast<long long>(h & 0x7fffffffull);
            std::println("seed for turn {}: {} (run seed {})", turn, turnEngine.seed, engine->seed);
        }
        const std::string callKey = "call/" + itemId + "/a" + std::to_string(attempt) + "/t" + std::to_string(turn);
        // Early abort (row 34): the reply is judged while it streams and cancelled when it is going wrong in a known way (twice at most per attempt).
        Runaway runaway;
        const StreamGuard guard = [&](const std::string& soFar) { runaway = detectRunaway(partialReply + soFar, currentFiles); return static_cast<bool>(runaway); };
        const ModelCall modelCall{callKey, itemId + " a" + std::to_string(attempt) + " t" + std::to_string(turn), itemId, "", std::string{toString(workOf(*item))}, attempt, turn};
        auto reply = model.ask(turnEngine, convo, modelCall, maxTokens, timeoutSec, {}, aborts < 2 ? guard : StreamGuard{});
        if (!reply) {
            recordActivityTouch(runStore, "agent", itemId, std::string{toString(workOf(*item))}, itemId, "", attempt, callKey,
                                "shown", "refused", "", "", 0, 0, itemId, reply.error());
            std::println(stderr, "llm-agent: engine call failed: {}", reply.error());
            if (!haveFiles) { recordAttemptFailure(attemptDir, "agent", providerStopped().value_or(FailureClass::engineUnavailable), "the engine call of turn " + std::to_string(turn) + " failed: " + reply.error()); return 2; }
            break;  // keep the files of the earlier turn
        }
        ++turns;
        recordCall(attemptDir, turn, engine->name, *reply);   // one record per engine call: `run coverage` counts these (backbone review D3)
        if (reply->finishReason == "aborted") {
            ++aborts;
            ++turnLimit;   // nothing was applied: the re-prompt is not a repair turn
            partialReply.clear();
            recordVerdictInStore(runStore, storeDir, itemId, "", attempt, turn, "cancelled while streaming (" + runaway.kind + ") after " + std::to_string(reply->content.size()) + " characters");
            std::println("turn {}: cancelled early ({})", turn, runaway.kind);
            events::note("reply cancelled early: " + runaway.kind);
            // No stop on a repeat: the third reply is let through unguarded, since the guard itself may be what is wrong.
            (void)model.refused(modelCall, {.kind = "reply-cancelled", .reason = runaway.instruction, .reply = reply->content, .same = runaway.kind});
            continueWith("[your previous reply was stopped and is not repeated here]", false, runaway.instruction);
            continue;
        }
        // A cut-off EDIT reply is continued by appending, like a cut-off file (row 34); the overlap a continuation repeats is trimmed (row 35).
        if (!partialReply.empty()) { reply->content = joinContinuation(partialReply, reply->content); partialReply.clear(); }
        // Concerns (stance.hpp) come out before the reply is read as files or edits: recorded, never applied, never counted as stray prose.
        if (const auto concerns = takeConcerns(reply->content); !concerns.empty()) {
            concernCount += static_cast<int>(concerns.size());
            (void)recordConcerns(dir, itemId, attempt, itemId, turn, concerns);
            raised.insert(raised.end(), concerns.begin(), concerns.end());
            publishConcerns(raised);
            recordVerdictInStore(runStore, storeDir, itemId, "", attempt, turn, std::to_string(concerns.size()) + " concern(s) recorded in concerns.md");
            events::note("worker raised " + std::to_string(concerns.size()) + " concern(s)");
            std::println("turn {}: {} concern(s) recorded", turn, concerns.size());
            if (reply->content.find("=== ") == std::string::npos) {   // concerns and no work: acknowledged; the first such reply costs no repair turn
                if (++concernOnly == 1) ++turnLimit;
                if (turn == turnLimit) break;
                continueWith(reply->content, false, concernAcknowledgement(concerns));
                continue;
            }
        }
        if (askScope) {   // the author's own reading of its statements: written beside its files, checked by the engine (`scopeProblems`)
            if (const auto scope = takeScope(reply->content, *item)) {
                (void)writeFile(attemptDir / "scope.json", toJson(*scope));
                recordVerdictInStore(runStore, storeDir, itemId, "", attempt, turn, "scope.json written: " + std::to_string(scope->statements.size()) + " statement(s) in the author's words");
            }
        }
        const auto replyBlocks = parseCanvasReply(reply->content);
        if (reply->finishReason == "length" && !replyBlocks.error.empty() && continuations < 3) {
            ++continuations;
            ++turnLimit;
            partialReply = reply->content;
            recordVerdictInStore(runStore, storeDir, itemId, "", attempt, turn, "continued an incomplete reply: " + replyBlocks.error);
            continueWith(reply->content, true, continuationPrompt(partialReply) +
                                                "\nContinue the open block and finish it with the original closing marker.");
            continue;
        }
        if (replyBlocks.error.empty() && !replyBlocks.hasEdits()) {
            const auto& requests = replyBlocks.reads;
            if (!requests.empty()) {
                std::string answer;
                std::size_t notFound = 0;
                bool fresh = false;
                const auto project = projectFiles(checks.startingFiles(), *plan, dir, itemId);
                for (const auto& rq : requests) {
                    const auto shown = resolveRead(rq, currentFiles, project, projectReadRoom(engine->contextTokens, maxTokens));
                    answer += shown.text;
                    fresh = reads.note(rq, shown) || fresh;
                    if (!shown.found) ++notFound;
                }
                // The one read rule of every worker (view.hpp): free while it shows something new, free once when it only repeats, then a turn each.
                const bool costs = reads.spend(fresh);
                if (!costs) ++turnLimit;
                recordVerdictInStore(runStore, storeDir, itemId, "", attempt, turn, "read request: " + std::to_string(requests.size() - notFound) + " region(s) shown" + (notFound ? ", " + std::to_string(notFound) + " not found" : std::string{}) + (fresh ? "" : ", all of them shown before") + (costs ? ", counted as a turn" : ", no repair turn used"));
                std::println("turn {}: read request answered ({} region(s)){}", turn, requests.size(), costs ? ", turn spent" : "");
                if (turn == turnLimit) break;
                continueWith(reply->content, false, answer + renderPrompt("worker/after-read", {{"fresh", fresh}, {"costs", !fresh && costs}, {"repeat", !fresh && !costs}}));
                continue;
            }
        }
        std::map<std::string, std::string> files;
        std::size_t fileChars = 0;
        std::string leftOut;   ///< the parts of this reply that could not apply, for the next turn
        if (!replyBlocks.error.empty() || replyBlocks.hasEdits()) {
            Canvas draft;
            for (const auto& [path, text] : currentFiles) draft.addFile(path, text);
            auto applied = applyReply(draft, replyBlocks, {allowed, itemId, true});   // a part that cannot apply never costs the ones beside it
            if (applied && !applied->skipped.empty()) {
                for (const auto& part : applied->skipped) leftOut += "- " + part + "\n";
                recordVerdictInStore(runStore, storeDir, itemId, "", attempt, turn, "parts of the reply were not applied:\n" + leftOut);
                if (draft.files() == currentFiles) applied = std::unexpected("no part of it applied:\n" + leftOut);
            }
            if (!applied) {
                recordVerdictInStore(runStore, storeDir, itemId, "", attempt, turn, "the reply could not be applied: " + applied.error());
                std::println("turn {}: reply rejected: {}", turn, applied.error());
                if (refusedAgain(modelCall, {.kind = "apply-failed", .reason = applied.error(), .reply = reply->content}) || turn == turnLimit) break;
                continueWith(reply->content, reply->finishReason == "length", "Your reply could not be applied: " + applied.error() + ". " + fileSyntax());
                continue;
            }
            files = draft.files();
            if (!replyBlocks.transactions.empty() || !replyBlocks.searchEdits.empty())
                fileChars = reply->content.size();
            else
                for (const auto& [path, text] : replyBlocks.wholeFiles) fileChars += text.size();
        }
        totIn += static_cast<double>(reply->promptTokens);
        totOut += static_cast<double>(reply->completionTokens);
        const double totalChars = std::max<double>(1.0, static_cast<double>(reply->content.size() + reply->reasoningChars));  // thinking is overhead, not deliverable
        lastWork = static_cast<double>(reply->completionTokens) * static_cast<double>(fileChars) / totalChars;
        if (reply->predictedMs > 0) decodeTps = static_cast<double>(reply->completionTokens) / (reply->predictedMs / 1000.0);
        if (reply->promptMs > 0) prefillTps = static_cast<double>(reply->promptTokens) / (reply->promptMs / 1000.0);
        lastFinish = reply->finishReason; lastFiles = files.size(); lastRejected = 0;
        std::println("turn {}, engine {}: {} prompt tokens (system {}, card {}, feedback {}), {} completion tokens, finish={}, {} file(s), {} rejected chars", turn, engine->name, reply->promptTokens, tSystem, tCard, tFeedback, reply->completionTokens, reply->finishReason, files.size(), lastRejected);
        if (files.empty()) {
            const std::string none = "no usable files in the reply (finish " + reply->finishReason + ")";
            recordVerdictInStore(runStore, storeDir, itemId, "", attempt, turn, none);
            if (refusedAgain(modelCall, {.kind = "empty-files", .reason = none, .reply = reply->content}) || turn == turnLimit) break;
            continueWith(reply->content, reply->finishReason == "length", std::string{reply->finishReason == "length" ? "Your reply was cut off at the token limit before it finished. Write less: shorter code, no comments, fewer helpers. " : ""} + "Your reply contained none of the requested files. " + fileSyntax());
            continue;
        }
        model.accepted(modelCall);   // files the tests can judge: what they say of them is no refusal
        std::string filesKey;
        for (const auto& [path, text] : files) filesKey += path + "\n" + text + "\n";
        if (turn > 0 && filesKey == previousFiles) {  // the same files again: another turn would repeat the same mistake, hand the item back to the ladder
            stagnated = true;
            recordVerdictInStore(runStore, storeDir, itemId, "", attempt, turn, "stagnated: the repair turn returned identical files, so the self-check loop stopped");
            events::note("stagnated: the repair turn returned identical files");
            std::println("turn {} returned files identical to the previous turn: stopping the self-check loop (stagnated)", turn);
            break;
        }
        previousFiles = filesKey;
        fs::remove_all(out, ec);
        fs::create_directories(out, ec);
        for (const auto& [path, text] : files) if (!writeFile(out / path, text)) { std::println(stderr, "llm-agent: cannot write {}", path); return 1; }
        for (const auto& [path, text] : files)
            recordActivityTouch(runStore, "agent", itemId, std::string{toString(workOf(*item))}, itemId, "", attempt,
                                "call/" + itemId + "/a" + std::to_string(attempt) + "/t" + std::to_string(turn),
                                "edit", "committed", path);
        haveFiles = true;
        currentFiles = files;
        if (!checks.canGate()) break;
        const int rc = checks.gate(attempt);
        lastGate = readArtefact(dir, artefact::gateText, {itemId, attempt});
        recordVerdictInStore(runStore, storeDir, itemId, "", attempt, turn, rc == 0 ? "self-check passed: the item's tests pass" : lastGate);
        events::note(rc == 0 ? "self-check passed" : "self-check failed");
        if (rc == 0) { verified = true; break; }
        if (turn == turnLimit) break;
        // The files as they now stand, numbered so the fix can name lines, as the one view shows them (view.hpp). The composer gives them the room the window
        // has after what is already in the conversation and the reply, then the gate's text gives way, never part of a line.
        if (!scale) scale = tokenScale(*engine, convo[0].content + convo[1].content, dir);
        const auto count = [&](std::string_view text) { return scale->tokens(text); };
        const auto draftsAt = [&](std::size_t room) {
            ViewInput input;
            input.attempt = currentFiles;
            for (const auto& [path, text] : currentFiles) input.own.push_back(path);
            const RenderedView view = renderView(input, {lastGate, {}}, {0, room, *scale});
            std::string drafts;
            for (const auto& path : input.own) drafts += "=== DRAFT: " + path + " ===\n" + view.own.at(path) + "=== END DRAFT ===\n";
            return drafts;
        };
        const std::size_t budget = turnBudget(engine->contextTokens, maxTokens), before = count(convo[0].content) + count(convo[1].content);
        const std::size_t room = budget > before ? budget - before : 0, floor = scale->tokens(std::string(800, ' ')) * currentFiles.size();
        const std::string gateText = fitText(lastGate, windowRoom(engine->contextTokens, 16));
        const Composed composed = compose({{"lead", std::string{reply->finishReason == "length" ? "Your reply was cut off at the token limit, so the file is incomplete. " : ""} +
                                                        (leftOut.empty() ? std::string{} : "Not applied from your reply:\n" + leftOut) + "Your files were checked by running the tests and failed:\n", 9, 0, {}},
                                           {"gate", gateText, 2, 0, {}},
                                           {"view", draftsAt(room), 1, floor, draftsAt},
                                           {"closer", "Fix exactly these failures. " + std::string{editSyntax()}, 9, 0, {}}},
                                          std::max(room, floor), count);
        std::ofstream(attemptDir / "compose.ndjson", std::ios::app | std::ios::binary) << composeLine(turn + 1, composed.record, lastGate, budget, composed.over) << '\n';
        // The earlier reply is not repeated: the numbered files are the current state, and a long edit reply would only crowd the window.
        continueWith("[your previous reply is not repeated: the files as they now stand are shown below]", false,
                     composed.texts[0] + composed.texts[1] + "\n" + composed.texts[2] + composed.texts[3]);
    }
    events::metric("tokens.in", totIn);
    events::metric("tokens.out", totOut);
    events::metric("tokens.work", lastWork);
    events::metric("tokens.waste", totOut - lastWork);
    events::metric("agent.turns", static_cast<double>(turns));
    events::metric("agent.selfcheck_passed", verified ? 1.0 : 0.0);
    events::metric("agent.stagnated", stagnated ? 1.0 : 0.0);
    events::metric("agent.concerns", static_cast<double>(concernCount));
    if (decodeTps > 0) events::metric("engine.decode_tps", decodeTps);
    if (engine->leavesMachine()) events::metric("engine.off_machine", 1.0);
    if (prefillTps > 0) events::metric("engine.prefill_tps", prefillTps);
    if (const std::size_t supplied = checks.scaffoldBytes()) events::metric("harness.bytes", static_cast<double>(supplied));
    std::println("done after {} turn(s): {}self-check {}, finish={}, {} file(s), {} rejected chars", turns, stagnated ? "stagnated, " : "", verified ? "passed" : "not passed", lastFinish, lastFiles, lastRejected);
    if (!haveFiles) {
        std::println(stderr, "llm-agent: no turn produced the requested files");
        recordAttemptFailure(attemptDir, "agent", FailureClass::formatError, "no reply held the requested files in the reply format: " + std::to_string(turns) + " turn(s), last finish " + lastFinish);
        return 3;
    }
    events::progress(turnLimit + 1, turnLimit + 1, "written");
    {
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
        std::ostringstream m;
        m << "{\"treatment\":\"" << treatment << "\",\"stance\":\"" << stance << "\",\"concerns\":" << concernCount << ",\"engine\":\"" << engine->name << "\",\"offMachine\":" << (engine->leavesMachine() ? "true" : "false") << ",\"tokensIn\":" << totIn << ",\"tokensOut\":" << totOut
          << ",\"tokensWork\":" << static_cast<long>(lastWork) << ",\"turns\":" << turns << ",\"selfcheck\":" << (verified ? "true" : "false") << ",\"seconds\":" << secs << "}";
        writeFile(attemptDir / "agent.json", m.str());
    }
    if (!verified && lastFinish == "length") {   // cut off at the token limit and not passing: it does not fit one attempt, so hand it back to be divided at once
        events::note("reply cut off at the token limit: the item is too big for one attempt");
        std::println("size verdict: split (the reply was cut off at the {} token limit)", maxTokens);
        recordAttemptFailure(attemptDir, "agent", FailureClass::oversize, "the reply was cut off at the " + std::to_string(maxTokens) + " token limit and the item's tests do not pass: it does not fit one attempt");
        return 4;
    }
    return 0;
}

int runLlmAgent(const std::vector<std::string>& args)
{
    return agent::providerBound([&] { return llmAgent(args); });
}

}  // namespace sub0squad
