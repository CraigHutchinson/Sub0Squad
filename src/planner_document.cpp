// The planner's single-document path: one reply holds the whole plan; a refused plan is kept as a document and repaired by edits.
#include "planner_impl.hpp"

#include "agent_impl.hpp"
#include "file_util.hpp"
#include "sub0squad/harness_diagnostics.hpp"
#include "sub0squad/canvas.hpp"
#include "sub0squad/event_channel.hpp"
#include "sub0squad/plan_lint.hpp"
#include "sub0squad/prompts.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <map>
#include <set>
#include <sstream>
#include <print>

namespace sub0squad::planning {

namespace fs = std::filesystem;
using files::writeFile;

namespace {

/// The plan document after a repair reply: each part applied on its own, so one bad edit never costs the others.
struct DocumentEdit
{
    std::map<std::string, std::string> files;
    std::vector<std::string> problems;
    bool changed = false;
};

DocumentEdit editDocument(const std::string& reply, const std::map<std::string, std::string>& doc, const std::set<std::string>& allowed)
{
    DocumentEdit out;
    sub0canvas::Canvas canvas;
    for (const auto& [path, text] : doc) canvas.addFile(path, text);
    const sub0canvas::CanvasReply parsed = sub0canvas::parseCanvasReply(reply, {}, doc);
    const auto applied = sub0canvas::applyReply(canvas, parsed, {allowed, "planner", true});
    if (!applied) {
        out.problems = {applied.error()};
        return out;
    }
    out.problems = applied->skipped;
    out.files = canvas.files();
    out.changed = out.files != doc;
    return out;
}

}  // namespace

int planAsDocument(PlanningRun& run)
{
    auto& dir = run.dir;
    auto& request = run.request;
    auto& maxTurns = run.maxTurns;
    auto& timeoutSec = run.timeoutSec;
    auto& maxTokensArg = run.maxTokensArg;
    auto& wallSec = run.wallSec;
    auto& bestPlanJson = run.bestPlanJson;
    auto& bestLintText = run.bestLintText;
    auto& bestSpeedup = run.bestSpeedup;
    auto& lastSpeedup = run.lastSpeedup;
    auto& barMet = run.barMet;
    auto& started = run.started;
    auto& kits = run.kits;
    auto& engine = run.engine;
    auto& model = run.model;
    auto& callSeq = run.callSeq;
    auto& discoveryRequest = run.discoveryRequest;
    auto& freeReads = run.freeReads;
    auto& readAllowanceSpent = run.readAllowanceSpent;
    auto& readAnswers = run.readAnswers;
    auto& proseReads = run.proseReads;
    auto& user = run.user;
    auto& planReviewEnabled = run.planReviewEnabled;
    auto& maxPlanReviews = run.maxPlanReviews;
    auto& reviewEngineBase = run.reviewEngineBase;
    auto& planReviewRounds = run.planReviewRounds;
    auto& planReviewsDone = run.planReviewsDone;
    auto& unmetCallsShown = run.unmetCallsShown;
    auto& designBriefText = run.designBriefText;
    auto& designDocText = run.designDocText;
    auto& design = run.design;
    auto& slots = run.slots;
    auto& bar = run.bar;
    auto& systemPrompt = run.systemPrompt;
    auto& messages = run.messages;
    auto& lintText = run.lintText;
    auto& barWaived = run.barWaived;
    auto& problemsByTurn = run.problemsByTurn;
    auto& kindByTurn = run.kindByTurn;
    auto& mendsMade = run.mendsMade;
    auto& rootKit = run.rootKit;
    auto& runnable = run.runnable;
    auto& scaffoldProblems = run.scaffoldProblems;
    auto& writePlanReview = run.writePlanReview;
    auto& record = run.record;
    auto& budgetFor = run.budgetFor;
    auto& appendReadAnswer = run.appendReadAnswer;
    // The plan as a DOCUMENT (docs/core/backlog.md): once a first reply exists, a repair is a few edits to it, not a second plan. The document is
    // `plan.json` laid out one field per line (so a line number names a place) plus one file per scaffold file. The model is shown the numbered document and the
    // problems, and answers with EDIT transactions; nothing it got right is rewritten, and no history is carried (the conversation is rebuilt from the document).
    std::map<std::string, std::string> doc;
    const auto numbered = [](const std::string& text) {
        std::string out;
        std::istringstream in(text);
        std::string line;
        for (int n = 1; std::getline(in, line); ++n) out += std::to_string(n) + "| " + line + "\n";
        return out;
    };
    // The document as the model last wrote it, from a reply's pieces: the plan JSON (mended when strict parsing fails) with the scaffold taken out into files.
    const auto toDocument = [&](const std::string& rawJson, const std::string& fullReplyBody, std::vector<PlanFile> files) {
        doc.clear();
        std::string jsonText = rawJson;
        if (auto parsed = Plan::fromJson(jsonText)) {
            for (const auto& f : parsed->scaffold) if (std::none_of(files.begin(), files.end(), [&](const PlanFile& g) { return g.path == f.path; })) files.push_back(f);
            parsed->scaffold.clear();
            jsonText = parsed->toJson();
        } else if (const std::string fixed = repairJson(fullReplyBody); !fixed.empty()) jsonText = fixed;
        doc["plan.json"] = layoutJson(jsonText) + "\n";
        for (const auto& f : files) doc[f.path] = f.content;
    };
    // What the model is shown on a repair turn: every file that matters to the problems whole and numbered, the rest by name.
    const auto documentView = [&](const std::vector<std::string>& problems) {
        std::string joined;
        for (const auto& p : problems) joined += p + "\n";
        std::string view;
        for (const auto& [path, text] : doc) {
            const bool mentioned = path == "plan.json" || joined.find(path) != std::string::npos;
            if (mentioned || text.size() < 700) view += "=== " + path + " ===\n" + numbered(text) + "=== END " + path + " ===\n";
            else view += "=== " + path + " === (" + std::to_string(std::count(text.begin(), text.end(), '\n') + 1) + " lines, not shown: no problem names it)\n";
        }
        return view;
    };
    bool haveDocument = false;
    std::vector<std::string> lastProblems;

    for (int turn = 1; turn <= maxTurns; ++turn) {
        const int left = wallSec - static_cast<int>(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - started).count());
        if (left < 300) { std::println(stderr, "llm-planner: {} s of the wall budget left, too little for another turn", left); break; }
        events::progress(turn - 1, maxTurns, turn == 1 ? "planning" : "repairing the plan");
        if (haveDocument) {   // a repair turn: the document and the problems only, answered with edits (small replies)
            std::string fix = "Request: " + request + "\n\nYou wrote the plan below (as files; `N| ` is a line number, not part of the file). It was refused for these reasons:\n";
            for (const auto& p : lastProblems) fix += "- " + p + "\n";
            fix += "\nFix exactly these problems with the SMALLEST edits; do not rewrite what is right. A missing bracket is an insert at that line. A new file (for example a header) is a === FILE: path === block. The `=== path ===` and `=== END path ===` lines around each file below only show where it starts and ends: they are not reply forms.\n\n" + documentView(lastProblems) + "\n" + agent::editSyntax() + "\n";
            if (!proseReads.empty()) fix += "\nThe planning lead inspected these kits in the workflow snapshot:\n" + proseReads;
            messages = {{"system", systemPrompt}, {"user", fix}};
        }
        auto askedMessages = messages;
        if (!readAnswers.empty())
            askedMessages.back().content += (discoveryRequest.empty() ? "\nThe lines you asked to read:\n" : "\nThe results you asked to read:\n") + readAnswers;
        if (!discoveryRequest.empty() && freeReads >= maxTurns)
            askedMessages.back().content += "\nThe read allowance is spent. Return the plan or requested edits now.\n";
        const int turnBudget = budgetFor(turn, askedMessages);
        const int callId = ++callSeq;
        const std::string callKey = "call/planner/a1/t" + std::to_string(callId);
        const agent::ModelCall call{callKey, "planner turn " + std::to_string(turn), "planner", "", "planner", 1, callId};
        auto reply = model.ask(*engine, askedMessages, call, turnBudget, std::min(timeoutSec, left));
        if (!reply) { std::println(stderr, "llm-planner: engine call failed: {}", reply.error()); record(false, turn - 1); return 2; }
        auto asked = haveDocument || !discoveryRequest.empty() ? parseReadRequests(reply->content) : std::vector<ReadRequest>{};
        if (!haveDocument) std::erase_if(asked, [](const ReadRequest& read) { return !isKitRead(read); });
        const bool onlyReads = !asked.empty() && reply->content.find("=== EDIT:") == std::string::npos && reply->content.find("=== FILE:") == std::string::npos && reply->content.find("\"schema\"") == std::string::npos;
        const bool freeRead = onlyReads && freeReads < maxTurns;
        recordCall(dir / "planner", turn, engine->name, *reply);   // one record per engine call: `run coverage` counts these (backbone review D3)
        // What is read: from the document, kept to a quarter of the window so that the next reply has room (the rest is asked for again).
        const auto answerReads = [&](const std::map<std::string, std::string>& from) {
            for (const auto& r : asked) {
                std::string answer;
                if (!discoveryRequest.empty() && isKitRead(r)) answer = readKitCatalogue(kits, r);
                else if (const auto file = from.find(r.path); file != from.end()) answer = answerRead(r, file->second);
                else answer = "=== " + r.path + ": the plan document has no such file ===\n";
                if (!appendReadAnswer(r, std::move(answer), readAnswers, proseReads.size())) break;
            }
        };
        if (freeRead) {
            ++freeReads;
            answerReads(doc);
            std::println(stderr, "llm-planner: turn {}: answered {} read request(s) (read {} of {})", turn, asked.size(), freeReads, maxTurns);
            --turn;   // the same turn is asked again, with the answers
            continue;
        }
        readAnswers.clear();

        std::vector<std::string> problems;
        std::string withoutBlocks;
        std::vector<PlanFile> blocks = extractFileBlocks(reply->content, withoutBlocks);
        std::string json = extractJsonObject(withoutBlocks);
        bool edited = false;
        if (onlyReads) {   // past the allowance
            readAllowanceSpent = true;
            answerReads(doc);
            problems = lastProblems;
            problems.insert(problems.begin(), "the read allowance is spent (" + std::to_string(freeReads) + " free reads): this reply only reads, so it used a turn; return the plan or requested edits");
        } else if (haveDocument && withoutBlocks.find("\"schema\"") == std::string::npos) {   // not a second plan: the edits apply to the document
            std::set<std::string> allowed;
            for (const auto& [path, text] : doc) allowed.insert(path);
            for (const auto& b : blocks) allowed.insert(b.path);
            const DocumentEdit next = editDocument(reply->content, doc, allowed);
            if (next.changed) {
                doc = next.files;
                edited = true;
                for (const auto& part : next.problems) (void)recordDropped(dir, "planner", "document turn " + std::to_string(turn), "edit", "an edit was not applied: " + part);
            } else {
                problems = lastProblems;   // the edits changed nothing, so the original problems stand
                problems.insert(problems.begin(), "your edits were not applied (nothing changed): " + (next.problems.empty() ? std::string{"the reply holds no edit blocks"} : next.problems.front()));
            }
        }
        if (edited) {   // rebuild the plan from the edited document
            json = doc["plan.json"];
            blocks.clear();
            for (const auto& [path, text] : doc) if (path != "plan.json") blocks.push_back({path, text});
            withoutBlocks = json;
        } else if (!haveDocument || problems.empty()) {   // a first reply, or a whole new plan: the old document is replaced
            if (reply->finishReason == "length") problems.push_back("the reply was cut off at the token limit: reply with the complete JSON object again, keeping every item, rule and example, with nothing said twice and no commentary");
            else if (json.empty()) problems.push_back("the reply holds no JSON object: reply with ONE plan-4 JSON object and nothing else");
        }
        if (problems.empty()) {
            auto plan = Plan::fromJson(json);
            if (!plan)
                if (const std::string fixed = repairJson(withoutBlocks); !fixed.empty())
                    if (auto again = Plan::fromJson(fixed)) {
                        plan = std::move(again);
                        std::println(stderr, "llm-planner: turn {}: the JSON was mended (quotes escaped, brackets closed)", turn);
                    }
            if (!plan) problems.push_back("the plan is refused: " + plan.error() + (plan.error().find("not valid JSON") != std::string::npos
                    ? ". Check the JSON: every string on ONE line with no double quote inside it (use single quotes), commas between all fields and items, 'reasons' is a list of short sentences only, and every item (id, title, goal, files, deps, complexity, card, gate) goes inside the 'items' list" : ""));
            else {
                if (plan->task.empty()) plan->task = request;
                if (edited) plan->scaffold.clear();   // the document's files are the scaffold
                for (const auto& b : blocks) {   // a block replaces a scaffold file of the same path in the JSON, or adds one
                    auto same = std::find_if(plan->scaffold.begin(), plan->scaffold.end(), [&](const PlanFile& f) { return f.path == b.path; });
                    if (same != plan->scaffold.end()) same->content = b.content; else plan->scaffold.push_back(b);
                }
                for (const auto& m : mendPlan(*plan, rootKit(*plan))) { std::println(stderr, "llm-planner: turn {}: mended: {}", turn, m); mendsMade.push_back({turn, m}); }
                {
                    auto ok = plan->validate();
                    if (ok) ok = runnable(*plan);
                    if (!ok) problems.push_back("the plan is refused: " + ok.error());
                    else recordOverLimit(dir, "planner", "document turn " + std::to_string(turn), plan->overLimit());
                }
                // given tests are the owner's (Plan::given): a planner that wrote them would be grading its own plan
                if (!plan->given.empty()) problems.push_back("the plan is refused: 'given' is for the owner's acceptance tests; the squad's tests come from tester items (leave 'given' out)");
                if (problems.empty()) problems = checkPlan(*plan, rootKit(*plan));
                if (problems.empty() && design) problems = checkPlanCoversDesign(*plan, *design);
                if (problems.empty() && !unmetCallsShown) {   // asked for once: a wrong guess about prose must not spend every repair turn
                    for (const UnmetCall& call : unmetCalls(*plan)) problems.push_back(call.toText());
                    unmetCallsShown = !problems.empty();
                }
                if (problems.empty())
                    if (const std::string bad = scaffoldProblems(*plan); !bad.empty()) problems.push_back(bad);
                PlanLint barLint;
                bool below = false;
                if (problems.empty()) {
                    barLint = lintPlan(*plan, 5.0, slots);
                    lastSpeedup = barLint.expectedSpeedup;
                    below = bar > 0 && barLint.expectedSpeedup + 1e-9 < bar;
                    barWaived = below ? serialByNature(*plan, slots, bar) : std::string{};
                    // The bar is advice: asked for once. A plan still under it after that is taken, so a wrong guess about what divides never spends every turn.
                    if (below && barWaived.empty() && bestPlanJson.empty()) {
                        bestSpeedup = barLint.expectedSpeedup;
                        bestPlanJson = plan->toJson();
                        bestLintText = barLint.toText();
                        char num[400];
                        std::snprintf(num, sizeof num, "the plan is valid but too serial: its expected speedup on %d slots is %.2fx and the bar is %.2fx (at most %d items can be ready at once; no schedule can beat %.2fx)", slots, barLint.expectedSpeedup, bar, barLint.maxWidth, barLint.boundSpeedup);
                        std::string why = num;
                        why += ". Raise it by splitting the work into more INDEPENDENT deliverables: modules that share no files and depend on nothing but their own tester item, each with its own tester item and developer item, so that several items can start at once and a slot that frees finds work waiting. Do not pad with invented parts; do not split one file's internals into items. Keep every card complete";
                        problems.push_back(why);
                        std::println(stderr, "llm-planner: turn {}: valid, but {:.2f}x is below the {:.2f}x bar", turn, barLint.expectedSpeedup, bar);
                    }
                }
                if (problems.empty() && planReviewEnabled && planReviewsDone < maxPlanReviews) {
                    PlanPublisher publisher{dir / "store"};
                    publisher.publishPlan(plan->toJson(), latestKey(dir, artefact::design));
                    EngineProfile reviewEngine = reviewEngineBase;
                    reviewEngine.thinking = true;
                    const ReviewText revText = planReviewRequest({.request = request, .plan = *plan, .designDoc = designDocText, .designBrief = designBriefText,
                                                                    .briefLast = false, .priorOpen = nullptr},
                                                                  reviewEngine, renderPrompt("reviewer/plan-review-system"), dir, planReviewsDone + 1,
                                                                  "\nAudit this plan before workers start.");
                    recordCompose(dir, revText);
                    const std::string& revUser = revText.user;
                    const std::vector<ChatMessage> revMsgs{{"system", renderPrompt("reviewer/plan-review-system")}, {"user", revUser}};
                    bool judged = false, refused = false;
                    std::vector<PlanFinding> notes;       // what replies without a verdict found
                    std::vector<std::string> unjudged;    // and their requests
                    for (int tries = 0; tries < 2 && !judged && !refused; ++tries) {
                        const ReplyBudget revBudget = longReplyBudget(reviewEngine, revMsgs, maxTokensArg);
                        ++planReviewsDone;
                        const agent::ModelCall revCall{"call/plan-reviewer/r" + std::to_string(planReviewsDone) + "/t" + std::to_string(turn), "plan-reviewer r" + std::to_string(planReviewsDone),
                                                       "plan-reviewer", "", "reviewer", planReviewsDone, turn};
                        const auto revReply = model.ask(reviewEngine, revMsgs, revCall, revBudget.tokens, timeoutSec);
                        if (!revReply) {
                            std::println(stderr, "llm-planner: plan-review round {} failed: {}", planReviewsDone, revReply.error());
                            refused = providerRefusedRequest(revReply.error());
                            continue;
                        }
                        PlanReply said = planReviewReply(model, revCall, *revReply);
                        const DesignTexts held{designBriefText, designDocText};
                        DesignTexts amended = said.verdict == "none" ? held : amendTexts(held, said.findings);
                        planReviewRounds.push_back({.round = planReviewsDone, .turn = turn, .verdict = said.verdict, .raw = revReply->content, .findings = said.findings, .dropped = said.dropped,
                                                   .planKey = publisher.planKey});
                        writePlanReview(publisher.planKey);
                        (void)keepTexts(run, std::move(amended), latestKey(dir, artefact::planReview));
                        std::println(stderr, "llm-planner: plan-review round {}: {} ({} finding(s))", planReviewsDone, said.verdict, said.findings.size());
                        if (said.verdict == "none") {
                            noteFindings(notes, said.findings);
                            unjudged.push_back(model.requestName(reviewEngine, revMsgs, revBudget.tokens));
                            reviewEngine = inBrief(std::move(reviewEngine));
                            continue;
                        }
                        judged = true;
                        if (said.verdict == "revise")
                            for (const auto& f : said.findings)
                                if (f.needsWork()) problems.push_back("[plan-review] " + f.item + ": " + f.told());
                    }
                    if (!judged && !refused && planReviewsDone < maxPlanReviews && mayReviseUnjudged(planReviewRounds))
                        for (const auto& f : notes) problems.push_back("[plan-review] " + f.item + ": " + f.told());
                    if (!judged && problems.empty()) {
                        if (unjudged.size() == 2) model.askAgain(unjudged);   // else a call was lost, which says so itself
                        std::println(stderr, "llm-planner: {}the plan as it stands was not reviewed: it is held", refused ? "the provider refused the plan review: " : "");
                        (void)keepArtefact(dir, artefact::planCandidate, {}, plan->toJson(), "planner", publisher.planKey);
                        record(false, turn);
                        return 1;
                    }
                }
                if (problems.empty()) {
                    problemsByTurn.push_back({});
                    kindByTurn.push_back(edited ? "edit" : "plan");
                    barMet = !below;
                    const PlanLint& lint = barLint;
                    lintText = lint.toText();
                    if (!barWaived.empty()) std::println(stderr, "llm-planner: turn {}: the {:.2f}x bar is waived: {}", turn, bar, barWaived);
                    if (const auto written = writeArtefact(dir, artefact::plan, {}, plan->toJson(), "planner"); !written) { std::println(stderr, "llm-planner: {}", written.error()); return 1; }
                    model.verdict(call,
                                                "accepted: planned " + std::to_string(plan->items.size()) + " item(s) in " + std::to_string(turn) + " turn(s)");
                    events::metric("plan.items", static_cast<double>(plan->items.size()));
                    events::metric("plan.turns", static_cast<double>(turn));
                    events::progress(maxTurns, maxTurns, "planned");
                    record(true, turn);
                    std::print("{}", lintText);
                    std::println("planned {} item(s) for '{}' on kit {} in {} turn(s)", plan->items.size(), request, plan->kit, turn);
                    return 0;
                }
                Plan bare = *plan;   // the mended plan is the document to repair: its JSON laid out, its scaffold as files
                bare.scaffold.clear();
                bare.base.clear();
                doc.clear();
                doc["plan.json"] = layoutJson(bare.toJson()) + "\n";
                for (const auto& f : plan->scaffold) doc[f.path] = f.content;
                haveDocument = true;
            }
            if (!plan && !edited) { toDocument(json, withoutBlocks, blocks); haveDocument = true; }   // not even a plan: repair the raw text
        }
        if (!haveDocument) {   // nothing to edit (no JSON at all, or cut off): the request is asked again with the reasons
            std::string again = user + "\n\nAn earlier reply was refused for these reasons; write the COMPLETE plan again, fixing them:\n";
            for (const auto& p : problems) again += "- " + p + "\n";
            messages = {{"system", systemPrompt}, {"user", again}};
        }
        if (!onlyReads && !asked.empty()) answerReads(doc);   // reads sent beside edits: answered from the document as it now is
        // The document is kept on disk, every turn: the planner can be resumed from it, and a reader sees what each repair changed.
        for (const auto& [path, text] : doc) writeFile(dir / "planner" / "doc" / ("turn-" + std::to_string(turn)) / path, text);
        bool repeated = false;
        if (!problems.empty()) {
            std::string joined;
            for (const auto& p : problems) joined += (joined.empty() ? "" : "; ") + p;
            repeated = model.refused(call, {.kind = "plan-refused", .reason = joined, .reply = reply->content}) >= agent::kRefusalsToStop;
        }
        lastProblems = problems;
        kindByTurn.push_back(edited ? "edit" : json.empty() ? "unreadable" : "plan");
        problemsByTurn.push_back(problems);
        std::println(stderr, "llm-planner: turn {} refused: {} problem(s); first: {}", turn, problems.size(), problems.front().substr(0, 200));
        if (repeated) {   // the same problems twice running: asking again changes nothing; the best plan so far stands, or none
            std::println(stderr, "llm-planner: turn {} was refused for the same reasons as the last: not asked again", turn);
            break;
        }
    }
    if (!bestPlanJson.empty()) {   // valid plans exist but none reached the bar: the best one stands, and the record says the bar was not met
        if (const auto written = writeArtefact(dir, artefact::plan, {}, bestPlanJson, "planner"); !written) { std::println(stderr, "llm-planner: {}", written.error()); return 1; }
        lintText = bestLintText;
        lastSpeedup = bestSpeedup;
        record(true, static_cast<int>(problemsByTurn.size()));
        std::print("{}", lintText);
        std::println("planned with the BAR NOT MET: best expected speedup {:.2f}x, bar {:.2f}x, after {} turn(s)", bestSpeedup, bar, problemsByTurn.size());
        return 0;
    }
    record(false, static_cast<int>(problemsByTurn.size()));
    std::println(stderr, "llm-planner: no valid plan in {} turn(s)", problemsByTurn.size());
    return 1;
}

}  // namespace sub0squad::planning
