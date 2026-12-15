#include "agent_impl.hpp"
#include "sub0squad/verdict.hpp"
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

namespace sub0squad {

namespace fs = std::filesystem;
using namespace agent;

int runLlmAgent(const std::vector<std::string>& args)
{
    std::setvbuf(stdout, nullptr, _IOLBF, 0);  // a killed job must not lose what it already printed
    const fs::path dir = arg(args, "workflow-dir");
    const std::string itemId = arg(args, "item"), tier = arg(args, "tier", "local");
    const int attempt = std::atoi(arg(args, "attempt", "1").c_str());
    int maxTokens = std::atoi(arg(args, "max-tokens", "3000").c_str());
    int timeoutSec = std::atoi(arg(args, "timeout", "1700").c_str());
    const int repairTurns = std::max(0, std::atoi(arg(args, "repair-turns", "0").c_str()));  // extra turns after the first: run the tests, feed failures back, repeat
    const long sizeBudget = std::atol(arg(args, "size-budget", "0").c_str());  // plan phase: above this estimate an item with tests is handed back to be divided
    const std::string treatment = arg(args, "treatment", "baseline");  // baseline | index | planfirst (the card's shape)
    const std::string stance = arg(args, "stance", "baseline");        // baseline | specialist (who the worker is told it is: stance.hpp, docs/proving/experiments.md E1)
    if (!isKnownStance(stance)) { std::fprintf(stderr, "llm-agent: --stance must be baseline or specialist\n"); return 64; }
    bool strategyThink = false;  // the manager's strategy for this item (written by the daemon): reasoning on and a bigger budget
    { std::ifstream sf(fs::path(arg(args, "workflow-dir")) / "items" / arg(args, "item") / "strategy.json"); std::stringstream sss; sss << sf.rdbuf(); strategyThink = sss.str().find("\"think\":true") != std::string::npos; }
    const auto began = std::chrono::steady_clock::now();

    if (tier == "frontier-stub") {  // no frontier provider exists: the stub tier is the reference implementation, recorded as a stub
        std::vector<std::string> a = {"--workflow-dir", dir.string(), "--item", itemId, "--tier", tier, "--attempt", std::to_string(attempt), "--delay-ms", "50"};
        return runMockAgent(a);
    }
    auto engine = EngineProfile::parse(arg(args, "engine"));
    if (!engine) { std::fprintf(stderr, "llm-agent: %s\n", engine.error().c_str()); return 64; }
    if (strategyThink) {  // the manager chose to think harder about this item: reasoning on, room for it, and time for the longer reply
        engine->thinking = true;
        maxTokens = std::max(maxTokens, 6000);
        timeoutSec = std::max(timeoutSec, 3600);
        std::printf("manager strategy: thinking on, %d token budget\n", maxTokens);
    }
    auto plan = Plan::fromJson(slurp(dir / "plan.json"));
    if (!plan) { std::fprintf(stderr, "llm-agent: %s\n", plan.error().c_str()); return 1; }
    WorkItem effective;
    if (const WorkItem* found = plan->find(itemId)) effective = *found;
    const WorkItem* item = plan->find(itemId) ? &effective : nullptr;
    if (item) (void)readCardOverride(dir / "items" / itemId / "card-override.json", effective.card);  // a rearchitect job rewrote the card
    if (!item) { std::fprintf(stderr, "llm-agent: no item '%s'\n", itemId.c_str()); return 1; }

    // ---- the prompt: a fixed system block, the work card, included files from accepted dependencies, and the previous failure only ----
    const ItemChecks checks{dir, *plan, itemId};
    const std::string system = systemBlock(workOf(*item), checks.brief(), stance);
    long testCount = 0;
    std::ostringstream card;
    card << buildCard(dir, *plan, *item, itemId, treatment, testCount);
    std::string feedback;
    std::map<std::string, std::string> baselineFiles;  // the best earlier version a retry starts from: its edits apply to these
    const std::string disputeText = takeDispute(dir, itemId, attempt);   // guidance for this item (a disputed test, a send-down, the manager): consumed once
    // Progress is never thrown away. Whatever this node's files looked like at their best is handed back, with the failure text, whether this is a retry, a redo after
    // guidance, or the first attempt of a part whose parent already tried (the draft from before the division). An attempt cut off at the token limit or crashing on a
    // syntax error still counts: it is the closest thing there is, and a fix to it is smaller than a rewrite. Edits then apply to these drafts.
    auto bestDraft = [&](const std::string& owner, const std::string& file, std::string& gateOut) -> std::string {
        int bestFail = 1 << 30;
        std::string bestText;
        for (int k = 1; k <= 12; ++k) {
            const fs::path d = dir / "items" / owner / ("attempt-" + std::to_string(k));
            const std::string t = slurp(d / "out" / file);
            if (t.empty()) continue;
            const std::string g = slurp(d / "gate.txt");
            if (g.rfind("GATE PASS", 0) == 0) continue;
            // A draft that did not build ranks below every draft the tests judged (wrong-approach: attempts 6 and 7 once restarted from attempt 1's
            // non-compiling draft because its compiler error said "binding reference of type").
            const int counted = gateTestCounts(g).first;
            const int f = counted >= 0 ? counted : 1 << 29;
            if (f <= bestFail) { bestFail = f; bestText = t; gateOut = g; }   // fewest failing tests; the latest on a tie, and the latest of those that could not be run
        }
        return bestText;
    };
    std::string draftGate, origin;
    {
        std::string drafts;
        for (const auto& f : item->files) {
            std::string g, text = bestDraft(itemId, f, g);
            if (text.empty()) {   // a part's first attempt: the drafts of the item it was divided from, and of that item's parents
                for (std::string anc = itemId; text.empty() && anc.find('.') != std::string::npos;) {
                    anc = anc.substr(0, anc.rfind('.'));
                    text = bestDraft(anc, f, g);
                    if (!text.empty()) origin = anc;
                }
            }
            if (text.empty()) continue;
            drafts += "=== DRAFT: " + f + " (" + std::to_string(std::count(text.begin(), text.end(), '\n') + 1) + " lines) ===\n" + draftView(f, text, g, 9000) + "=== END DRAFT ===\n";
            baselineFiles[f] = text;
            if (draftGate.empty()) draftGate = g;
        }
        if (!drafts.empty())
            feedback = (origin.empty() ? std::string{"Your best earlier draft is below. It failed:\n"} : "An earlier draft from before '" + origin + "' was divided is below (it may be incomplete or wrong: keep what is right, fix the rest). It failed:\n") +
                       clip(draftGate, 1200) + "\n" + drafts + "Change only what is needed and keep everything else. " + editSyntax() + "\n";
        else if (attempt > 1) feedback = "Your previous attempt produced nothing usable. Reply in the required file format.\n";
        if (!disputeText.empty()) feedback = disputeText + (feedback.empty() ? std::string{} : "\n" + feedback);
    }
    // A reviewer's findings of the last pass come after the gate's text (loop-core.md section 4.2); the scope block is asked for once per contract revision.
    const std::string findings = reviewFindingsFor(dir, itemId, attempt);
    if (!findings.empty()) feedback += (feedback.empty() ? "" : "\n") + findings;
    const std::string scopeMode = arg(args, "scope", "off");
    if (scopeMode != "off" && scopeMode != "echo" && scopeMode != "reviewed") { std::fprintf(stderr, "llm-agent: --scope must be off, echo or reviewed\n"); return 64; }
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
        writeFile(dir / "items" / itemId / "size.json", "{\"estimateTokens\":" + std::to_string(estimate) + ",\"budget\":" + std::to_string(budget) + ",\"configuredBudget\":" + std::to_string(sizeBudget) + ",\"capacity\":\"" + capacity + "\",\"tests\":" + std::to_string(testCount) + ",\"verdict\":\"split\"}\n");
        writeFile(dir / "items" / itemId / "attempt-1" / "gate.txt", "PLAN PHASE: not attempted. Estimated " + std::to_string(estimate) + " completion tokens for " + std::to_string(testCount) + " tests, over the budget of " + std::to_string(sizeBudget) + ". Divide the item so each part is small.\n");
        events::note("plan phase: estimated " + std::to_string(estimate) + " tokens against a budget of " + std::to_string(budget) + (capacity.empty() ? std::string{} : " (" + capacity + ")") + ": split before implementing");
        std::printf("size verdict: split (estimate %ld tokens for %ld tests, budget %ld; %s)\n", estimate, testCount, budget, capacity.empty() ? "capacity unknown" : capacity.c_str());
        recordAttemptFailure(dir / "items" / itemId / "attempt-1", "agent", "oversize", "plan phase: not attempted; estimated " + std::to_string(estimate) + " completion tokens against a budget of " + std::to_string(budget));
        return 4;
    }
    const std::string executor = arg(args, "executor", "session");
    if (executor != "session" && executor != "canvas") { std::fprintf(stderr, "llm-agent: --executor must be session or canvas (forked sections are the llm-fork command)\n"); return 64; }
    if (executor == "canvas") {   // docs/architecture/canvas.md slice 0: the attempt runs on a revisioned canvas
        AttemptContext ctx;
        ctx.dir = dir; ctx.itemId = itemId; ctx.tier = tier; ctx.treatment = treatment; ctx.stance = stance;
        ctx.attempt = attempt; ctx.maxTokens = maxTokens; ctx.timeoutSec = timeoutSec; ctx.repairTurns = repairTurns;
        ctx.engine = *engine; ctx.plan = &*plan; ctx.item = item;
        ctx.card = card.str(); ctx.guidance = disputeText + (findings.empty() ? "" : (disputeText.empty() ? "" : "\n") + findings);
        ctx.baselineFiles = baselineFiles; ctx.draftGate = draftGate; ctx.draftOrigin = origin;
        ctx.began = began;
        return runCanvasAttempt(ctx);
    }
    const std::string user = card.str() + (feedback.empty() ? "" : "\n" + feedback);

    bool est1 = false, est2 = false, est3 = false;
    const long tSystem = countTokens(*engine, system, est1), tCard = countTokens(*engine, card.str(), est2), tFeedback = feedback.empty() ? 0 : countTokens(*engine, feedback, est3);
    if (const char* slot = std::getenv("SUB0SQUAD_LEASE_INDEX"); slot && *slot) events::metric("engine.slot", static_cast<double>(std::atoi(slot)));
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
    const fs::path attemptDir = dir / "items" / itemId / ("attempt-" + std::to_string(attempt));
    const fs::path out = attemptDir / "out";
    std::error_code ec;
    fs::remove_all(out, ec);
    fs::create_directories(out, ec);
    std::set<std::string> allowed(item->files.begin(), item->files.end());

    const fs::path storeDir = dir / "store";
    const std::string docName = dir.filename().string();
    std::unique_ptr<RunStoreWriter> runStore;
    if (storeEnabled()) {
        const std::string writerName = "item-" + itemId + "-a" + std::to_string(attempt);
        runStore = std::make_unique<RunStoreWriter>(RunStoreWriter::segmentPath(storeDir, writerName), docName, writerName);
    }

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
    std::size_t lastFiles = 0, lastRejected = 0;
    int continuations = 0, reads = 0, aborts = 0, concernCount = 0, concernOnly = 0;
    std::vector<Concern> raised;   // every concern of this attempt: the job's result (stance.hpp)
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
            std::printf("seed for turn %d: %lld (run seed %lld)\n", turn, turnEngine.seed, engine->seed);
        }
        const std::string callKey = "call/" + itemId + "/a" + std::to_string(attempt) + "/t" + std::to_string(turn);
        std::unique_ptr<LiveFeedWriter> feed;
        if (runStore)
            feed = std::make_unique<LiveFeedWriter>(storeDir, callKey, itemId + " a" + std::to_string(attempt) + " t" + std::to_string(turn),
                                                    "control/" + callKey, maxTokens);
        const DeltaSink combinedSink = feed ? feed->deltaSink() : DeltaSink{};
        // Early abort (row 34): the reply is judged while it streams and cancelled when it is going wrong in a known way (twice at most per attempt).
        Runaway runaway;
        const StreamGuard guard = [&](const std::string& soFar) { runaway = detectRunaway(partialReply + soFar, currentFiles); return static_cast<bool>(runaway); };
        auto reply = chatCompleteMessages(turnEngine, convo, maxTokens, timeoutSec, combinedSink, aborts < 2 ? guard : StreamGuard{});
        if (!reply) {
            if (feed) feed->finish(docName, "control", callKey, 0);
            recordActivityTouch(runStore.get(), "agent", itemId, std::string{workWord(workOf(*item))}, itemId, "", attempt, callKey,
                                "shown", "refused", "", "", 0, 0, itemId, reply.error());
            recordVerdictInStore(runStore.get(), storeDir, itemId, "", attempt, turn, "the engine call failed: " + reply.error());
            std::fprintf(stderr, "llm-agent: engine call failed: %s\n", reply.error().c_str());
            if (!haveFiles) { recordAttemptFailure(attemptDir, "agent", "engine", "the engine call of turn " + std::to_string(turn) + " failed: " + reply.error()); return 2; }
            break;  // keep the files of the earlier turn
        }
        if (feed) feed->finish(docName, "control", callKey, reply->promptTokens + reply->completionTokens);
        recordTurnInStore(runStore.get(), storeDir,
                          {docName, itemId, "", "", std::string{workWord(workOf(*item))}, attempt, turn, turnEngine, turnEngine.seed,
                           formatMessagesForStore(convo), *reply, reply->finishReason, ""});
        ++turns;
        recordCall(attemptDir, turn, engine->name, *reply);   // one record per engine call: `run coverage` counts these (backbone review D3)
        if (reply->finishReason == "aborted") {
            ++aborts;
            ++turnLimit;   // nothing was applied: the re-prompt is not a repair turn
            partialReply.clear();
            recordVerdictInStore(runStore.get(), storeDir, itemId, "", attempt, turn, "cancelled while streaming (" + runaway.kind + ") after " + std::to_string(reply->content.size()) + " characters");
            std::printf("turn %d: cancelled early (%s)\n", turn, runaway.kind.c_str());
            events::note("reply cancelled early: " + runaway.kind);
            continueWith("[your previous reply was stopped and is not repeated here]", false, runaway.instruction);
            continue;
        }
        // A cut-off EDIT reply is continued by appending, like a cut-off file (row 34); the overlap a continuation repeats is trimmed (row 35).
        if (!partialReply.empty()) { reply->content = joinContinuation(partialReply, reply->content); partialReply.clear(); }
        // Concerns (stance.hpp) come out before the reply is read as files or edits: recorded, never applied, never counted as stray prose.
        if (const auto concerns = takeConcerns(reply->content); !concerns.empty()) {
            concernCount += static_cast<int>(concerns.size());
            (void)recordConcerns(attemptDir, itemId, turn, concerns);
            raised.insert(raised.end(), concerns.begin(), concerns.end());
            publishConcerns(raised);
            recordVerdictInStore(runStore.get(), storeDir, itemId, "", attempt, turn, std::to_string(concerns.size()) + " concern(s) recorded in concerns.md");
            events::note("worker raised " + std::to_string(concerns.size()) + " concern(s)");
            std::printf("turn %d: %zu concern(s) recorded\n", turn, concerns.size());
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
                recordVerdictInStore(runStore.get(), storeDir, itemId, "", attempt, turn, "scope.json written: " + std::to_string(scope->statements.size()) + " statement(s) in the author's words");
            }
        }
        const auto replyBlocks = parseCanvasReply(reply->content);
        if (reply->finishReason == "length" && !replyBlocks.error.empty() && continuations < 3) {
            ++continuations;
            ++turnLimit;
            partialReply = reply->content;
            recordVerdictInStore(runStore.get(), storeDir, itemId, "", attempt, turn, "continued an incomplete reply: " + replyBlocks.error);
            continueWith(reply->content, true, continuationPrompt(partialReply) +
                                                "\nContinue the open block and finish it with the original closing marker.");
            continue;
        }
        if (replyBlocks.error.empty() && !replyBlocks.hasEdits()) {
            const auto& requests = replyBlocks.reads;
            if (!requests.empty()) {
                std::string answer;
                std::size_t notFound = 0;
                const auto project = projectFiles(checks.startingFiles(), *plan, dir);
                for (const auto& rq : requests) {
                    if (const auto f = currentFiles.find(rq.path); f != currentFiles.end()) { answer += answerRead(rq, f->second); continue; }
                    bool found = false;
                    answer += answerProjectRead(rq, project, found);
                    if (!found) ++notFound;
                }
                // Reads are bounded (row 36): two read-only replies are answered without using a turn; from the third each one is a spent turn.
                ++reads;
                const bool freeRead = reads <= 2;
                if (freeRead) ++turnLimit;
                recordVerdictInStore(runStore.get(), storeDir, itemId, "", attempt, turn, "read request: " + std::to_string(requests.size() - notFound) + " region(s) shown" + (notFound ? ", " + std::to_string(notFound) + " not found" : std::string{}) + (freeRead ? ", no repair turn used" : ", counted as a turn (reads are used up)"));
                std::printf("turn %d: read request answered (%zu region(s))%s\n", turn, requests.size(), freeRead ? "" : ", turn spent");
                if (turn == turnLimit) break;
                continueWith(reply->content, false, answer + (reads >= 2 ? "You have used your reads: your next reply MUST be an edit (=== EDIT: ... ===) or a complete file, not another read." : "Now reply with your edits (or complete files)."));
                continue;
            }
        }
        std::map<std::string, std::string> files;
        std::size_t fileChars = 0;
        if (!replyBlocks.error.empty() || replyBlocks.hasEdits()) {
            Canvas draft;
            for (const auto& [path, text] : currentFiles) draft.addFile(path, text);
            const auto applied = applyReply(draft, replyBlocks, {allowed, itemId, false});
            if (!applied) {
                recordRefusalInStore(runStore.get(), storeDir, docName, itemId, "", attempt, turn, "apply-failed", applied.error(), reply->content);
                recordVerdictInStore(runStore.get(), storeDir, itemId, "", attempt, turn, "the reply could not be applied: " + applied.error());
                std::printf("turn %d: reply rejected: %s\n", turn, applied.error().c_str());
                if (turn == turnLimit) break;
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
        std::printf("turn %d, engine %s: %ld prompt tokens (system %ld, card %ld, feedback %ld), %ld completion tokens, finish=%s, %zu file(s), %zu rejected chars\n",
                    turn, engine->name.c_str(), reply->promptTokens, tSystem, tCard, tFeedback, reply->completionTokens, reply->finishReason.c_str(), files.size(), lastRejected);
        if (files.empty()) {
            recordRefusalInStore(runStore.get(), storeDir, docName, itemId, "", attempt, turn, "empty-files", "no usable files in reply", reply->content);
            recordVerdictInStore(runStore.get(), storeDir, itemId, "", attempt, turn, "no usable files in the reply (finish " + reply->finishReason + ")");
            if (turn == turnLimit) break;
            continueWith(reply->content, reply->finishReason == "length", std::string{reply->finishReason == "length" ? "Your reply was cut off at the token limit before it finished. Write less: shorter code, no comments, fewer helpers. " : ""} + "Your reply contained none of the requested files. " + fileSyntax());
            continue;
        }
        std::string filesKey;
        for (const auto& [path, text] : files) filesKey += path + "\n" + text + "\n";
        if (turn > 0 && filesKey == previousFiles) {  // the same files again: another turn would repeat the same mistake, hand the item back to the ladder
            stagnated = true;
            recordVerdictInStore(runStore.get(), storeDir, itemId, "", attempt, turn, "stagnated: the repair turn returned identical files, so the self-check loop stopped");
            events::note("stagnated: the repair turn returned identical files");
            std::printf("turn %d returned files identical to the previous turn: stopping the self-check loop (stagnated)\n", turn);
            break;
        }
        previousFiles = filesKey;
        fs::remove_all(out, ec);
        fs::create_directories(out, ec);
        for (const auto& [path, text] : files) if (!writeFile(out / path, text)) { std::fprintf(stderr, "llm-agent: cannot write %s\n", path.c_str()); return 1; }
        for (const auto& [path, text] : files)
            recordActivityTouch(runStore.get(), "agent", itemId, std::string{workWord(workOf(*item))}, itemId, "", attempt,
                                "call/" + itemId + "/a" + std::to_string(attempt) + "/t" + std::to_string(turn),
                                "edit", "committed", path);
        haveFiles = true;
        currentFiles = files;
        if (!checks.canGate()) break;
        const int rc = checks.gate(attempt);
        lastGate = slurp(attemptDir / "gate.txt");
        recordVerdictInStore(runStore.get(), storeDir, itemId, "", attempt, turn, rc == 0 ? "self-check passed: the item's tests pass" : lastGate);
        events::note(rc == 0 ? "self-check passed" : "self-check failed");
        if (rc == 0) { verified = true; break; }
        if (turn == turnLimit) break;
        // The files as they now stand, numbered so the fix can name lines. The slot is small (the first real use overflowed it: 7,913 prompt tokens of 8,192 left
        // 279 for the reply), so the view gets only what the window still has after the system block, the card with its draft, the gate text and the reply room.
        const std::size_t fixedChars = convo[0].content.size() + convo[1].content.size();
        const long availTokens = static_cast<long>(engine->contextTokens) - maxTokens - 300;
        const long availChars = static_cast<long>(static_cast<double>(availTokens) * 3.2) - static_cast<long>(fixedChars) - 1500 - 1200;
        const std::size_t perFile = static_cast<std::size_t>(std::clamp(availChars / std::max<long>(1, static_cast<long>(currentFiles.size())), 800L, 9000L));
        std::string numbered;
        for (const auto& [path, text] : currentFiles) numbered += "=== DRAFT: " + path + " ===\n" + draftView(path, text, lastGate, perFile) + "=== END DRAFT ===\n";
        // The earlier reply is not repeated: the numbered files are the current state, and a long edit reply would only crowd the window.
        continueWith("[your previous reply is not repeated: the files as they now stand are shown below]", false, std::string{reply->finishReason == "length" ? "Your reply was cut off at the token limit, so the file is incomplete. " : ""} + "Your files were checked by running the tests and failed:\n" + clip(lastGate, 1500) + "\n" + numbered + "Fix exactly these failures. " + std::string{editSyntax()});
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
    std::printf("done after %d turn(s): %sself-check %s, finish=%s, %zu file(s), %zu rejected chars\n", turns, stagnated ? "stagnated, " : "", verified ? "passed" : "not passed", lastFinish.c_str(), lastFiles, lastRejected);
    if (!haveFiles) {
        std::fprintf(stderr, "llm-agent: no turn produced the requested files\n");
        recordAttemptFailure(attemptDir, "agent", "format", "no reply held the requested files in the reply format: " + std::to_string(turns) + " turn(s), last finish " + lastFinish);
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
        std::printf("size verdict: split (the reply was cut off at the %d token limit)\n", maxTokens);
        recordAttemptFailure(attemptDir, "agent", "oversize", "the reply was cut off at the " + std::to_string(maxTokens) + " token limit and the item's tests do not pass: it does not fit one attempt");
        return 4;
    }
    return 0;
}

}  // namespace sub0squad
