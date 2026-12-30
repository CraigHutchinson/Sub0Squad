// Canvas slice 0 (docs/architecture/canvas.md): a single-worker canvas per attempt. The document is the state and a reply is a TRANSACTION against the revision the
// worker was shown. Each turn the conversation is rebuilt from the card, the verdict of the last turn and a folded view of the current revision: it never
// carries files or earlier replies. A transaction is applied to a scratch copy, the harness's cheapest check (compile or parse) gates the commit, and only
// then do the item's tests run. A rejected transaction changes nothing and says why; a commit that makes the tests worse is reverted. Reads are bounded,
// a runaway reply is cancelled while it streams, a reply cut off at the token limit is continued by appending. Off by default (`--canvas 1`).
#include "agent_impl.hpp"
#include "context_desk.hpp"
#include "file_util.hpp"
#include "model_calls.hpp"
#include "sub0squad/composer.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/verdict.hpp"
#include "sub0squad/attempt_failure.hpp"

#include "sub0squad/canvas.hpp"
#include "sub0squad/gate_records.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0squad/doc_layers.hpp"
#include "sub0squad/edits.hpp"
#include "sub0squad/event_channel.hpp"
#include "sub0squad/outline.hpp"
#include "sub0squad/stance.hpp"
#include "sub0canvas/event.hpp"
#include "sub0canvas/store.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/node.hpp"
#include "sub0canvas/turn_control.hpp"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <print>

namespace sub0squad::agent {

namespace fs = std::filesystem;

const std::string& foldDescription()
{
    static const std::string text = renderPrompt("worker/canvas/fold-description");
    return text;
}
const std::string& readInstruction()
{
    static const std::string text = renderPrompt("worker/canvas/read-instruction");
    return text;
}
/// Numbered areas offered by this worker's view. A continuation retains the initial reply's view.
using VisibleLines = std::map<std::string, std::set<int>>;

void rememberVisibleLines(VisibleLines& visible, const std::string& path, const std::string& view)
{
    auto& lines = visible[path];
    std::istringstream input(view);
    for (std::string row; std::getline(input, row);) {
        const auto start = row.find_first_not_of(' ');
        const auto margin = row.find("| ");
        if (start == std::string::npos || margin == std::string::npos || margin <= start) continue;
        int line = 0;
        const auto [end, error] = std::from_chars(row.data() + start, row.data() + margin, line);
        if (error == std::errc{} && end == row.data() + margin && line > 0) lines.insert(line);
    }
}

/// Verify numeric spans before the native transaction path can touch even a scratch revision.
[[nodiscard]] std::string visibleRangeRefusal(const CanvasReply& reply, const VisibleLines& visible)
{
    for (const auto& transaction : reply.transactions) {
        const auto file = visible.find(transaction.path);
        for (const auto& op : transaction.ops) {
            if (op.kind != CanvasOp::Kind::replaceLines) continue;
            if (file == visible.end() || op.from < 1 || op.to < op.from
                || !file->second.contains(op.from) || !file->second.contains(op.to)
                || std::distance(file->second.lower_bound(op.from), file->second.upper_bound(op.to))
                       != static_cast<long long>(op.to) - op.from + 1)
                return transaction.path + " LINES " + std::to_string(op.from) + "-" + std::to_string(op.to)
                       + " includes lines outside the numbered canvas view. Read that range or use a visible range.";
        }
    }
    return {};
}

/// Keep the worked replacement neutral and show both endpoints so the example cannot imply a one-line limit.
void useVisibleRangePrompt(std::string& system)
{
    constexpr std::string_view form = "=== EDIT: <path> ===\n<<<<<<< SEARCH";
    constexpr std::string_view file = "=== FILE: <path> ===";
    const auto forms = system.find(form);
    system.replace(forms, system.find(file, forms) - forms,
                   "For numbered replacements, use an EDIT header ending in LINES first-last, followed by source and END EDIT.\n");
    const auto rule = system.find("3. A few lines");
    system.replace(rule, system.find(readInstruction(), rule) - rule,
                   "3. For a local edit use LINES with the visible source numbers (one number or an inclusive range). "
                   "Cover all affected lines and write only their replacement. Read folded lines before using them. "
                   "Preserve indentation and any unchanged lines within the range. SEARCH/REPLACE is also accepted.\n");
    const auto example = system.find("The view shows\n");
    const auto after = system.find("afterwards you are shown", example);
    system.replace(example, after - example,
                   "The view shows\n  7|     count += 1;\n  8|     return count;\n"
                   "Suppose line 7 should add two and line 8 should return one more. The reply is:\n"
                   "=== EDIT: src/counter.cpp LINES 7-8 ===\n    count += 2;\n    return count + 1;\n=== END EDIT ===\n"
                   "Keep the numbered margin out of the body. Every edit is kept and checked: when the files do not compile or parse ");
}

std::string canvasSystemBlock(Work work, const std::string& brief, const std::string& stance)
{
    return renderPrompt("worker/canvas/system", {{"foldDescription", foldDescription()}, {"readInstruction", readInstruction()}, {"closed", stance == "closed"},
                                                 {"brief", brief}, {"tester", work == Work::tests}, {"stance", stanceText(stance, work, WorkerShape::canvas)}});
}

long long turnSeed(long long base, const std::string& label)
{
    if (base < 0) return base;
    std::uint64_t h = 1469598103934665603ull ^ static_cast<std::uint64_t>(base);
    for (const char c : label) { h ^= static_cast<unsigned char>(c); h *= 1099511628211ull; }
    return static_cast<long long>(h & 0x7fffffffull);
}

namespace {
constexpr double kThinkingShare = 0.6;               ///< share of a turn's token budget thinking may use before it is stopped and carried over
/// What a thinking turn is asked to reason about (experiment SUB0SQUAD_THINKPLAN): the cause and the plan, never the code itself.
constexpr std::string_view kThinkPlanNote =
    "Before you answer, think about the problem, not the code: what is wrong or missing and why, its root cause, and the plan (which "
    "functions or lines change, in what order, and what each change does). Keep the reasoning short and do not write the code in it: "
    "the code goes in your reply, written once.";
/// The "options" prompt gives a thinking turn a bounded sequence for choosing an approach.
constexpr std::string_view kThinkOptionsNote =
    "Before you answer, think in three short steps and then stop: (1) the root cause, in one or two sentences; (2) three different options for "
    "acting on it, one line each with its main risk; (3) the strongest of them, and why, in one sentence. Skip the line-by-line review "
    "and leave the code for the act turn.";
/// The plan turn asks for a short decision before the act turn writes the transaction.
constexpr std::string_view kPlanStepNote =
    "\nThink about the root cause, the next useful edit and the check it should satisfy. Aim for about 150 words for the current step. "
    "Use more detail when the next edit needs it. Note unresolved evidence, dependencies and work that can be planned separately later. "
    "This turn, reply with your plan only between === PLAN === and === END PLAN ===. You write the transaction in the next turn.";
constexpr std::size_t kVerdictFloor = 700;            ///< tokens a gate's verdict keeps when the window is short (the count line, the first failures, the last)
constexpr std::size_t kViewFloorPerFile = 250;        ///< tokens of view each of the files keeps however short the window: a worker cannot edit what it cannot see
constexpr std::size_t kReadsFloor = 600;              ///< tokens the reads carried keep
constexpr std::size_t kCarriedReasoningChars = 3000; ///< how much of stopped reasoning comes back with the next turn (its end, where it was heading)

/// The last `n` characters of `s`, starting at a line boundary when one is near.
std::string tailAtLine(const std::string& s, std::size_t n)
{
    if (s.size() <= n) return s;
    std::size_t from = s.size() - n;
    if (const std::size_t nl = s.find('\n', from); nl != std::string::npos && nl - from < 200) from = nl + 1;
    return s.substr(from);
}

/// A diagnostic or refusal with its numbers removed: the same error at moved line numbers gives the same key.
std::string errorKey(const std::string& text)
{
    std::string key;
    for (const char c : text.substr(0, 400)) if (!std::isdigit(static_cast<unsigned char>(c))) key += c;
    return key;
}

/// Every file of the canvas at its current revision, as the worker is told it: "src/a.cpp r3, src/b.cpp r1".
std::string revisionList(const Canvas& canvas)
{
    std::string s;
    for (const auto& path : canvas.paths()) s += (s.empty() ? "" : ", ") + path + " r" + std::to_string(canvas.revision(path));
    return s;
}
}  // namespace

/// Tests failing by the gate's text; -1 when it names no count (a pass, or a file that did not build).
int failingTests(const std::string& gateText)
{
    const auto [failed, total] = gateTestCounts(gateText);
    return gateText.rfind("GATE FAIL: ", 0) == 0 ? failed : -1;
}

/// Whether the gate's text says a test program crashed before it could report: the gate lists it under the files that did not load.
bool gateSaysCrashed(const std::string& gateText)
{
    if (!gateText.starts_with("GATE FAIL: a file failed while loading")) return false;
    const auto at = gateText.find("the test program ");
    return at != std::string::npos && gateText.find(" before it reported a result", at) != std::string::npos;
}

std::string precheckCanvas(const Canvas& canvas, const ItemChecks& checks, int attempt, const fs::path& attemptDir, bool partial)
{
    const fs::path candidate = attemptDir / "candidate";
    (void)sub0platform::removeTree(candidate);
    for (const auto& [path, text] : canvas.files()) (void)writeFile(candidate / path, text);
    std::string bad = checks.precheck(attempt, candidate, partial);
    (void)sub0platform::removeTree(candidate);
    return bad;
}

void persistCanvas(const Canvas& canvas, const fs::path& attemptDir, AttemptLog& log)
{
    (void)writeFile(attemptDir / "canvas.json", canvas.logJson() + "\n");
    log.record(canvas);
}

namespace {
/// What a job that was stopped had committed: the canvas of this attempt, or of the one before, when its job wrote no result and the worker had changed it.
std::optional<Canvas> interruptedCanvas(const AttemptContext& a)
{
    const WorkflowLayout layout{a.dir};
    for (const int attempt : {a.attempt, a.attempt - 1}) {
        if (attempt < 1 || fs::exists(layout.passDir(a.itemId, attempt) / "agent.json")) continue;
        auto canvas = replayAttempt(a.dir, a.itemId, attempt);
        if (canvas && std::ranges::any_of(canvas->log(), [&](const auto& entry) { return entry.by == a.itemId; })) return canvas;
    }
    return std::nullopt;
}

/// Whether any file reads differently from how it did at `before`: an edit that writes what already stands makes a revision and changes nothing.
bool changedSince(const Canvas& canvas, const Canvas::Mark& before)
{
    if (canvas.mark().added > before.added) return true;
    std::set<std::string> seen;
    for (std::size_t i = before.log; i < canvas.log().size(); ++i) {
        const CanvasLogEntry& entry = canvas.log()[i];
        if (seen.insert(entry.path).second && canvas.text(entry.path) != canvas.textAt(entry.path, entry.revision - 1)) return true;
    }
    return false;
}
}  // namespace

int runCanvasAttempt(const AttemptContext& a)
{
    const fs::path attemptDir = WorkflowLayout{a.dir}.passDir(a.itemId, a.attempt), out = attemptDir / "out";
    (void)files::resetDir(out);
    const std::set<std::string> allowed(a.item->files.begin(), a.item->files.end());
    const ItemChecks checks{a.dir, *a.plan, a.itemId};
    pinAccepted(*a.plan, *a.item, a.attempt, a.dir);   // what the acceptance lands against, and what a `since` brief is measured from
    // The project view below shows the supplied files themselves, folded, and a READ opens any of them: the brief does not list them again.
    std::string system = canvasSystemBlock(workOf(*a.item), checks.brief(SuppliedSeen::inView), a.stance);
    const char* const rangeMode = std::getenv("SUB0SQUAD_EDIT_ADDRESS");
    const bool visibleRanges = rangeMode != nullptr && std::string_view{rangeMode} == "visible-range";
    if (visibleRanges) useVisibleRangePrompt(system);

    const std::optional<Canvas> interrupted = interruptedCanvas(a);   // read before this attempt's log starts
    AttemptLog attemptLog(a.dir, a.itemId, a.attempt);
    Canvas canvas;
    if (interrupted)
        for (const auto& [path, text] : interrupted->files()) { if (allowed.contains(path)) canvas.addFile(path, text); }
    else
        for (const auto& [path, text] : a.baselineFiles) canvas.addFile(path, text);
    // No earlier draft: the canvas starts from what the workspace starts with (the harness's stubs, the plan's scaffold), so the first turn edits a file that
    // compiles instead of writing every file from nothing in one reply (tier 1 of 2026-11-17: an 11k-character first draft, cut off three times, refused).
    std::vector<std::string> seeded;
    if (!interrupted && a.baselineFiles.empty())
        for (const auto& [path, text] : checks.startingFiles())
            if (allowed.count(path) && !text.empty()) { canvas.addFile(path, text); seeded.push_back(path); }
    persistCanvas(canvas, attemptDir, attemptLog);

    // What the next message says about the last turn: the failure of the earlier draft to begin with, then a gate failure, a refusal or the lines a read asked for.
    std::string seededNote;
    for (const auto& p : seeded) seededNote += (seededNote.empty() ? "" : ", ") + p;
    std::string verdict = a.baselineFiles.empty() ? (seeded.empty() ? std::string{} : "These files are what the workspace starts with (" + seededNote + "): change them with edits, or write one whole when it is only a stub.") : (a.draftVerdict.passed() ? renderPrompt("worker/accepted-draft") + "\n" : a.draftOrigin.empty() ? std::string{"These files are your best earlier draft. It failed:\n"} : "These files are an earlier draft from before '" + a.draftOrigin + "' was divided (keep what is right, fix the rest). It failed:\n") + a.draftVerdict.told();
    if (interrupted) {
        verdict = renderPrompt("worker/canvas/resumed");
        for (const auto& path : canvas.paths()) seeded.push_back(path);   // judged before the first turn, as starting files are
    }
    std::string focus = interrupted || !a.draftVerdict.current() ? std::string{} : a.draftVerdict.text;      // the text whose file:line references keep regions of the view open
    std::string partial;                  // a reply cut off at the token limit, so far: the next reply is appended to it
    std::string prefill;                  // this turn continues `partial` as the assistant's own message, from this text (empty: not a prefill turn)
    int prefilled = 0;                    // continuations sent as a prefill (the rest fell back to the tail prompt)
    int spent = 0;                        // turns used of repairTurns + 1
    int rejects = 0, aborts = 0, continuations = 0, calls = 0, commits = 0, reverts = 0, concernCount = 0, concernOnly = 0;
    std::vector<Concern> raised;   // every concern of this attempt: the job's result (stance.hpp)
    const char* const simpleProfile = std::getenv("SUB0SQUAD_T0_SIMPLE");
    const bool simpleT0 = simpleProfile && std::string_view{simpleProfile} == "1";
    const int freeRejects = simpleT0 ? 0 : 3;
    const int freeAborts = simpleT0 ? 0 : 2;
    const int freeContinuations = simpleT0 ? 1 : 3;
    bool verified = false, haveFiles = false, stagnated = false;
    int bestFailing = -1;                 // fewest failing tests of any committed revision, and where it was
    std::map<std::string, int> bestRevision;
    bool bestIsSeed = false;              // the best tested revision is the starting files, not the worker's: a draft is not traded back for them
    std::string lastFinish, lastGate, lastRefusal;
    bool refusedAgain = false;            // the attempt was stopped for the same refusal, again and again
    // Scope escalation. A file that exists is improved by edits; FILE may replace only a file that does not exist yet or is a stub. When edits stop
    // making progress (kRestructureAfter tested revisions in a row without fewer failing tests), the harness widens the scope: the worker is told the
    // approach may be wrong and FILE is allowed for every file. Tier 0 wrong-approach (2026-11-18): offered a whole rewrite on turn 0, the 35B wrote
    // 300-650-line files past the token limit; stitched from continuations they did not compile, and the attempts went on repairing seams.
    constexpr int kRestructureAfter = 2;
    bool restructure = false;
    int noProgress = 0, restructuredAt = -1;
    // A file cut off part way (its braces still open at its end: T0 half-written, 2026-11-18, 3/3 first attempt before the edits-first scope, 0/3
    // after it: the completion stopped as a big edit over and over). It is named as cut off, with the form that finishes it (the A/B of 2026-11-18 on
    // the 35B, 5 runs an arm: the hint 2/5 in 4-7 turns; treating it as a stub 0/5; lifting the edit size limits 0/5; neither 4/19).
    const auto cutOff = [&](const std::string& path, const std::string& text) { return endsInsideBlock(path, text); };
    const auto starting = checks.startingFiles();
    const auto isStub = [&](const std::string& path, const std::string& text) {   // the stub a workspace starts with (the harness's or the plan's), or a skeleton's `not implemented` bodies
        if (text.find("not implemented") != std::string::npos) return true;
        const auto stub = starting.find(path);
        return !text.empty() && stub != starting.end() && text == stub->second;
    };
    // After a tested revision: a revision with fewer failing tests than the best so far is progress; anything else counts towards the escalation.
    const auto scopeRefusalFor = [&](const std::string& path) -> std::string {   // why a FILE over `path` is refused now ("" when it is allowed)
        if (restructure || !canvas.has(path) || isStub(path, canvas.text(path))) return {};
        return "FILE would replace " + path + ", which exists and is not a stub. Improve it with edits instead: SYMBOL for a whole function (replaced, or added "
               "when it is new), SEARCH/REPLACE for a few lines; a new design goes in function by function. The harness allows a restructure once edits stop "
               "making progress.";
    };
    // The second way edits fail to make progress: the worker keeps writing the rewrite and every reply is stopped (2026-11-18, 35B wrong-approach: 0 of 3,
    // every turn stopped). kRestructureAfter scope stops in a row, with no tested revision between them, widen the scope too.
    // The run store (on by default, opt out with SUB0SQUAD_STORE=0):
    // unified run store segment for this attempt, plus live streaming feeds and content-addressed bodies.
    ModelCalls model(a.dir, "item-" + a.itemId + "-a" + std::to_string(a.attempt));
    const fs::path& storeDir = model.storeDir();
    RunStoreWriter* const runStore = model.store();
    int scopeStops = 0;
    const auto widen = [&](const std::string& why, int call, std::string& verdictOut) {
        restructure = true;
        restructuredAt = call;
        verdictOut += "\nRESTRUCTURE ALLOWED: " + why + ", so the approach itself may be wrong (its structure, its grammar, how data flows through it). You may "
                      "now replace a file whole: FILE, the complete new file, written in steps when it is long (FILE with its first part, then one SYMBOL edit "
                      "for each function still to add). Edits remain allowed.";
        recordVerdictInStore(runStore, storeDir, a.itemId, "", a.attempt, call, "scope widened: restructure allowed: " + why);
        std::println("canvas turn {}: restructure allowed ({})", call, why);
        events::note("restructure allowed: " + why);
    };
    const auto noteProgress = [&](bool improved, int call, std::string& verdictOut) {
        noProgress = improved ? 0 : noProgress + 1;
        scopeStops = 0;
        if (restructure || noProgress < kRestructureAfter) return;
        widen(std::to_string(noProgress) + " tested revisions in a row have not reduced the failing tests", call, verdictOut);
    };
    const auto noteScopeStop = [&](int call, std::string& verdictOut) {
        if (restructure || ++scopeStops < kRestructureAfter) return;
        widen(std::to_string(scopeStops) + " replies in a row were stopped for growing into a rewrite", call, verdictOut);
    };
    // The same refusal three times running (line numbers aside) is a worker that cannot see its error: more turns repeat it (run-v11's tester spent six
    // turns an attempt on one compile error, catalogue row 72). The attempt stops and says why; the ladder decides with that evidence. Three, not
    // `kRefusalsToStop`: the first refusals cost no turn, and each is answered with the files as they now stand.
    constexpr int kWorkerRefusals = 3;
    const auto stopped = [&](int times, int call, const std::string& what, const std::string& why) {
        if (times < kWorkerRefusals) return false;
        stagnated = refusedAgain = true;
        recordVerdictInStore(runStore, storeDir, a.itemId, "", a.attempt, call, "stopped: the same " + what + " three times running: " + clip(why, 600));
        std::println("canvas turn {}: the same {} three times running: stopped", call, what);
        return true;
    };
    double totIn = 0, totOut = 0, decodeTps = 0, prefillTps = 0;
    long changedLines = 0;

    // The view (view.hpp): the project as accepted when the attempt began (its pin), this canvas over it, and what this role has read on the item before.
    ContextDesk desk{ContextScope::open(a.dir, a.plan, {workerRole(workOf(*a.item)), a.itemId, a.attempt}), *runStore, storeDir};   // what this attempt asks to read
    const ProjectTexts project = desk.scope().view();
    std::vector<std::string> nearest;
    for (const auto& id : a.plan->dependencyClosure(a.itemId))
        if (const WorkItem* dep = a.plan->find(id)) nearest.insert(nearest.end(), dep->files.begin(), dep->files.end());
    nearest.insert(nearest.end(), a.item->card.include.begin(), a.item->card.include.end());
    nearest.insert(nearest.end(), a.item->gate.tests.begin(), a.item->gate.tests.end());
    std::string sample;
    for (const auto& [path, textNow] : canvas.files()) sample += textNow;
    for (const auto& [path, text] : project) if (sample.size() < 20000) sample += text;
    const TokenScale scale = tokenScale(a.engine, sample, a.dir);
    const std::size_t budget = turnBudget(a.engine, a.maxTokens);
    KeptViews views(a.dir, toString(workOf(*a.item)), a.itemId);
    const auto currentTexts = [&] {   // what the reader can open: the project at the pin with the canvas over it
        std::map<std::string, std::string> texts;
        for (const auto& [path, text] : project)
            if (!allowed.contains(path)) texts[path] = text;
        for (const auto& [path, textNow] : canvas.files()) texts[path] = textNow;
        return texts;
    };
    if (const auto gone = views.dropOrphans(currentTexts()); !gone.empty()) {
        std::string names;
        for (const auto& [path, target] : gone) names += (names.empty() ? "" : ", ") + path + "#" + target;
        recordVerdictInStore(runStore, storeDir, a.itemId, "", a.attempt, -1, "kept reads whose code is gone were dropped: " + names);
    }
    const auto reviewed = latestFindings(a.dir, a.itemId, a.attempt);   // its findings are marked under their lines, where those lines are now

    // What the loop does in several places, each said once.
    const auto writeOut = [&] {   // out/ holds exactly the canvas's current files: what the gate judges and what the attempt hands on
        (void)files::resetDir(out);
        for (const auto& [path, textNow] : canvas.files())
            if (!writeFile(out / path, textNow)) { std::println(stderr, "llm-agent: cannot write {}", path); return false; }
        return true;
    };
    const auto selfCheck = [&] {   // the item's gate over out/, not published; afterwards gate.txt (and lastGate) describe out/
        const int rc = checks.gate(a.attempt);
        lastGate = readArtefact(a.dir, artefact::gateText, {a.itemId, a.attempt});
        return rc;
    };
    const auto markBest = [&](int failing, bool seed) {
        bestFailing = failing;
        bestIsSeed = seed;
        for (const auto& path : canvas.paths()) bestRevision[path] = canvas.revision(path);
    };
    const auto restoreBest = [&] {   // back to the best tested revision, as new revisions (the ones undone stay in the history); returns which were undone
        std::string undone;
        for (const auto& [path, rev] : bestRevision)
            if (canvas.has(path) && canvas.revision(path) != rev) { undone += (undone.empty() ? "" : ", ") + path + " r" + std::to_string(canvas.revision(path)); (void)canvas.revertTo(path, rev, "harness", canvas.revision(path)); }
        persistCanvas(canvas, attemptDir, attemptLog);
        return undone;
    };
    if (const int f = failingTests(a.draftVerdict.text); f >= 0 && a.draftVerdict.current() && !a.baselineFiles.empty() && !interrupted) markBest(f, false);

    // The issues layer (Sub0Canvas docs/LAYERED_DOCUMENT.md): a verdict is parsed into issues bound to stable block ids, the worker is shown their summary (every
    // failure, each with the function it is in or likely in), the first few in full with their functions' code (slice 2), and reads any one in full with
    // `=== READ: ISSUE n ===`. SUB0SQUAD_ISSUE_LAYER picks the mode, so one build is measured every way: 0 off (the gate's text), 1 always on, 2 (the
    // default) adaptive: on only where the gate's text is clipped, by length or by more than kAdaptiveIssues failures, since on tier 0 the summary helped
    // long, clipped verdicts and cost short ones. SUB0SQUAD_ISSUE_INLINE is how many issues are shown in full (default 3; 0 is slice 1's summary alone).
    // kAdaptiveIssues is the gate's own excerpt (gate.txt keeps six failures): at 3, adaptive showed the layer for fix-many's five short failures, which
    // the gate's text already held, and cost it as much as always-on (Sub0Canvas docs/LAYERED_DOCUMENT.md, "Slice 2 on tier 0").
    constexpr std::size_t kAdaptiveIssues = 6;
    const auto envInt = [](const char* name, int fallback) {
        const char* v = std::getenv(name);
        if (!v || !*v) return fallback;
        char* end = nullptr;
        const long n = std::strtol(v, &end, 10);
        return end && *end == '\0' && n >= 0 && n <= 100 ? static_cast<int>(n) : fallback;
    };
    const int issueMode = std::min(envInt("SUB0SQUAD_ISSUE_LAYER", 2), 2);
    const bool issueLayer = issueMode != 0;
    const auto inlineIssues = static_cast<std::size_t>(envInt("SUB0SQUAD_ISSUE_INLINE", 3));
    BlockIndex blockIndex;
    // What the attempt's earlier `layers/turn-N.json` files already hold: each file carries only the events since the one before and each text once
    // (Sub0Canvas docs/LAYERED_DOCUMENT.md). `...Before` is that state as the newest file found it: a second verdict in one turn rewrites that file and starts from there.
    std::size_t eventsCarried = 0, eventsBefore = 0;
    std::set<std::string> textsCarried, textsBefore;
    int layerTurn = -1;
    std::vector<LayerItem> issues;
    int issueReads = 0;
    int layerShown = 0, layerPassed = 0;   // failing verdicts shown through the layer, and those adaptive mode left as the gate's text
    // The verdict for a failing gate (`tests`: the gate ran the tests; else `text` is the compile or parse check's output) and the focus that keeps the
    // anchored functions open. Without the layer, or where adaptive mode finds the gate's own text enough: the clipped text, as before.
    const auto layeredVerdict = [&](const std::string& text, bool tests, std::size_t clipAt, std::string& focusOut) {
        focusOut = text;
        if (!issueLayer) return text;   // whole: the composer fits it to the window
        blockIndex.setTurn(calls);
        for (const auto& [path, textNow] : canvas.files()) blockIndex.update(path, textNow);
        const std::string all = tests ? readArtefact(a.dir, artefact::failures, {a.itemId, a.attempt}) : std::string{};
        std::map<std::string, std::string> testSources;   // the item's tests as the gate ran them: a test is localised from its own function's expressions
        for (const auto& t : a.item->gate.tests) if (const std::string src = slurp(attemptDir / "ws" / t); !src.empty()) testSources[t] = src;
        issues = parseIssues(all.empty() ? text : all, blockIndex, testSources);
        if (runStore) {
            // On the store an issue is its node's: two nodes failing alike are two items, and a reader asks for one node's by `item`, not by what a key contains.
            const auto keyOf = [&](const LayerItem& issue) { return issue.key.empty() ? std::string{} : "issues/" + a.item->id + "/" + issue.key; };
            std::vector<sub0canvas::ItemInput> inputs;
            for (const LayerItem& issue : issues) {
                sub0canvas::ItemInput& in = inputs.emplace_back();
                in.item = issue;
                in.item.key = keyOf(issue);
                in.data = std::format("{{\"item\":\"{}\",\"attempt\":{}}}", a.item->id, a.attempt);
            }
            (void)runStore->putLayer("issues", "squad-gate", inputs);
            for (auto& issue : issues)   // what the store holds is what the verdict is built from; an item it did not take (an empty key) stays as parsed
                if (const auto* held = runStore->store().item(keyOf(issue))) {
                    const int number = issue.number;
                    std::string key = std::move(issue.key);
                    issue = held->item;
                    issue.number = number;
                    issue.key = std::move(key);
                }
        }
        std::map<std::string, int> revisions;
        for (const auto& path : canvas.paths()) revisions[path] = canvas.revision(path);
        if (calls == layerTurn) {
            eventsCarried = eventsBefore;
            textsCarried = textsBefore;
        } else {
            layerTurn = calls;
            eventsBefore = eventsCarried;
            textsBefore = textsCarried;
        }
        SnapshotSpec snapshot;
        snapshot.turn = calls;
        snapshot.files = canvas.files();
        snapshot.revisions = revisions;
        snapshot.layers = {{"issues", issues}};
        snapshot.layerMeta = {{"issues", issuesLayerMeta()}};
        snapshot.eventsFrom = eventsCarried;
        snapshot.textsCarried = &textsCarried;
        (void)writeFile(attemptDir / "layers" / ("turn-" + std::to_string(calls) + ".json"), layeredJson(snapshot, blockIndex) + "\n");
        eventsCarried = blockIndex.events().size();
        if (issues.empty()) return text;
        if (issueMode == 2 && text.size() <= clipAt && issues.size() <= kAdaptiveIssues) { ++layerPassed; return text; }   // it fits: sent unchanged
        ++layerShown;
        focusOut = text + "\n" + layerFocus(issues, blockIndex);
        const std::string summary = layerSummary(issues, blockIndex);
        const std::string inlined = layerInline(issues, blockIndex, canvas.files(), inlineIssues);
        if (tests) return text.substr(0, text.find('\n') + 1) + summary + inlined;   // the gate's count line, every failure, the first few in full
        // Diagnostics keep the compiler's own words (source lines and carets) unless every one is already shown in full.
        const bool allInline = !inlined.empty() && inlined.rfind("In full:", 0) == 0;
        return summary + inlined + (allInline ? std::string{} : "The compiler's own words:\n" + text);
    };

    // EXPERIMENT (SUB0SQUAD_FIXSITE=1, the A/B of 2026-11-18): a compile verdict says the cause may be away from the lines the errors name. T0
    // undeclared-member/-many (T1's check_eol): the 35B edited the definition and the call the errors named, never the declaration the class lacked.
    // Plan and act are separate by default. The experiment switch still permits a direct control and the options prompt.
    const auto thinkPlanMode = [] {
        const char* value = std::getenv("SUB0SQUAD_THINKPLAN");
        return std::string_view{value && *value ? value : "read-handoff"};
    }();
    const bool compareOptions = thinkPlanMode == "options";
    const bool handoffRead = thinkPlanMode == "read-handoff";
    FoldEchoWindow foldEchoes;
    const bool separatePlan = thinkPlanMode == "steps" || compareOptions || handoffRead;
    std::string carriedPlan;    // the plan the last turn wrote, for this turn to carry out
    int plans = 0;
    const bool fixSite = [] { const char* v = std::getenv("SUB0SQUAD_FIXSITE"); return v && std::string_view{v} == "1"; }();
    // The owner's wording (2026-11-18): every error reviewed, the root cause addressed directly, the how left to the worker.
    const std::string causeNote = "Review all of these errors together before you edit: several may come from one root cause, and an error is reported "
                                  "where the compiler noticed it, which is not always where the cause is. Address the root cause directly; how is yours "
                                  "to decide.\n";

    // A seeded canvas is judged before the first turn, so the worker starts from what fails (a fix-one-bug task names its bug; stubs say every test fails)
    // instead of having to edit before it can see anything. It is also the first best revision: a commit worse than the seed is undone.
    // Starting files that do not compile say so with their errors, in the numbering the worker is shown (else its first sight of the problem is a
    // refusal of its own edit).
    bool headCompiles = true;
    const bool seedComplete = !seeded.empty() && seeded.size() == a.item->files.size();
    const std::string seedBad = seedComplete ? precheckCanvas(canvas, checks, a.attempt, attemptDir) : std::string{};
    if (!seedBad.empty()) {
        headCompiles = false;
        verdict += "\nThey do not compile as they stand:\n" + layeredVerdict(seedBad, false, 1500, focus);
        if (fixSite) verdict += "\n" + causeNote;
        recordVerdictInStore(runStore, storeDir, a.itemId, "", a.attempt, -1, "the starting files were checked before the first turn and do not compile: " + clip(seedBad, 600));
    }
    if (seedComplete && seedBad.empty() && checks.canGate()) {
        (void)writeOut();
        const int rc = selfCheck();
        recordVerdictInStore(runStore, storeDir, a.itemId, "", a.attempt, -1, "the starting files were checked before the first turn: " + (rc == 0 ? std::string{"the item's tests pass"} : lastGate));
        if (rc == 0) verified = haveFiles = true;
        else {
            const auto [failed, total] = gateTestCounts(lastGate);
            if (failed >= 0) markBest(failed, true);
            verdict += "\nThe tests were run on them as they stand and failed:\n" + layeredVerdict(lastGate, true, 1500, focus);
            if (writesCode(workOf(*a.item)) && total >= 8 && failed >= total - total / 4)
                widen("the starting implementation fails at least three quarters of the owner tests", -1, verdict);
        }
    }
    // What the worker read stays open in the view for the rest of the attempt (`path:line` references, the form the folded view's focus takes), and a
    // read of lines already read on an unchanged revision is named as such (tier 1 of 2026-11-18: only the latest answer stayed in view, the regions
    // folded again, and the 35B read the same two ranges at least six times, its reads used up and turns spent).
    std::string readFocus;
    std::vector<ReadRequest> readKept;    // the line and symbol reads of this attempt, answered again when the view cannot keep them open
    std::map<std::string, std::pair<int, int>> readBefore;   // "path LINES a-b" | "path SYMBOL name" -> (turn, revision of the file then)
    std::string verdictBeforeRead;
    bool verdictIsRead = false;           // the verdict is a read answer (set where it is written, cleared once a message carried it)
    std::string carriedReasoning;         // the end of reasoning that ran out before an edit, shown with the next turn
    std::string carriedLoop;              // ... and what repeated, when the reasoning was stopped in a loop (rolled back to where it began)
    bool evidenceNeedsPlan = true;     // the initial plan or a new checked failure in the simple workflow
    bool decideNext = false;              // the next turn writes down what was reasoned, with thinking off
    std::string loopKept;                 // a loop stop: the reply up to where the loop began (Runaway::keep), set by the stream guard
    std::string interception;             // the next turn resumes `partial` after a loop: the reply so far in full, then this instruction
    int loopStreak = 0;                   // loop stops in a row: the first is rolled back and continued, a second starts afresh
    bool rolledBack = false;              // `partial` is a loop's rollback: a reply that moves on to other blocks keeps it, made whole (completeCutFile)
    int thinkingStops = 0;
    // Staged revisions: a transaction that does not compile is still KEPT (as revisions with its diagnostics), never discarded; it is fixed by the next
    // edits. The out/ directory holds only revisions that compile, and the gate runs only on those.
    int staged = 0;
    VisibleLines issuedLines;
    while (!verified && spent <= a.repairTurns) {
        // ---- the message: the card, the verdict, and the current revision folded to fit what the window has left ----
        // A verdict is clipped to 2,400 characters (a gate's output, a refusal), but a READ answer is what the worker asked to see: it gets the window
        // left after a minimal view of every file. Clipped like a gate output, the worker never saw the lines it read and asked again until its turns ran
        // out (tier 1 of 2026-11-17: attempts 2 and 4 only ever read, and committed nothing).
        const bool editAfterRead = handoffRead && verdictIsRead;
        const bool planStep = separatePlan && !decideNext && !editAfterRead && partial.empty()
                              && (!simpleT0 || evidenceNeedsPlan) && plans < 2 * (a.repairTurns + 2);
        if (planStep) evidenceNeedsPlan = false;
        VisibleLines shownLines;
        if (partial.empty()) issuedLines.clear();
        // A transaction refusal replaces the last message, but the measured near pass still describes this canvas.
        std::string repairEvidence;
        if (editAfterRead && !verdictBeforeRead.empty())
            repairEvidence = "\nRepair evidence from before the read:\n" + verdictBeforeRead + "\n";
        else if (headCompiles && !restructure && bestFailing == 1 && failingTests(lastGate) == 1 && verdict.find("GATE FAIL: 1 of ") == std::string::npos)
            repairEvidence = "\nThe current tested revision still has this failing assertion:\n" + lastGate + "\n";
        std::map<std::string, FoldEchoes> issuedEchoes;
        std::size_t ownTokens = 0;
        for (const auto& [path, textNow] : canvas.files()) ownTokens += scale.tokens(textNow);
        // The files as they stand, each under its header, then the rest of the project as far as the band shows it, all in at most `room` tokens.
        const auto viewAt = [&](std::size_t room) {
            issuedEchoes.clear();
            shownLines.clear();
            if (canvas.paths().empty()) return std::string{"No file exists yet. Write every file whole: === FILE: <path> === ... === END FILE ===\n"};
            ViewInput input;
            for (const auto& [path, text] : project)
                if (!allowed.contains(path)) input.project[path] = text;
            input.attempt = canvas.files();
            input.own = canvas.paths();
            input.nearest = nearest;
            // Own files whole when they fit, then their neighbours while under the floor; never past the room.
            const std::vector<ViewMark> marks = reviewed ? findingMarks(reviewed->first, reviewed->second, canvas.files()) : std::vector<ViewMark>{};
            const RenderedView view = renderView(input, {focus + "\n" + readFocus, views.held(), marks}, {ownTokens + ownTokens / 4 + 200, room, scale});
            std::string shown;
            for (const auto& path : canvas.paths()) {
                const std::string& textNow = canvas.text(path);
                const auto rows = view.own.find(path);
                const std::string body = rows == view.own.end() ? std::string{} : rows->second;
                if (const auto echoes = view.echoes.find(path); echoes != view.echoes.end()) issuedEchoes[path] = echoes->second;
                if (allowed.contains(path)) rememberVisibleLines(shownLines, path, body);
                shown += "=== CANVAS: " + path + " (revision " + std::to_string(canvas.revision(path)) + ", " + std::to_string(std::count(textNow.begin(), textNow.end(), '\n')) + " lines) ===\n" + body + "=== END CANVAS ===\n";
            }
            if (!view.context.empty()) shown += "=== PROJECT (read only; READ any of it) ===\n" + view.context + "=== END PROJECT ===\n";
            return shown;
        };
        std::string notes;   // what the view cannot say for itself: files still to write, and a file cut off part way
        if (!canvas.paths().empty()) {
            for (const auto& f : a.item->files) if (!canvas.has(f)) notes += "(" + f + " does not exist yet: write it whole with === FILE: " + f + " ===)\n";
            // A cut-off file is named as such, with the form that finishes it under the edits-first scope (without it the 35B's first moves were a
            // 43-line SEARCH of the cut region and a 165-line completion, both stopped; appending after the last line never came up).
            for (const auto& path : canvas.paths())
                if (const std::string& t = canvas.text(path); cutOff(path, t)) {
                    const auto n = std::to_string(std::count(t.begin(), t.end(), '\n') + (t.empty() || t.back() == '\n' ? 0 : 1));
                    notes += "(" + path + " is cut off: it ends at line " + n + " inside a block that is never closed. Finish it by appending only what is "
                             "missing after its last line: === EDIT: " + path + " AFTER " + n + " === then the rest of the code, then === END EDIT ===. "
                             "Preserve the completed prefix. Finish the open scopes and implement the public entry point in the namespace declared by the header.)\n";
                }
        }
        const std::string closer = canvas.paths().empty() || ((simpleT0 || visibleRanges) && planStep) ? std::string{}
            : "Reply with the transaction that fixes EVERYTHING listed above (every failing test, every error, one edit each), its form picked once by the rules above: " +
              std::string{restructure ? "a few functions wrong, edit just them; the approach wrong, the complete new file (in steps when it is long).\n"
                          : visibleRanges ? "a few visible lines wrong, LINES; a function wrong or missing, SYMBOL.\n"
                                          : "a few lines wrong, SEARCH/REPLACE; a function wrong or missing, SYMBOL (as many as it takes; FILE only for a file that is new or a stub).\n"} +
              "The edit reply has a " + std::to_string(a.maxTokens) + "-token budget. "
              "Use normal formatting and short comments for non-obvious constraints. Keep each rule in one place "
              "and preserve every check the contract requires. A longer file can be written in steps "
              "(its first part, then the remaining functions as SYMBOL edits).\n";
        const auto count = [&](std::string_view t) { return scale.tokens(t); };
        const auto fitted = [&](const std::string& whole) {   // whole lines, the start and the end, saying what was left out
            return [&whole, &scale](std::size_t room) { return fitText(whole, scale.chars(room)); };
        };
        // What was read earlier in this attempt and the view cannot keep open is answered again from the files as they now stand.
        std::string readCarried;
        const std::size_t viewFloor = kViewFloorPerFile * std::max<std::size_t>(1, canvas.paths().size());
        const std::size_t others = count(system) + count(a.card) + count(a.guidance) + count(verdict) + count(closer);
        const std::string wholeView = viewAt(std::max(viewFloor, budget > others ? budget - others : 0));
        if (!verdictIsRead) {
            std::set<std::string> done;
            for (const auto& rq : readKept) {
                const std::string key = rq.path + " " + rq.symbol + " " + std::to_string(rq.from) + "-" + std::to_string(rq.to);
                if (!canvas.has(rq.path) || !done.insert(key).second) continue;
                const std::string ans = answerRead(rq, canvas.text(rq.path));
                std::string last;   // the answer's last numbered line: in the view when the region is open there
                std::istringstream in(ans);
                for (std::string l; std::getline(in, l);) if (l.find("| ") != std::string::npos && l.find("| ") < 8) last = l;
                if (!last.empty() && wholeView.find(last) == std::string::npos) readCarried += ans;
            }
            if (!readCarried.empty()) readCarried = "The lines you read earlier in this attempt, as they now stand (the view below has no room to keep them open):\n" + readCarried;
        }
        const std::string carriedReads = readCarried;
        const std::string planText = carriedPlan;
        const std::string verdictText = verdict.empty() ? std::string{} : "\n" + verdict + "\n";
        // What gives way first: the plan (to an eighth of the turn), the verdict (a read answer is what the worker asked to see, and gives way last),
        // the evidence, the view, and then the reads carried because the view could not keep them.
        const std::string fixedSystem = system, cardText = a.card;
        const std::string since = landedSincePin(*a.plan, *a.item, a.attempt, a.dir);   // said only while another item's work has landed on these files
        const std::string guidance = (since.empty() ? std::string{} : "\n" + since) + (a.guidance.empty() ? std::string{} : "\n" + a.guidance + "\n");
        std::vector<Section> sections{
            {"system", fixedSystem, 9, 0, {}},
            {"card", cardText, 9, 0, {}},
            {"guidance", guidance, 9, 0, {}},
            {"evidence", repairEvidence, 2, kVerdictFloor / 2, fitted(repairEvidence)},
            {"verdict", verdictText, verdictIsRead ? 5 : 1, kVerdictFloor, fitted(verdictText)},
            {"reads", carriedReads, 4, kReadsFloor, fitted(carriedReads)},
            {"view", wholeView + notes, 3, viewFloor, [&](std::size_t room) { return viewAt(room > count(notes) ? room - count(notes) : 0) + notes; }},
            {"plan", planText, 0, budget / 8, fitted(planText)},
            {"closer", closer, 9, 0, {}},
        };
        const Composed composed = compose(std::move(sections), budget, count);
        const std::string &turnSystem = composed.texts[0], &evidenceSent = composed.texts[3], &verdictSent = composed.texts[4], &readsSent = composed.texts[5],
                          &state = composed.texts[6], &planView = composed.texts[7];
        if (visibleRanges && partial.empty()) {
            // A read can be visible above the Canvas even when the body cannot fit inside its folded view.
            const std::string shownAnswers = verdictSent + "\n" + readsSent;
            for (const auto& read : readKept) {
                if (!allowed.contains(read.path) || !canvas.has(read.path)) continue;
                const std::string answer = answerRead(read, canvas.text(read.path));
                if (shownAnswers.find(answer) != std::string::npos) rememberVisibleLines(shownLines, read.path, answer);
            }
        }
        for (const auto& [path, lines] : shownLines) desk.shown(path, lines);
        if (visibleRanges && partial.empty()) issuedLines = shownLines;
        const std::string user = composed.texts[1] + composed.texts[2] + evidenceSent + verdictSent + "\n" + readsSent + state + composed.texts[8];
        verdictIsRead = false;
        // Reasoning that ran out before an edit is kept, not thrown away: its end comes back with this turn, which runs with thinking off so the decision
        // already reasoned out is written down (the 35B runs: 19 turns, 114k tokens of thinking that never reached an edit).
        // A loop in the thinking is the same, rolled back to where the loop began, and the decision asked for names the loop: the "change strategy"
        // step of the loop ladder, with a fresh decoding state and no penalty (docs/core/backlog.md).
        const std::string carried = carriedReasoning.empty() ? std::string{}
            : !carriedLoop.empty()
            ? "\nYour reasoning in the last turn went round in a loop (" + carriedLoop + ") and was stopped where the loop began. What came before it is kept. Its end:\n[reasoning]\n" +
                  carriedReasoning + "\n[end of reasoning]\nDo not reason over it again. Pick one approach (a different one if the loop was going nowhere) and write the transaction now.\n"
            : "\nYour reasoning from the last turn is kept: it ran out before you wrote an edit. Its end:\n[reasoning]\n" + carriedReasoning +
              "\n[end of reasoning]\nDo not start the reasoning over. Write the transaction it was leading to now.\n";
        carriedReasoning.clear();
        carriedLoop.clear();
        std::string planForTurn = std::move(carriedPlan);
        carriedPlan.clear();
        const std::string planned = planView.empty() ? std::string{}
            : (editAfterRead ? "\nYour current plan:\n" : "\nYour plan from the last turn:\n") + planView +
              "\nCarry it out now: reply with the transaction it describes (the forms above), written once.\n";
        std::vector<ChatMessage> convo = {{"system", turnSystem}, {"user", user + carried + planned}};
        // A reply cut off at the token limit is continued as itself: its text so far goes back as the assistant's own unfinished message (a prefill), cut to
        // its last complete line, so the model carries on token by token, seeing everything it wrote (2026-11-18: shown only a 700-character tail, the 35B
        // lost its own design and wrote a second engine after the cut; a prefill ending mid-token, `ret`, is ended at once, one at a line end is continued).
        // Prompt, partial and the reply's budget must fit the context; when they do not, the tail is shown and the rest asked for (the fallback).
        prefill.clear();
        if (!partial.empty() && !interception.empty()) {   // after a loop: the reply rolled back to where the loop began, shown whole, then the interception
            convo.push_back({"assistant", partial});
            convo.push_back({"user", interception + "\nYour reply so far is above, rolled back to where the loop began; it is kept. Continue it from its end: "
                                                    "only what is still missing, nothing already written, no header, no fence, and finish it."});
            interception.clear();
        } else if (!partial.empty()) {
            const auto nl = partial.rfind('\n');
            const std::string atLine = nl == std::string::npos ? std::string{} : partial.substr(0, nl + 1);
            const auto estimate = static_cast<int>(scale.tokens(turnSystem + user + carried + planned + atLine)) + a.maxTokens;
            if (!atLine.empty() && estimate < a.engine.contextTokens) {
                prefill = atLine;
                convo.push_back({"assistant", prefill});
            } else {
                convo.push_back({"assistant", "[your reply so far is kept; it was cut off at the token limit]"});
                convo.push_back({"user", continuationPrompt(partial)});   // resumed at a line boundary: mid-line resumes lost spaces and lost their place
            }
        }

        EngineProfile turnEngine = a.engine;
        turnEngine.seed = turnSeed(a.engine.seed, a.itemId + "#" + std::to_string(a.attempt) + "#" + std::to_string(calls));
        const bool decide = decideNext || editAfterRead;   // write the edit after reasoning or an experimental read handoff
        decideNext = false;
        if (decide || !prefill.empty()) turnEngine.thinking = false;   // a prefill continues the answer: the template closes the reasoning before it
        if (headCompiles && !restructure && bestFailing == 1 && commits > 0 && partial.empty() &&
            writesCode(workOf(*a.item)) && failingTests(lastGate) == 1) {
            convo.back().content += "\nWalk the failing input through the proposed code and check its result against the assertion. "
                                    "If calls can cycle, verify that each cycle consumes input or advances state toward a stopping condition. "
                                    "Preserve a nearby passing case.\n";
        }
        if (planStep) {
            convo.back().content += "\nOn a plan turn, follow the plan-only instruction instead of the transaction format.";
            if (compareOptions) convo.back().content += "\n" + std::string{kThinkOptionsNote};
            if (!restructure && bestFailing == 1 && writesCode(workOf(*a.item)))
                convo.back().content += "\nFollow the single failing input through the current code. Identify the first incorrect value or state "
                                        "and the affected callers. Check that the proposed repair preserves a nearby passing case.\n";
            convo.back().content += kPlanStepNote;
        } else if (turnEngine.thinking && thinkPlanMode == "1") {
            convo.back().content += "\n" + std::string{kThinkPlanNote};
        }
        for (auto& [path, echoes] : issuedEchoes) foldEchoes.remember(path, std::move(echoes));
        {
            std::vector<SectionRecord> record = composed.record;
            for (const auto& path : canvas.paths()) record.push_back({"view:" + path, canvas.text(path).size(), 0, canvas.revision(path)});
            for (auto& entry : record)
                if (entry.id.starts_with("view:")) {
                    const std::string header = "=== CANVAS: " + entry.id.substr(5) + " (";
                    const auto from = state.find(header), to = state.find("=== END CANVAS ===\n", from);
                    entry.sent = from == std::string::npos || to == std::string::npos ? 0 : to - from;
                }
            record.push_back({"reasoning", carried.size(), carried.size()});
            std::size_t sentBytes = 0;
            for (const auto& m : convo) sentBytes += m.content.size();
            record.push_back({"turn", sentBytes, sentBytes});   // everything sent, the fixed wording and the file headers included
            std::ofstream(attemptDir / "compose.ndjson", std::ios::app | std::ios::binary) << composeLine(calls, record, focus + "\n" + readFocus, budget, composed.over) << '\n';
        }
        events::progress(spent, a.repairTurns + 1, calls == 0 ? "generating" : "editing");
        const std::string callKey = "call/" + a.itemId + "/a" + std::to_string(a.attempt) + "/t" + std::to_string(calls);
        std::size_t reasoningChars = 0, reasoningJudged = 0;
        std::string reasoningSoFar;
        const DeltaSink trackReasoning = [&](std::string_view, std::string_view reasoning) {
            reasoningChars += reasoning.size();
            reasoningSoFar += reasoning;
        };
        // Early abort: the reply is judged while it streams and cancelled as soon as it is going wrong in a known way (twice at most per attempt). Thinking
        // that passes its share of the budget with no edit begun is stopped too, with room left: what it reasoned is carried into the next turn.
        Runaway runaway;
        const auto drafts = canvas.files();
        std::map<std::string, std::string> locked;   // under the narrow scope: the files that exist and are not stubs, improved by edits of a function's size
        if (!restructure) for (const auto& [p, t] : drafts) if (!isStub(p, t)) locked[p] = t;
        const std::size_t thinkingCap = turnEngine.thinking ? scale.chars(static_cast<std::size_t>(a.maxTokens * kThinkingShare)) : 0;
        const StreamGuard guard = [&](const std::string& streamed) {
            // The whole reply so far: a prefill turn's stream repeats the prefill (llama.cpp); a fallback continuation is appended to the partial.
            const std::string soFar = !prefill.empty() ? (streamed.rfind(prefill, 0) == 0 ? streamed : prefill + streamed) : partial + streamed;
            if (thinkingCap > 0 && reasoningChars > thinkingCap && soFar.find("=== ") == std::string::npos) { runaway.kind = "thinking"; return true; }
            // Thinking that goes round in a loop (the same verbatim lines, as in a reply) is stopped where the loop began, not at the cap: what came
            // before is carried, and the next turn decides with thinking off (judged every 400 characters of reasoning: the rule walks the whole text).
            if (thinkingCap > 0 && reasoningSoFar.size() >= reasoningJudged + 400 && soFar.find("=== ") == std::string::npos) {
                reasoningJudged = reasoningSoFar.size();
                if (auto r = detectRunaway(reasoningSoFar, {}); r.kind == "repeat") { runaway = {.kind = "thinking-loop", .instruction = r.instruction, .keep = r.keep, .detail = r.detail}; return true; }
            }
            // The scope rules never run out (2026-11-18: after two free stops the 35B's third rewrite went through, ran past the token limit and failed
            // to apply); a scope stop past the free aborts costs a turn instead.
            // A FILE header over a file the scope does not yet open: stopped at the header, before thousands of tokens of rewrite are spent on it.
            for (std::size_t at = soFar.find("=== FILE:"); at != std::string::npos; at = soFar.find("=== FILE:", at + 1)) {
                const std::size_t eol = soFar.find('\n', at);
                if (eol == std::string::npos) break;
                std::string path = soFar.substr(at + 9, eol - at - 9);
                if (const auto close = path.rfind("==="); close != std::string::npos) path.erase(close);
                path.erase(0, path.find_first_not_of(" \t"));
                path.erase(path.find_last_not_of(" \t\r") + 1);
                if (auto why = scopeRefusalFor(path); !why.empty()) { runaway = {"scope", "Your reply was stopped: " + why}; return true; }
            }
            // Keep the whole-file SEARCH guard. Replacement bodies are bounded by tokens so formatting cannot trigger a scope refusal.
            if (!locked.empty())
                if (runaway = detectEditOverrun(soFar, locked, std::numeric_limits<int>::max()); runaway) return true;
            // After a rollback the kept text was judged when it was written: it is not a restatement now (its head may be the draft's, as written).
            runaway = detectRunaway(soFar, rolledBack ? std::map<std::string, std::string>{} : drafts);
            if (runaway && aborts >= freeAborts && runaway.kind != "repeat") runaway = {};   // a loop is always stopped (past the free aborts it costs a turn)
            if (runaway.kind == "repeat") loopKept = soFar.substr(0, std::min(runaway.keep, soFar.size()));
            return static_cast<bool>(runaway);
        };
        const ModelCall modelCall{callKey, a.itemId + " a" + std::to_string(a.attempt) + " t" + std::to_string(calls), a.itemId, "", std::string{toString(workOf(*a.item))}, a.attempt, calls};
        auto reply = model.ask(turnEngine, convo, modelCall, a.maxTokens, a.timeoutSec, trackReasoning, guard);
        const int call = calls++;
        if (!reply) {
            recordActivityTouch(runStore, "agent", a.itemId, std::string{toString(workOf(*a.item))}, a.itemId, "", a.attempt, callKey,
                                "shown", "refused", "", "", 0, 0, a.itemId, reply.error());
            std::println(stderr, "llm-agent: engine call failed: {}", reply.error());
            if (!haveFiles) { recordAttemptFailure(attemptDir, "agent", providerStopped().value_or(FailureClass::engineUnavailable), "the engine call of turn " + std::to_string(call) + " failed: " + reply.error()); return 2; }
            break;
        }
        recordCall(attemptDir, call, a.engine.name, *reply);   // one record per engine call: `run coverage` counts these (backbone review D3)
        totIn += static_cast<double>(reply->promptTokens);
        totOut += static_cast<double>(reply->completionTokens);
        if (reply->predictedMs > 0) decodeTps = static_cast<double>(reply->completionTokens) / (reply->predictedMs / 1000.0);
        if (reply->promptMs > 0) prefillTps = static_cast<double>(reply->promptTokens) / (reply->promptMs / 1000.0);
        lastFinish = reply->finishReason;
        std::println("canvas turn {}: {} prompt tokens, {} completion tokens, finish={}", call, reply->promptTokens, reply->completionTokens, reply->finishReason);

        if (replyEnd(reply->finishReason) == ReplyEnd::stopped && runaway.kind == "thinking-loop") {   // a loop in the thinking: rolled back to where it began, then decided
            if (++thinkingStops > 1) ++spent;
            const std::string& r = reply->reasoning.size() >= reasoningSoFar.size() ? reply->reasoning : reasoningSoFar;
            carriedReasoning = tailAtLine(r.substr(0, std::min(runaway.keep, r.size())), kCarriedReasoningChars);
            carriedLoop = runaway.detail;
            decideNext = true;
            recordVerdictInStore(runStore, storeDir, a.itemId, "", a.attempt, call, "thinking stopped in a loop (" + runaway.detail + "): rolled back to where it began and carried into the next turn, which runs with thinking off");
            std::println("canvas turn {}: thinking loop ({}), carried over", call, runaway.detail);
            events::note("thinking loop stopped and carried over");
            continue;
        }
        if (replyEnd(reply->finishReason) == ReplyEnd::stopped && runaway.kind == "thinking") {   // stopped thinking: kept, and written down next turn (the verdict stands)
            if (++thinkingStops > 1) ++spent;
            carriedReasoning = tailAtLine(reply->reasoning, kCarriedReasoningChars);
            decideNext = true;
            recordVerdictInStore(runStore, storeDir, a.itemId, "", a.attempt, call, "thinking stopped after " + std::to_string(reasoningChars) + " characters with no edit begun: the reasoning is carried into the next turn, which runs with thinking off");
            std::println("canvas turn {}: thinking stopped ({} chars), carried over", call, reasoningChars);
            events::note("thinking stopped and carried over");
            continue;
        }
        if (replyEnd(reply->finishReason) == ReplyEnd::stopped) {   // cancelled while streaming: nothing is applied, the worker is told exactly what to do instead
            if (++aborts > freeAborts) ++spent;   // only a scope stop or a loop gets here once the free aborts are used
            loopStreak = runaway.kind == "repeat" ? loopStreak + 1 : 0;
            partial.clear();
            verdict = runaway.instruction;
            // A loop is caught after the fact and rolled back, not thrown away (owner, 2026-11-18): what came before it (its first copy included) is kept
            // when it holds a block, and the next turn continues it with the interception. No repetition penalty: in code, repetition is often right.
            // The second loop in a row is not rolled back: the kept text led straight back into it (Gemini CLI's loop service likewise recovers once
            // with feedback, then stops).
            if (loopStreak == 1 && loopKept.find("=== ") != std::string::npos) {
                partial = loopKept;
                rolledBack = true;
                interception = verdict;
                verdict.clear();
            } else if (loopStreak > 1) {
                verdict += "\nThis is the second loop in a row, so the reply is not kept this time: start it afresh, built a different way.";
            }
            loopKept.clear();
            // Its own rules decide what follows (the free aborts, a second loop, the widened scope), so the count is not read.
            if (!rolledBack) (void)model.refused(modelCall, {.kind = "reply-cancelled", .reason = verdict, .reply = reply->content, .same = runaway.kind});
            if (runaway.kind == "scope" || runaway.kind == "rewrite-search") noteScopeStop(call, verdict);
            recordVerdictInStore(runStore, storeDir, a.itemId, "", a.attempt, call, "cancelled while streaming (" + runaway.kind + ") after " + std::to_string(reply->content.size()) + " characters");
            std::println("canvas turn {}: cancelled early ({})", call, runaway.kind);
            events::note("reply cancelled early: " + runaway.kind);
            continue;
        }
        loopStreak = 0;
        std::string text;
        if (!prefill.empty()) {   // the server's reply repeats the prefill (llama.cpp): what follows it is the continuation, joined at the line it was cut back to
            const std::string& c = reply->content;
            text = prefill + (c.rfind(prefill, 0) == 0 ? c.substr(prefill.size()) : c);
            ++prefilled;
        } else if (const std::string whole = rolledBack ? finishRolledBackFile(partial, reply->content, [&](const std::string& path) -> const std::string& {
                return canvas.text(path);
            }) : std::string{}; !whole.empty()) {
            text = whole;
        } else {
            text = partial.empty() ? reply->content : joinContinuation(partial, reply->content);
        }
        rolledBack = false;
        // The plan turn's reply: the plan is carried into the act turn (thinking off), and the verdict it answered stands. A reply that went straight to
        // edits is taken as the transaction.
        if (planStep && text.find("=== EDIT") == std::string::npos && text.find("=== FILE") == std::string::npos
                     && text.find("=== READ") == std::string::npos) {
            const auto open = text.find("=== PLAN ===");
            const auto first = open == std::string::npos ? std::string::npos : text.find('\n', open);
            const auto end = first == std::string::npos ? std::string::npos : text.find("=== END PLAN ===", first + 1);
            if (end != std::string::npos) {
                std::string plan = text.substr(first + 1, end - first - 1);
                plan.erase(0, plan.find_first_not_of(" \t\r\n"));
                if (!plan.empty()) {
                    ++plans;
                    carriedPlan = std::move(plan);
                    decideNext = true;
                    recordVerdictInStore(runStore, storeDir, a.itemId, "", a.attempt, call, "plan written (" + std::to_string(carriedPlan.size()) + " characters): carried into the next turn, which runs with thinking off; no turn used");
                    std::println("canvas turn {}: plan written", call);
                    continue;
                }
            }
            if (readReply(reply->finishReason, ReplyNeeds::parts).cut()) {
                ++plans;
                decideNext = true;
                if (first != std::string::npos) carriedPlan = text.substr(first + 1);
                verdict += "\nThe plan ran out of room. Use the current evidence and write the smallest applicable transaction now.";
                recordVerdictInStore(runStore, storeDir, a.itemId, "", a.attempt, call, "bounded plan cut off; continuing to the edit without spending an edit turn");
                continue;
            }
        }
        if (readReply(reply->finishReason, ReplyNeeds::parts).cut() && continuations < freeContinuations && (text.find("=== EDIT:") != std::string::npos || text.find("=== FILE:") != std::string::npos)) {
            ++continuations;
            partial = text;
            recordVerdictInStore(runStore, storeDir, a.itemId, "", a.attempt, call, "cut off at the token limit after " + std::to_string(text.size()) + " characters: asked to continue (continuation " + std::to_string(continuations) + ")");
            std::println("canvas turn {}: cut off, continuing ({})", call, continuations);
            continue;
        }
        partial.clear();

        // Concerns (stance.hpp) come out before the transaction is read: recorded, never applied, never counted as stray text.
        if (const auto concerns = takeConcerns(text); !concerns.empty()) {
            concernCount += static_cast<int>(concerns.size());
            (void)recordConcerns(a.dir, a.itemId, a.attempt, a.itemId, call, concerns);
            raised.insert(raised.end(), concerns.begin(), concerns.end());
            publishConcerns(raised);
            recordVerdictInStore(runStore, storeDir, a.itemId, "", a.attempt, call, std::to_string(concerns.size()) + " concern(s) recorded in concerns.md");
            events::note("worker raised " + std::to_string(concerns.size()) + " concern(s)");
            if (text.find("=== ") == std::string::npos) {   // concerns and no work: acknowledged; the first such reply costs no turn
                if (++concernOnly > 1) ++spent;
                verdict = concernAcknowledgement(concerns);
                continue;
            }
        }

        CanvasReply parsed = parseCanvasReply(text, {}, canvas.files(), &foldEchoes);
        const std::vector<int> issueAsks = issueLayer ? parseIssueReads(text) : std::vector<int>{};
        if (parsed.hasEdits()) desk.unserved(parsed.reads, {modelCall.key, *reply});   // the edit stands
        if (parsed.error.empty() && !parsed.hasEdits()) {
            const bool asksToRead = !parsed.reads.empty() || !issueAsks.empty();
            if (asksToRead) {
                // A read (docs/architecture/canvas.md (Folded views)) costs no turn while it shows lines not yet shown; one that asks only for what the
                // worker has is answered free once, and after that costs a turn. The ceiling is a runaway guard.
                const ContextAnswer given = desk.answer(parsed.reads, canvas.files(), roomWithin(a.engine, a.maxTokens), {modelCall.key, *reply}, !issueAsks.empty());
                std::string answer = given.text();
                const std::size_t notFound = given.notFound();
                const bool showsNew = given.fresh, costs = given.costs;
                int readEarlier = -1;   // every region read before, on the same revision: the turn it was first read in; -1 when any region is new
                for (const auto& [rq, shown, fresh] : given.parts) {
                    const int from = shown.from, to = shown.to;
                    if (const auto texts = currentTexts(); texts.contains(rq.path)) views.keep(rq.path, keptTarget(rq.path, texts.at(rq.path), rq));
                    if (!canvas.has(rq.path) || from <= 0) { readEarlier = -2; continue; }   // not its own file, or an outline: nothing to keep open
                    readKept.push_back(rq);
                    for (int l = from; l <= std::max(from, to); l += 8) readFocus += rq.path + ":" + std::to_string(l) + "\n";
                    const std::string key = rq.path + (rq.symbol.empty() ? " LINES " + std::to_string(rq.from) + "-" + std::to_string(rq.to) : " SYMBOL " + rq.symbol);
                    const int rev = canvas.revision(rq.path);
                    if (const auto seen = readBefore.find(key); seen != readBefore.end() && seen->second.second == rev) { if (readEarlier != -2) readEarlier = std::max(readEarlier, seen->second.first); }
                    else { readEarlier = -2; readBefore[key] = {call, rev}; }
                }
                if (readEarlier >= 0 && issueAsks.empty())
                    answer = "You read all of these lines before (turn " + std::to_string(readEarlier) + ") and they have not changed since: the canvas view keeps "
                             "them open from now on while it has room. Do not read them again; write the edit.\n" + answer;
                for (const int n : issueAsks) {   // an issue in full, its anchors resolved to the lines of the files as they now stand
                    ++issueReads;
                    for (const auto& [path, textNow] : canvas.files()) blockIndex.update(path, textNow);
                    answer += n >= 1 && n <= static_cast<int>(issues.size()) ? layerDetail(issues[static_cast<std::size_t>(n) - 1], blockIndex, canvas.files())
                                                                             : "=== ISSUE " + std::to_string(n) + ": there is no such issue (" + std::to_string(issues.size()) + " listed) ===\n";
                }
                if (costs) ++spent;
                if (handoffRead) {
                    if (!editAfterRead) verdictBeforeRead = verdict;
                    carriedPlan = std::move(planForTurn);
                }
                verdict = renderPrompt("worker/after-read", {{"fresh", showsNew}, {"costs", !showsNew && costs}, {"repeat", !showsNew && !costs}}) + "\n";
                verdict += "The lines you asked to read:\n" + answer;
                verdictIsRead = true;
                recordVerdictInStore(runStore, storeDir, a.itemId, "", a.attempt, call, "read request: " + std::to_string(parsed.reads.size() + issueAsks.size() - notFound) + " region(s) or issue(s) shown" +
                                                  (notFound ? ", " + std::to_string(notFound) + " not found" : std::string{}) +
                                                  (showsNew ? "" : ", all of them shown before") + (costs ? ", a turn used" : ", no turn used"));
                std::println("canvas turn {}: read answered ({} region(s))", call, parsed.reads.size() + issueAsks.size());
                continue;
            }
            ++spent;
            const bool cutThinking = readReply(reply->finishReason, ReplyNeeds::parts).cut() && !reply->reasoning.empty() && text.find("=== ") == std::string::npos;
            if (cutThinking) { carriedReasoning = tailAtLine(reply->reasoning, kCarriedReasoningChars); decideNext = true; }   // kept, not thrown away
            verdict = std::string{readReply(reply->finishReason, ReplyNeeds::parts).cut() ? "Your reply was cut off at the token limit before it held an edit. Write less. " : ""} + "Your reply held no transaction. Reply with one transaction (the forms above) and nothing else.";
            recordVerdictInStore(runStore, storeDir, a.itemId, "", a.attempt, call, "no transaction in the reply (finish " + reply->finishReason + ")" + (cutThinking ? "; its reasoning is carried into the next turn" : ""));
            if (stopped(model.refused(modelCall, {.kind = "no-transaction", .reason = verdict, .reply = text}), call, "reply without a transaction", verdict)) break;
            continue;
        }

        // ---- the transaction: every part that applies is applied (one bad edit never costs the good ones beside it), then the cheap check ----
        const Canvas::Mark before = canvas.mark();
        std::vector<std::string> skipped;
        std::string scopeRefusal;   // FILE over a file that exists and is not a stub, before the scope is widened: refused, nothing applied
        const std::string rangeRefusal = visibleRanges && parsed.error.empty() ? visibleRangeRefusal(parsed, issuedLines) : std::string{};
        scopeRefusal = rangeRefusal;
        if (scopeRefusal.empty())
            for (const auto& [path, body] : parsed.wholeFiles)
                if (scopeRefusal = scopeRefusalFor(path); !scopeRefusal.empty()) break;
        std::string refusal = scopeRefusal;
        std::string skippedNote;
        {
            sub0canvas::CanvasTrial trial(canvas);   // a refused reply leaves the files, their revisions and the log as they were
            if (scopeRefusal.empty()) {
                if (auto applied = applyReply(canvas, parsed, {.allowed = allowed, .by = a.itemId, .partial = true})) skipped = std::move(applied->skipped);
                else refusal = applied.error();
            }
            for (const auto& s : skipped) skippedNote += "- " + s + "\n";
            if (!skippedNote.empty()) skippedNote = "These parts of your reply did not apply (the rest did):\n" + skippedNote;
            if (refusal.empty() && !changedSince(canvas, before))
                refusal = skipped.empty() ? "the transaction changes nothing: the files are exactly as before" : "no part of it applied:\n" + skippedNote;
            if (refusal.empty()) trial.keep();
        }
        if (!refusal.empty()) {
            const int times = model.refused(modelCall, {.kind = "transaction-refused", .reason = refusal, .reply = text, .same = rangeRefusal.empty() ? errorKey(refusal) : rangeRefusal});
            ++rejects;
            if (rejects > freeRejects) ++spent;   // the first refusals are answered in the same turn; after that each costs one
            if (refusal.rfind("the transaction changes nothing", 0) == 0 && rejects > 1) { stagnated = true; recordVerdictInStore(runStore, storeDir, a.itemId, "", a.attempt, call, "stagnated: " + refusal); break; }
            lastRefusal = refusal;
            if (stopped(times, call, "refusal", refusal)) break;
            verdict = "Your transaction was REFUSED and nothing changed: " + refusal + "\nThe files are as shown below. Reply with a corrected transaction.";
            recordVerdictInStore(runStore, storeDir, a.itemId, "", a.attempt, call, "transaction refused: " + refusal);
            std::println("canvas turn {}: transaction refused: {}", call, refusal.substr(0, 200));
            continue;
        }
        for (std::size_t i = before.log; i < canvas.log().size(); ++i) { const auto& e = canvas.log()[i]; changedLines += std::max(e.to - e.from + 1, e.to - e.from + 1 + e.delta); }
        const std::string bad = precheckCanvas(canvas, checks, a.attempt, attemptDir);
        persistCanvas(canvas, attemptDir, attemptLog);
        if (!bad.empty()) {
            const int times = model.refused(modelCall, {.kind = "precheck-failed", .reason = bad, .reply = text, .same = errorKey(bad)});
            // Staged, not discarded (tier 1b of 2026-11-17: 54k tokens of drafts refused over compile errors and warnings, every one written again from
            // nothing). The diagnostics now name lines of the revision the worker is shown next, so it fixes them with small edits.
            headCompiles = false;
            ++staged;
            if (staged > freeRejects) ++spent;
            const std::string badVerdict = layeredVerdict(bad, false, 1200, focus);
            evidenceNeedsPlan = times == 1;
            lastRefusal = "kept but does not compile: " + bad;
            if (stopped(times, call, "compile error", bad)) break;
            verdict = skippedNote + "Your edits were KEPT (" + revisionList(canvas) + "; nothing was thrown away), but the files do not compile yet:\n" + badVerdict +
                      (fixSite ? "\n" + causeNote + "The line numbers are those of the files shown below. Edit; do not rewrite the file."
                               : std::string{"\nThe line numbers are those of the files shown below. Fix just those lines with edits; do not rewrite the file."});
            recordVerdictInStore(runStore, storeDir, a.itemId, "", a.attempt, call, "staged (does not compile yet): " + clip(bad, 600));
            std::println("canvas turn {}: staged, does not compile yet", call);
            continue;
        }
        headCompiles = true;
        model.accepted(modelCall);
        ++commits;
        ++spent;
        if (!writeOut()) return 1;
        for (const auto& path : canvas.paths())
            recordActivityTouch(runStore, "agent", a.itemId, std::string{toString(workOf(*a.item))}, a.itemId, "", a.attempt, callKey,
                                "edit", "committed", path, "r" + std::to_string(canvas.revision(path)));
        haveFiles = true;
        std::string missing;
        for (const auto& f : a.item->files) if (!canvas.has(f)) missing += (missing.empty() ? "" : ", ") + f;
        if (!missing.empty()) {
            verdict = skippedNote + "Committed. Still to write (whole, with === FILE: <path> ===): " + missing;
            recordVerdictInStore(runStore, storeDir, a.itemId, "", a.attempt, call, "committed; missing " + missing);
            continue;
        }
        if (!checks.canGate()) break;
        const auto priorBehaviorKey = simpleT0 ? errorKey(lastGate) : std::string{};
        const int rc = selfCheck();
        evidenceNeedsPlan = rc != 0 && (priorBehaviorKey != errorKey(lastGate));
        recordVerdictInStore(runStore, storeDir, a.itemId, "", a.attempt, call, rc == 0 ? "committed (revision log in canvas.json); self-check passed: the item's tests pass" : "committed; " + lastGate);
        events::note(rc == 0 ? "self-check passed" : "self-check failed");
        std::println("canvas turn {}: committed, self-check {}", call, rc == 0 ? "passed" : "failed");
        if (rc == 0) { verified = true; break; }
        // Keep the best measured revision when more tests fail or a crashing program cannot report results.
        const auto [failing, total] = gateTestCounts(lastGate);
        const bool crashed = gateSaysCrashed(lastGate);
        if (bestFailing >= 0 && (failing > bestFailing || crashed)) {
            const std::string broke = layeredVerdict(lastGate, true, 1200, focus);   // what the worse revision broke, before it is undone
            const std::string undone = restoreBest();   // the worse revisions are not lost: they stay in the history, and the worker is told where
            ++reverts;
            (void)writeOut();
            const std::string regression = crashed ? "Your transaction crashed the test program before it reported results"
                : "Your transaction made it worse (" + std::to_string(failing) + " tests failing, " + std::to_string(bestFailing) + " before)";
            verdict = skippedNote + regression + ", so the files below are back at the better revision (yours stays in the history as " + undone +
                      "). What your change broke:\n" + broke;
            recordVerdictInStore(runStore, storeDir, a.itemId, "", a.attempt, call, "reverted to the best revision (" + std::to_string(bestFailing) + " failing)");
            std::println("canvas turn {}: reverted ({} failing, best {})", call, failing, bestFailing);
            (void)selfCheck();   // gate.txt describes what is in out/
            noteProgress(false, call, verdict);
        } else {
            const bool improved = failing >= 0 && (bestFailing < 0 || failing < bestFailing);
            if (failing >= 0 && (bestFailing < 0 || failing <= bestFailing)) markBest(failing, false);
            verdict = skippedNote + "Your files were checked by running the tests and failed:\n" + layeredVerdict(lastGate, true, 1500, focus);
            if (restructure && improved && total >= 8 && failing == 1) {
                restructure = false;
                verdict += "\nThe implementation passes every other test. Preserve that revision and edit only the failing behavior.\n";
                recordVerdictInStore(runStore, storeDir, a.itemId, "", a.attempt, call, "rewrite scope closed after the implementation reached one failing test");
            }
            noteProgress(improved, call, verdict);
        }
    }

    if (!headCompiles) {
        // The attempt ended on a staged revision. A decision, recorded: a tested revision is handed on in its place (out/ already holds it) and the draft
        // stays in the history; with none, the draft itself is handed on (its gate says why it fails), so the next attempt starts from it, not from nothing.
        const std::string draft = revisionList(canvas);
        if (bestFailing >= 0 && !bestRevision.empty() && !bestIsSeed) {
            (void)restoreBest();
            recordVerdictInStore(runStore, storeDir, a.itemId, "", a.attempt, calls, "ended on a draft that does not compile (" + draft + ", kept in the history): the best tested revision (" + std::to_string(bestFailing) + " failing) is handed on");
        } else if ((!haveFiles || bestIsSeed) && staged > 0) {   // only the worker's own draft: unchanged starting files are not its output
            haveFiles = writeOut();
            recordVerdictInStore(runStore, storeDir, a.itemId, "", a.attempt, calls, "ended on a draft that does not compile (" + draft + "): no revision of the worker's was tested, so the draft is handed on");
        }
    }
    long fileLines = 0;
    for (const auto& [path, textNow] : canvas.files()) fileLines += std::count(textNow.begin(), textNow.end(), '\n');
    events::metric("tokens.in", totIn);
    events::metric("tokens.out", totOut);
    events::metric("agent.turns", static_cast<double>(calls));
    events::metric("agent.selfcheck_passed", verified ? 1.0 : 0.0);
    events::metric("agent.stagnated", stagnated ? 1.0 : 0.0);
    events::metric("canvas.commits", static_cast<double>(commits));
    events::metric("canvas.refused", static_cast<double>(rejects));
    events::metric("canvas.staged", static_cast<double>(staged));
    events::metric("canvas.thinking_stops", static_cast<double>(thinkingStops));
    events::metric("canvas.aborted", static_cast<double>(aborts));
    events::metric("canvas.reads", static_cast<double>(desk.allowance().replies));
    events::metric("canvas.redundant_reads", static_cast<double>(desk.allowance().redundant));
    events::metric("canvas.changed_lines", static_cast<double>(changedLines));
    events::metric("agent.concerns", static_cast<double>(concernCount));
    events::metric("canvas.issue_reads", static_cast<double>(issueReads));
    if (decodeTps > 0) events::metric("engine.decode_tps", decodeTps);
    if (a.engine.leavesMachine()) events::metric("engine.off_machine", 1.0);
    if (prefillTps > 0) events::metric("engine.prefill_tps", prefillTps);
    std::println("done after {} call(s): canvas, {} commit(s), {} refused, {} read(s), {} cancelled, {} reverted, self-check {}, finish={}", calls, commits, rejects, desk.allowance().replies, aborts, reverts, verified ? "passed" : "not passed", lastFinish);
    if (!haveFiles && !a.baselineFiles.empty()) haveFiles = writeOut();   // nothing was committed: the earlier draft stands, the best there is to hand on
    events::metric("tokens.work", haveFiles ? deliverableTokens(a.engine, out, totOut) : 0.0);   // the ledger's work ratio
    {
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - a.began).count();
        std::ostringstream m;
        m << "{\"treatment\":\"" << a.treatment << "\",\"stance\":\"" << a.stance << "\",\"concerns\":" << concernCount << ",\"engine\":\"" << a.engine.name << "\",\"offMachine\":" << (a.engine.leavesMachine() ? "true" : "false") << ",\"tokensIn\":" << totIn << ",\"tokensOut\":" << totOut << ",\"turns\":" << calls << ",\"issueLayer\":" << (issueLayer ? "true" : "false") << ",\"issueMode\":" << issueMode
          << ",\"issueInline\":" << inlineIssues << ",\"storeEvents\":" << (runStore ? runStore->store().eventCount() : 0) << ",\"layerShown\":" << layerShown << ",\"layerPassed\":" << layerPassed << ",\"issueReads\":" << issueReads
          << ",\"selfcheck\":" << (verified ? "true" : "false") << ",\"seconds\":" << secs
          << ",\"canvas\":{\"commits\":" << commits << ",\"refused\":" << rejects << ",\"reads\":" << desk.allowance().replies << ",\"redundantReads\":" << desk.allowance().redundant << ",\"aborted\":" << aborts << ",\"continued\":" << continuations << ",\"prefilled\":" << prefilled
          << ",\"reverted\":" << reverts << ",\"restructuredAt\":" << restructuredAt << ",\"staged\":" << staged << ",\"thinkingStops\":" << thinkingStops << ",\"changedLines\":" << changedLines << ",\"fileLines\":" << fileLines << "}}";
        (void)writeFile(attemptDir / "agent.json", m.str());
    }
    if (!haveFiles) {
        std::println(stderr, "llm-agent: no turn produced the requested files");
        recordAttemptFailure(attemptDir, "agent", FailureClass::formatError, "no reply was kept: " + std::to_string(calls) + " call(s), " + std::to_string(rejects) + " transaction(s) refused" + (refusedAgain ? ", the same refusal three times running" : "") +
                                                                           (lastRefusal.empty() ? std::string{"; last finish "} + lastFinish : ". The last refusal: " + lastRefusal));
        return 3;
    }
    events::progress(a.repairTurns + 1, a.repairTurns + 1, "written");
    if (!verified && lastFinish == "length") {
        recordAttemptFailure(attemptDir, "agent", FailureClass::oversize, "the reply was cut off at the " + std::to_string(a.maxTokens) + " token limit and the item's tests do not pass: it is taken as too big for one attempt");
        events::note("reply cut off at the token limit: the item is taken as too big for one attempt");
        std::println("size verdict: split (the reply was cut off at the {} token limit)", a.maxTokens);
        return 4;
    }
    return 0;
}

}  // namespace sub0squad::agent
