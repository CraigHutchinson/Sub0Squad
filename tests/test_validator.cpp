// Validation of an enhanced product and what it writes, over a fake engine and a node runner whose drive is scripted (no browser): the checks of the validated
// version are carried over, so the first round may say nothing is missing; a stale one is corrected by the judge; a journey with a step the drive cannot read
// is not written; and a product that has not changed is not driven again.
#include "fake_engine.hpp"
#include "kit_run.hpp"
#include "recorded.hpp"
#include "sub0platform/file.hpp"
#include "sub0squad/composer.hpp"
#include "sub0squad/finding_desk.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/record_check.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0squad/runner.hpp"
#include "sub0squad/validator.hpp"
#include "sub0squad/work_findings.hpp"

using namespace sub0squad;
namespace fs = std::filesystem;

namespace {

int gDrives = 0;
std::string gDriven;       // what every scripted drive says beyond that the page opened
std::string gStandalone;   // when non-empty, scripted delivery writes `standalone.html` into the product

/// The node runner, but for delivery: every check passes, and a drive leaves one screenshot and is counted.
std::map<std::string, std::string> gShots{{"drive.png", "picture"}};   // what the drive shoots: file and pixels

class ScriptedDrive final : public IRunner
{
public:
    std::string_view id() const override { return node_->id(); }
    std::span<const std::string_view> tools() const override { return node_->tools(); }
    std::vector<CheckFault> check(const RunRequest& req, std::span<const std::string> files, bool partial) const override { return node_->check(req, files, partial); }
    std::string faultText(std::span<const CheckFault> faults) const override { return node_->faultText(faults); }
    std::string_view faultSummary() const override { return node_->faultSummary(); }
    Execution execute(const RunRequest& req) const override { return node_->execute(req); }
    Delivery deliver(const RunRequest& req) const override
    {
        Delivery done;
        done.ok = true;
        done.passed = 1;
        if (!gStandalone.empty()) CHECK(sub0platform::writeFile(req.ws.root / "standalone.html", gStandalone).has_value());
        if (req.drive) {
            ++gDrives;
            for (const auto& [file, pixels] : gShots) CHECK(sub0platform::writeFile(req.ws.root / file, pixels).has_value());
            done.driven = std::string{"drive: opened standalone.html (file:)\ndrive: errors: 0, canvases: 0, buttons clicked: 1, domChanged: true\n"} + gDriven;
        }
        return done;
    }

private:
    std::unique_ptr<IRunner> node_ = makeNodeRunner();
};

const std::string kPlan = R"J({"schema":"plan-4","task":"a page that says one","kit":"web/app@1","project":"one",
"items":[{"id":"dev-one","title":"code","goal":"say one","files":["src/one.js"],"deps":[],"complexity":1,
  "card":{"context":"c","contract":"one() returns 1","acceptance":["tests pass"],"include":[],"notes":[],"examples":["one() = 1","one() + 0 = 1","one() * 1 = 1"]},
  "gate":{"minTests":1,"tests":["tests/one.test.mjs"]}}]})J";

std::string nodeTest(const std::string& expected)
{
    return "import test from 'node:test';\nimport assert from 'node:assert/strict';\nimport { one } from '../src/one.js';\ntest('one', () => assert.equal(one(), " +
           expected + "));\n";
}

const std::string kChecks = R"J({"schema":"project-checks-1","journeys":[{"id":"opens","steps":[{"action":"clickText","text":"One"}],"expect":{"maxErrors":0}}]})J";

/// A workflow as integration leaves an enhanced one: the product built from the items, and beside it the version that had passed, with what validation wrote.
fs::path enhanced(const std::string& staleExpected)
{
    const fs::path d = makeTempDir("validator");
    adoptKits(d);
    recorded::put(d / "plan.json", kPlan);
    for (const fs::path& root : {d / "product", d / "validated-product"}) {
        recorded::put(root / "index.html", "<!doctype html><title>one</title><button>One</button>\n");
        recorded::put(root / "src/one.js", "export function one() { return 1; }\n");
        recorded::put(root / "tests/one.test.mjs", nodeTest("1"));
    }
    recorded::put(d / "validated-product/project-checks.json", kChecks);
    recorded::put(d / "validated-product/tests/sys-e2e-r1.test.mjs", nodeTest(staleExpected));
    return d;
}

int validate(const fs::path& d, fake::Engine& engine, const char* rounds, const char* attempts = "1", const char* profile = "", const char* contextArg = "")
{
    gDrives = 0;
    std::vector<std::string> args{"--workflow-dir", d.string(), "--request", "a page that says one", "--engine", engine.profile() + ",ctx=65536" + profile,
                                  "--validation-rounds", rounds, "--repair-attempts", attempts, "--timeout", "30"};
    if (contextArg && *contextArg) {
        args.emplace_back("--context");
        args.emplace_back(contextArg);
    }
    return runLlmValidator(args);
}

}  // namespace

int main()
{
    registerRunner(std::make_unique<ScriptedDrive>());
    registerBuiltinRunners();

    {   // Carried over: the first round may answer CONVERGED, and the one drive of the unchanged product serves the delivery too.
        const fs::path d = enhanced("1");
        std::string audited;
        fake::Engine engine([&](const fake::Request& r, int) -> fake::Reply {
            if (r.all().contains("VISUAL & UX REVIEWER")) return {"VISUAL_VERDICT: pass\n"};
            audited = r.all();
            return {"CONVERGED"};
        });
        CHECK_EQ(validate(d, engine, "3"), 0);
        CHECK(audited.contains("tests/sys-e2e-r1.test.mjs") && audited.contains("\"id\":\"opens\""));
        CHECK_EQ(sub0platform::readFileText(d / "product/project-checks.json"), kChecks);
        CHECK(sub0platform::readFileText(d / "validation-report.md").contains("## Round 1\n- Status: **CONVERGED**"));
        CHECK_EQ(gDrives, 1);
        removeTree(d);
    }
    {   // Every validation drives and shoots the whole product, and sends the reviewer only what it has not judged as it is.
        const fs::path d = enhanced("1");
        gShots = {{"drive.png", "picture"}, {"drive-a.png", "a"}, {"drive-b.png", "b"}};
        std::vector<int> sent;
        std::string asked;
        fake::Engine engine([&](const fake::Request& r, int) -> fake::Reply {
            if (!r.all().contains("VISUAL & UX REVIEWER")) return {"CONVERGED"};
            sent.push_back(r.images);
            asked = r.all();
            return {"VISUAL_VERDICT: pass\nVISUAL_FINDING | minor | drive-b.png | a tight margin\n"};
        });
        CHECK_EQ(validate(d, engine, "1"), 0);
        CHECK(sent == std::vector<int>{3} && !asked.contains("not attached:") && !asked.contains("# Findings Withdrawn On Dispute"));
        CHECK_EQ(validate(d, engine, "1"), 0);
        CHECK_EQ(sent.size(), std::size_t{1});
        CHECK(sub0platform::readFileText(d / "validation-report.md").contains("## Final Visual Review\n- **PASS**\n- VISUAL_FINDING | minor | drive-b.png"));
        gShots["drive-a.png"] = "another a";
        CHECK(recordWithdrawnVisual(d, "- VISUAL_FINDING | minor | drive-a.png | faint", "it meets the contrast rule").has_value());
        CHECK_EQ(validate(d, engine, "1"), 0);
        CHECK(sent == std::vector<int>({3, 1}) && asked.contains("- drive-a.png: ") && !asked.contains("- drive-b.png: ") && asked.contains("and not attached: drive.png, drive-b.png."));
        CHECK(asked.contains("# Findings Withdrawn On Dispute") && asked.contains("it meets the contrast rule"));
        CHECK(openVisualFindings(d).contains("a tight margin"));
        CHECK(!fs::exists(d / "visual-findings.txt") && !fs::exists(d / "validator" / "judged-shots"));
        CHECK_EQ(gDrives, 1);   // the product is driven, every journey of it, in each validation
        gShots = {{"drive.png", "picture"}};
        removeTree(d);
    }
    {   // A carried check the enhancement made stale is the check judge's to correct.
        const fs::path d = enhanced("2");
        std::string judged;
        fake::Engine engine([&](const fake::Request& r, int) -> fake::Reply {
            if (r.all().contains("VISUAL & UX REVIEWER")) return {"VISUAL_VERDICT: pass\n"};
            if (r.all().contains("CHECK JUDGE")) {
                judged = r.all();
                return {"=== EDIT: tests/sys-e2e-r1.test.mjs ===\n<<<<<<< SEARCH\nassert.equal(one(), 2)\n=======\nassert.equal(one(), 1)\n>>>>>>> REPLACE\n=== END EDIT ===\n"};
            }
            return {"CONVERGED"};
        });
        CHECK_EQ(validate(d, engine, "1"), 0);
        CHECK(judged.contains("sys-e2e-r1"));
        CHECK(sub0platform::readFileText(d / "product/tests/sys-e2e-r1.test.mjs").contains("one(), 1)"));
        // What was wrong with it is told to the audit of the next validation too, which would write it into a new check otherwise.
        std::string audited;
        fake::Engine next([&](const fake::Request& r, int) -> fake::Reply {
            if (r.all().contains("VISUAL & UX REVIEWER")) return {"VISUAL_VERDICT: pass\n"};
            audited = r.all();
            return {"CONVERGED"};
        });
        CHECK_EQ(validate(d, next, "1"), 0);
        CHECK(audited.contains("## tests/sys-e2e-r1.test.mjs\n- ") && audited.contains("assert.equal(one(), 2)") && audited.contains("+ ") && audited.contains("assert.equal(one(), 1)"));
        removeTree(d);
    }
    {   // The lines two texts differ in; a long one from where they part.
        CHECK_EQ(changedLines("a\n  b\nc\n", "a\nb\nd\n"), std::string{"- c\n+ d\n"});
        CHECK(changedLines("a\nb", "b\na").empty());
        const std::string head(5000, 'x');
        const std::string change = changedLines(head + "5.", head + "5.5");
        CHECK(change.size() < 300 && change.contains("x5.\n") && change.contains("x5.5\n") && change.starts_with("- ..."));
    }
    {   // A visual finding withdrawn on dispute changed nothing: the page is not driven again, in the round or at delivery.
        const fs::path d = enhanced("1");
        int reviews = 0;
        fake::Engine engine([&](const fake::Request& r, int) -> fake::Reply {
            if (r.all().contains("VISUAL & UX REVIEWER"))
                return ++reviews == 1 ? fake::Reply{"VISUAL_VERDICT: fail\nVISUAL_FINDING | major | drive.png | the button is missing\n"} : fake::Reply{"VISUAL_VERDICT: pass\n"};
            return {"The button is there; nothing to repair."};
        });
        CHECK_EQ(validate(d, engine, "1"), 0);
        CHECK_EQ(reviews, 2);
        CHECK(sub0platform::readFileText(d / "validation-report.md").contains("withdrew its findings"));
        CHECK_EQ(gDrives, 1);
        removeTree(d);
    }
    {   // A journey with a step the drive cannot read is not written, and the next audit is told why.
        const fs::path d = enhanced("1");
        std::string second;
        int audits = 0;
        const std::string unread = R"J({"schema":"project-checks-1","journeys":[{"id":"opens","steps":[{"action":"clickText","text":"One"}],"expect":{"maxErrors":0}},)J"
                                   R"J({"id":"resized","steps":[{"action":"resize","width":300}],"expect":{"maxErrors":0}}]})J";
        fake::Engine engine([&](const fake::Request& r, int) -> fake::Reply {
            if (r.all().contains("VISUAL & UX REVIEWER")) return {"VISUAL_VERDICT: pass\n"};
            if (++audits == 1) return {"=== FILE: project-checks.json ===\n" + unread + "\n=== END FILE ===\n"};
            second = r.all();
            return {"CONVERGED"};
        });
        CHECK_EQ(validate(d, engine, "2"), 0);
        const std::string written = sub0platform::readFileText(d / "product/project-checks.json");
        CHECK(written.contains("\"opens\"") && !written.contains("resized"));
        CHECK(second.contains("journey `resized`, step 1: there is no action `resize`"));
        removeTree(d);
    }
    {   // A journey that types what its field cannot hold is the check judge's alone: no repair of the product is asked for.
        const fs::path d = enhanced("1");
        gDriven = "check opens: FAIL (type: #a did not take \"1,5\" (it holds \"15\"))\n";
        int judged = 0, others = 0;
        fake::Engine engine([&](const fake::Request& r, int) -> fake::Reply {
            if (r.all().contains("VISUAL & UX REVIEWER")) return {"VISUAL_VERDICT: pass\n"};
            if (r.all().contains("CHECK JUDGE")) { ++judged; return {"The check stands."}; }
            if (r.all().contains("REPAIR ENGINEER")) ++others;
            return {"CONVERGED"};
        });
        CHECK_EQ(validate(d, engine, "1"), 1);
        CHECK(judged == 1 && others == 0);
        CHECK(sub0platform::readFileText(d / "validation-report.md").contains("left to the check judge"));
        gDriven.clear();
        removeTree(d);
    }
    {   // A refused repair is not forgotten at the next round: it is told of, and the same refusal again ends that round's repairs at once.
        const fs::path d = enhanced("1");
        gDriven = "check opens: FAIL (the button did nothing)\n";
        std::vector<std::string> repairs;
        fake::Engine engine([&](const fake::Request& r, int) -> fake::Reply {
            if (r.all().contains("VISUAL & UX REVIEWER")) return {"VISUAL_VERDICT: pass\n"};
            if (r.all().contains("CHECK JUDGE")) return {"The check stands."};
            if (!r.all().contains("REPAIR ENGINEER")) return {"CONVERGED"};
            repairs.push_back(r.all());
            return {"=== EDIT: src/one.js ===\n<<<<<<< SEARCH\nno such text\n=======\nother\n>>>>>>> REPLACE\n=== END EDIT ===\n"};
        });
        CHECK_EQ(validate(d, engine, "2", "3"), 1);
        CHECK_EQ(repairs.size(), std::size_t{3});   // twice in the first round, once in the second
        if (repairs.size() == 3) {
            CHECK(!repairs[0].contains("# Edits Refused In Earlier Rounds"));
            CHECK(repairs[2].contains("# Edits Refused In Earlier Rounds") && repairs[2].contains("- not applied: "));
        }
        gDriven.clear();
        removeTree(d);
    }
    {   // A validation killed during any of its calls is run again and makes only the calls it had not been answered, each as it was.
        const fs::path d = enhanced("1"), killed = fs::path(d.string() + "-killed");
        gDriven = "check opens: FAIL (the button did nothing)\n";
        std::vector<std::string> asked;
        bool keep = true;
        const auto run = [&] {
            fake::Engine engine([&](const fake::Request& r, int n) -> fake::Reply {
                if (keep) fs::copy(d, killed / std::to_string(n), fs::copy_options::recursive);   // the disk as a kill here leaves it: n calls answered
                asked.push_back(r.all());
                if (r.all().contains("VISUAL & UX REVIEWER")) return {"VISUAL_VERDICT: pass\n"};
                if (r.all().contains("CHECK JUDGE")) return {"The check stands."};
                if (!r.all().contains("REPAIR ENGINEER")) return {"CONVERGED"};
                return {"=== EDIT: src/one.js ===\n<<<<<<< SEARCH\nno such text\n=======\nother\n>>>>>>> REPLACE\n=== END EDIT ===\n"};
            });
            asked.clear();
            CHECK_EQ(validate(d, engine, "2", "3", ",offmachine=1"), 1);
            return asked;
        };
        fs::create_directories(killed);
        const std::vector<std::string> full = run();
        keep = false;
        CHECK(full.size() > 3);
        for (std::size_t n = 1; n < full.size(); ++n) {
            removeTree(d);
            fs::copy(killed / std::to_string(n), d, fs::copy_options::recursive);
            const auto again = run();
            const std::vector<std::string> missing(full.begin() + static_cast<std::ptrdiff_t>(n), full.end());
            CHECK_EQ(again.size(), missing.size());
            CHECK(again == missing);
        }
        gDriven.clear();
        removeTree(killed);
        removeTree(d);
    }
    {   // Under a price step a turn is composed to the step, not to the window.
        const fs::path d = enhanced("1");
        fake::Engine engine([](const fake::Request& r, int) -> fake::Reply {
            return {r.all().contains("VISUAL & UX REVIEWER") ? "VISUAL_VERDICT: pass\n" : "CONVERGED"};
        });
        CHECK_EQ(validate(d, engine, "1", "1", ",step=30000"), 0);
        CHECK(sub0platform::readFileText(d / "validator/compose.ndjson").contains("\"budget\":" + std::to_string(turnBudget(30000, 0)) + ","));
        removeTree(d);
    }
    {   // A hosted engine that answers 504 is asked by the engine client alone, three times in all: the validator does not multiply that.
        const fs::path d = enhanced("1");
        int audits = 0;
        fake::Engine engine([&](const fake::Request& r, int) -> fake::Reply {
            if (r.all().contains("VISUAL & UX REVIEWER")) return {"VISUAL_VERDICT: pass\n"};
            ++audits;
            return {.content = "upstream timed out", .status = 504};
        });
        CHECK_EQ(validate(d, engine, "1", "1", ",offmachine=1"), 2);
        CHECK_EQ(audits, 3);
        removeTree(d);
    }
    {   // Removing an impossible HTML5 DOM selection assertion (e.g. `selectionStart` on `<input type="number">`) in a validator-authored `sys-*` test is
        // allowed while every test keeps assertions; dropping real assertions or emptying a test is still refused (calc-qwen-2-none).
        const std::string sysTest =
            "import test from 'node:test';\n"
            "import assert from 'node:assert/strict';\n"
            "test('clear focuses input-a', () => {\n"
            "  const el = { id: 'input-a', type: 'number', value: '', selectionStart: null, selectionEnd: null };\n"
            "  assert.equal(el.id, 'input-a');\n"
            "  assert.equal(el.value, '');\n"
            "  assert.equal(el.selectionStart, 0);\n"
            "});\n";
        const std::map<std::string, std::string> files{{"tests/sys-e2e-r1.test.mjs", sysTest}};

        // Direct removal of `selectionStart` assertion while other assertions stay -> accepted.
        const auto dropSelection = applyRepairReply(
            "=== EDIT: tests/sys-e2e-r1.test.mjs ===\n<<<<<<< SEARCH\n  assert.equal(el.value, '');\n  assert.equal(el.selectionStart, 0);\n=======\n  assert.equal(el.value, '');\n>>>>>>> REPLACE\n=== END EDIT ===\n",
            files, {});
        CHECK(dropSelection.changed.size() == 1 && dropSelection.problems.empty());

        // Indirect binding (`start: el.selectionStart` + `assert.equal(state.start, 0)`) -> accepted.
        const std::string indirectTest =
            "import test from 'node:test';\n"
            "import assert from 'node:assert/strict';\n"
            "test('clear focuses input-a', () => {\n"
            "  const state = { activeId: 'input-a', start: el.selectionStart };\n"
            "  assert.equal(state.activeId, 'input-a');\n"
            "  assert.equal(state.start, 0);\n"
            "});\n";
        const auto dropIndirect = applyRepairReply(
            "=== EDIT: tests/sys-e2e-r1.test.mjs ===\n<<<<<<< SEARCH\n  const state = { activeId: 'input-a', start: el.selectionStart };\n  assert.equal(state.activeId, 'input-a');\n  assert.equal(state.start, 0);\n=======\n  const state = { activeId: 'input-a' };\n  assert.equal(state.activeId, 'input-a');\n>>>>>>> REPLACE\n=== END EDIT ===\n",
            {{"tests/sys-e2e-r1.test.mjs", indirectTest}}, {});
        CHECK(dropIndirect.changed.size() == 1 && dropIndirect.problems.empty());

        // Replacing two impossible selection assertions with one valid focus assertion -> accepted.
        const std::string twoSelection =
            "import test from 'node:test';\n"
            "import assert from 'node:assert/strict';\n"
            "test('focus input-a', () => {\n"
            "  assert.equal(el.selectionStart, 0);\n"
            "  assert.equal(el.selectionEnd, 0);\n"
            "});\n";
        const auto replaceTwoWithOne = applyRepairReply(
            "=== EDIT: tests/sys-e2e-r1.test.mjs ===\n<<<<<<< SEARCH\n  assert.equal(el.selectionStart, 0);\n  assert.equal(el.selectionEnd, 0);\n=======\n  assert.equal(document.activeElement, el);\n>>>>>>> REPLACE\n=== END EDIT ===\n",
            {{"tests/sys-e2e-r1.test.mjs", twoSelection}}, {});
        CHECK(replaceTwoWithOne.changed.size() == 1 && replaceTwoWithOne.problems.empty());

        // Anti-cheating: dropping a normal assertion in repair mode is still refused.
        const auto dropNormal = applyRepairReply(
            "=== EDIT: tests/sys-e2e-r1.test.mjs ===\n<<<<<<< SEARCH\n  assert.equal(el.id, 'input-a');\n  assert.equal(el.value, '');\n=======\n  assert.equal(el.id, 'input-a');\n>>>>>>> REPLACE\n=== END EDIT ===\n",
            files, {});
        CHECK(dropNormal.changed.empty() && dropNormal.problems.size() == 1);

        // Anti-cheating: piggybacking a normal assertion drop onto a `selectionStart` drop is refused.
        const auto dropBoth = applyRepairReply(
            "=== EDIT: tests/sys-e2e-r1.test.mjs ===\n<<<<<<< SEARCH\n  assert.equal(el.value, '');\n  assert.equal(el.selectionStart, 0);\n=======\n>>>>>>> REPLACE\n=== END EDIT ===\n",
            files, {});
        CHECK(dropBoth.changed.empty() && dropBoth.problems.size() == 1);

        // Anti-cheating: emptying a test even when its only assertions were `selectionStart`/`selectionEnd` is refused.
        const auto emptySelection = applyRepairReply(
            "=== EDIT: tests/sys-e2e-r1.test.mjs ===\n<<<<<<< SEARCH\n  assert.equal(el.selectionStart, 0);\n  assert.equal(el.selectionEnd, 0);\n=======\n>>>>>>> REPLACE\n=== END EDIT ===\n",
            {{"tests/sys-e2e-r1.test.mjs", twoSelection}}, {});
        CHECK(emptySelection.changed.empty() && emptySelection.problems.size() == 1);
    }
    {   // End-to-end check-judge fix of `calc-qwen-2-none`: removing an impossible `selectionStart` assertion (and an unasked extra assertion) from
        // `tests/sys-e2e-r1.test.mjs` succeeds in `correctChecks` without entering repair, while emptying a test is still refused.
        const fs::path d = enhanced("1");
        const std::string brokenSys =
            "import test from 'node:test';\n"
            "import assert from 'node:assert/strict';\n"
            "import { one } from '../src/one.js';\n"
            "test('focus input-a', () => {\n"
            "  const el = { id: 'input-a', type: 'number', selectionStart: null };\n"
            "  assert.equal(one(), 1);\n"
            "  assert.equal(el.id, 'input-a');\n"
            "  assert.equal(el.selectionStart, 0);\n"
            "});\n";
        recorded::put(d / "validated-product/tests/sys-e2e-r1.test.mjs", brokenSys);
        int repairs = 0, judges = 0;
        fake::Engine engine([&](const fake::Request& r, int) -> fake::Reply {
            if (r.all().contains("VISUAL & UX REVIEWER")) return {"VISUAL_VERDICT: pass\n"};
            if (r.all().contains("REPAIR ENGINEER")) { ++repairs; return {"NONE"}; }
            if (r.all().contains("CHECK JUDGE")) {
                ++judges;
                return {"=== EDIT: tests/sys-e2e-r1.test.mjs ===\n<<<<<<< SEARCH\n  assert.equal(el.id, 'input-a');\n  assert.equal(el.selectionStart, 0);\n=======\n  assert.equal(el.id, 'input-a');\n>>>>>>> REPLACE\n=== END EDIT ===\n"};
            }
            return {"CONVERGED"};
        });
        CHECK_EQ(validate(d, engine, "1"), 0);
        CHECK_EQ(judges, 1);
        CHECK_EQ(repairs, 0);
        const std::string fixedSys = sub0platform::readFileText(d / "product/tests/sys-e2e-r1.test.mjs");
        CHECK(fixedSys.contains("assert.equal(el.id, 'input-a');") && !fixedSys.contains("selectionStart, 0"));
        removeTree(d);
    }
    {   // Even in the check judge, emptying a test in `tests/sys-e2e-r1.test.mjs` is refused.
        const fs::path d = enhanced("2");
        std::string refusedCheck;
        fake::Engine engine([&](const fake::Request& r, int) -> fake::Reply {
            if (r.all().contains("VISUAL & UX REVIEWER")) return {"VISUAL_VERDICT: pass\n"};
            if (r.all().contains("CHECK JUDGE")) {
                if (r.all().contains("# Your Corrections Not Applied Last Round")) refusedCheck = r.all();
                return {"=== FILE: tests/sys-e2e-r1.test.mjs ===\nimport test from 'node:test';\nimport assert from 'node:assert/strict';\ntest('one', () => {});\n=== END FILE ===\n"};
            }
            if (r.all().contains("REPAIR ENGINEER")) return {"NONE"};
            return {"CONVERGED"};
        });
        CHECK_EQ(validate(d, engine, "2", "1"), 1);
        CHECK(refusedCheck.contains("refused, it removes assertions or expectations"));
        CHECK(sub0platform::readFileText(d / "product/tests/sys-e2e-r1.test.mjs").contains("assert.equal(one(), 2)"));
        removeTree(d);
    }
    {   // Renaming + emptying a test while adding a trivial extra test (`now.tests > was.tests`) must still be refused even in `correctChecks`.
        const fs::path d = enhanced("2");
        std::string refusedCheck;
        fake::Engine engine([&](const fake::Request& r, int) -> fake::Reply {
            if (r.all().contains("VISUAL & UX REVIEWER")) return {"VISUAL_VERDICT: pass\n"};
            if (r.all().contains("CHECK JUDGE")) {
                if (r.all().contains("# Your Corrections Not Applied Last Round")) refusedCheck = r.all();
                return {"=== FILE: tests/sys-e2e-r1.test.mjs ===\nimport test from 'node:test';\nimport assert from 'node:assert/strict';\ntest('renamed empty', () => {});\ntest('trivial', () => { assert.ok(true); });\n=== END FILE ===\n"};
            }
            if (r.all().contains("REPAIR ENGINEER")) return {"NONE"};
            return {"CONVERGED"};
        });
        engine.census = false;
        CHECK_EQ(validate(d, engine, "2", "1"), 1);
        CHECK(refusedCheck.contains("refused, it removes assertions or expectations"));
        removeTree(d);
    }
    {   // E4: an unreviewed product (visual review outage OR vision=0 engine) records `visual-review-not-run` on `kValidationDesk`, lists the deficiency in
        // `validation-report.md` and `report.md`, and does NOT fail validation when tests & drive pass.
        {
            const fs::path d = enhanced("1");
            fake::Engine engine([&](const fake::Request& r, int) -> fake::Reply {
                if (r.all().contains("VISUAL & UX REVIEWER")) return {"I could not inspect the screenshots today."};
                return {"CONVERGED"};
            });
            engine.census = false;
            CHECK_EQ(validate(d, engine, "1"), 0);
            const std::string valReport = sub0platform::readFileText(d / "validation-report.md");
            const std::string report = sub0platform::readFileText(d / "report.md");
            CHECK(valReport.contains("## Deficiencies\n- visual-review-not-run: "));
            CHECK(report.contains("## Validation deficiencies") && report.contains("- visual-review-not-run: "));
            {
                const auto desk = FindingDesk::read(d, kValidationDesk);
                CHECK(desk.has_value());
                const Mark mark{MarkKind::harnessFault, "visual-review-not-run"};
                bool found = false;
                if (desk)
                    for (const FindingRecord& rec : desk->all())
                        if (rec.type == "harness" && isOpen(rec) && std::ranges::contains(rec.subjects, mark)) found = true;
                CHECK(found);
            }
            removeTree(d);
        }
        {
            const fs::path d = enhanced("1");
            int visCalls = 0;
            fake::Engine engine([&](const fake::Request& r, int) -> fake::Reply {
                if (r.all().contains("VISUAL & UX REVIEWER")) { ++visCalls; return {"VISUAL_VERDICT: pass\n"}; }
                return {"CONVERGED"};
            });
            engine.census = false;
            CHECK_EQ(validate(d, engine, "1", "1", ",vision=0"), 0);
            CHECK_EQ(visCalls, 0);
            const std::string valReport = sub0platform::readFileText(d / "validation-report.md");
            const std::string report = sub0platform::readFileText(d / "report.md");
            CHECK(valReport.contains("## Deficiencies\n- visual-review-not-run: engine cannot see pictures (vision=0)"));
            CHECK(report.contains("## Validation deficiencies") && report.contains("- visual-review-not-run: engine cannot see pictures (vision=0)"));
            {
                const auto desk = FindingDesk::read(d, kValidationDesk);
                CHECK(desk.has_value());
                const Mark mark{MarkKind::harnessFault, "visual-review-not-run"};
                bool found = false;
                if (desk)
                    for (const FindingRecord& rec : desk->all())
                        if (rec.type == "harness" && isOpen(rec) && std::ranges::contains(rec.subjects, mark) && rec.first().text.contains("vision=0")) found = true;
                CHECK(found);
            }
            // E4 close path: a later validation that runs visual review cleanly closes `visual-review-not-run` and clears `## Validation deficiencies`.
            fake::Engine visionEngine([&](const fake::Request& r, int) -> fake::Reply {
                if (r.all().contains("VISUAL & UX REVIEWER")) { ++visCalls; return {"VISUAL_VERDICT: pass\n"}; }
                return {"CONVERGED"};
            });
            visionEngine.census = false;
            CHECK_EQ(validate(d, visionEngine, "1", "1"), 0);
            CHECK_EQ(visCalls, 1);
            const std::string clearedReport = sub0platform::readFileText(d / "report.md");
            CHECK(!clearedReport.contains("## Validation deficiencies") && !clearedReport.contains("visual-review-not-run"));
            {
                const auto desk = FindingDesk::read(d, kValidationDesk);
                CHECK(desk.has_value());
                const Mark mark{MarkKind::harnessFault, "visual-review-not-run"};
                bool closed = false;
                if (desk)
                    for (const FindingRecord& rec : desk->all())
                        if (rec.type == "harness" && !isOpen(rec) && rec.state == sub0canvas::ItemState::verified && std::ranges::contains(rec.subjects, mark)) closed = true;
                CHECK(closed);
            }
            removeTree(d);
        }
        {   // Under vision=0, repair does not attach images and tells the repair model the engine cannot see pictures.
            const fs::path d = enhanced("1");
            gDriven = "check opens: FAIL (the button did nothing)\n";
            int repImages = -1;
            std::string repPrompt;
            fake::Engine engine([&](const fake::Request& r, int) -> fake::Reply {
                if (r.all().contains("CHECK JUDGE")) return {"NONE"};
                if (r.all().contains("REPAIR ENGINEER")) {
                    repImages = r.images;
                    repPrompt = r.all();
                    return {"NONE"};
                }
                return {"CONVERGED"};
            });
            engine.census = false;
            CHECK_EQ(validate(d, engine, "1", "1", ",vision=0"), 1);
            CHECK_EQ(repImages, 0);
            CHECK(repPrompt.contains("vision=0"));
            gDriven.clear();
            removeTree(d);
        }
    }
    {   // E5: a failed check judge records a `check-judge/r1` `harness` finding on `kValidationDesk`.
        const fs::path d = enhanced("2");
        fake::Engine engine([&](const fake::Request& r, int) -> fake::Reply {
            if (r.all().contains("VISUAL & UX REVIEWER")) return {"VISUAL_VERDICT: pass\n"};
            if (r.all().contains("CHECK JUDGE")) return {.content = "cut off before any judgement", .finish = "length"};
            if (r.all().contains("REPAIR ENGINEER")) return {"NONE"};
            return {"CONVERGED"};
        });
        engine.census = false;
        CHECK_EQ(validate(d, engine, "1", "1"), 1);
        {
            const auto desk = FindingDesk::read(d, kValidationDesk);
            CHECK(desk.has_value());
            const Mark mark{MarkKind::harnessFault, "check-judge/r1"};
            bool found = false;
            if (desk)
                for (const FindingRecord& rec : desk->all())
                    if (rec.type == "harness" && isOpen(rec) && std::ranges::contains(rec.subjects, mark)) found = true;
            CHECK(found);
        }
        removeTree(d);
    }
    {   // Desk migration: zero legacy side stores or `issues/val-*`/`issues/visual-*` items; `system-test` & `journey` findings raised and closed on fix;
        // `artefact::shots` manifest & `artefact::standalone` published in run store with clean `checkRecord`.
        const fs::path d = enhanced("2");
        gStandalone = "<!doctype html><title>One Standalone</title><body>1</body>\n";
        gDriven = "check opens: FAIL (the button did nothing)\n";
        fake::Engine engine([&](const fake::Request& r, int) -> fake::Reply {
            if (r.all().contains("VISUAL & UX REVIEWER")) return {"VISUAL_VERDICT: pass\nVISUAL_FINDING | minor | drive.png | tiny padding\n"};
            if (r.all().contains("CHECK JUDGE")) return {"NONE"};
            if (r.all().contains("REPAIR ENGINEER")) {
                gDriven.clear();
                return {"=== EDIT: tests/sys-e2e-r1.test.mjs ===\n<<<<<<< SEARCH\nassert.equal(one(), 2)\n=======\nassert.equal(one(), 1)\n>>>>>>> REPLACE\n=== END EDIT ===\n"
                        "=== EDIT: src/one.js ===\n<<<<<<< SEARCH\nexport function one() { return 1; }\n=======\nexport function one() { return 1; } // repaired\n>>>>>>> REPLACE\n=== END EDIT ===\n"};
            }
            return {"CONVERGED"};
        });
        engine.census = false;
        CHECK_EQ(validate(d, engine, "1", "2"), 0);
        CHECK(!fs::exists(d / "visual-findings.txt"));
        CHECK(!fs::exists(d / "validator" / "judged-shots"));
        CHECK(!fs::exists(d / "validator" / "judged-checks"));
        CHECK(!fs::exists(d / "validator" / "corrections"));
        CHECK(!fs::exists(d / "validator" / "withdrawn-findings"));
        CHECK(openVisualFindings(d).contains("tiny padding"));
        {
            sub0canvas::Query q;
            q.layers.insert("issues");
            const auto loaded = loadRunStore(d / "store");
            for (const auto* item : loaded.store.items(q)) {
                CHECK(!item->item.key.starts_with("issues/val-"));
                CHECK(!item->item.key.starts_with("issues/visual-"));
            }
        }
        {
            const auto desk = FindingDesk::read(d, kValidationDesk);
            CHECK(desk.has_value());
            bool sawClosedSys = false, sawClosedJourney = false;
            if (desk) {
                for (const FindingRecord& rec : desk->all()) {
                    if (rec.type == "system-test" && !isOpen(rec)) sawClosedSys = true;
                    if (rec.type == "journey" && !isOpen(rec)) sawClosedJourney = true;
                }
            }
            CHECK(sawClosedSys);
            CHECK(sawClosedJourney);
        }
        {
            const RunArtefacts rec = RunArtefacts::load(d);
            CHECK_EQ(rec.text(artefact::standalone, {}), gStandalone);
            const std::string shotsJson = rec.text(artefact::shots, {});
            CHECK(shotsJson.contains("\"file\":\"drive.png\"") && shotsJson.contains("\"bodyId\":\"") && shotsJson.contains("\"bytes\":7"));
            CHECK(checkRecord(d).empty());
        }
        gStandalone.clear();
        gDriven.clear();
        removeTree(d);
    }
    {   // Desk migration (Audit #6): `refusedEdits` survives restart via `kValidationDesk` and clears automatically when referenced check content changes.
        const fs::path d = enhanced("1");
        gDriven = "check opens: FAIL (the button did nothing)\n";
        fake::Engine run1([&](const fake::Request& r, int) -> fake::Reply {
            if (r.all().contains("VISUAL & UX REVIEWER")) return {"VISUAL_VERDICT: pass\n"};
            if (r.all().contains("CHECK JUDGE")) return {"NONE"};
            if (r.all().contains("REPAIR ENGINEER"))
                return {"=== EDIT: src/one.js ===\n<<<<<<< SEARCH\nno such text\n=======\nother\n>>>>>>> REPLACE\n=== END EDIT ===\n"};
            return {"CONVERGED"};
        });
        run1.census = false;
        CHECK_EQ(validate(d, run1, "1", "2"), 1);
        CHECK_EQ(loadRefusedEdits(d).size(), std::size_t{1});

        std::string run2Repair;
        fake::Engine run2([&](const fake::Request& r, int) -> fake::Reply {
            if (r.all().contains("VISUAL & UX REVIEWER")) return {"VISUAL_VERDICT: pass\n"};
            if (r.all().contains("CHECK JUDGE")) return {"NONE"};
            if (r.all().contains("REPAIR ENGINEER")) { run2Repair = r.all(); return {"NONE"}; }
            return {"CONVERGED"};
        });
        run2.census = false;
        CHECK_EQ(validate(d, run2, "1", "1"), 1);
        CHECK(run2Repair.contains("# Edits Refused In Earlier Rounds") && run2Repair.contains("- not applied: "));

        const std::string changedChecks = R"J({"schema":"project-checks-1","journeys":[{"id":"opens","steps":[{"action":"clickText","text":"One!"}],"expect":{"maxErrors":0}}]})J";
        CHECK(sub0platform::writeFile(d / "product/project-checks.json", changedChecks).has_value());
        std::string run3Repair;
        fake::Engine run3([&](const fake::Request& r, int) -> fake::Reply {
            if (r.all().contains("VISUAL & UX REVIEWER")) return {"VISUAL_VERDICT: pass\n"};
            if (r.all().contains("CHECK JUDGE")) return {"NONE"};
            if (r.all().contains("REPAIR ENGINEER")) { run3Repair = r.all(); return {"NONE"}; }
            return {"CONVERGED"};
        });
        run3.census = false;
        CHECK_EQ(validate(d, run3, "1", "1"), 1);
        CHECK(!run3Repair.contains("# Edits Refused In Earlier Rounds"));
        CHECK(loadRefusedEdits(d).empty());
        gDriven.clear();
        removeTree(d);
    }
    {   // Context Stage 7 (`--context ask=all`): `visualReviewer` (with `holdsPass` re-asking on PASS beside unread READ), `testAuditor`, and `checkJudge`
        // can issue `READ` requests, while default `context.ask=current` keeps prompts unchanged.
        {
            const fs::path d = enhanced("2");
            recorded::put(d / "design-brief.md", "Brief detail: SECRET_BRIEF_TOKEN must hold.\n");
            int visCalls = 0, auditCalls = 0, judgeCalls = 0;
            bool visReasked = false, auditSawBrief = false, judgeSawBrief = false;
            fake::Engine engine([&](const fake::Request& r, int) -> fake::Reply {
                const std::string all = r.all();
                if (all.contains("VISUAL & UX REVIEWER")) {
                    ++visCalls;
                    if (visCalls == 1) {
                        CHECK(r.messages.front().second.contains("=== READ:"));
                        return {"=== READ: @drive/drive.txt ===\nVISUAL_VERDICT: pass\n"};
                    }
                    visReasked = r.last().contains("=== @drive/drive.txt:") && r.last().contains("You asked to read more before passing the work") && r.last().contains("standalone.html");
                    return {"VISUAL_VERDICT: pass\n"};
                }
                if (all.contains("TEST AUDITOR")) {
                    ++auditCalls;
                    if (auditCalls == 1) {
                        CHECK(r.messages.front().second.contains("=== READ:"));
                        return {"=== READ: @brief/brief.md ===\n"};
                    }
                    auditSawBrief = r.last().contains("=== @brief/brief.md:") && r.last().contains("SECRET_BRIEF_TOKEN");
                    return {"CONVERGED"};
                }
                if (all.contains("CHECK JUDGE")) {
                    ++judgeCalls;
                    if (judgeCalls == 1) {
                        CHECK(r.messages.front().second.contains("=== READ:"));
                        return {"=== READ: @brief/brief.md ===\n"};
                    }
                    judgeSawBrief = r.last().contains("=== @brief/brief.md:") && r.last().contains("SECRET_BRIEF_TOKEN");
                    return {"=== EDIT: tests/sys-e2e-r1.test.mjs ===\n<<<<<<< SEARCH\nassert.equal(one(), 2)\n=======\nassert.equal(one(), 1)\n>>>>>>> REPLACE\n=== END EDIT ===\n"};
                }
                return {"CONVERGED"};
            });
            engine.census = false;
            CHECK_EQ(validate(d, engine, "1", "1", "", "ask=all"), 0);
            CHECK_EQ(visCalls, 2);
            CHECK_EQ(auditCalls, 2);
            CHECK_EQ(judgeCalls, 2);
            CHECK(visReasked && auditSawBrief && judgeSawBrief);
            removeTree(d);
        }
        {
            const fs::path d = enhanced("2");
            bool anyAskContext = false;
            fake::Engine engine([&](const fake::Request& r, int) -> fake::Reply {
                const std::string& sys = r.messages.front().second;
                if (sys.contains("=== READ:") && (sys.contains("VISUAL & UX REVIEWER") || sys.contains("TEST AUDITOR") || sys.contains("CHECK JUDGE")))
                    anyAskContext = true;
                if (sys.contains("VISUAL & UX REVIEWER")) return {"VISUAL_VERDICT: pass\n"};
                if (sys.contains("CHECK JUDGE"))
                    return {"=== EDIT: tests/sys-e2e-r1.test.mjs ===\n<<<<<<< SEARCH\nassert.equal(one(), 2)\n=======\nassert.equal(one(), 1)\n>>>>>>> REPLACE\n=== END EDIT ===\n"};
                return {"CONVERGED"};
            });
            engine.census = false;
            CHECK_EQ(validate(d, engine, "1", "1"), 0);
            CHECK(!anyAskContext);
            removeTree(d);
        }
        {   // `repair` under `--context ask=all` issues a `READ` and applies the subsequent repair edit cleanly.
            const fs::path d = enhanced("2");
            recorded::put(d / "design-brief.md", "Brief detail: REPAIR_BRIEF_SECRET must hold.\n");
            int repairCalls = 0;
            bool repairSawBrief = false;
            fake::Engine engine([&](const fake::Request& r, int) -> fake::Reply {
                const std::string all = r.all();
                if (all.contains("VISUAL & UX REVIEWER")) return {"VISUAL_VERDICT: pass\n"};
                if (all.contains("CHECK JUDGE")) return {"NONE"};
                if (all.contains("REPAIR ENGINEER")) {
                    ++repairCalls;
                    if (repairCalls == 1) {
                        CHECK(r.messages.front().second.contains("=== READ:"));
                        return {"=== READ: @brief/brief.md ===\n"};
                    }
                    repairSawBrief = r.last().contains("=== @brief/brief.md:") && r.last().contains("REPAIR_BRIEF_SECRET");
                    return {"=== EDIT: tests/sys-e2e-r1.test.mjs ===\n<<<<<<< SEARCH\nassert.equal(one(), 2)\n=======\nassert.equal(one(), 1)\n>>>>>>> REPLACE\n=== END EDIT ===\n"};
                }
                return {"CONVERGED"};
            });
            engine.census = false;
            CHECK_EQ(validate(d, engine, "1", "1", "", "ask=all"), 0);
            CHECK_EQ(repairCalls, 2);
            CHECK(repairSawBrief);
            CHECK(sub0platform::readFileText(d / "product/tests/sys-e2e-r1.test.mjs").contains("assert.equal(one(), 1)"));
            removeTree(d);
        }
    }
    return finish();
}
