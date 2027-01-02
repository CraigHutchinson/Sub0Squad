// The roles of the loop as jobs (docs/architecture/loop-core.md step 5): the scripted agents (author, reviewer, arbitrator, the parent's revision) against a loop
// script, and the model-driven reviewer and architect modes against the fake engine. No model call is made anywhere: the fake engine answers from recorded replies.
// The reviewer's prompt is asserted BY CONTENT to hold the contract, the files and the harness's evidence and nothing the author said.
#include "agent_bench.hpp"
#include "recorded.hpp"
#include "kit_run.hpp"
#include "sub0squad/drive_report.hpp"
#include "sub0squad/briefing.hpp"
#include "sub0squad/coverage.hpp"
#include "sub0squad/finding_desk.hpp"
#include "sub0squad/judged_shots.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/review.hpp"
#include "sub0squad/reviewer.hpp"
#include "sub0squad/runner.hpp"
#include "sub0squad/sandbox.hpp"
#include "sub0squad/validator.hpp"
#include "sub0squad/work_findings.hpp"
#include "sub0platform/file.hpp"

#include <cstdlib>
#include <format>
#include <map>
#include <set>

using namespace sub0squad;
using namespace bench;

static void setRunDir(const std::string& dir)
{
#ifdef _WIN32
    _putenv_s("SUB0SQUAD_RUN_DIR", dir.c_str());
#else
    if (dir.empty()) unsetenv("SUB0SQUAD_RUN_DIR"); else setenv("SUB0SQUAD_RUN_DIR", dir.c_str(), 1);
#endif
}

static bool has(const std::string& text, const std::string& needle) { return text.find(needle) != std::string::npos; }

static fs::path passDir(const fs::path& d, int pass) { return d / "nodes" / kItem / ("pass-" + std::to_string(pass)); }

/// Run a job as the daemon does: with a run directory, whose `result.json` is returned in `result`.
template <class F> static int asJob(const fs::path& d, std::string& result, F&& job)
{
    const fs::path runDir = d / "run";
    fs::remove_all(runDir);
    fs::create_directories(runDir);
    setRunDir(runDir.string());
    const int rc = job();
    setRunDir("");
    result = slurp(runDir / "result.json");
    return rc;
}

static std::vector<std::string> mock(const fs::path& d, int pass, std::vector<std::string> extra = {})
{
    std::vector<std::string> a = {"--workflow-dir", d.string(), "--item", kItem, "--attempt", std::to_string(pass)};
    a.insert(a.end(), extra.begin(), extra.end());
    return a;
}

int main()
{
    sub0squad::registerBuiltinRunners();
    // A visual finding's severity is its own field: the word "major" in the description does not raise a minor finding (it used to fail the verdict).
    CHECK_EQ(sub0squad::visualFindingSeverity("VISUAL_FINDING | minor | a.png | the major panel is slightly off"), std::string("minor"));
    CHECK_EQ(sub0squad::visualFindingSeverity("VISUAL_FINDING | Major | a.png | blocking overlay text"), std::string("major"));
    CHECK_EQ(sub0squad::visualFindingSeverity("VISUAL_FINDING | <blocking> | a.png | x"), std::string("blocking"));
    CHECK_EQ(sub0squad::visualFindingSeverity("VISUAL_FINDING major"), std::string(""));
    {   // a visual review that judged nothing is not a pass, and its verdict is its first word (it was any "fail" in the line)
        using sub0squad::readVisualReview;
        CHECK(!readVisualReview("", "stop").judged && !readVisualReview("", "stop").notRun.empty());
        CHECK(!readVisualReview("The screenshots look fine.", "stop").judged);
        CHECK(!readVisualReview("VISUAL_VERDICT: pass\n", "length").judged);
        // continued past its limit: what it faults is faulted, and it passes nothing
        CHECK(!readVisualReview("VISUAL_VERDICT: pass\n", "continued").judged && !readVisualReview("VISUAL_VERDICT: pass\n", "continued").passed);
        CHECK(readVisualReview("VISUAL_VERDICT: fail\n", "continued").judged && !readVisualReview("VISUAL_VERDICT: fail\n", "length").judged);
        const auto pass = readVisualReview("**VISUAL_VERDICT: pass** (nothing would fail)\n", "stop");
        CHECK(pass.judged && pass.passed);
        const auto fail = readVisualReview("VISUAL_VERDICT: FAIL\nVISUAL_FINDING | major | a.png | the result line overflows\n", "stop");
        CHECK(fail.judged && !fail.passed && fail.severityScore == 1 && fail.findings.contains("overflows"));
        CHECK(!readVisualReview("VISUAL_VERDICT: maybe\n", "stop").judged);
    }
    {   // one row per observable, with what the drive did and saw: a journey that did not run, or checked nothing on the page, shows nothing
        using sub0squad::readDrive;
        const auto drive = readDrive("drive: opened standalone.html (file:)\ndrive: errors: 0, canvases: 0, buttons clicked: 1, domChanged: true\n"
                                     "check x [o1,o2]: PASS\n  did: click #go\n  held: #out holds \"3|4\", new errors: 0\ncheck y [o2]: FAIL (no)\n  step 1: click #go -> body\n"
                                     "check z [o3]: not driven\ncheck bare [o4]: PASS\n  did: nothing, the page as it opened\n  held: nothing on the page was checked, new errors: 0\n"
                                     "check old [o5]: PASS\n");
        CHECK(drive.opened == "standalone.html (file:)" && drive.notChecked.empty() && drive.journeys.size() == 4);
        const std::string table = sub0squad::observableTable({"a shows", "b moves", "c restarts", "d opens", "e saves"}, drive, {{"m", "tests/m.test.mjs: 2 pass"}});
        CHECK(table.contains("The drive opened standalone.html (file:)."));
        CHECK(table.contains("| o1 | a shows | shown by `x` (did: click #go; held: #out holds \"3\\|4\", new errors: 0) |"));
        CHECK(table.contains("| o2 | b moves | failed in `y` |") && table.contains("| o3 | c restarts | not exercised |"));
        CHECK(table.contains("| o4 | d opens | claimed by `bare` (did: nothing, the page as it opened; nothing on the page was checked, new errors: 0) |"));
        CHECK(table.contains("| o5 | e saves | claimed by `old` (the report does not say what it did) |") && !table.contains("proved"));
        CHECK(table.contains("\n- m: tests/m.test.mjs: 2 pass\n"));   // a module's test file is no evidence for one observable, so it is in no row
        CHECK(sub0squad::observableTable({}, drive).empty());
        {   // a value put in by script is put in by no person: a journey that did so shows nothing (calc-haiku-full-26: a typed 1e-12 gave 1e12)
            const auto scripted = readDrive("drive: errors: 0, canvases: 0\ncheck s [o1]: PASS\n  scripted: a step ran `eval`, so this journey covers nothing\n"
                                            "  did: eval \"x\"\n  held: #out holds \"1e-12\"\n");
            CHECK(scripted.journeys.size() == 1 && scripted.journeys[0].scripted);
            CHECK(sub0squad::observableTable({"a small number is shown"}, scripted)
                      .contains("| o1 | a small number is shown | claimed by `s` (it put input in by `eval`, not by typing or clicking; did: eval \"x\"; held: #out holds \"1e-12\") |"));
        }
        {   // that something is on the page shows no more than that (calc-haiku-qt-3: "the focus is on the first field" was shown by "the fields are shown")
            const auto visible = readDrive("drive: errors: 0, canvases: 0\ncheck v [o1,o2]: PASS\n  did: press \"Tab\"\n  held: a is shown, b is hidden, new errors: 0\n"
                                           "check f [o3]: PASS\n  did: press \"Tab\"\n  held: a is shown, b has the focus\ncheck q [o4]: PASS\n  did: x\n  held: a holds \"it, now, is shown\"\n");
            const std::string rows = sub0squad::observableTable({"Tab puts the focus on b", "the menu opens", "Tab puts the focus on b", "a says it"}, visible);
            CHECK(rows.contains("| o1 | Tab puts the focus on b | claimed by `v` (only visibility was checked; did: press \"Tab\"; held: a is shown, b is hidden, new errors: 0) |"));
            CHECK(rows.contains("| o2 | the menu opens | shown by `v`") && rows.contains("| o3 | Tab puts the focus on b | shown by `f`") && rows.contains("| o4 | a says it | shown by `q`"));
        }

        // PASS is said only of a page checked to its end: a drive that could not run, or stopped part-way, found nothing wrong because it did not look
        CHECK(readDrive("").verdict() == "no drive" && readDrive("drive: errors: 0, canvases: 0\n").verdict() == "PASS");
        const auto unrun = readDrive("drive: not checked: no Chrome was found\n");
        CHECK(unrun.verdict() == "NOT CHECKED" && unrun.notChecked == "no Chrome was found" && unrun.defects.empty());
        CHECK(readDrive("drive: opened standalone.html (file:)\n").verdict() == "NOT CHECKED");
        const auto stopped = readDrive("drive: not checked: it did not finish in 40 s; it was running journey c\ncheck a [o1]: PASS\n  did: x\n  held: #a is shown\ncheck b: FAIL (no)\n");
        CHECK(stopped.verdict() == "FAIL" && stopped.defects.size() == 1 && stopped.journeys.size() == 2 && !stopped.notChecked.empty());   // what it had seen stands
        // what a journey quotes from the page is not the drive's finding
        CHECK(readDrive("drive: errors: 0, canvases: 0\ncheck a: PASS\n  did: x\n  held: the page holds \"WARNING: canvas blank/monochrome\"\n").verdict() == "PASS");
        // an observable no journey reaches is shown with what its module's own tests did (calc-haiku-8: o1 to o7 read "not exercised" beside passing node tests)
        // read from TAP as node writes it, where a test that passed has no location: the file of each point comes from the runner (Program::pointFiles)
        const std::string tap = "TAP version 13\nok 1 - a1\n  ---\n  duration_ms: 1\n  type: 'test'\n  ...\nok 2 - a2\n  ---\n  duration_ms: 1\n  type: 'test'\n  ...\n"
                                "not ok 3 - b1\n  ---\n  duration_ms: 1\n  type: 'test'\n  location: '/ws/tests/b.test.mjs:3:1'\n  error: 'no'\n  ...\n1..3\n# tests 3\n";
        const std::vector<std::string> points{"/ws/tests/a.test.mjs", "/ws/tests/a.test.mjs", "/ws/tests/b.test.mjs"};
        CHECK_EQ(sub0squad::testFileReading(sub0squad::parseTap(tap, "/ws"), "tests/a.test.mjs"), std::string("tests/a.test.mjs: no test ran"));   // without them
        sub0squad::RunReport run = sub0squad::parseTap(tap, "/ws", points);
        sub0squad::Diagnostic unloaded;
        unloaded.file = "tests/c.test.mjs";
        run.loadErrors.push_back(unloaded);
        CHECK_EQ(sub0squad::testFileReading(run, "tests/a.test.mjs"), std::string("tests/a.test.mjs: 2 pass"));
        CHECK_EQ(sub0squad::testFileReading(run, "tests/b.test.mjs"), std::string("tests/b.test.mjs: 1 of 1 fail"));
        CHECK_EQ(sub0squad::testFileReading(run, "tests/c.test.mjs"), std::string("tests/c.test.mjs: did not load"));
        CHECK_EQ(sub0squad::testFileReading(run, "tests/d.test.mjs"), std::string("tests/d.test.mjs: no test ran"));
        {   // every drive shot goes to the visual review, drive.png first (calc-haiku-9: four of fifteen were attached, the review said PASS)
            const fs::path shots = makeTempDir("drive-shots");
            const std::string png = std::string("\x89PNG\r\n\x1a\n", 8) + "x";
            for (const std::string name : {"drive.png", "drive-a.png", "drive-b.png", "drive-c.png", "drive-d.png", "drive-e.png", "notes.png"})
                std::ofstream(shots / name, std::ios::binary) << png;
            const auto imgs = sub0squad::collectDriveImages(shots);
            CHECK(imgs.size() == 6 && imgs.front().first == "drive.png" && imgs.back().first == "drive-e.png");
            // Whoever judges them is told which is the dark one and which the narrow one.
            CHECK(sub0squad::shotMoment("drive-view.dark.png", "page").contains("dark colour scheme"));
            CHECK(sub0squad::shotMoment("drive-view.narrow.png", "page").contains("360 px wide"));
            CHECK(sub0squad::shotMoment("drive-a.png", "page").contains("journey or step `a`"));
            CHECK(sub0squad::shotMoment("drive-view.error.narrow.png", "page").contains("showing an error"));
            CHECK(sub0squad::shotMoment("drive-view.png", "page").contains("journey or step `view`"));
            removeTree(shots);
        }
        // the brief's obligations with the leaves that own them; one nobody owns is said (calc-haiku-8: R1 "HTML, CSS and plain JavaScript")
        sub0squad::DesignModule page, calc;
        page.id = "app.page";
        page.covers = "R1, R2";
        calc.id = "app.calc";
        calc.covers = "R2";
        const std::string owned = sub0squad::obligationTable(sub0squad::obligationsOf("## Obligations\n- R1: styled with CSS\n- R2: adds\n- R3: remembers\n"), {page, calc});
        CHECK(owned.contains("| R1 | styled with CSS | app.page |") && owned.contains("| R2 | adds | app.page, app.calc |") && owned.contains("| R3 | remembers | no module |"));
        CHECK(sub0squad::obligationTable({}, {page}).empty());
        // A module the plan review added is in no design: its card says what can be seen and what it covers. A divided one keeps what the design says of it.
        sub0squad::DesignProjection design;
        design.modules = {calc};
        design.divided = {page};
        design.divided[0].observable = {"the page opens"};
        sub0squad::Plan plan;
        for (const char* id : {"test-app-page", "dev-app-page", "dev-app-calc", "dev-app-calc.sum", "dev-app-log"}) plan.items.emplace_back().id = id;
        plan.items[1].card.acceptance = {"the page opens", "a click adds"};
        plan.items[4].card.contract = "log(text) keeps what was said, by R3";
        plan.items[4].card.acceptance = {"a line is kept"};
        const auto built = sub0squad::modulesBuilt(design, plan);
        CHECK(built.size() == 3 && built[0].id == "app.calc" && built[1].id == "app.page" && built[2].id == "app-log");
        CHECK(built.size() == 3 && built[1].observable == (std::vector<std::string>{"the page opens", "a click adds"}) && built[2].observable.size() == 1);
        CHECK(sub0squad::obligationTable(sub0squad::obligationsOf("## Obligations\n- R1: styled\n- R3: remembers\n"), built).contains("| R3 | remembers | app-log |"));
    }
    {   // sources are ranked by what failures name and by who imports whom, never by a past project's file names
        const std::map<std::string, std::string> sources{{"index.html", "<script type=\"module\" src=\"src/start.js\"></script>\n"},
                                                         {"src/start.js", "import { a } from './alpha.js';\n"}, {"src/alpha.js", "import { b } from './beta.js';\nexport const a = 1;\n"},
                                                         {"src/beta.js", "export const b = 2;\n"}, {"src/app-renderer.js", "export const r = 3;\n" + std::string(5000, ' ')}};
        const auto ranked = sub0squad::rankSources(sources, "TypeError at src/beta.js:1");
        CHECK_EQ(ranked[0].path, std::string("src/beta.js"));
        CHECK_EQ(ranked[1].path, std::string("src/alpha.js"));   // it imports what failed
        CHECK_EQ(ranked[2].path, std::string("index.html"));      // where the program starts
        CHECK_EQ(ranked.back().path, std::string("src/app-renderer.js"));
        CHECK(!ranked.back().focused && ranked[0].focused);
    }
    {   // a repair reply is read by the library's parser: every form applies, a part that cannot never costs the others, the unit tests stay as they are
        const std::map<std::string, std::string> files{{"src/a.js", "export function f() {\n  return 1;\n}\n"}, {"tests/a.test.mjs", "keep\n"}};
        const std::set<std::string> unit{"tests/a.test.mjs"};
        const auto mixed = sub0squad::applyRepairReply("=== EDIT: src/a.js SYMBOL f ===\nexport function f() {\n  return 2;\n}\n=== END EDIT ===\n"
                                                       "=== EDIT: src/a.js ===\n<<<<<<< SEARCH\n  nothing like this\n=======\n  x\n>>>>>>> REPLACE\n=== END EDIT ===\n"
                                                       "=== FILE: src/b.js ===\nexport const b = 1;\n=== END FILE ===\n", files, unit);
        CHECK(mixed.hasEdits && mixed.changed.size() == 2 && mixed.changed.at("src/a.js").find("return 2;") != std::string::npos && mixed.changed.contains("src/b.js"));
        CHECK_EQ(mixed.problems.size(), std::size_t{1});
        const auto protectedEdit = sub0squad::applyRepairReply("=== FILE: tests/a.test.mjs ===\nchanged\n=== END FILE ===\n", files, unit);
        CHECK(protectedEdit.changed.empty() && !protectedEdit.problems.empty());
        CHECK(sub0squad::applyRepairReply("=== FILE: ../out.js ===\nx\n=== END FILE ===\n", files, unit).changed.empty());
        CHECK(!sub0squad::applyRepairReply("=== READ: src/a.js ===", files, unit).hasEdits);
    }
    {   // sources that fit their room are given whole; else one view of them, the failing function open, the rest folded and saying so
        std::string big = "export function broken() {\n  return 'broken-marker';\n}\n";
        for (int i = 0; i < 60; ++i) big += "export function other" + std::to_string(i) + "() {\n  const a = " + std::to_string(i) + ";\n  const b = a + 1;\n  return 'hidden-" + std::to_string(i) + "' + b;\n}\n";
        const std::map<std::string, std::string> sources{{"src/main.js", "import { broken } from './big.js';\nbroken();\n"}, {"src/big.js", big}};
        const std::string whole = sub0squad::productSources(sources, "TypeError at src/big.js:2", 100000, 3.5);
        CHECK(whole.contains("hidden-59") && whole.contains("=== FILE: src/big.js ===") && !whole.contains("(view)"));
        const std::string view = sub0squad::productSources(sources, "TypeError at src/big.js:2", 900, 3.5);
        CHECK(view.contains("(view)") && view.contains("broken-marker") && !view.contains("hidden-59"));
        CHECK(view.contains("=== READ:") && view.size() < whole.size() / 2);
    }
    {   // a validation repair turn: the product's sources whole while they fit, a read answered without spending the attempt, the turn recorded
        const fs::path d = workflow("validator-turns");
        failedAttempt(d, 1, defective());
        const fs::path product = d / "product";
        fs::remove_all(product);
        fs::copy(attemptDir(d, 1) / "ws", product, fs::copy_options::recursive);
        const int line = lineOf(defective(), "v = v / d");
        recorded::put(d / "design-brief.md", "## Obligations\n- R1: a wrong input shows `error`\n");
        recorded::put(d / "design.md", "## app\nWrite a calculator\nCheck: it works\n\n## app.engine\nProvides: evaluate(text)\nObservable: a wrong input shows `bad input`\nObservable: the sum is shown\nCheck: x\nSplit: write\n");
        fake::Engine engine([&](const fake::Request& r, int) -> fake::Reply {
            const std::string all = r.all();
            if (!all.contains("REPAIR ENGINEER"))   // an observable the brief contradicts is settled in the design; what cannot be is its owner's, by the report (calc-haiku-qt-3)
                return {"REPLACE | shows `bad input` | shows `error`\nREPLACE | the sum is shown | the sum is shown in `green`\nCONVERGED\n"};
            if (!all.contains("Zoomed-In Source Lines")) return {std::string{"=== READ: "} + kFile + " SYMBOL term ===\n"};
            return {std::string{"=== EDIT: "} + kFile + " LINES " + std::to_string(line) + " ===\n                v = v % d\n=== END EDIT ===\n"};
        });
        CHECK_EQ(sub0squad::runLlmValidator({"--workflow-dir", d.string(), "--request", "Write a calculator", "--engine", engine.profile() + ",ctx=65536", "--validation-rounds", "1",
                                             "--repair-attempts", "1", "--drive-strict", "0", "--max-tokens", "8000"}), 0);
        for (const auto& rq : engine.requests()) CHECK(rq.maxTokens > 40000);   // the run's cap is a worker's: a judge or a repair reasons past it (calc-8)
        CHECK(slurp(product / kFile).contains("v = v % d"));
        CHECK(slurp(d / "design.md").contains("Observable: a wrong input shows `error`\nObservable: the sum is shown\n"));
        const std::string report = slurp(d / "validation-report.md");
        CHECK(report.contains("it now says:\n\n- shows `error`\n") && report.contains("| o1 | app.engine: a wrong input shows `error` |"));
        CHECK(report.contains("## Contradictions left in the design") && report.contains("the design brief does not state `green`"));
        std::vector<std::string> repairs;
        for (const auto& rq : engine.requests()) if (rq.all().contains("REPAIR ENGINEER")) repairs.push_back(rq.last());
        CHECK_EQ(repairs.size(), std::size_t{2});
        CHECK(repairs.size() == 2 && repairs[0].contains(defective()) && repairs[1].contains("def term(self):"));
        CHECK(slurp(d / "validator" / "compose.ndjson").contains("\"view\""));
        removeTree(d);
    }
    {   // the visual review's findings, the engineer's answer that nothing is to be repaired, and a provider that stops answering
        const fs::path d = workflow("validator-nothing");
        failedAttempt(d, 1, defective());
        const fs::path product = d / "product";
        fs::remove_all(product);
        fs::copy(attemptDir(d, 1) / "ws", product, fs::copy_options::recursive);
        std::string sound = slurp(product / kFile);
        sound.replace(sound.find("v = v / d"), 9, "v = v % d");
        std::ofstream(product / kFile, std::ios::binary) << sound;
        for (const char* shot : {"drive.png", "drive-empty.png", "drive-sum.png"}) std::ofstream(product / shot, std::ios::binary) << "\x89PNG" << shot;
        const std::string finding = "VISUAL_VERDICT: fail\nVISUAL_FINDING | major | drive-empty.png | the message is shown, which is fine\n";
        const std::string limit = "engine_unavailable: claude reported an error: success You've hit your 5-hour limit \u00b7 resets 12:30am (Europe/London)";
        const auto validate = [&](const std::string& profile, const char* rounds) {
            fs::remove(d / "store" / "segments" / "findings-validation.ndjson");   // each is a run of its own: no earlier review of these pictures
            return sub0squad::runLlmValidator({"--workflow-dir", d.string(), "--request", "Write a calculator", "--engine", profile + ",ctx=65536", "--validation-rounds", rounds, "--repair-attempts", "6"});
        };
        {   // the review is asked again with the reason, and withdraws: nothing is unresolved (calc-haiku-10: "no repair is needed" was refused six times)
            int reviews = 0, repairs = 0, shown = 0;
            std::vector<int> sent;
            std::string again;
            fake::Engine engine([&](const fake::Request& r, int) -> fake::Reply {
                const std::string all = r.all();
                if (all.contains("VISUAL & UX REVIEWER")) {
                    sent.push_back(r.images);
                    if (++reviews == 1) return {finding + "VISUAL_FINDING | minor | drive-sum.png | a tight margin\n"};
                    if (reviews == 2) again = all;
                    return {"VISUAL_VERDICT: pass\n"};
                }
                if (!all.contains("REPAIR ENGINEER")) return {"CONVERGED\n"};
                ++repairs;
                shown = r.images;
                return {"NOTHING TO REPAIR: the message is what the brief asks for\n"};
            });
            CHECK_EQ(validate(engine.profile(), "1"), 0);
            CHECK_EQ(repairs, 1);
            CHECK_EQ(shown, 3);   // the page as it stands and each shot a finding names
            CHECK(sent == std::vector<int>({3, 2}));   // the dispute shows each a finding is about, the minor one too
            CHECK(again.contains("# Findings In Dispute") && again.contains("the message is what the brief asks for") && again.contains("- drive-empty.png: ") && !again.contains("- drive.png: "));
            CHECK(slurp(d / "validation-report.md").contains("withdrew its findings"));
            CHECK(!fs::exists(d / "visual-findings.txt"));   // nothing rebutted is left for the enhancement
            CHECK(sub0squad::openVisualFindings(d).empty());
            const std::string withdrawn = sub0squad::withdrawnSection(d);
            CHECK(withdrawn.contains("a tight margin") && withdrawn.contains("the message is what the brief asks for"));
        }
        {   // a review that stands by its findings: the engineer is told so, and a second answer without an edit ends the round; the next round's dispute clears it
            int reviews = 0, repairs = 0;
            fake::Engine engine([&](const fake::Request& r, int) -> fake::Reply {
                const std::string all = r.all();
                if (all.contains("VISUAL & UX REVIEWER")) return {++reviews <= 2 ? finding : "VISUAL_VERDICT: pass\n"};
                if (!all.contains("REPAIR ENGINEER")) return {"CONVERGED\n"};
                ++repairs;
                return {"No repair is needed.\n"};
            });
            CHECK_EQ(validate(engine.profile(), "2"), 0);
            CHECK_EQ(repairs, 3);
            CHECK_EQ(reviews, 3);   // the first, and a dispute each round
            const std::string report = slurp(d / "validation-report.md");
            CHECK(report.contains("**UNRESOLVED**") && report.contains("## Final Visual Review\n- **PASS**"));
        }
        {   // edits that are all refused count as a refusal: the second for the same thing ends the round, and the reply is shown labelled as what became of it
            std::vector<std::string> turns;
            fake::Engine engine([&](const fake::Request& r, int) -> fake::Reply {
                const std::string all = r.all();
                if (all.contains("VISUAL & UX REVIEWER")) return {finding};
                if (!all.contains("REPAIR ENGINEER")) return {"CONVERGED\n"};
                turns.push_back(r.last());
                return {std::string{"=== EDIT: "} + kFile + " ===\n<<<<<<< SEARCH\nnothing like this\n=======\nx\n>>>>>>> REPLACE\n=== END EDIT ===\n"};
            });
            (void)validate(engine.profile(), "1");
            CHECK_EQ(turns.size(), std::size_t{2});
            CHECK(turns.size() == 2 && !turns[0].contains("# Your Previous Reply") && turns[1].contains("# Your Previous Reply (refused: ") && turns[1].contains("- not applied: "));
            CHECK(slurp(d / "validation-report.md").contains("**UNRESOLVED** after 2 repair attempt(s)"));
        }
        {   // an edit that broke the unit tests is shown as rolled back, one that stands as applied
            std::vector<std::string> turns;
            const std::string edit = std::string{"=== EDIT: "} + kFile + " ===\n<<<<<<< SEARCH\nv = v % d\n=======\n";
            fake::Engine engine([&](const fake::Request& r, int) -> fake::Reply {
                const std::string all = r.all();
                if (all.contains("VISUAL & UX REVIEWER")) return {finding};
                if (!all.contains("REPAIR ENGINEER")) return {"CONVERGED\n"};
                turns.push_back(r.last());
                if (turns.size() > 2) return {"No repair is needed.\n"};
                return {edit + (turns.size() == 1 ? "v = v / d" : "v = v % d  # remainder") + "\n>>>>>>> REPLACE\n=== END EDIT ===\n"};
            });
            (void)validate(engine.profile(), "1");
            CHECK(turns.size() > 2 && turns[1].contains("# Your Previous Reply (rolled back: ") && turns[2].contains("# Your Previous Reply (applied: "));
            std::ofstream(product / kFile, std::ios::binary) << sound;
        }
        {   // edits that break the same unit tests twice running end the round; ones that stand and move nothing are told so, and go on
            const int line = lineOf(sound, "v = v % d");
            for (const bool breaks : {true, false}) {
                std::vector<std::string> turns;
                fake::Engine engine([&](const fake::Request& r, int) -> fake::Reply {
                    const std::string all = r.all();
                    if (all.contains("VISUAL & UX REVIEWER")) return {finding};
                    if (!all.contains("REPAIR ENGINEER")) return {"CONVERGED\n"};
                    turns.push_back(r.last());
                    return {std::format("=== EDIT: {} LINES {} ===\n                v = v {} d  # try {}\n=== END EDIT ===\n", kFile, line, breaks ? "/" : "%", turns.size())};
                });
                (void)validate(engine.profile(), "1");
                CHECK_EQ(turns.size(), breaks ? std::size_t{2} : std::size_t{6});
                CHECK(turns.back().contains(breaks ? "(rolled back: " : "fails exactly as it did before it"));
                CHECK(turns.back().contains("the message is shown, which is fine"));   // what is to be repaired is still told
                if (breaks) CHECK_EQ(slurp(product / kFile), sound);
                std::ofstream(product / kFile, std::ios::binary) << sound;
            }
        }
        {   // a spent limit is no judgement: nothing is asked after it, no report is written over, and the job ends stopped, with its class (HTTP 502 it was)
            const fs::path runDir = d / "job";
            fs::create_directories(runDir);
            sub0platform::setEnvironment("SUB0SQUAD_RUN_DIR", runDir.string());
            int calls = 0;
            fake::Engine engine([&](const fake::Request&, int) -> fake::Reply { return ++calls == 1 ? fake::Reply{"CONVERGED\n"} : fake::Reply{.content = limit, .status = 502}; });
            const std::string before = slurp(d / "validation-report.md");
            CHECK_EQ(validate(engine.profile(), "3"), 2);
            CHECK_EQ(calls, 2);
            CHECK(slurp(runDir / "result.json").contains("\"failureClass\":\"quota_exhausted\""));
            CHECK_EQ(slurp(d / "validation-report.md"), before);
            sub0platform::setEnvironment("SUB0SQUAD_RUN_DIR", "");
            fake::Engine well([&](const fake::Request& r, int) -> fake::Reply { return {r.all().contains("VISUAL & UX REVIEWER") ? "VISUAL_VERDICT: pass\n" : "CONVERGED\n"}; });
            CHECK_EQ(validate(well.profile(), "1"), 0);   // the stop is that job's, not the next one's
        }
        removeTree(d);
    }
    {   // a validation check that expects the wrong thing is corrected; one that is emptied is refused
        const std::map<std::string, std::string> files{{"tests/sys-e2e-r1.test.mjs", "test('a', () => { assert.equal(x, 32); });\n"}};
        const auto corrected = sub0squad::applyRepairReply("=== FILE: tests/sys-e2e-r1.test.mjs ===\ntest('a', () => { assert.equal(x, 12); });\n=== END FILE ===\n", files, {});
        CHECK(corrected.changed.size() == 1 && corrected.problems.empty());
        const auto emptied = sub0squad::applyRepairReply("=== FILE: tests/sys-e2e-r1.test.mjs ===\ntest('a', () => {});\n=== END FILE ===\n", files, {});
        CHECK(emptied.changed.empty() && emptied.problems.size() == 1);
    }
    {   // a later version of the project checks never covers less (calc-haiku-3: seven journeys the runner misread became two, and validation passed)
        const std::string seven = R"({"schema":"project-checks-1","visualRubric":["x"],"journeys":[{"id":"load","covers":["o9"],"expect":{"maxErrors":0}},)"
                                  R"({"id":"zero","covers":["o1","o11"],"expect":{"domTextContains":[{"selector":"#r","text":"cannot divide by zero"}]}},{"id":"bare","expect":{"maxErrors":0}}]})";
        const std::string two = R"({"schema":"project-checks-1","journeys":[{"id":"load","covers":["o9"],"expect":{"maxErrors":0}},{"id":"sum","covers":["o6"],"expect":{"domTextContains":["0.3"]}}]})";
        CHECK(sub0squad::checksCoverage(seven) == std::set<std::string>({"journey:bare", "o1", "o11", "o9"}));
        CHECK(sub0squad::droppedCoverage(seven, two) == std::vector<std::string>({"journey:bare", "o1", "o11"}));
        CHECK(sub0squad::droppedCoverage(seven, seven).empty() && sub0squad::droppedCoverage("not json", two).empty());
        {   // a journey known by its id alone that comes to name what it covers covers no less (validator/journey-steps.md asks for `covers`)
            std::string named = seven;
            named.replace(named.find(R"({"id":"bare",)"), 13, R"({"id":"bare","covers":["o3"],)");
            CHECK(sub0squad::droppedCoverage(seven, named).empty());
            const auto repaired = sub0squad::applyRepairReply("=== FILE: project-checks.json ===\n" + named + "\n=== END FILE ===\n", {{"project-checks.json", seven}}, {});
            CHECK(repaired.changed.size() == 1 && repaired.problems.empty());
            std::vector<std::string> none;
            CHECK_EQ(sub0squad::keepCoverage(seven, named, none), named);
            CHECK(none.empty());
        }
        // a repair or a check correction that narrows them is refused, naming what would go
        const auto narrowed = sub0squad::applyRepairReply("=== FILE: project-checks.json ===\n" + two + "\n=== END FILE ===\n", {{"project-checks.json", seven}}, {});
        CHECK(narrowed.changed.empty() && narrowed.problems.size() == 1 && narrowed.problems.front().contains("o1, o11"));
        // an audit that rewrites them keeps the dropped journeys that covered what no new one does, after its own
        std::vector<std::string> carried;
        const std::string merged = sub0squad::keepCoverage(seven, two, carried);
        CHECK(carried == std::vector<std::string>({"zero", "bare"}));
        CHECK(sub0squad::droppedCoverage(seven, merged).empty() && sub0squad::checksCoverage(merged).contains("o6"));
        CHECK(merged.find("\"sum\"") < merged.find("\"zero\"") && !merged.contains("visualRubric\":[\"x\"]"));
        CHECK_EQ(sub0squad::keepCoverage(seven, merged, carried), merged);   // nothing dropped: the new version as written
        CHECK(carried.empty());
        CHECK_EQ(sub0squad::keepCoverage(seven, "{\"journeys\":[", carried), seven);   // unreadable: the earlier stands
        // one journey per observable is not enough: a journey goes only when its id is replaced, whatever another claims to cover (calc-haiku-full-16)
        const std::string other = R"({"journeys":[{"id":"sum","covers":["o9","o1","o11","journey:bare"],"expect":{"maxErrors":0}}]})";
        CHECK(sub0squad::keepCoverage(seven, other, carried).contains("\"id\":\"load\""));
        CHECK(carried == std::vector<std::string>({"load", "zero", "bare"}));
    }
    {   // a screenshot is judged once as it is: again only when it, what the drive says of it or what it is held to changes (calc-haiku-full-23: 932 sent, 173 new)
        const fs::path d = makeTempDir("judged-shots");
        const auto shoot = [&](const char* file, const char* pixels) { recorded::put(d / file, std::string{"\x89PNG"} + pixels); };
        for (const char* file : {"drive.png", "drive-a.png", "drive-b.png", "drive-view.dark.png", "drive-view.narrow.png"}) shoot(file, file);
        const std::string driven = "drive: opened index.html\nviews: drive-view.dark.png and drive-view.narrow.png show the state\ncontrols 360 px wide: 40 x 40\n"
                                   "check a [o1]: PASS\n  did: press\ncheck b: PASS\nerror: none\n";
        const auto shots = [&](const std::string& report, const char* rubric = "rubric") { return sub0squad::driveShots(d, report, rubric); };
        const auto names = [](const std::vector<sub0squad::DriveShot>& list) { std::string out; for (const auto& s : list) out += s.file.substr(5, s.file.size() - 9) + ","; return out; };
        const auto said = [](const char* lines) { return sub0squad::readVisualReview(lines, "stop"); };
        const auto lines = sub0squad::linesByShot(driven);
        CHECK(lines.size() == 5 && lines[1].shots.size() == 2 && lines[1].text.contains("40 x 40") && lines[2].text == "check a [o1]: PASS\n  did: press\n" && lines[4].shots.front() == "drive.png");
        const auto all = shots(driven);
        {
            sub0squad::JudgedShots judged(d);
            CHECK_EQ(names(judged.unjudged(all)), std::string{",-a,-b,-view.dark,-view.narrow,"});
            judged.judge(all, said("VISUAL_VERDICT: fail\nVISUAL_FINDING | major | `drive-a.png` | clipped\nVISUAL_FINDING | minor | drive-b.png | tight\n"));
            CHECK(judged.unjudged(all).empty() && names(judged.found(all)) == "-a,-b,");   // a dispute takes in every finding, minor too
            const auto stands = judged.standing(all);
            CHECK(stands.judged && !stands.passed && stands.severityScore == 1 && stands.findings.contains("clipped") && stands.findings.contains("tight"));
            CHECK(sub0squad::openVisualFindings(d).contains("clipped") && sub0squad::openVisualFindings(d).contains("tight"));
        }
        CHECK(!fs::exists(d / "validator" / "judged-shots") && fs::exists(d / "store" / "segments" / "findings-validation.ndjson"));
        sub0squad::JudgedShots later(d);   // the validation of the enhanced product
        CHECK(later.unjudged(all).empty() && !later.standing(all).passed);
        CHECK_EQ(names(later.unjudged(shots(driven, "another rubric"))), names(all));
        CHECK_EQ(names(later.unjudged(shots(driven + "check c: PASS\n"))), std::string{});             // another journey's line is not about these
        std::string smaller = driven;
        smaller.replace(smaller.find("40 x 40"), 7, "20 x 20");
        CHECK_EQ(names(later.unjudged(shots(smaller))), std::string{"-view.dark,-view.narrow,"});
        shoot("drive-a.png", "mended");
        const auto mended = shots(driven);
        CHECK_EQ(names(later.unjudged(mended)), std::string{"-a,"});
        later.judge(later.unjudged(mended), said("VISUAL_VERDICT: pass\n"));
        CHECK(later.standing(mended).passed && later.standing(mended).findings.contains("tight") && !later.standing(mended).findings.contains("clipped"));
        CHECK(sub0squad::openVisualFindings(d).contains("tight") && !sub0squad::openVisualFindings(d).contains("clipped"));
        CHECK(!later.standing(all).passed && later.unjudged(all).empty());                              // put back as it was, it is as it was judged
        const std::string disputed = later.standing(all).findings;
        later.judge(later.found(all), said("VISUAL_VERDICT: pass\n"));                                  // withdrawn when it was disputed, the minor one with it
        CHECK(later.standing(all).passed && later.standing(all).findings.empty() && sub0squad::openVisualFindings(d).empty());
        // What a dispute withdraws is kept with why on `kValidationDesk`; what its review still says of a screenshot is not.
        CHECK(sub0squad::withdrawnSection(d).empty());
        sub0squad::keepWithdrawn(d, disputed, "- VISUAL_FINDING | minor | `drive-b.png` | tight still\n", "the brief asks for the clip");
        CHECK(sub0squad::withdrawnSection(d).contains("| clipped\nAnswered: the brief asks for the clip\n") && !sub0squad::withdrawnSection(d).contains("tight"));
        CHECK(!fs::exists(d / "validator" / "withdrawn-findings"));
        // A finding that names no screenshot is about all it was said of, and is asked again of those left when one of them changes; so is a failure that names none.
        later.judge(all, said("VISUAL_VERDICT: fail\n"));
        CHECK(!later.standing(all).passed && names(later.found(all)) == names(all));
        CHECK_EQ(names(later.unjudged(mended)), std::string{",-b,-view.dark,-view.narrow,"});
        removeTree(d);
    }
    {   // a journey the check judge corrected is not written back by a later audit; the others are the audit's to write
        const std::string now = R"({"journeys":[{"id":"big","expect":{"domTextContains":["not a number"]}},{"id":"sum","expect":{"domTextContains":["9"]}}]})";
        std::string later = now;
        later.replace(later.find("not a number"), 12, "too large to show");
        later.replace(later.find(R"(["9"])"), 5, R"(["10"])");
        CHECK(sub0squad::changedJourneys(now, later) == std::set<std::string>({"big", "sum"}));
        std::vector<std::string> kept;
        const std::string held = sub0squad::keepJudged(now, later, {"big"}, kept);
        CHECK(kept == std::vector<std::string>({"big"}));
        CHECK(held.contains("not a number") && !held.contains("too large to show") && held.contains(R"(["10"])"));
    }
    {   // a correction keeps what a person does in a journey: its expectation, selectors, typed text and waits may change, its actions may not (calc-haiku-8:
        // the check judge put typing and a click before "both inputs and the result are empty on load", and o8 still read proved)
        const std::string load = R"({"journeys":[{"id":"load-controls","covers":["o8"],"steps":[{"action":"wait","ms":100}],"expect":{"mustShow":["#left","#result"]}},)"
                                 R"({"id":"plus","covers":["o9"],"steps":[{"action":"type","selector":"#l","text":"6"},{"action":"click","selector":"#plus"}],"expect":{"domTextContains":["9"]}}]})";
        std::string acted = load;
        acted.replace(acted.find(R"([{"action":"wait","ms":100}])"), 28, R"([{"action":"type","selector":"#left","text":"6"},{"action":"click","selector":"#plus"}])");
        CHECK(sub0squad::rewrittenJourneys(load, acted) == std::vector<std::string>({"load-controls"}));
        const auto refused = sub0squad::applyRepairReply("=== FILE: project-checks.json ===\n" + acted + "\n=== END FILE ===\n", {{"project-checks.json", load}}, {});
        CHECK(refused.changed.empty() && refused.problems.size() == 1 && refused.problems.front().contains("load-controls"));
        std::string corrected = load;   // another selector, another typed text, a longer wait and another expectation: the same state, checked better
        corrected.replace(corrected.find(R"("ms":100)"), 8, R"("ms":400)");
        corrected.replace(corrected.find(R"("selector":"#l")"), 15, R"("selector":"#left")");
        corrected.replace(corrected.find(R"("text":"6")"), 10, R"("text":"6.0")");
        corrected.replace(corrected.find(R"(["#left","#result"])"), 19, R"(["#left","#right","#result"])");
        CHECK(sub0squad::rewrittenJourneys(load, corrected).empty());
        CHECK(sub0squad::applyRepairReply("=== FILE: project-checks.json ===\n" + corrected + "\n=== END FILE ===\n", {{"project-checks.json", load}}, {}).changed.size() == 1);
        {   // A step a drive cannot read is refused as it is written: its action, or a field it needs; a window does less than a page.
            using Kind = sub0squad::Surface::Kind;
            const auto journey = [](const std::string& step) { return "{\"journeys\":[{\"id\":\"j\",\"steps\":[" + step + "]}]}"; };
            for (const char* step : {R"({"action":"resize"})", R"({"action":"click"})", R"({"action":"eval","code":"1"})", R"({"action":"drag","from":[0,0]})", "7"})
                CHECK_EQ(sub0squad::readableChecks(journey(step), Kind::page).refused.size(), 1u);
            for (const char* step : {R"({"action":"goto","query":"?a"})", R"({"action":"type","selector":"#a","text":""})", R"({"action":"wait"})"})
                CHECK(sub0squad::readableChecks(journey(step), Kind::page).refused.empty());
            CHECK_EQ(sub0squad::readableChecks(journey(R"({"action":"burst","name":"b"})"), Kind::window).refused.size(), 1u);
            // a key is one the browser helper presses: a chord for `press`, one key for `hold`; a window's keys are the toolkit's
            for (const char* key : {"a", "+", "/", "Enter", "Space", " ", "F12", "Control+/", "Ctrl+Shift+s", "Control++", "Shift+Tab", "\u00e9"})
                CHECK(sub0squad::readableChecks(journey(std::string{R"({"action":"press","key":")"} + key + "\"}"), Kind::page).refused.empty());
            for (const char* key : {"Return", "F13", "Control+", "Hyper+a", "a+b", "Control+Nope"})
                CHECK_EQ(sub0squad::readableChecks(journey(std::string{R"({"action":"press","key":")"} + key + "\"}"), Kind::page).refused.size(), 1u);
            CHECK_EQ(sub0squad::readableChecks(journey(R"({"action":"hold","key":"Control+a"})"), Kind::page).refused.size(), 1u);
            CHECK(sub0squad::readableChecks(journey(R"({"action":"press","key":"Ctrl+Return"})"), Kind::window).refused.empty());
            const auto unread = sub0squad::applyRepairReply("=== FILE: project-checks.json ===\n" + journey(R"({"action":"click"})") + "\n=== END FILE ===\n", {}, {});
            CHECK(unread.changed.empty() && unread.problems.size() == 1 && unread.problems.front().contains("`click` needs `selector`"));
        }
        std::string swapped = load;   // the same actions in another order check another state
        swapped.replace(swapped.find(R"({"action":"type","selector":"#l","text":"6"},{"action":"click","selector":"#plus"})"), 82,
                        R"({"action":"click","selector":"#plus"},{"action":"type","selector":"#l","text":"6"})");
        CHECK(sub0squad::rewrittenJourneys(load, swapped) == std::vector<std::string>({"plus"}));
    }
    const std::string ref = reference(), bad = defective();

    {   // Adaptive repair uses the best judged draft and the two failed gates; the retry receives the approved guidance.
        const fs::path d = workflow("adaptive-repair-packet");
        const std::string earlier = "# best-draft-marker\ndef evaluate(expr, degrees=False):\n    return 0\n";
        const std::string later = "# worse-draft-marker\ndef evaluate(expr, degrees=False):\n    raise ValueError(expr)\n";
        put(passDir(d, 1) / "out" / kFile, earlier);
        recorded::put(passDir(d, 1) / "gate.txt", "GATE FAIL: 1 of 16 tests failed\nfirst gate evidence\n");
        put(passDir(d, 2) / "out" / kFile, later);
        recorded::put(passDir(d, 2) / "gate.txt", "GATE FAIL: 3 of 16 tests failed\nsecond gate evidence\n");
        std::string result;
        CHECK_EQ(asJob(d, result, [&] { return runMockArchitect(mock(d, 2, {"--mode", "repair-review", "--options", "retry"})); }), 0);
        CHECK(has(result, "\"item\":\"dev-engine\"") && has(result, "\"action\":\"retry\"") && has(result, "\"evidence\""));
        const std::string guidance = "Keep the first draft and repair the failed remainder.";
        const std::string proposal = "{\"item\":\"dev-engine\",\"action\":\"retry\",\"evidence\":\"" + guidance + "\"}";
        {
            fake::Engine engine({{proposal}});
            CHECK_EQ(asJob(d, result, [&] { return runLlmArchitect(mock(d, 2, {"--mode", "repair-review", "--options", "retry", "--engine", engine.profile(), "--timeout", "30"})); }), 0);
            CHECK_EQ(engine.requestCount(), static_cast<std::size_t>(1));
            const auto requests = engine.requests();
            const std::string prompt = requests.empty() ? std::string{} : requests[0].all();
            CHECK(has(prompt, "Eligible actions: retry") && has(prompt, "first gate evidence") && has(prompt, "second gate evidence"));
            CHECK(has(prompt, "Best judged draft pass 1") && has(prompt, "best-draft-marker") && !has(prompt, "worse-draft-marker"));
            CHECK(has(result, proposal));
        }
        CHECK_EQ(slurp(passDir(d, 1) / "out" / kFile), earlier);
        CHECK_EQ(slurp(passDir(d, 2) / "out" / kFile), later);
        recorded::put(passDir(d, 2) / "repair-guidance.txt", guidance);   // the validated decision's guidance, as the daemon writes it
        Review prior;
        prior.node = kItem; prior.pass = 1; prior.reviewer = "reviewer:fake"; prior.verdict = "revise";
        Finding finding;
        finding.id = "f1"; finding.trace = "contract"; finding.text = "Independent review finding: preserve error handling.";
        prior.findings.push_back(finding);
        recorded::put(passDir(d, 1) / "review.json", toJson(prior));
        {
            fake::Engine author({{fileBlock(ref)}});
            CHECK_EQ(asJob(d, result, [&] { return runLlmAgent(agentArgs(d, author, 3, 1)); }), 0);
            const auto requests = author.requests();
            const std::string prompt = requests.empty() ? std::string{} : requests[0].all();
            CHECK(has(prompt, guidance) && has(prompt, finding.text) && has(prompt, "best-draft-marker") && !has(prompt, "worse-draft-marker"));
            CHECK_EQ(slurp(passDir(d, 3) / "out" / kFile), ref);
        }
        removeTree(d);
    }
    {   // The loop script: absent is empty, a malformed one is an error that names the file.
        const fs::path d = workflow("script-read");
        const auto none = readLoopScript(d);
        CHECK(none.has_value() && none->authors.empty());
        put(d / kLoopScriptFile, "{\"schema\":\"loop-script-1\",\"authors\":{\"x\":{\"0\":\"ok\"}}}");
        const auto broken = readLoopScript(d);
        CHECK(!broken.has_value() && has(broken.error(), "loop-script.json") && has(broken.error(), "pass number"));
        removeTree(d);
    }
    {   // The scripted author: `ok`, `bug`, `same`; concerns; a scope that echoes the statements, once per contract revision.
        const fs::path d = workflow("script-author");
        put(d / kLoopScriptFile,
            "{\"schema\":\"loop-script-1\",\"authors\":{\"dev-engine\":{\"1\":\"bug\",\"2\":\"same\",\"3\":\"ok\"}},"
            "\"concerns\":{\"dev-engine\":{\"1\":[{\"kind\":\"wrong\",\"text\":\"the modulo test expects a division\"}]}}}");
        std::string result;
        CHECK_EQ(asJob(d, result, [&] { return runMockAgent(mock(d, 1, {"--tier", "local", "--delay-ms", "0", "--scope", "echo"})); }), 0);
        CHECK_EQ(slurp(passDir(d, 1) / "out" / kFile), bad);
        CHECK(has(slurp(passDir(d, 1) / "agent.json"), "\"injectedDefect\":true") && has(slurp(passDir(d, 1) / "agent.json"), "\"scripted\":\"bug\""));
        CHECK(has(slurp(passDir(d, 1) / "concerns.md"), "expects a division") && has(result, "\"kind\":\"wrong\""));
        const auto plan = Plan::fromJson(slurp(d / "plan.json"));
        CHECK(plan.has_value());
        const auto scope = scopeFromJson(slurp(passDir(d, 1) / "scope.json"));
        CHECK(scope.has_value() && scope->statements.size() == statementIds(*plan->find(kItem)).size() && scopeProblems(*scope, *plan->find(kItem)).empty());
        CHECK_EQ(asJob(d, result, [&] { return runMockAgent(mock(d, 2, {"--tier", "local", "--delay-ms", "0", "--scope", "echo"})); }), 0);
        CHECK_EQ(slurp(passDir(d, 2) / "out" / kFile), bad);                                   // the same files again
        CHECK(!fs::exists(passDir(d, 2) / "scope.json"));                                      // the scope of this revision is already written
        CHECK(has(slurp(passDir(d, 2) / "agent.json"), "\"injectedDefect\":true"));            // and it is still the defective ones
        CHECK_EQ(outputTreeId(passDir(d, 1) / "out"), outputTreeId(passDir(d, 2) / "out"));
        CHECK_EQ(runMockAgent(mock(d, 3, {"--tier", "local", "--delay-ms", "0"})), 0);
        CHECK_EQ(slurp(passDir(d, 3) / "out" / kFile), ref);
        CHECK(outputTreeId(passDir(d, 3) / "out") != outputTreeId(passDir(d, 1) / "out"));
        put(d / kLoopScriptFile, "{\"schema\":\"loop-script-1\",\"authors\":{\"dev-engine\":{\"1\":\"same\"}}}");
        CHECK_EQ(runMockAgent(mock(d, 1, {"--delay-ms", "0"})), 1);                            // nothing earlier to repeat
        put(d / kLoopScriptFile, "{\"schema\":\"loop-script-1\",\"authors\":{\"dev-engine\":{\"1\":\"bug\"}}}");
        CHECK_EQ(runMockAgent(mock(d, 1, {"--tier", "frontier-stub", "--delay-ms", "0"})), 0);
        CHECK_EQ(slurp(passDir(d, 1) / "out" / kFile), ref);                                   // the stub tier is never broken
        removeTree(d);
    }
    {   // The scripted reviewer: the default accepts; a script gives the findings; a script that names what the node lacks is refused.
        const fs::path d = workflow("script-reviewer");
        CHECK_EQ(runMockAgent(mock(d, 1, {"--delay-ms", "0"})), 0);
        std::string result;
        CHECK_EQ(asJob(d, result, [&] { return runMockReviewer(mock(d, 1)); }), 0);
        auto review = reviewFromJson(slurp(passDir(d, 1) / "review.json"));
        CHECK(review.has_value() && review->verdict == "accept" && review->findings.empty() && review->independence == "other-engine" && review->scripted);
        CHECK(review && review->reviewer == "reviewer:mock" && review->node == kItem && review->pass == 1 && review->artefact == outputTreeId(passDir(d, 1) / "out"));
        CHECK(has(result, "\"verdict\":\"accept\"") && has(result, "\"now\":0") && has(result, "\"independence\":\"other-engine\""));
        CHECK_EQ(runMockReviewer(mock(d, 1, {"--independence", "fresh-context"})), 0);
        review = reviewFromJson(slurp(passDir(d, 1) / "review.json"));
        CHECK(review && review->independence == "fresh-context");
        CHECK_EQ(runMockReviewer(mock(d, 1, {"--independence", "psychic"})), 64);
        put(d / kLoopScriptFile,
            "{\"schema\":\"loop-script-1\",\"reviews\":{\"dev-engine\":{\"1\":{\"verdict\":\"revise\",\"independence\":\"fresh-context\","
            "\"statements\":[{\"id\":\"a1\",\"met\":false,\"evidence\":\"\"}],"
            "\"findings\":[{\"id\":\"f1\",\"question\":\"wrong\",\"text\":\"modulo is computed as a division\",\"anchor\":\"calc/engine.py:12\",\"trace\":\"a1\",\"value\":3,\"cost\":\"S\",\"proposed\":\"now\"},"
            "{\"id\":\"f2\",\"question\":\"more\",\"text\":\"a history\",\"trace\":\"extra\",\"value\":1,\"cost\":\"M\",\"proposed\":\"register\"}]}}},"
            "\"panel2\":{\"dev-engine\":{\"1\":{\"verdict\":\"accept\"}}}}");
        CHECK_EQ(asJob(d, result, [&] { return runMockReviewer(mock(d, 1)); }), 0);
        review = reviewFromJson(slurp(passDir(d, 1) / "review.json"));
        CHECK(review && review->verdict == "revise" && review->findings.size() == 2 && !review->findings[0].fingerprint.empty() && review->contractRev == 1);
        CHECK(has(result, "\"verdict\":\"revise\"") && has(result, "\"now\":1") && has(result, "\"findings\":2") && has(result, "\"independence\":\"fresh-context\""));
        CHECK_EQ(runMockReviewer(mock(d, 1, {"--panel", "2"})), 0);
        const auto second = reviewFromJson(slurp(passDir(d, 1) / "review-2.json"));
        CHECK(second && second->verdict == "accept" && second->findings.empty());
        CHECK(review && !fs::exists(passDir(d, 2) / "review.json"));
        {   // the briefing an author gets next carries the findings proposed now, not the registered one
            const std::string guidance = findingsGuidance(*review);
            CHECK(has(guidance, "[wrong, a1] modulo is computed as a division (at calc/engine.py:12)") && !has(guidance, "a history"));
            CHECK(findingsGuidance(*second).empty());
        }
        put(d / kLoopScriptFile, "{\"schema\":\"loop-script-1\",\"reviews\":{\"dev-engine\":{\"1\":{\"verdict\":\"accept\",\"statements\":[{\"id\":\"a9\",\"met\":true,\"evidence\":\"\"}]}}}}");
        CHECK_EQ(runMockReviewer(mock(d, 1)), 1);
        put(d / kLoopScriptFile, "{\"schema\":\"loop-script-1\",\"reviews\":{\"dev-engine\":{\"1\":{\"verdict\":\"revise\",\"findings\":[{\"id\":\"f1\",\"question\":\"gap\",\"text\":\"x\",\"trace\":\"R4\"}]}}}}");
        CHECK_EQ(runMockReviewer(mock(d, 1)), 1);                                              // the plan has no root clause R4
        removeTree(d);
    }
    {   // The scripted arbitrator and the parent's revision, as `mock-arbitrator` and `mock-architect` run them.
        const fs::path d = workflow("script-arbitrator");
        std::string result;
        CHECK_EQ(asJob(d, result, [&] { return runMockArbitrator(mock(d, 2, {"--question", "converged"})); }), 0);
        auto arbitration = arbitrationFromJson(slurp(passDir(d, 2) / "arbitration.json"));
        CHECK(arbitration && arbitration->decision == "fail" && arbitration->question == "converged" && arbitration->pass == 2 && has(result, "\"decision\":\"fail\""));
        CHECK_EQ(runMockArbitrator(mock(d, 2, {"--question", "whim"})), 64);
        put(d / kLoopScriptFile,
            "{\"schema\":\"loop-script-1\",\"arbitrations\":{\"dev-engine\":{\"2\":{\"decision\":\"accept-with-deficiencies\",\"intent\":true,\"reasons\":[\"good enough\"]}},\"\":{\"1\":{\"decision\":\"continue\"}}},"
            "\"revisions\":{\"dev-engine\":{\"3\":{\"card.acceptance\":[\"every test passes\",\"no network\"],\"complexity\":2}}}}");
        CHECK_EQ(asJob(d, result, [&] { return runMockArbitrator(mock(d, 2, {"--question", "converged"})); }), 0);
        arbitration = arbitrationFromJson(slurp(passDir(d, 2) / "arbitration.json"));
        CHECK(arbitration && arbitration->decision == "accept-with-deficiencies" && arbitration->intent && has(result, "\"intent\":true"));
        CHECK_EQ(runMockArchitect({"--mode", "arbitrate", "--workflow-dir", d.string(), "--item", kItem, "--attempt", "2", "--question", "oscillation"}), 0);
        CHECK(has(slurp(passDir(d, 2) / "arbitration.json"), "\"question\":\"oscillation\""));
        CHECK_EQ(runMockArbitrator({"--workflow-dir", d.string(), "--item", "", "--attempt", "1", "--question", "ceiling"}), 0);     // the root's passes
        CHECK(has(slurp(d / "root" / "pass-1" / "arbitration.json"), "\"decision\":\"continue\""));
        // revise: the scripted revision becomes `contract.json`, which `revisedItem` applies; a pass with none is a decline
        CHECK_EQ(asJob(d, result, [&] { return runMockArchitect({"--mode", "revise", "--workflow-dir", d.string(), "--item", kItem, "--attempt", "3"}); }), 0);
        const auto change = contractChangeFromJson(slurp(passDir(d, 3) / "contract.json"));
        CHECK(change && change->decision == "revised" && change->changes.size() == 2 && has(result, "\"decision\":\"revised\""));
        const auto plan = Plan::fromJson(slurp(d / "plan.json"));
        CHECK(change && plan);
        const auto revised = revisedItem(*plan->find(kItem), change->changes);
        CHECK(revised.has_value() && revised->rev == 2 && revised->card.acceptance.size() == 2 && revised->complexity == 2);
        CHECK_EQ(asJob(d, result, [&] { return runMockArchitect({"--mode", "revise", "--workflow-dir", d.string(), "--item", kItem, "--attempt", "4"}); }), 0);
        const auto declined = contractChangeFromJson(slurp(passDir(d, 4) / "contract.json"));
        CHECK(declined && declined->decision == "declined" && declined->changes.empty() && has(result, "\"decision\":\"declined\""));
        put(d / kLoopScriptFile, "{\"schema\":\"loop-script-1\",\"revisions\":{\"dev-engine\":{\"3\":{\"complexity\":9}}}}");
        CHECK_EQ(runMockArchitect({"--mode", "revise", "--workflow-dir", d.string(), "--item", kItem, "--attempt", "3"}), 1);        // a revision the plan would refuse
        removeTree(d);
    }
    {   // The reviewer's prompt: the contract, the files and the harness's evidence, and NOTHING of the author's conversation or replies.
        const fs::path d = workflow("llm-reviewer");
        CHECK_EQ(runMockAgent(mock(d, 1, {"--delay-ms", "0"})), 0);
        CHECK_EQ(kitGateCode({"--workflow-dir", d.string(), "--item", kItem, "--attempt", "1", "--no-publish", "1"}), 0);
        const std::string secret = "AUTHOR-REPLY-MARKER-7731";
        for (const char* name : {"conversation.md", "reply.txt", "concerns.md", "notes.txt"}) recorded::put(passDir(d, 1) / name, secret + " " + name);
        put(passDir(d, 1) / "calls.ndjson", "{\"reply\":\"" + secret + "\"}\n");
        put(d / "store" / "author-conversation.txt", secret);
        const auto plan = Plan::fromJson(slurp(d / "plan.json"));
        const WorkItem& item = *plan->find(kItem);
        const auto ids = statementIds(item);
        CHECK_EQ(ids.size(), static_cast<std::size_t>(2));
        const std::string good = "VERDICT: revise\nSTATEMENT | a1 | met | test:evaluates a sum\nSTATEMENT | a2 | unmet |\n"
                                 "FINDING | wrong | a2 | 3 | S | now | calc/engine.py:12 | the stdlib-only rule is not shown to hold\n"
                                 "FINDING | more | extra | 1 | M | register |  | a history of results\n";
        {   // Files too large for this reviewer are shown folded, nothing left out unsaid; what it asks to read is answered before it judges.
            const std::string whole = slurp(passDir(d, 1) / "out" / "calc/engine.py");
            std::string big = whole;
            for (int f = 0; f < 120; ++f) {
                big += "\ndef extra_" + std::to_string(f) + "(x):\n";
                for (int i = 0; i < 12; ++i) big += "    x = x + " + std::to_string(i) + "  # filler of extra_" + std::to_string(f) + "\n";
                big += "    return x\n";
            }
            put(passDir(d, 1) / "out" / "calc/engine.py", big);
            fake::Engine engine({{"=== READ: calc/engine.py SYMBOL extra_119 ===\n"}, {good}});
            std::string said;
            CHECK_EQ(asJob(d, said, [&] { return runLlmReviewer(mock(d, 1, {"--engine", engine.profile(8192), "--independence", "fresh-context", "--timeout", "30"})); }), 0);
            const auto rq = engine.requests();
            CHECK_EQ(rq.size(), static_cast<std::size_t>(2));
            if (rq.size() == 2) {
                CHECK(has(rq[0].all(), "=== FILE: calc/engine.py (folded) ===") && has(rq[0].all(), "lines folded") && !has(rq[0].all(), "not shown: the files are over"));
                CHECK(!has(rq[0].all(), "filler of extra_119"));
                CHECK(has(rq[1].last(), "filler of extra_119") && has(rq[1].last(), "Now give your review."));
            }
            put(passDir(d, 1) / "out" / "calc/engine.py", whole);
        }
        {   // Stage 6 (context + B4): under ask=all, reviewer sees obligations, file ownership, mount index, and READ paths on cut gate text; a pass beside an unread READ is asked again.
            const std::string origGate = slurp(passDir(d, 1) / "gate.txt");
            std::string longGate = "GATE PASS\n";
            for (int i = 0; i < 400; ++i) longGate += "ok " + std::to_string(i + 1) + " - long diagnostic detail line number " + std::to_string(i + 1) + "\n";
            recorded::put(passDir(d, 1) / "gate.txt", longGate);
            recorded::put(d / "design-brief.md", "# Brief\n## Obligations\n- R1: exact arithmetic\n");
            const std::string passWithRead = "=== READ: @brief/brief.md ===\nVERDICT: accept\nSTATEMENT | a1 | met | test:evaluates a sum\nSTATEMENT | a2 | met | test:evaluates a sum\n";
            fake::Engine engine({{passWithRead}, {good}});
            std::string said;
            CHECK_EQ(asJob(d, said, [&] { return runLlmReviewer(mock(d, 1, {"--engine", engine.profile(8192), "--independence", "fresh-context", "--context", "ask=all", "--timeout", "30"})); }), 0);
            const auto rq = engine.requests();
            CHECK_EQ(rq.size(), static_cast<std::size_t>(2));
            if (rq.size() == 2) {
                CHECK(has(rq[0].all(), "Design brief obligations:") && has(rq[0].all(), "- R1: exact arithmetic"));
                CHECK(has(rq[0].all(), "Which item owns each file:") && has(rq[0].all(), "`calc/engine.py` -> `dev-engine`"));
                CHECK(has(rq[0].all(), "Reading More Of The Run"));
                CHECK(has(rq[0].all(), "=== READ: @passes/dev-engine/p1/gate.txt ==="));
                CHECK(has(rq[1].last(), "You asked to read more before passing the work") && has(rq[1].last(), "exact arithmetic"));
            }
            const auto r = reviewFromJson(slurp(passDir(d, 1) / "review.json"));
            CHECK(r && r->verdict == "revise");   // the pass beside the unread read did not stand
            recorded::put(passDir(d, 1) / "gate.txt", origGate);
        }
        {   // Stage 6 (findings): carried plan findings shown to the reviewer; unquoted resolution leaves it open, quoted resolution closes via carried-resolved.
            {
                auto pdesk = FindingDesk::open(d, "plan");
                CHECK(pdesk.has_value());
                if (pdesk) {
                    CHECK(pdesk->begin({}).has_value());
                    FindingEntry r;
                    r.event = FindingEvent::raise;
                    r.by = {"plan-reviewer", ""};
                    r.text = "evaluate must handle negative inputs cleanly";
                    r.evidence = {"call/plan-reviewer/r1"};
                    const auto fid = pdesk->raise("r1/raise/F1", r);
                    CHECK(fid.has_value());
                    if (fid) {
                        FindingEntry h; h.event = FindingEvent::handOff; h.by = {"harness", ""}; h.to = {"contract-owner", "app.engine"}; h.text = "revise";
                        CHECK(!pdesk->tell(*fid, "r1/handoff/F1", h).has_value());
                        FindingEntry a; a.event = FindingEvent::check; a.by = {"contract-owner", "app.engine"}; a.text = "revised"; a.evidence = {"planning/plan@r1"};
                        CHECK(!pdesk->tell(*fid, "r1/answer/F1", a).has_value());
                        FindingEntry c; c.event = FindingEvent::carry; c.by = {"harness", ""}; c.to = {"author", std::string{kItem}}; c.text = "carried"; c.evidence = {"planning/plan@r1"};
                        CHECK(!pdesk->tell(*fid, "r1/carry/F1", c).has_value());
                    }
                }
            }
            const std::string unquotedReply = "VERDICT: accept\nPRIOR | F1 | resolved | completely fabricated words\nSTATEMENT | a1 | met | test:evaluates a sum\nSTATEMENT | a2 | met | test:evaluates a sum\n";
            {
                fake::Engine engine({{unquotedReply}});
                std::string said;
                CHECK_EQ(asJob(d, said, [&] { return runLlmReviewer(mock(d, 1, {"--engine", engine.profile(), "--independence", "fresh-context", "--timeout", "30"})); }), 0);
                CHECK(has(engine.requests()[0].all(), "# Carried Findings from the Plan") && has(engine.requests()[0].all(), "- F1: evaluate must handle negative inputs cleanly"));
                const auto still = carriedBy(d, kItem);
                CHECK(still && still->size() == 1);   // unquoted resolution leaves F1 open
            }
            const std::string snippet = ref.substr(0, ref.find('\n'));
            const std::string quotedReply = "VERDICT: accept\nPRIOR | F1 | resolved | `" + snippet + "`\nSTATEMENT | a1 | met | test:evaluates a sum\nSTATEMENT | a2 | met | test:evaluates a sum\n";
            {
                fake::Engine engine({{quotedReply}});
                std::string said;
                CHECK_EQ(asJob(d, said, [&] { return runLlmReviewer(mock(d, 1, {"--engine", engine.profile(), "--independence", "fresh-context", "--timeout", "30"})); }), 0);
                const auto closed = carriedBy(d, kItem);
                CHECK(closed && closed->empty());   // quoted resolution closed F1 via carried-resolved
            }
        }
        std::string result;
        {
            fake::Engine engine({{good}});
            CHECK_EQ(asJob(d, result, [&] { return runLlmReviewer(mock(d, 1, {"--engine", engine.profile(), "--independence", "fresh-context", "--timeout", "30"})); }), 0);
            CHECK_EQ(engine.requestCount(), static_cast<std::size_t>(1));
            const auto rq = engine.requests();
            const std::string prompt = rq.empty() ? std::string{} : rq[0].all();
            CHECK(has(prompt, plan->task) && has(prompt, item.goal) && has(prompt, item.card.contract.substr(0, 40)));     // the contract
            CHECK(has(prompt, "a1: every test in tests/eval_test.py passes") && has(prompt, "a2: Python 3, standard library only"));
            CHECK(has(prompt, "=== FILE: calc/engine.py ===") && has(prompt, ref.substr(0, 60)));                           // the pass's files
            const std::string testFile = plan->find("test-engine")->files.front();                                          // and the bodies of the tests it is judged by
            CHECK(has(prompt, "# The tests it is judged by\n") && has(prompt, "=== FILE: " + testFile + " ===\n" + slurp(d / "nodes" / "test-engine" / "pass-1" / "out" / testFile)));
            CHECK(has(prompt, "GATE PASS"));                                                                                  // the harness's evidence
            CHECK(!has(prompt, "# What the project type supplies"));                                                          // nothing in the pass uses it
            CHECK(!has(prompt, secret) && !has(prompt, "conversation") && !has(prompt, "reply.txt") && !has(prompt, "notes.txt"));   // never the author's words
            CHECK(!rq.empty() && has(rq[0].messages.front().second, "you were not shown how the author worked"));
            const auto review = reviewFromJson(slurp(passDir(d, 1) / "review.json"));
            CHECK(review.has_value());
            if (review) {
                CHECK(review->verdict == "revise" && review->independence == "fresh-context" && !review->scripted && review->reviewer == "reviewer:fake");
                CHECK(review->findings.size() == 2 && review->findings[0].id == "f1" && review->findings[0].value == 3 && review->findings[0].proposed == Disposition::now);
                CHECK(review->findings[1].proposed == Disposition::registered && review->findings[1].trace == "extra");
                CHECK(review->statements.size() == 2 && review->statements[0].met && review->statements[0].evidence == "test:evaluates a sum" && !review->statements[1].met);
                CHECK(review->artefact == outputTreeId(passDir(d, 1) / "out") && reviewProblem(*plan, item, *review).empty());
            }
            CHECK(has(result, "\"verdict\":\"revise\"") && has(result, "\"now\":1") && has(result, "\"independence\":\"fresh-context\""));
            CHECK(coverageOf(d).unaccounted.empty());
        }
        {   // a pass that imports a supplied file is reviewed beside what that file offers
            const std::string whole = slurp(passDir(d, 1) / "out" / "calc/engine.py"), before = slurp(passDir(d, 1) / "review.json");
            put(passDir(d, 1) / "out" / "calc/engine.py", "from helpers.tap import main\n" + whole);
            fake::Engine engine({{good}});
            CHECK_EQ(runLlmReviewer(mock(d, 1, {"--engine", engine.profile(), "--timeout", "30"})), 0);
            const auto rq = engine.requests();
            CHECK(!rq.empty() && has(rq[0].all(), "# What the project type supplies\nSupplied files") && has(rq[0].all(), "- tests/helpers/tap.py"));
            put(passDir(d, 1) / "out" / "calc/engine.py", whole);
            put(passDir(d, 1) / "review.json", before);
        }
        {   // why a pass was sent back is told to whoever reviews it (calc-haiku-full-21: the reviewer asked for the disputed line back)
            const std::string before = slurp(passDir(d, 1) / "review.json");
            const auto promptOf = [&] {
                fake::Engine engine({{good}});
                CHECK_EQ(runLlmReviewer(mock(d, 1, {"--engine", engine.profile(), "--timeout", "30"})), 0);
                const auto rq = engine.requests();
                return rq.empty() ? std::string{} : rq[0].last();
            };
            CHECK(!has(promptOf(), "# Why this work was changed"));
            recorded::ask(d, kItem, "no one can type 1,5 there\n");
            const std::string told = promptOf();
            CHECK(has(told, "# Why this work was changed\nThis work was sent back") && has(told, "no one can type 1,5 there"));
            put(passDir(d, 1) / "review.json", before);
        }
        {   // a malformed reply is sent back once, with the reason, and then the review is written
            fs::remove(passDir(d, 1) / "review.json");
            fake::Engine engine({{"Looks fine to me."}, {good}});
            CHECK_EQ(runLlmReviewer(mock(d, 1, {"--engine", engine.profile(), "--timeout", "30"})), 0);
            const auto rq = engine.requests();
            CHECK_EQ(rq.size(), static_cast<std::size_t>(2));
            CHECK(rq.size() == 2 && has(rq[1].last(), "Your reply was rejected: there is no VERDICT line"));
            CHECK(fs::exists(passDir(d, 1) / "review.json"));
        }
        {   // inconsistent: a revise with nothing to take now, then a statement left out: refused twice, no review, exit 3
            fs::remove(passDir(d, 1) / "review.json");
            fake::Engine engine({{"VERDICT: revise\nSTATEMENT | a1 | met |\nSTATEMENT | a2 | met |\n"}, {"VERDICT: accept\nSTATEMENT | a1 | met |\n"}});
            CHECK_EQ(runLlmReviewer(mock(d, 1, {"--engine", engine.profile(), "--timeout", "30"})), 3);
            CHECK_EQ(engine.requestCount(), static_cast<std::size_t>(2));
            const auto rq = engine.requests();
            CHECK(rq.size() == 2 && has(rq[1].last(), "needs a finding proposed now"));
            CHECK(!fs::exists(passDir(d, 1) / "review.json"));
        }
        {   // a node that writes tests has no passing test to cite: its suite is named, by how each test came out before the code (calc-haiku-12: three passes of
            // one node, each for a review that could cite nothing), and what the reviewer cites is evidence the floor takes
            const std::string kept = slurp(passDir(d, 1) / "verdict.json");
            Verdict suite;
            suite.outcome = Outcome::pass;
            suite.tests = 3; suite.failed = 1;
            suite.failsBefore = {"shows a sum"};
            suite.passesBefore = {"starts empty", "makes no request"};
            suite.unproven = {"makes no request"};
            recorded::put(passDir(d, 1) / "verdict.json", toJson(suite));
            fake::Engine engine({{good}});
            CHECK_EQ(runLlmReviewer(mock(d, 1, {"--engine", engine.profile(), "--timeout", "30"})), 0);
            const auto rq = engine.requests();
            CHECK(!rq.empty() && has(rq[0].last(), "- shows a sum: fails there, as a new test must\n") && has(rq[0].last(), "- starts empty: passes there, as it says it should\n") &&
                  has(rq[0].last(), "- makes no request: passes there with no stated reason (unproven)\n"));
            recorded::put(passDir(d, 1) / "verdict.json", kept);
            fs::remove(passDir(d, 1) / "review.json");
        }
        {   // what a review left out is named whole; its limit leaves room to reason; and one cut off is no review, however well it starts
            fake::Engine none({{"VERDICT: accept\n"}, {good}});
            CHECK_EQ(runLlmReviewer(mock(d, 1, {"--engine", none.profile(32768), "--timeout", "30"})), 0);
            const auto rq = none.requests();
            CHECK(rq.size() == 2 && has(rq[1].last(), "there is no STATEMENT line for a1, a2") && rq[0].maxTokens > 8000);
            fs::remove(passDir(d, 1) / "review.json");
            fake::Engine cut({{good, "length"}});
            CHECK_EQ(runLlmReviewer(mock(d, 1, {"--engine", cut.profile(), "--timeout", "30"})), 2);
            CHECK(!fs::exists(passDir(d, 1) / "review.json"));
        }
        {   // one continued past its limit may ask for work and may not accept
            const std::string met = "VERDICT: accept\nSTATEMENT | a1 | met |\nSTATEMENT | a2 | met |\n";
            fake::Engine accepts({{met, "continued"}});
            CHECK_EQ(runLlmReviewer(mock(d, 1, {"--engine", accepts.profile(), "--timeout", "30"})), 2);
            CHECK(!fs::exists(passDir(d, 1) / "review.json"));
            fake::Engine revises({{met + "FINDING | gap | a1 | 3 | S | now | calc/engine.py:1 | modulo is missing\n", "continued"}});
            CHECK_EQ(runLlmReviewer(mock(d, 1, {"--engine", revises.profile(), "--timeout", "30"})), 0);
            const auto review = reviewFromJson(slurp(passDir(d, 1) / "review.json"));
            CHECK(review && review->verdict == "revise");
        }
        {   // a finding proposed now is work to do, whatever the verdict line says: taken as `revise` at once
            fs::remove(passDir(d, 1) / "review.json");
            fake::Engine engine({{"VERDICT: accept\nSTATEMENT | a1 | met |\nSTATEMENT | a2 | met |\nFINDING | gap | a1 | 3 | S | now | calc/engine.py:1 | modulo is missing\n"}});
            CHECK_EQ(runLlmReviewer(mock(d, 1, {"--engine", engine.profile(), "--timeout", "30"})), 0);
            CHECK_EQ(engine.requestCount(), static_cast<std::size_t>(1));
            const auto review = reviewFromJson(slurp(passDir(d, 1) / "review.json"));
            CHECK(review && review->verdict == "revise");
            fs::remove(passDir(d, 1) / "review.json");
        }
        {   // `extra` in the question's place says nothing asked for it: it is read as that, never refused for a graver word (calc-haiku-qt-3); one proposed now keeps its trace
            fake::Engine engine({{"VERDICT: accept\nSTATEMENT | a1 | met |\nSTATEMENT | a2 | met |\nFINDING | extra | contract | 1 | S | register | | name the helper\n"
                                  "FINDING | extra | a2 | 2 | S | now | | the import is not used\n"}});
            CHECK_EQ(runLlmReviewer(mock(d, 1, {"--engine", engine.profile(), "--timeout", "30"})), 0);
            CHECK_EQ(engine.requestCount(), static_cast<std::size_t>(1));
            const auto review = reviewFromJson(slurp(passDir(d, 1) / "review.json"));
            CHECK(review && review->findings.size() == 2 && review->findings[0].question == Question::more && review->findings[0].trace == "extra" &&
                  review->findings[0].proposed == Disposition::registered && review->findings[1].trace == "a2");
            fs::remove(passDir(d, 1) / "review.json");
        }
        {   // a failing engine is exit 2; a pass with no output is exit 1; a bad independence is usage
            fake::Engine engine({{"engine down", "stop", "", 48, 0, 0, 500}});
            CHECK_EQ(runLlmReviewer(mock(d, 1, {"--engine", engine.profile(), "--timeout", "30"})), 2);
            CHECK_EQ(runLlmReviewer(mock(d, 5, {"--engine", engine.profile(), "--timeout", "30"})), 1);
            CHECK_EQ(runLlmReviewer(mock(d, 1, {"--engine", engine.profile(), "--independence", "mechanical"})), 64);
        }
        {   // the second panel reviewer, and the author's scope under `reviewed`: asked for, shown, answered per statement
            fs::remove(passDir(d, 1) / "review.json");
            sub0squad::Scope scope;
            scope.node = kItem;
            scope.statements = {{"a1", "all the tests pass"}, {"a2", "only the standard library"}};
            recorded::put(passDir(d, 1) / "scope.json", toJson(scope));
            const std::string withScope = "VERDICT: accept\nSTATEMENT | a1 | met |\nSTATEMENT | a2 | met |\nSCOPE | a1 | same\nSCOPE | a2 | different\n";
            fake::Engine engine({{"VERDICT: accept\nSTATEMENT | a1 | met |\nSTATEMENT | a2 | met |\n"}, {withScope}});
            CHECK_EQ(runLlmReviewer(mock(d, 1, {"--engine", engine.profile(), "--scope", "reviewed", "--panel", "2", "--timeout", "30"})), 0);   // no SCOPE lines: sent back
            const auto rq = engine.requests();
            CHECK(rq.size() == 2 && has(rq[0].last(), "a1: all the tests pass") && has(rq[1].last(), "there is no SCOPE line for a1"));
            const auto review = reviewFromJson(slurp(passDir(d, 1) / "review-2.json"));
            CHECK(review && review->scope.size() == 2 && review->scope[0].sameMeaning && !review->scope[1].sameMeaning);
            CHECK(!fs::exists(passDir(d, 1) / "review.json"));
        }
        {   // The prompt agrees with the parser (docs/proving/prompt-review.md): a reply made of the prompt's own example lines is accepted as it stands, and so
            // is the "nothing to report" answer, accept with no FINDING line.
            const std::string system = renderPrompt("reviewer/system");
            std::string fromPrompt;
            for (const char* head : {"VERDICT: revise\n", "STATEMENT | a1 | met | test:", "STATEMENT | a2 | unmet |\n", "FINDING | gap | a2 |"}) {
                const auto at = system.find(head);
                CHECK(at != std::string::npos);
                if (at != std::string::npos) fromPrompt += system.substr(at, system.find('\n', at) + 1 - at);
            }
            for (const std::string& reply : {fromPrompt, std::string{"VERDICT: accept\nSTATEMENT | a1 | met |\nSTATEMENT | a2 | met |\n"}}) {
                fs::remove(passDir(d, 1) / "review.json");
                fake::Engine engine({{reply}});
                CHECK_EQ(runLlmReviewer(mock(d, 1, {"--engine", engine.profile(), "--timeout", "30"})), 0);
                CHECK_EQ(engine.requestCount(), static_cast<std::size_t>(1));   // accepted at once: nothing was sent back
                const auto review = reviewFromJson(slurp(passDir(d, 1) / "review.json"));
                CHECK(review.has_value());
                if (review && reply == fromPrompt) CHECK(review->verdict == "revise" && review->findings.size() == 1 && review->findings[0].trace == "a2" && review->findings[0].value == 3);
                if (review && reply != fromPrompt) CHECK(review->verdict == "accept" && review->findings.empty());
            }
        }
        removeTree(d);
    }
    {   // The author's next pass is told what the review found (after its gate text) and asked for its scope; both through `llm-agent`.
        const fs::path d = workflow("author-guidance");
        failedAttempt(d, 1, bad);
        Review review;
        review.node = kItem;
        review.verdict = "revise";
        review.findings.push_back({"f1", "the division is not a modulo", "calc/engine.py:12", "a1", fingerprintOf("x", ""), Question::wrong, 3, 'S', Disposition::now});
        review.findings.push_back({"f2", "a history of results is welcome", "", "extra", fingerprintOf("y", ""), Question::more, 1, 'M', Disposition::registered});
        recorded::put(passDir(d, 1) / "review.json", toJson(review));
        const std::string scopeBlock = "=== SCOPE ===\na1: the engine's tests all pass\nassume: Python 3\n=== END SCOPE ===\n";
        const int bugLine = lineOf(bad, "v = v / d");
        const std::string edit = std::string{"=== EDIT: "} + kFile + " LINES " + std::to_string(bugLine) + " ===\n" + lines(ref)[static_cast<std::size_t>(bugLine) - 1] + "\n=== END EDIT ===\n";
        fake::Engine engine({{scopeBlock + edit}});
        CHECK_EQ(runLlmAgent(agentArgs(d, engine, 2, 0, {"--scope", "echo"})), 0);
        const auto rq = engine.requests();
        CHECK_EQ(rq.size(), static_cast<std::size_t>(1));
        const std::string asked = rq.empty() ? std::string{} : rq[0].last();
        CHECK(has(asked, "GATE FAIL") || has(asked, "failed"));
        CHECK(has(asked, "the division is not a modulo (at calc/engine.py:12)") && !has(asked, "a history of results"));
        CHECK(asked.find("the division is not a modulo") > asked.find("Your best earlier draft"));          // after its gate text
        CHECK(has(asked, "=== SCOPE ===") && has(asked, "a1:"));
        CHECK_EQ(slurp(passDir(d, 2) / "out" / kFile), ref);
        const auto scope = scopeFromJson(slurp(passDir(d, 2) / "scope.json"));
        CHECK(scope && scope->statements.size() == 1 && scope->statements[0].second == "the engine's tests all pass" && scope->assumptions == std::vector<std::string>{"Python 3"});
        const auto plan = Plan::fromJson(slurp(d / "plan.json"));
        CHECK(scope && plan && scopeProblems(*scope, *plan->find(kItem)).size() == 1);                      // a2 is missing: the echo check names it
        {   // once written for the revision, it is not asked for again
            fake::Engine again({{edit}});
            CHECK_EQ(runLlmAgent(agentArgs(d, again, 3, 0, {"--scope", "echo"})), 0);
            const auto rq2 = again.requests();
            CHECK(!rq2.empty() && !has(rq2[0].last(), "=== SCOPE ==="));
        }
        removeTree(d);
    }
    {   // The model-driven architect: a revision of a contract, an arbitration of a node and of the root.
        const fs::path d = workflow("llm-architect-roles");
        recorded::put(passDir(d, 2) / "concerns.md", "## CONCERN: contradictory  (dev-engine, turn 0)\n\nThe contract asks for no network and for a download.\n\n");
        const std::string revise = "{\"decision\":\"revised\",\"answer\":\"The download is dropped.\",\"changes\":{\"card.contract\":\"evaluate(text) returns a float; no network.\",\"card.acceptance\":[\"every test passes\",\"no network\"]}}";
        std::string result;
        {
            fake::Engine engine({{revise}});
            CHECK_EQ(asJob(d, result, [&] { return runLlmArchitect({"--mode", "revise", "--workflow-dir", d.string(), "--item", kItem, "--attempt", "2", "--engine", engine.profile(), "--timeout", "30"}); }), 0);
            const auto rq = engine.requests();
            CHECK(!rq.empty() && has(rq[0].last(), "asks for no network and for a download") && has(rq[0].all(), "card.contract"));
            const auto change = contractChangeFromJson(slurp(passDir(d, 2) / "contract.json"));
            CHECK(change && change->decision == "revised" && change->node == kItem && change->pass == 2 && change->changes.size() == 2);
            CHECK(has(result, "\"decision\":\"revised\"") && has(result, "The download is dropped."));
            CHECK(!fs::exists(d / "nodes" / kItem / "card-override.json"));                                  // the one way a contract changes is a revision
            CHECK(coverageOf(d).unaccounted.empty());
        }
        {   // a change to a field no revision may touch is sent back, and a decline is a decision too
            CHECK(withdrawArtefact(d, artefact::contract, {kItem, 2}, "test", "asked again").has_value());
            fake::Engine engine({{"{\"decision\":\"revised\",\"answer\":\"x\",\"changes\":{\"files\":[\"a.py\"]}}"}, {"{\"decision\":\"declined\",\"answer\":\"Test only what the contract states.\"}"}});
            CHECK_EQ(asJob(d, result, [&] { return runLlmArchitect({"--mode", "revise", "--workflow-dir", d.string(), "--item", kItem, "--attempt", "2", "--engine", engine.profile(), "--timeout", "30"}); }), 0);
            const auto rq = engine.requests();
            CHECK(rq.size() == 2 && has(rq[1].last(), "'files' is not a field a revision may change"));
            const auto change = contractChangeFromJson(slurp(passDir(d, 2) / "contract.json"));
            CHECK(change && change->decision == "declined" && change->changes.empty() && has(result, "\"decision\":\"declined\""));
        }
        {   // nor may it ask the item for what only another item's test file can hold (calc-haiku-qt-3)
            CHECK(withdrawArtefact(d, artefact::contract, {kItem, 2}, "test", "asked again").has_value());
            const auto plan = Plan::fromJson(slurp(d / "plan.json"));
            const std::string tests = plan->find("test-engine")->files.front();
            fake::Engine engine({{"{\"decision\":\"revised\",\"answer\":\"x\",\"changes\":{\"card.acceptance\":[\"" + tests + " checks the modulo\"]}}"}, {revise}});
            CHECK_EQ(asJob(d, result, [&] { return runLlmArchitect({"--mode", "revise", "--workflow-dir", d.string(), "--item", kItem, "--attempt", "2", "--engine", engine.profile(), "--timeout", "30"}); }), 0);
            const auto rq = engine.requests();
            CHECK(rq.size() == 2 && has(rq[1].last(), "may not change; 'test-engine' writes it"));
        }
        {   // nor may it keep the page from loading a script the item writes: the gate would refuse every pass (calc-haiku-full-9)
            CHECK(withdrawArtefact(d, artefact::contract, {kItem, 2}, "test", "asked again").has_value());
            const std::string stood = slurp(d / "plan.json");
            auto plan = Plan::fromJson(stood);
            auto& files = std::ranges::find(plan->items, std::string{kItem}, &WorkItem::id)->files;
            files.push_back("index.html");
            files.push_back("src/page.js");
            for (WorkItem& other : plan->items) std::erase(other.deps, std::string{kItem});   // nothing else is built with it
            recorded::put(d / "plan.json", plan->toJson());
            fake::Engine engine({{"{\"decision\":\"revised\",\"answer\":\"x\",\"changes\":{\"card.contract\":\"index.html loads only src/entry.js; src/page.js is for tests\"}}"}, {revise}});
            CHECK_EQ(asJob(d, result, [&] { return runLlmArchitect({"--mode", "revise", "--workflow-dir", d.string(), "--item", kItem, "--attempt", "2", "--engine", engine.profile(), "--timeout", "30"}); }), 0);
            const auto rq = engine.requests();
            CHECK(rq.size() == 2 && has(rq[1].last(), "writes src/page.js, and by its card index.html loads other scripts only"));
            recorded::put(d / "plan.json", stood);
        }
        {   // It may read more of the run before it answers, when the process lets every role ask; else a reply that only asks is one it must give again.
            const auto ask = [&](const char* mode, const char* question, const std::string& answer, std::vector<std::string> extra) {
                fake::Engine engine({{"=== READ: @plan/test-engine.md ===\n"}, {answer}});
                std::vector<std::string> args = {"--mode", mode, "--workflow-dir", d.string(), "--item", kItem, "--attempt", "2", "--engine", engine.profile(), "--timeout", "30"};
                if (*question) args.insert(args.end(), {"--question", question});
                args.insert(args.end(), extra.begin(), extra.end());
                CHECK_EQ(asJob(d, result, [&] { return runLlmArchitect(args); }), 0);
                return engine.requests();
            };
            const std::string settled = "{\"decision\":\"continue\",\"reasons\":[\"one more pass\"]}";
            CHECK(withdrawArtefact(d, artefact::contract, {kItem, 2}, "test", "asked again").has_value());
            const auto changed = ask("revise", "", revise, {"--context", "ask=all"});
            CHECK(changed.size() == 2 && has(changed[0].all(), "Reading More Of The Run") && has(changed[0].all(), "decide it in the answer you give"));
            CHECK(changed.size() == 2 && has(changed[1].last(), "@plan/test-engine.md: read only") && has(changed[1].last(), "Now give the JSON object"));
            const auto ruled = ask("arbitrate", "ceiling", settled, {"--context", "ask=all"});
            CHECK(ruled.size() == 2 && has(ruled[0].all(), "say so in your reasons") && has(ruled[1].last(), "@plan/test-engine.md: read only"));
            const auto plain = ask("arbitrate", "ceiling", settled, {});
            CHECK(plain.size() == 2 && !has(plain[0].all(), "Reading More Of The Run") && !has(plain[1].last(), "@plan/test-engine.md: read only"));
        }
        {   // no request, no job
            fake::Engine engine({{revise}});
            CHECK_EQ(runLlmArchitect({"--mode", "revise", "--workflow-dir", d.string(), "--item", kItem, "--attempt", "7", "--engine", engine.profile(), "--timeout", "30"}), 1);
            CHECK_EQ(engine.requestCount(), static_cast<std::size_t>(0));
        }
        {   // arbitration (A2): the evidence is the reviews and the author's concerns; an overturn on a dispute must quote the work or contract
            recorded::put(passDir(d, 2) / "review.json", toJson([&] { Review r; r.node = kItem; r.pass = 2; r.verdict = "revise"; r.reviewer = "reviewer:x";
                                                           r.findings.push_back({"f1", "scene is blank", "", "a1", "fp", Question::wrong, 3, 'S', Disposition::now}); return r; }()));
            fake::Engine engine({
                {"Decision: {\"decision\":\"overturn\",\"intent\":true,\"reasons\":[\"the scene is not blank\"],\"findings\":{\"f1\":\"overturn\"}}"},
                {"Decision: {\"decision\":\"overturn\",\"intent\":true,\"reasons\":[\"the contract says `Python 3, standard library only`\"],\"findings\":{\"f1\":\"overturn\"}}"}
            });
            CHECK_EQ(asJob(d, result, [&] { return runLlmArchitect({"--mode", "arbitrate", "--question", "dispute", "--workflow-dir", d.string(), "--item", kItem, "--attempt", "2", "--engine", engine.profile(), "--timeout", "30"}); }), 0);
            const auto rq = engine.requests();
            CHECK(rq.size() == 2 && has(rq[0].last(), "Question: dispute") && has(rq[0].last(), "scene is blank") && has(rq[0].last(), "asks for no network"));
            CHECK(has(rq[1].last(), "an overturn ruling must quote the deciding words of the work or the contract"));
            const auto a = arbitrationFromJson(slurp(passDir(d, 2) / "arbitration.json"));
            CHECK(a && a->decision == "overturn" && a->intent && a->question == "dispute" && a->node == kItem && a->pass == 2 && a->findings.at("f1") == "overturn");
            CHECK(has(result, "\"decision\":\"overturn\""));
        }
        {   // the root arbitrates too, with no item and no kit; a decision that is no decision is refused
            fake::Engine engine({{"{\"decision\":\"maybe\"}"}, {"{\"decision\":\"continue\",\"reasons\":[\"one more pass\"]}"}});
            CHECK_EQ(runLlmArchitect({"--mode", "arbitrate", "--question", "ceiling", "--workflow-dir", d.string(), "--item", "", "--attempt", "1", "--engine", engine.profile(), "--timeout", "30"}), 0);
            const auto rq = engine.requests();
            CHECK(rq.size() == 2 && has(rq[0].last(), "The whole project") && has(rq[1].last(), "is not one of"));
            CHECK(has(slurp(d / "root" / "pass-1" / "arbitration.json"), "\"decision\":\"continue\""));
            CHECK_EQ(runLlmArchitect({"--mode", "arbitrate", "--question", "whim", "--workflow-dir", d.string(), "--item", "", "--attempt", "1", "--engine", engine.profile()}), 64);
        }
        removeTree(d);
    }
    {   // contract-1 and the scope block as formats
        ContractChange c;
        c.node = "x"; c.pass = 2; c.decision = "revised"; c.answer = "ok"; c.changes["complexity"] = {{"3"}, false};
        const auto back = contractChangeFromJson(toJson(c));
        CHECK(back && *back == c);
        CHECK(!contractChangeFromJson("{\"schema\":\"contract-1\",\"node\":\"x\",\"pass\":1,\"decision\":\"revised\",\"answer\":\"a\"}").has_value());
        CHECK(!contractChangeFromReply("{\"decision\":\"declined\",\"answer\":\"a\",\"changes\":{\"complexity\":2}}").has_value());
        CHECK(!contractChangeFromReply("{\"decision\":\"declined\",\"answer\":\"a\",\"amend\":[\"x | y\"]}").has_value());
        const auto amending = contractChangeFromReply("{\"decision\":\"revised\",\"answer\":\"a\",\"amend\":[\"x | y\"]}");
        CHECK(amending && amending->amends == std::vector<std::string>{"x | y"});
        ContractChange whole = amending.value_or(ContractChange{});
        whole.node = "x";
        CHECK(contractChangeFromJson(toJson(whole)).value_or(ContractChange{}) == whole);
        CHECK(!contractChangeFromReply("{\"schema\":\"contract-1\",\"decision\":\"declined\",\"answer\":\"a\"}").has_value());
        CHECK(!arbitrationFromReply("{\"node\":\"x\",\"decision\":\"fail\"}").has_value());
        WorkItem item; item.id = "n"; item.card.acceptance = {"one", "two"};
        std::string reply = "words\n=== FILE: a ===\n=== SCOPE ===\nlooks like a scope\n=== END FILE ===\n";
        std::string filled = "=== SCOPE ===\na1: one thing\nassume: none\nexclude: N/A\nask: No questions.\nask: is it 8 or 10 wide?\n=== END SCOPE ===\n";
        const auto scope = takeScope(filled, item);
        CHECK(scope && scope->statements.size() == 1 && scope->assumptions.empty() && scope->exclusions.empty() && scope->questions == std::vector<std::string>{"is it 8 or 10 wide?"});   // "none" asks nothing
        {
            std::string crowded = "=== SCOPE ===\na1: works\nperhaps: more\n";
            for (int i = 0; i < 21; ++i) crowded += "assume: thing " + std::to_string(i) + "\n";
            std::vector<std::string> left;
            const auto kept = takeScope(crowded += "=== END SCOPE ===\n", item, &left);
            CHECK(kept && kept->assumptions.size() == 20 && left.size() == 2 && left[0] == "perhaps: more" && left[1] == "assume: thing 20");
        }
        CHECK(!takeScope(reply, item).has_value() && has(reply, "looks like a scope"));                    // after a file header it is file text
    }
    return finish();
}
