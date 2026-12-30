// Validation of an enhanced product and what it writes, over a fake engine and a node runner whose drive is scripted (no browser): the checks of the validated
// version are carried over, so the first round may say nothing is missing; a stale one is corrected by the judge; a journey with a step the drive cannot read
// is not written; and a product that has not changed is not driven again.
#include "fake_engine.hpp"
#include "kit_run.hpp"
#include "recorded.hpp"
#include "sub0platform/file.hpp"
#include "sub0squad/composer.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/runner.hpp"
#include "sub0squad/validator.hpp"

using namespace sub0squad;
namespace fs = std::filesystem;

namespace {

int gDrives = 0;
std::string gDriven;   // what every scripted drive says beyond that the page opened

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

int validate(const fs::path& d, fake::Engine& engine, const char* rounds, const char* attempts = "1", const char* profile = "")
{
    gDrives = 0;
    return runLlmValidator({"--workflow-dir", d.string(), "--request", "a page that says one", "--engine", engine.profile() + ",ctx=65536" + profile,
                            "--validation-rounds", rounds, "--repair-attempts", attempts, "--timeout", "30"});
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
        recorded::put(d / "validator" / "withdrawn-findings", "- VISUAL_FINDING | minor | drive-a.png | faint\nAnswered: it meets the contrast rule\n\n");
        CHECK_EQ(validate(d, engine, "1"), 0);
        CHECK(sent == std::vector<int>({3, 1}) && asked.contains("- drive-a.png: ") && !asked.contains("- drive-b.png: ") && asked.contains("and not attached: drive.png, drive-b.png."));
        CHECK(asked.contains("# Findings Withdrawn On Dispute") && asked.contains("it meets the contrast rule"));
        CHECK(sub0platform::readFileText(d / "visual-findings.txt").contains("a tight margin"));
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
    return finish();
}
