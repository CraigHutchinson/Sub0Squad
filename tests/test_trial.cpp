// A check is on trial until some draft passes it (referee.hpp). The cases are the first gate failures of recorded runs (tests/data/trial: the two cards, the
// tests as judged, the draft and the verdict), driven through the engine with a scripted judge: a fault of the check costs no second pass of the worker, a
// fault of the product does, and a test that comes back unchanged is set aside and never called settled.
#include "workflow_sim.hpp"
#include "fake_engine.hpp"
#include "kit_run.hpp"
#include "recorded.hpp"
#include "sub0squad/enhance.hpp"
#include "sub0squad/referee.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0squad/runner.hpp"
#include "sub0squad/sandbox.hpp"
#include "sub0squad/stance.hpp"
#include "sub0squad/workflow_jobs.hpp"
#include "sub0squad/workflow_status.hpp"
#include "sub0platform/file.hpp"

#include <functional>
#include <optional>
#include <print>

namespace fs = std::filesystem;
using Kind = WorkflowAction::Kind;

namespace {

std::string slurp(const fs::path& file) { return sub0platform::readFileText(file); }

std::string quoted(const std::string& text)
{
    std::string out = "\"";
    for (const char c : text) out += c == '\n' ? std::string{"\\n"} : c == '"' || c == '\\' ? std::string{'\\', c} : std::string{c};
    return out + "\"";
}

std::string replaced(std::string text, const std::string& from, const std::string& to)
{
    CHECK(text.contains(from));
    for (auto at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size())) text.replace(at, from.size(), to);
    return text;
}

/// One recorded first failure as a run at that point: the plan, the accepted tests, and the worker's first pass with its verdict.
struct Case
{
    fs::path from, dir;
    Plan plan;
    std::string tests, dev, file;
    Sim sim = startSim(2, OffMachinePolicy::off, false, builtinProcess("standard"), true);
    LoopProcess process;

    explicit Case(const char* name, LoopProcess with = builtinProcess("standard")) : from(fs::path{SUB0SQUAD_TEST_DATA} / "trial" / name), dir(makeTempDir("trial")), process(std::move(with))
    {
        gScenario = name;
        adoptKits(dir);
        plan = *Plan::fromJson(slurp(from / "plan.json"));
        tests = plan.items[0].id;
        dev = plan.items[1].id;
        file = plan.items[0].files.front();
        recorded::put(dir / "plan.json", plan.toJson());
        CHECK(accept(dir, tests, {{file, slurp(from / "ws" / file)}}, tests).has_value());
        begin();
        for (int job = 0; job < 2; ++job) finish(only(sim.step()), JobState::succeeded);   // the tests, written and accepted
    }
    ~Case() { fs::remove_all(dir); }

    /// The run from its start, on `plan` as it stands.
    void begin()
    {
        sim = Sim{};
        WorkflowSpec spec;
        spec.task = plan.task;
        spec.sandboxDir = dir.string();
        spec.agent = "llm";
        spec.engines = {"e=http://127.0.0.1:9/v1"};
        spec.process = process;
        spec.process.decide.requests = true;
        sim.submit(spec);
        sim.feed("workflowPlanned", wfbody::planned("w-000001", plan));
    }

    /// The one job `acts` start, submitted.
    std::string only(const std::vector<WorkflowAction>& acts)
    {
        const auto ids = sim.run(acts);
        CHECK_EQ(ids.size(), 1u);
        return ids.empty() ? std::string{} : ids[0];
    }
    void finish(const std::string& id, JobState state, const std::string& exit = "") { if (!id.empty()) sim.finishJob(id, state, exit); }
    const JobSpec& spec(const std::string& id) { return sim.job(id)->spec; }
    std::string text() const { return *acceptedText(dir, tests, file); }

    /// Pass `n` of the worker, judged by the tests as they stand, with the recorded failure; what the engine does next. `said`: a concern its job reported.
    std::vector<WorkflowAction> failed(int n, const std::string& agentJob, const std::string& said = "")
    {
        CHECK(spec(agentJob).role == "agent" && spec(agentJob).item == dev && spec(agentJob).attempt == n);
        finish(agentJob, JobState::succeeded, said.empty() ? "" : R"({"result":{"concerns":[{"kind":"wrong","text":)" + quoted(said) + "}]}}");
        return refused(n, only(sim.step()));
    }
    /// The gate `gate` of pass `n` of the worker, ended with the recorded failure of the tests as they stand.
    std::vector<WorkflowAction> refused(int n, const std::string& gate)
    {
        CHECK(spec(gate).role == "gate" && spec(gate).item == dev && spec(gate).attempt == n);
        const fs::path pass = dir / "nodes" / dev / ("pass-" + std::to_string(n));
        CHECK(sub0platform::writeFile(pass / "ws" / file, text()).has_value());
        for (const auto& draft : plan.items[1].files)
            if (fs::exists(from / "out" / draft)) CHECK(sub0platform::writeFile(pass / "out" / draft, slurp(from / "out" / draft)).has_value());
        recorded::put(pass / "verdict.json", slurp(from / "verdict.json"));
        recorded::put(pass / "gate.txt", slurp(from / "gate.txt"));
        finish(gate, JobState::failed, gateExit);
        return sim.step();
    }
    std::string gateExit = "{\"code\":3}";
    std::vector<WorkflowAction> firstFailure() { return failed(1, only(sim.step())); }

    /// The judge's job, run with `replies` as the model's; its exit code.
    int judge(const std::vector<fake::Reply>& replies, std::string* prompt = nullptr, const std::string& item = {})
    {
        fake::Engine engine(replies);
        const int rc = runLlmArchitect({"--mode", "referee", "--workflow-dir", dir.string(), "--item", item.empty() ? dev : item, "--attempt", "1", "--engine", engine.profile(65536), "--timeout", "30"});
        if (prompt && engine.requestCount() > 0) *prompt = engine.requests()[0].all();
        return rc;
    }
    /// The failing tests of the first pass as their file declares them.
    std::vector<TestBlock> failing() const
    {
        std::vector<TestBlock> out;
        for (const auto& [at, name] : failingTestsIn(slurp(from / "verdict.json"))) out.push_back(*testNamed(slurp(from / "ws" / at), name));
        return out;
    }
};

struct Ruled { std::string ruling, quote, test, draft = {}; };
/// `amends` go with each ruling `card line`.
std::string reply(const std::vector<Ruled>& rulings, const std::vector<std::string>& amends = {})
{
    std::string edits, out = "{\"rulings\":[";
    for (const std::string& edit : amends) edits += (edits.empty() ? "" : ",") + quoted(edit);
    for (std::size_t n = 0; n < rulings.size(); ++n)
        out += (n ? "," : "") + std::string{"{\"case\":"} + std::to_string(n + 1) + ",\"ruling\":" + quoted(rulings[n].ruling) + ",\"quote\":" + quoted(rulings[n].quote) + ",\"why\":\"because\"" +
               (rulings[n].test.empty() ? "" : ",\"test\":" + quoted(rulings[n].test)) + (rulings[n].draft.empty() ? "" : ",\"draft\":" + quoted(rulings[n].draft)) + (rulings[n].ruling == "card line" ? ",\"amend\":[" + edits + "]" : "") + "}";
    return out + "]}";
}

int started(const std::vector<WorkflowAction>& acts, std::string_view role)
{
    return static_cast<int>(std::ranges::count_if(acts, [&](const WorkflowAction& a) { return a.kind == Kind::startJob && a.job.role == role; }));
}
int ofKind(const std::vector<WorkflowAction>& acts, Kind kind) { return static_cast<int>(std::ranges::count(acts, kind, &WorkflowAction::kind)); }

/// A fault of the check: judged before anything else is tried, put right, and the same draft judged again with no second pass and no charge.
void checkFault(const char* name, const std::vector<Ruled>& rulings, const std::vector<std::string>& amends, const std::vector<std::string>& cardsSay)
{
    Case c{name};
    const auto acts = c.firstFailure();
    CHECK(acts.size() == 1 && started(acts, "referee") == 1 && acts[0].job.attempt == 1);
    const std::string judging = c.only(acts);
    CHECK(c.sim.step().empty());   // nothing else is started while it rules
    std::string prompt;
    CHECK_EQ(c.judge({{reply(rulings, amends)}}, &prompt), 0);
    for (const TestBlock& test : c.failing()) CHECK(prompt.contains(test.text));
    for (const WorkItem& item : c.plan.items) CHECK(prompt.contains(item.card.contract));
    CHECK(prompt.contains("# The kit") && prompt.contains(c.plan.task) && prompt.contains("# The draft: " + c.plan.items[1].files.front()));
    c.finish(judging, JobState::succeeded);
    const auto applied = c.sim.step();
    CHECK(ofKind(applied, Kind::amendTests) == 1 && ofKind(applied, Kind::reviseContract) == (amends.empty() ? 0 : 1));
    CHECK(started(applied, "gate") == 1 && started(applied, "agent") == 0 && ofKind(applied, Kind::recordDecision) == 0);
    const std::string again = c.only(applied);
    CHECK_EQ(c.spec(again).attempt, 1);
    for (const Ruled& ruled : rulings) CHECK(c.text().contains(ruled.test));
    CHECK_EQ(testsIn(c.text()).size(), testsIn(slurp(c.from / "ws" / c.file)).size());   // none was dropped
    const Plan& now = *c.sim.wfs.find("w-000001")->plan;
    for (const std::string& words : cardsSay)
        CHECK(std::ranges::all_of(now.items, [&](const WorkItem& i) { return std::ranges::contains(i.card.examples, words) || std::ranges::contains(i.card.acceptance, words) || &i != &now.items[0]; }));
    c.finish(again, JobState::succeeded);
    (void)c.sim.step();
    const auto items = itemStatuses(*c.sim.wfs.find("w-000001"), c.sim.jobs);
    CHECK_EQ(items[1].status, std::string{"accepted"});
    CHECK_EQ(items[1].attempts, 1);
    CHECK(c.sim.wfs.find("w-000001")->decisions.empty());
}

}  // namespace

int main()
{
    registerBuiltinRunners();
    {   // what a test is: found however its file declares it, the same when only its title, comments or layout change, another when a helper it uses does
        const std::string source = "import { test } from 'node:test';\nconst LIMIT = 5;\nfunction run(name, fn) {\n  test(name, async () => {\n    await fn(LIMIT);\n  });\n}\n\n"
                                   "// covers: R1\nrun('one', async (n) => {\n  assert.equal(n, 5);   // five\n});\n\ntest('two', () => { assert.ok(1); });\n"
                                   "for (const c of cases) {\n  test(`case ${c.name} holds`, () => {\n    assert.ok(c.ok);\n  });\n}\n"
                                   "test(\n  'three',\n  () => {\n    assert.ok(`\n)`);\n  },\n);\ndescribe('group', () => {\n  it('four', () => {\n    assert.ok(4);\n  });\n});\n";
        std::vector<std::string> titles;
        for (const TestBlock& test : testsIn(source)) titles.push_back(test.title);
        CHECK(titles == (std::vector<std::string>{"one", "two", "case ${c.name} holds", "three", "four"}));
        const auto one = testNamed(source, "one"), loop = testNamed(source, "case empty holds"), three = testNamed(source, "three");
        CHECK(one && one->from == 10 && one->to == 12 && one->helpers.contains("const LIMIT") && one->helpers.contains("function run") && one->skippable);
        CHECK(loop && !loop->skippable && !testNamed(source, "case empty fails"));
        CHECK(three && three->to - three->from == 6);
        const auto idIn = [](const std::string& text, std::string_view name) { return testNamed(text, name)->id; };
        CHECK_EQ(idIn(replaced(replaced(source, "'one'", "'uno'"), "   // five", ""), "uno"), one->id);
        CHECK(idIn(replaced(source, "LIMIT = 5", "LIMIT = 6"), "one") != one->id);
        CHECK_EQ(idIn(replaced(source, "LIMIT = 5", "LIMIT = 6"), "two"), idIn(source, "two"));
        CHECK(skipTest(source, "one").contains("\ntest.skip('one'") && testNamed(skipTest(source, "one"), "one")->skipped);
        CHECK(skipTest(source, "four").contains("  it.skip('four'") && skipTest(source, "case empty holds") == source && skipTest(source, "absent") == source);
        CHECK_EQ(testsIn(*correctTest(source, "three", {"test('three', () => {\n  assert.ok(3);\n});\n", {}})).size(), 5u);
        const auto python = testsIn("class T(unittest.TestCase):\n    def test_a(self):\n        self.assertEqual(1, 1)\n\n    def test_b(self):\n        pass\n");
        CHECK(python.size() == 2 && python[0].to == 3 && !python[0].skippable && python[0].named("T.test_a"));
        const auto cpp = testsIn("TEST(adds) { CHECK_EQ(1, 1); }\nTEST(takes)\n{\n    CHECK_EQ(1, 1);\n}\n");
        CHECK(cpp.size() == 2 && cpp[1].title == "takes" && cpp[1].to == 5);
    }
    {   // what a test runs with: the hooks of the file and of each group around it, what they and it use, and nothing of another group
        const std::string source = "import { test, describe, before, after } from 'node:test';\nimport { open } from './open.mjs';\nconst HTML = `<p>\n</p>`;\nlet page;\nbefore(async () => {\n  page = await open(HTML);\n});\n\n"
                                   "test('plain', () => { assert.ok(page); });\n\ndescribe('one', () => {\n  let hud;\n  const make = () => ({ hud });\n  beforeEach(() => { hud = 1; });\n\n  test('inner', () => {\n    assert.ok(make());\n  });\n});\n\n"
                                   "describe('two', () => {\n  after(() => { closeTwo(); });\n  test('other', () => {\n    assert.ok(2);\n  });\n});\n";
        const auto plain = *testNamed(source, "plain"), inner = *testNamed(source, "inner"), other = *testNamed(source, "other");
        CHECK(plain.helpers.contains("before(async") && plain.helpers.contains("let page;") && plain.helpers.contains("const HTML") && plain.imports.contains("open.mjs") && !plain.helpers.contains("beforeEach") && !plain.helpers.contains("closeTwo"));
        CHECK(inner.helpers.contains("before(async") && inner.helpers.contains("beforeEach") && inner.helpers.contains("const make") && inner.helpers.contains("let hud;") && !inner.helpers.contains("closeTwo"));
        CHECK(other.helpers.contains("closeTwo") && !other.helpers.contains("beforeEach"));
        const std::string changed = replaced(source, "hud = 1", "hud = 2");   // a changed hook is a changed test, to those it runs around
        CHECK(testNamed(changed, "inner")->id != inner.id && testNamed(changed, "other")->id == other.id && testNamed(changed, "plain")->id == plain.id);
        const std::string python = "import pytest\n\ndef make():\n    return 1\n\n@pytest.fixture(autouse=True)\ndef clean():\n    yield\n\nclass A(Base):\n    def setUp(self):\n        self.x = make()\n\n    def test_a(self):\n        self.assertEqual(self.x, 1)\n\n"
                                   "class B(Base):\n    def setUp(self):\n        self.y = 2\n\n    def test_b(self):\n        self.assertEqual(self.y, 2)\n";
        const auto a = *testNamed(python, "test_a");
        CHECK(a.helpers.contains("self.x = make()") && a.helpers.contains("def make()") && a.helpers.contains("autouse=True") && !a.helpers.contains("self.y"));
        const auto fixture = testsIn("struct Desk { int n = 1; };\nclass Room\n{\n};\nTEST_F(Room, holds)\n{\n    CHECK_EQ(1, 1);\n}\n");
        CHECK(fixture.size() == 1 && fixture[0].helpers.contains("class Room"));

        // A corrected test goes back with its setup, by name: the same again changes nothing, and what has no one place is refused.
        const auto corrected = [&](const std::string& given, std::string_view name) -> std::expected<std::string, std::string> {
            const auto correction = correctionIn(given, source, *testNamed(source, name));
            if (!correction) return std::unexpected(correction.error());
            const auto once = correctTest(source, name, *correction);
            if (once) CHECK(correctTest(*once, name, *correction) == once);
            return once;
        };
        const std::string body = "test('inner', () => {\n  assert.equal(make().hud, 3);\n});\n";
        auto made = corrected(body, "inner");
        CHECK(made && made->contains("  test('inner', () => {\n    assert.equal(make().hud, 3);\n  });\n"));   // at the place it had
        made = corrected("import { test } from 'node:test';\nimport { open, close } from './open.mjs';\nlet hud, spare;\nbeforeEach(() => { hud = 3; });\nafter(() => close(spare));\n" + body, "inner");
        CHECK(made && made->contains("import { close } from './open.mjs';\n") && made->contains("  beforeEach(() => { hud = 3; });\n") && !made->contains("hud = 1") && made->contains("let spare;\n") && made->contains("  after(() => close(spare));\n"));
        CHECK(made && testsIn(*made).size() == 3u && testNamed(*made, "other")->id == other.id && testNamed(*made, "plain")->id == plain.id);
        made = corrected("describe('one', () => {\n  const make = () => ({ hud: 3 });\n  test('inner', () => {\n    assert.equal(make().hud, 3);\n  }\n});\n", "inner");
        CHECK(made && made->contains("  const make = () => ({ hud: 3 });\n") && !made->contains("({ hud });"));
        CHECK(!corrected(body + "test('more', () => { assert.ok(1); });\n", "inner") && !corrected("start();\n" + body, "inner") && !corrected("no test", "inner"));
        CHECK(!corrected("const open = 1;\nbefore(() => { open; });\n" + body, "inner"));                     // the file imports that name
        made = corrected("test('plain', () => {\n  assert.ok(page.x);\n}\n", "plain");                          // one line needs no closing line of its own
        CHECK(made.has_value());
        const auto cut = correctionIn("test('inner', () => {\n  assert.equal(make().hud, 3);\n}\n", source, inner);
        CHECK(cut && cut->test.ends_with("\n});\n"));                                                          // cut short of its closing line

        // What a changed helper may do to the other tests: nothing, unless they are on trial too or the process allows it, and never empty a check.
        const std::string shared = "import assert from 'node:assert';\nfunction same(a, b) {\n  assert.equal(a, b);\n}\ntest('first', () => {\n  same(1, 2);\n});\ntest('second', () => {\n  same(2, 2);\n});\n";
        const auto caseOf = [&](std::string_view name) { TrialCase one; one.failure = {std::string{name}, "tests/a.test.mjs", 0, {}, {}, "1 !== 2"}; one.test = *testNamed(shared, name); one.source = shared; return one; };
        const auto ruledWith = [&](const std::string& helper, const std::vector<TrialCase>& cases, const char* setup) {
            const auto rulings = rulingsFromReply(reply({{"test", "1 !== 2", helper + "test('first', () => {\n  same(1, 1);\n});\n"}}), cases, "1 !== 2", "", *TrialPolicy::fromArg(setup));
            return !rulings ? rulings.error() : (*rulings)[0] ? std::string{} : (*rulings)[0].error().why;
        };
        const std::string strict = "function same(a, b) {\n  assert.strictEqual(a, b);\n}\n", empty = "function same(a, b) {}\n", fresh = "function alike(a, b) {\n  assert.ok(a == b);\n}\n";
        CHECK(ruledWith(strict, {caseOf("first")}, "").contains("\"second\" runs with, which is not on trial"));
        CHECK_EQ(ruledWith(strict, {caseOf("first"), caseOf("second")}, ""), std::string{});
        CHECK_EQ(ruledWith(strict, {caseOf("first")}, "setup=shared"), std::string{});
        CHECK(ruledWith(empty, {caseOf("first")}, "setup=shared").contains("checks less"));
        CHECK_EQ(ruledWith(fresh, {caseOf("first")}, ""), std::string{});                                        // a new name touches nobody (and is left out: nothing uses it)
        // two rulings of one judgement that give the same helper otherwise do not go together
        const auto giving = [&](const std::string& name, const std::string& body, const std::string& helper) {
            TestRuling r;
            r.file = "f";
            r.name = name;
            r.ruling = "test";
            r.test = "test('" + name + "', () => {\n  " + body + "\n});\n";
            r.setup = {helper};
            return r;
        };
        Judgement two;
        two.rulings = {giving("first", "same(1, 1);", strict), giving("second", "same(3, 3);", replaced(strict, "strictEqual", "deepEqual"))};
        CHECK(!two.amended("f", shared) && two.amended("f", shared).error().contains("\"first\""));
        CHECK(judgementFromJson(toJson(two)) == two);
    }
    {   // the saved replies of emberwake-qwen-max-polish-3: refused whole, twice each, for the setup they came with; and its rulings that showed nothing of the draft
        const fs::path from = fs::path{SUB0SQUAD_TEST_DATA} / "trial" / "emberwake";
        const auto casesOf = [&](const std::string& source, auto&& failed) {
            std::vector<TrialCase> out;
            for (const TestBlock& test : testsIn(source))
                if (failed(test.title)) { TrialCase one; one.failure = {test.title, "tests/x.test.mjs", 0, {}, {}, {}}; one.test = test; one.source = source; out.push_back(std::move(one)); }
            return out;
        };
        const std::string misuse = "S0Q-MISUSE: withPage(options, fn) requires a callback function; use openPage(options) in before/after hooks";
        const std::string glancing = "glancing angles (wallProximity.nearest large relative to capsule radius) produce slideVelocity close to ship.velocity";
        for (const std::string name : {"ship", "collision"}) {
            const std::string source = slurp(from / (name + ".test.mjs"));
            const auto cases = casesOf(source, [&](const std::string& title) { return name == "ship" || title.contains("glancing"); });
            const auto rulings = rulingsFromReply(slurp(from / (name + ".reply.json")), cases, misuse + "\n" + glancing, "");
            CHECK(rulings && !rulings->empty());
            if (!rulings) continue;
            Judgement judged;
            for (const auto& ruling : *rulings) {
                CHECK_EQ(ruling ? std::string{} : ruling.error().why, std::string{});
                if (ruling) judged.rulings.push_back(*ruling);
            }
            const auto amended = judged.amended("tests/x.test.mjs", source);
            CHECK(amended && testsIn(*amended).size() == testsIn(source).size());
            if (!amended) continue;
            if (name == "ship") CHECK(amended->contains("page = await openPage({") && !amended->contains("page = await withPage({") && amended->contains("import { openPage } from './helpers/browser.mjs';"));
            else CHECK(amended->contains("nearest: 14") && judged.rulings[0].setup.empty());   // it came with the file's own imports: nothing of the file changes but the test
        }
        const std::string draft = "function restartMission() {\n  gameState.score = 0;\n  gameState.enemies = [];\n}\n";
        for (const int pass : {5, 6, 9}) {
            const auto recorded = judgementFromJson(slurp(from / ("index-" + std::to_string(pass) + ".json")));
            CHECK(recorded && !recorded->rulings.empty());
            if (!recorded) continue;
            std::string card;
            std::vector<TrialCase> cases;
            std::vector<Ruled> asTheyStood, shown;
            for (const TestRuling& r : recorded->rulings) {
                TrialCase one;
                one.failure = {r.name, r.file, 0, {}, {}, {}};
                cases.push_back(std::move(one));
                card += r.quote + "\n";
                asTheyStood.push_back({r.ruling, r.quote, ""});
                shown.push_back({r.ruling, r.quote, "", "gameState.score = 0;"});
            }
            const auto refused = rulingsFromReply(reply(asTheyStood), cases, card, draft), held = rulingsFromReply(reply(shown), cases, card, draft);
            CHECK(refused && std::ranges::all_of(*refused, [](const auto& r) { return !r && r.error().undecided && r.error().undecided->ruling == kUndecided; }));
            CHECK(held && std::ranges::all_of(*held, [](const auto& r) { return r && r->ruling == "product" && r->draft == "gameState.score = 0;"; }));
            CHECK(rulingsFromReply(reply(asTheyStood), cases, card, "")->front().has_value());   // against stubs there is no line to show
        }
    }
    {   // a set-aside test is known by its title, its number in the report or its lines, whichever a concern gives
        const SetAside gap{"tests/app-shell.test.mjs", "the copy runs no module", "id", 19, 460, 480, "why"};
        CHECK(gap.meantBy("the copy runs no module fails", false) && gap.meantBy("it cannot pass (tests/app-shell.test.mjs, test 19)", false) && gap.meantBy("test #19 cannot pass", true));
        CHECK(gap.meantBy("app-shell.test.mjs:464 reads the focus", false) && gap.meantBy("line 464 reads the focus", true));
        CHECK(!gap.meantBy("test 19 cannot pass", false) && !gap.meantBy("test 190 cannot pass", true) && !gap.meantBy("latest 19", true) && !gap.meantBy("app-shell.test.mjs:12", true));
        CHECK(setAsideIn(setAsideJson({gap})) == std::vector<SetAside>{gap});
    }
    // The check faults: a browser that never gives the state a card line names, a text no one can type, a file the harness builds later, a sign the card itself states.
    {
        const auto fix = [](const Case& c, std::size_t n, const std::string& from, const std::string& to) { return replaced(c.failing()[n].text, from, to); };
        {
            const Case c{"17-dev-app-main"};
            checkFault("17-dev-app-main", {{"card line", "#first-hint holds \"not a number\"", fix(c, 0, "too large to show", "not a number")}},
                       {"'1e400' in first: first-hint 'too large to show', first-field prompt kept | '1e400' in first: first-hint 'not a number', first-field prompt kept"},
                       {"'1e400' in first: first-hint 'not a number', first-field prompt kept"});
        }
        {
            const Case c{"17-dev-app-fields"};
            const std::string line = "second field holds 1e400 (value parses to Infinity) and an input event fires = second-hint text 'too large to show', second aria-invalid 'true', second aria-describedby 'second-hint'";
            const std::string held = "second field holds 1e400 (the browser reports bad input) and an input event fires = second-hint text 'not a number', second aria-invalid 'true', second aria-describedby 'second-hint'";
            checkFault("17-dev-app-fields", {{"card line", line, fix(c, 0, "too large to show", "not a number")}, {"card line", line, fix(c, 1, "too large to show", "not a number")}},
                       {line + " | " + held}, {held});
        }
        {
            const Case c{"18-dev-app-controller"};
            checkFault("18-dev-app-controller", {{"test", "no one can type that text into it", fix(c, 0, "'1,5'", "'1e'")}}, {}, {});
        }
        {
            const Case c{"18-dev-app-page"};
            checkFault("18-dev-app-page", {{"test", "nothing matches #a; the page has no field", fix(c, 0, "{ path: 'standalone.html' }", "{ path: 'index.html' }")}}, {}, {});
        }
        {
            const Case c{"20-dev-app-arithmetic"};
            checkFault("20-dev-app-arithmetic", {{"test", "{ok: true, value: -0, text: '-0 × 5 = 0'}", fix(c, 0, "assert.equal(r.value, 0)", "assert.equal(r.value, -0)")}}, {}, {});
        }
        {
            const Case c{"20-dev-app-shell"};
            checkFault("20-dev-app-shell", {{"card line", "openPage({ url }) of the harness-built standalone.html shows the prompt and an empty result, and runs no module",
                                             fix(c, 0, "assert.notEqual(state.focusedId, 'first', 'the controls module ran and focused the first field');", "assert.equal(state.focusedId, 'first');")}},
                       {"openPage({ url }) of the harness-built standalone.html shows the prompt and an empty result, and runs no module | openPage({ url }) of the harness-built standalone.html shows the prompt and an empty result"},
                       {"openPage({ url }) of the harness-built standalone.html shows the prompt and an empty result"});
        }
    }
    {   // a real fault of the product: the worker is sent back, told what the judge found, and its tests stay as they are
        Case c{"20-dev-app-controls"};
        const std::string judging = c.only(c.firstFailure());
        const std::string quote = c.plan.items[1].card.contract.substr(0, 60);
        CHECK_EQ(c.judge({{reply({4, Ruled{"product", quote, "", "function isValidEntry(text)"}})}}), 0);
        c.finish(judging, JobState::succeeded);
        const auto next = c.sim.step();
        CHECK(started(next, "agent") == 1 && ofKind(next, Kind::amendTests) == 0 && ofKind(next, Kind::setAside) == 0);
        const auto decided = std::ranges::find(next, Kind::recordDecision, &WorkflowAction::kind);
        CHECK(decided != next.end() && decided->decisionAction == "retry" && decided->note.contains("holds the code at fault: because") && decided->note.contains("in your draft at \"function isValidEntry(text)\""));
        CHECK_EQ(c.text(), slurp(c.from / "ws" / c.file));
        // the same failure again is not put to another judge
        const auto after = c.failed(2, c.only(next));
        CHECK(started(after, "referee") == 0);
    }
    {   // a ruling that quotes nothing, drops the check, or takes the request's words off a card is refused and asked for again
        Case c{"20-dev-app-shell"};
        (void)c.only(c.firstFailure());
        const std::string test = c.failing()[0].text, held = "runs no module";
        const std::string mended = replaced(test, "'first', 'the controls module ran and focused the first field'", "'second'");
        CHECK_EQ(c.judge({{reply({{"test", "words that stand nowhere", mended}})}}), 3);
        CHECK_EQ(c.judge({{reply({{"test", held, test}})}}), 3);                                                  // the test as it was
        CHECK_EQ(c.judge({{reply({{"test", held, "test('the standalone copy', () => {});\n"}})}}), 3);            // checks nothing
        CHECK_EQ(c.judge({{reply({{"test", held, replaced(test, "test(", "test.skip(")}})}}), 3);
        CHECK_EQ(c.judge({{reply({{"test", held, mended + "test('another', () => { assert.ok(1); });\n"}})}}), 3);
        CHECK_EQ(c.judge({{reply({{"test", held, replaced(mended, "} finally {", "")}})}}), 3);                    // cannot be read
        CHECK_EQ(c.judge({{reply({{"card line", held, mended}})}}), 3);                                           // no edit of the card
        CHECK_EQ(c.judge({{reply({{"card line", held, mended}}, {c.plan.task.substr(0, 40) + " | something else"})}}), 3);
        CHECK(!fs::exists(c.dir / "nodes" / c.dev / "pass-1" / "referee.json"));
        const std::string step = "'first', 'the controls module ran and focused the first field'";   // the test's own words: they show what is wrong with it, and with nothing else
        CHECK_EQ(c.judge({{reply({{"product", step, "", "outline: 3px solid var(--focus)"}})}}), 3);
        CHECK_EQ(c.judge({{"no json"}, {reply({{"test", step, mended}})}}), 0);
    }
    {   // a ruling that holds stands whatever is wrong with another, and only the other is asked for again (calc-haiku-full-23: four were lost for one)
        const std::string line = "second field holds 1e400 (value parses to Infinity) and an input event fires = second-hint text 'too large to show', second aria-invalid 'true', second aria-describedby 'second-hint'";
        const std::vector<std::string> edit{line + " | " + replaced(line, "too large to show", "not a number")};
        const auto ruled = [](const Case& c) { return judgementFromJson(slurp(c.dir / "nodes" / c.dev / "pass-1" / "referee.json")); };
        {   // refused twice for the same thing: what holds is recorded, and what does not is left unruled
            Case c{"17-dev-app-fields"};
            const std::string judging = c.only(c.firstFailure());
            const std::string half = reply({{"card line", line, c.failing()[0].text}, {"test", line, c.failing()[1].text}}, edit);
            CHECK_EQ(c.judge({{half}, {half}}), 0);
            const auto held = ruled(c);
            CHECK(held && held->rulings.size() == 1 && held->rulings[0].name == c.failing()[0].title && held->amends() == edit);
            CHECK(held && held->rulings[0].test.empty());   // a card line's test, given as it was, holds as it is
            c.finish(judging, JobState::succeeded);
            const auto applied = c.sim.step();
            CHECK(ofKind(applied, Kind::reviseContract) == 1 && ofKind(applied, Kind::amendTests) == 0 && started(applied, "gate") == 1);
        }
        {   // the second reply rules on the refused case alone
            Case c{"17-dev-app-fields"};
            (void)c.only(c.firstFailure());
            const std::string first = reply({{"card line", line, ""}, {"product", "words that stand nowhere", ""}}, edit);
            CHECK_EQ(c.judge({{first}, {R"({"rulings":[{"case":2,"ruling":"product","quote":)" + quoted(line) + R"(,"why":"because","draft":"function updateField(name) {"}]})"}}), 0);
            const auto held = ruled(c);
            CHECK(held && held->rulings.size() == 2 && held->rulings[0].ruling == "card line" && held->rulings[1].ruling == "product");
        }
        {   // a card line whose edit cannot be made is refused alone
            Case c{"17-dev-app-fields"};
            (void)c.only(c.firstFailure());
            const std::string bad = reply({{"product", line, "", "updateField(name)"}, {"card line", line, ""}}, {"no card says this | nor this"});
            CHECK_EQ(c.judge({{bad}, {bad}}), 0);
            const auto held = ruled(c);
            CHECK(held && held->rulings.size() == 1 && held->rulings[0].ruling == "product" && held->amends().empty());
        }
    }
    {   // what the page loads is before the judge, and can be quoted (calc-haiku-full-23: a module that takes the focus as it loads was read as the page's fault)
        Case c{"20-dev-app-shell"};
        const fs::path ws = c.dir / "nodes" / c.dev / "pass-1" / "ws";
        (void)c.only(c.firstFailure());
        const std::string page = c.plan.items[1].files.front(), other = "src/loaded-first.js", deep = "src/loaded-second.js", idle = "src/not-loaded.js";
        Plan plan = c.plan;
        plan.scaffold.push_back({other, "stub"});
        plan.scaffold.push_back({deep, "stub"});
        plan.scaffold.push_back({idle, "stub"});
        recorded::put(c.dir / "plan.json", plan.toJson());
        CHECK(sub0platform::writeFile(ws / page, "<script type=\"module\" src=\"./" + other + "\"></script>").has_value());
        CHECK(sub0platform::writeFile(ws / other, "import { focusFirst } from './loaded-second.js';\nfocusFirst();\n").has_value());
        CHECK(sub0platform::writeFile(ws / deep, "export const focusFirst = () => document.querySelector('#first').focus();\n" + std::string(200000, '/')).has_value());
        CHECK(sub0platform::writeFile(ws / idle, "export const idle = 1;\n").has_value());
        std::string prompt;
        CHECK_EQ(c.judge({{reply({{"product", "document.querySelector('#first').focus()", "", "<script type=\"module\""}})}}, &prompt), 0);
        CHECK(prompt.contains("loaded with it: " + other) && prompt.contains("loaded with it: " + deep) && !prompt.contains(idle));
        CHECK(prompt.size() < 150000);   // in its room, however long a module is
    }
    {   // the kit's helper that a test uses is before its judge whole, and can be quoted: what it does not do is in its code (calc-haiku-full-26, `createDom()`)
        Case c{"17-dev-app-main"};
        (void)c.only(c.firstFailure());
        const fs::path helper = c.dir / "nodes" / c.dev / "pass-1" / "ws" / "tests/helpers/browser.mjs";
        CHECK(sub0platform::writeFile(helper, "export function openPage() { return { document: fakeDocument() }; }   // no global is set\n").has_value());
        std::string prompt;
        CHECK_EQ(c.judge({{reply({{"product", "return { document: fakeDocument() };", ""}})}}, &prompt), 0);
        CHECK(prompt.contains("which the tests use: tests/helpers/browser.mjs") && prompt.contains("no global is set"));
    }
    {   // tests sent back whose failing test comes back as it was: set aside, reported, never settled, and no enhancement opens it again (calc-haiku-full-20)
        Case c{"20-dev-app-shell"};
        const std::string concern = "The check cannot pass (" + c.file + ", test 19).";
        const std::string judging = c.only(c.firstFailure());
        c.finish(judging, JobState::failed);   // nobody ruled on it
        auto acts = c.failed(2, c.only(c.sim.step()), concern);
        CHECK_EQ(started(acts, "referee"), 1);   // still on trial
        c.finish(c.only(acts), JobState::failed);
        acts = c.sim.step();
        (void)c.sim.run(acts);
        const std::string back = c.only(c.sim.step());   // sent back: the tests are written again, renamed and no more
        CHECK(c.spec(back).role == "agent" && c.spec(back).item == c.tests);
        CHECK(accept(c.dir, c.tests, {{c.file, replaced(c.text(), "// ", "//  ")}}, c.tests).has_value());
        c.finish(back, JobState::succeeded);
        c.finish(c.only(c.sim.step()), JobState::succeeded);
        const auto open = [&] {   // the matter the developer raised
            const auto desk = FindingDesk::read(c.dir, kWorkDesk);
            return desk && std::ranges::any_of(desk->all(), [&](const FindingRecord& r) { return isOpen(r) && std::ranges::any_of(r.marks, [&](const Mark& m) { return m.kind == MarkKind::test && m.value.starts_with(c.file); }); });
        };
        acts = c.sim.step();
        CHECK(open());   // written again and accepted: that says nothing of the check
        acts = c.failed(3, c.only(acts));
        CHECK(ofKind(acts, Kind::setAside) == 1 && started(acts, "gate") == 1 && started(acts, "agent") == 0 && started(acts, "referee") == 0);
        const std::string again = c.only(acts);
        CHECK_EQ(c.spec(again).attempt, 3);
        CHECK(testNamed(c.text(), c.failing()[0].title)->skipped);
        c.finish(again, JobState::succeeded);
        (void)c.sim.run(c.sim.step());
        CHECK(open());
        const auto gaps = openGaps(c.dir, c.plan, c.dev);
        CHECK(gaps.size() == 1 && gaps[0].number == 19 && gaps[0].why.contains("as it was"));
        recorded::put(c.dir / "nodes" / c.dev / "accepted.json", "{\"attempt\":3,\"gate\":\"kit\",\"tests\":18}");
        const auto items = workflowStatusJson(c.sim.wfs, c.sim.jobs, "w-000001", "test");
        CHECK(items.contains("\"gapCount\":1") && items.contains(c.failing()[0].title));
        CHECK(recordConcerns(c.dir, c.dev, 2, c.dev, 0, {{"wrong", concern}}));
        const auto registered = registeredFindings(c.dir);
        CHECK(registered.size() == 1 && registered[0].recordOnly == "the harness set that test aside as a known gap");
    }
    {   // ... but one a judge held the cards to ask for, and its author stands by, stays: the failure is the product's, and the ladder goes on
        Case c{"20-dev-app-shell"};
        (void)c.only(c.firstFailure());
        const auto trial = [&] { return trialOf(c.dir, c.plan, c.plan.items[1], 2, {.mayAsk = false, .returned = {c.failing()[0].id}, .aside = {}}); };
        for (const char* record : {"verdict.json", "gate.txt"}) recorded::put(c.dir / "nodes" / c.dev / "pass-2" / record, slurp(c.from / record));
        CHECK_EQ(trial().aside.size(), 1u);
        CHECK_EQ(c.judge({{reply({{"product", "runs no module", "", "outline: 3px solid var(--focus)"}})}}), 0);
        CHECK(trial().aside.empty() && trial().unjudged.empty());
    }
    {   // ... and one held against the product with no line of the draft to show for it, twice, is undecided: nobody is told the code is at fault, no other judge is asked, and it goes when its author stands by it
        Case c{"20-dev-app-shell"};
        const std::string judging = c.only(c.firstFailure());
        const std::string bare = reply({{"product", "runs no module", "", "focus"}});   // one bare word shows no place
        CHECK_EQ(c.judge({{bare}, {bare}}), 0);
        const auto held = judgementFromJson(slurp(c.dir / "nodes" / c.dev / "pass-1" / "referee.json"));
        CHECK(held && held->rulings.size() == 1 && held->rulings[0].ruling == kUndecided && held->rulings[0].draft.empty());
        c.finish(judging, JobState::succeeded);
        const auto next = c.sim.step();
        CHECK(started(next, "agent") == 1 && started(next, "referee") == 0 && std::ranges::none_of(next, [](const WorkflowAction& a) { return a.note.contains("at fault"); }));
        for (const char* record : {"verdict.json", "gate.txt"}) recorded::put(c.dir / "nodes" / c.dev / "pass-2" / record, slurp(c.from / record));
        TestsStanding stoodBy;
        stoodBy.returned.insert(held->rulings[0].id);
        CHECK_EQ(trialOf(c.dir, c.plan, c.plan.items[1], 2, stoodBy).aside.size(), 1u);
    }
    {   // what the judge may change of a test file is the process's to say
        LoopProcess process = builtinProcess("standard");
        CHECK(process.set("trial.setup", "shared").has_value());
        for (const bool shared : {true, false}) {
            Case c{"20-dev-app-shell", shared ? process : builtinProcess("standard")};
            const auto& argv = c.spec(c.only(c.firstFailure())).argv;
            const auto at = std::ranges::find(argv, std::string{"--trial"});
            CHECK(shared ? at != argv.end() && *std::next(at) == "setup=shared" : at == argv.end());
        }
    }
    // A test that asks what nobody can do (calc-haiku-full-21: it never came before a judge, and the second one ended the run).
    const auto impossible = [](Case& c) {
        c.gateExit = R"({"code":1,"result":{"verdict":{"outcome":"fail","class":"outside_reach","outside":)" + toJson(OutsideReach{{c.file}, {c.tests}, {}, false, "1 of 18 tests failed", true}) + "}}}";
    };
    const auto skipped = [](const Case& c) { return testNamed(c.text(), c.failing()[0].title)->skipped; };
    for (const bool blamed : {true, false}) {   // tried like any check; whatever is ruled of it, or nothing at all, it is not the product's, and no pass is charged
        Case c{"18-dev-app-controller"};
        impossible(c);
        auto acts = c.firstFailure();
        CHECK(acts.size() == 1 && started(acts, "referee") == 1);
        const std::string judging = c.only(acts);
        if (blamed) CHECK_EQ(c.judge({{reply({{"product", c.plan.items[1].card.contract.substr(0, 60), "", "function setPressed(doc, opKey)"}})}}), 0);
        c.finish(judging, blamed ? JobState::succeeded : JobState::failed);
        acts = c.sim.step();
        CHECK(ofKind(acts, Kind::setAside) == 1 && started(acts, "gate") == 1 && started(acts, "agent") == 0 && ofKind(acts, Kind::recordDecision) == 0);
        c.finish(c.only(acts), JobState::succeeded);
        CHECK(skipped(c));
        (void)c.sim.step();
        const auto gaps = openGaps(c.dir, c.plan, c.dev);
        CHECK(gaps.size() == 1 && gaps[0].why == "it asks what nobody can do");
        CHECK_EQ(itemStatuses(*c.sim.wfs.find("w-000001"), c.sim.jobs)[1].attempts, 1);
    }
    {   // the judge's own correction that still asks it is set aside too, and is not put to another
        Case c{"18-dev-app-controller"};
        impossible(c);
        const std::string judging = c.only(c.firstFailure());
        CHECK_EQ(c.judge({{reply({{"test", "no one can type that text into it", replaced(c.failing()[0].text, "'1,5'", "'2,5'")}})}}), 0);
        c.finish(judging, JobState::succeeded);
        const std::string again = c.only(c.sim.step());
        CHECK(c.text().contains("'2,5'"));
        const auto acts = c.refused(1, again);
        CHECK(ofKind(acts, Kind::setAside) == 1 && started(acts, "gate") == 1 && started(acts, "referee") == 0 && started(acts, "agent") == 0);
    }
    {   // with no judge to ask it goes at once, but never as the only cover of what the request asks: then it is its author's to change
        Case c{"18-dev-app-controller"};
        (void)c.only(c.firstFailure());
        const auto trial = [&](bool noJudge) { return trialOf(c.dir, c.plan, c.plan.items[1], 1, {}, noJudge); };
        CHECK(trial(false).aside.empty() && trial(false).unjudged.size() == 1);
        CHECK(trial(true).aside.size() == 1 && trial(true).unjudged.empty());
        const std::string test = c.failing()[0].text;
        CHECK(accept(c.dir, c.tests, {{c.file, replaced(c.text(), test, "// covers: R9\n" + test)}}, c.tests).has_value());
        CHECK(trial(true).aside.empty());
    }
    {   // a tester's own test that asks it goes before the same judge, who corrects the pass's draft; one that comes back is set aside, its author having been told
        Case c{"18-dev-app-controller"};
        const WorkItem& tests = c.plan.items[0];
        c.begin();
        c.finish(c.only(c.sim.step()), JobState::succeeded);
        const std::string gate = c.only(c.sim.step()), recordedTests = slurp(c.from / "ws" / c.file);
        const auto record = [&](int pass) {
            const fs::path at = c.dir / "nodes" / c.tests / ("pass-" + std::to_string(pass));
            for (const char* tree : {"out", "ws"}) CHECK(sub0platform::writeFile(at / tree / c.file, recordedTests).has_value());
            for (const char* name : {"verdict.json", "gate.txt"}) recorded::put(at / name, slurp(c.from / name));
        };
        record(1);
        CHECK(trialOf(c.dir, c.plan, tests, 1, {}, true).aside.empty());
        c.finish(gate, JobState::failed, "{\"code\":1}");
        const auto acts = c.sim.step();
        CHECK(started(acts, "referee") == 1 && acts[0].job.item == c.tests);
        const std::string judging = c.only(acts);
        std::string prompt;
        CHECK_EQ(c.judge({{reply({{"test", "no one can type that text into it", replaced(c.failing()[0].text, "'1,5'", "'1e'")}})}}, &prompt, c.tests), 0);
        CHECK(prompt.contains(c.plan.items[1].card.contract) && prompt.contains("the tests ran against stubs") && !prompt.contains("# The draft: "));
        c.finish(judging, JobState::succeeded);
        const auto applied = c.sim.step();
        CHECK(ofKind(applied, Kind::amendTests) == 1 && started(applied, "gate") == 1 && started(applied, "agent") == 0);
        (void)c.only(applied);
        CHECK(slurp(c.dir / "nodes" / c.tests / "pass-1" / "out" / c.file).contains("'1e'") && c.text() == recordedTests);
        record(2);
        const Trial back = trialOf(c.dir, c.plan, tests, 2);
        CHECK(back.aside.size() == 1 && back.unjudged.empty());
        if (!back.aside.empty()) (void)applySetAside(c.dir, c.tests, c.tests, 2, setAsideJson({back.aside[0].second}));
        CHECK(testNamed(slurp(c.dir / "nodes" / c.tests / "pass-2" / "out" / c.file), c.failing()[0].title)->skipped);
        // an ordinary failure of its own test is the author's work, not a trial
        recorded::put(c.dir / "nodes" / c.tests / "pass-3" / "verdict.json", replaced(slurp(c.from / "verdict.json"), "S0Q-MISUSE", "Error"));
        CHECK(trialOf(c.dir, c.plan, tests, 3, {}).unjudged.empty());
    }
    // The author and the reviewer both say that the card and the passing tests exclude each other (calc-haiku-full-22: the worker was sent back for it, handed
    // over the same bytes, and the node ended `converged`): the judge settles it, on the pass as it is.
    struct Contradiction : Case
    {
        Contradiction() : Case("22-dev-app-page-wiring", [] { LoopProcess p = builtinProcess("iterative"); CHECK(p.set("acceptance.statements", "off").has_value()); return p; }())
        {
            CHECK(ofKind(sim.step(), Kind::recordDecision) == 1);
            (void)sim.run(sim.step());   // the tests are accepted
        }
        fs::path pass() const { return dir / "nodes" / dev / "pass-1"; }
        void judged(const std::string& gate)
        {
            CHECK(sub0platform::writeFile(pass() / "ws" / file, text()).has_value());
            finish(gate, JobState::succeeded);
        }
        /// The first pass, passed and reviewed as recorded, with or without its author's concern; what the engine does next.
        std::vector<WorkflowAction> reviewed(bool objected = true)
        {
            finish(only(sim.step()), JobState::succeeded);
            const std::string draft = plan.items[1].files.front();
            CHECK(sub0platform::writeFile(pass() / "out" / draft, slurp(from / "out" / draft)).has_value());
            for (const char* name : {"verdict.json", "gate.txt"}) recorded::put(pass() / name, slurp(from / name));
            if (objected) recorded::put(pass() / "concerns.md", slurp(from / "concerns.md"));
            judged(only(sim.step()));
            const std::string review = only(sim.step());
            CHECK_EQ(spec(review).role, std::string{"review"});
            recorded::put(pass() / "review.json", slurp(from / "review.json"));
            finish(review, JobState::succeeded, R"({"code":0,"result":{"review":{"verdict":"accept","independence":"other-engine","now":0,"findings":2}}})");
            return sim.step();
        }
        Trial trial() const { return trialOf(dir, plan, plan.items[1], 1, {}); }
        const std::string& decided() const { return sim.wfs.find("w-000001")->decisions.back().json; }
        const std::vector<WorkItem>& cards() const { return sim.wfs.find("w-000001")->plan->items; }
    };
    const std::string cardSays = "tag: 'result', kind: 'ok'", testsHold = "tag: '', kind: 'ok'", quote = "first 3, second 4, click plus = result text '3 + 4 = 7' with plus pressed";
    {   // the card line is at fault: the cards are put right, the tests stand, and the draft is accepted at its first pass with nothing left to settle
        Contradiction c;
        const auto acts = c.reviewed();
        CHECK(acts.size() == 1 && started(acts, "referee") == 1 && acts[0].job.attempt == 1);
        const Trial trial = c.trial();
        CHECK_EQ(trial.contradiction.size(), 2u);
        CHECK(!trial.unjudged.empty() && std::ranges::all_of(trial.unjudged, [](const TrialCase& one) { return one.passes && (one.test.text.contains("tagOf(s)") || one.test.text.contains("state.tag")); }));
        const std::string judging = c.only(acts);
        CHECK(c.sim.step().empty());
        std::vector<Ruled> rulings(trial.unjudged.size(), Ruled{"product", quote, ""});
        rulings.front().ruling = "card line";
        std::string prompt;
        CHECK_EQ(c.judge({{reply(std::vector<Ruled>(rulings.size(), rulings.front()))}}), 3);   // no edit of the card
        CHECK_EQ(c.judge({{reply(rulings, {cardSays + " | " + testsHold})}}, &prompt), 0);
        CHECK(prompt.contains("both say that the card and these tests exclude each other") && prompt.contains("# What its reviewer said") && prompt.contains("the parent must settle the contract or the tests"));
        const std::string before = c.text();
        c.finish(judging, JobState::succeeded);
        const auto applied = c.sim.step();
        CHECK(ofKind(applied, Kind::reviseContract) == 1 && ofKind(applied, Kind::amendTests) == 0 && started(applied, "gate") == 1 && started(applied, "agent") == 0);
        c.judged(c.only(applied));
        CHECK_EQ(c.text(), before);
        for (const WorkItem& item : c.cards()) CHECK(item.card.contract.contains(testsHold) && !item.card.contract.contains(cardSays));
        (void)c.sim.run(c.sim.step());
        CHECK(c.decided().contains("\"outcome\":\"accepted\"") && c.decided().contains("\"ruled\":[{\"id\":\"f1\""));
        CHECK_EQ(itemStatuses(*c.sim.wfs.find("w-000001"), c.sim.jobs)[1].attempts, 1);
        CHECK(accept(c.dir, c.dev, {{c.plan.items[1].files.front(), "x"}}, c.dev).has_value());
        recorded::put(c.dir / "nodes" / c.dev / "accepted.json", "{\"attempt\":1,\"gate\":\"kit\",\"tests\":20}");
        const auto registered = registeredFindings(c.dir);   // and no enhancement takes it up again
        CHECK_EQ(std::ranges::count(registered, std::string{"a judge settled it between the card and the tests"}, &RegisteredFinding::recordOnly), 2);
    }
    {   // a test is at fault: it is corrected and the same draft judged by it; what fails then is the worker's, and no second trial
        Contradiction c;
        const std::string judging = c.only(c.reviewed());
        std::vector<Ruled> rulings;
        for (const TrialCase& one : c.trial().unjudged)
            rulings.push_back(rulings.empty() ? Ruled{"test", cardSays, replaced(one.test.text, "assert.equal(tagOf(s), '');", "assert.equal(tagOf(s), 'result');")} : Ruled{"product", cardSays, ""});
        CHECK_EQ(c.judge({{reply(rulings)}}), 0);
        c.finish(judging, JobState::succeeded);
        const auto applied = c.sim.step();
        CHECK(ofKind(applied, Kind::amendTests) == 1 && ofKind(applied, Kind::reviseContract) == 0 && started(applied, "gate") == 1);
        const std::string again = c.only(applied);
        CHECK(c.text().contains("assert.equal(tagOf(s), 'result');"));
        c.finish(again, JobState::failed, "{\"code\":1}");
        const auto next = c.sim.step();
        CHECK(started(next, "agent") == 1 && started(next, "referee") == 0);
    }
    for (const bool objected : {true, false}) {   // nobody rules on it, or the reviewer alone says so: the parent is asked, never the worker, and a refusal is on record
        Contradiction c;
        auto acts = c.reviewed(objected);
        CHECK_EQ(started(acts, "referee"), objected ? 1 : 0);
        if (objected) { c.finish(c.only(acts), JobState::failed); acts = c.sim.step(); }
        CHECK(started(acts, "agent") == 0 && ofKind(acts, Kind::raiseRequest) == 1 && ofKind(acts, Kind::recordDecision) == 1);
        (void)c.sim.run(acts);
        const std::string parent = c.only(c.sim.step());
        CHECK_EQ(c.spec(parent).role, std::string{"revise"});
        c.finish(parent, JobState::failed);
        (void)c.sim.run(c.sim.step());
        (void)c.sim.run(c.sim.step());
        CHECK(c.decided().contains("contract-request-declined:") && !c.decided().contains("converged"));
        CHECK_EQ(itemStatuses(*c.sim.wfs.find("w-000001"), c.sim.jobs)[1].attempts, 1);
    }
    {   // so does a test that fails over the parts of a divided item: judged before a part is sent back for it
        Case c{"18-dev-app-controller"};
        WorkItem part = c.plan.items[1];
        part.id = c.dev + ".1";
        c.plan.items[1].files.clear();
        c.plan.items[1].deps.push_back(part.id);
        c.plan.items.push_back(part);
        recorded::put(c.dir / "plan.json", c.plan.toJson());
        const std::string code = part.files.front(), written = slurp(c.from / "out" / code);
        CHECK(accept(c.dir, part.id, {{code, written}}, part.id).has_value());
        c.begin();
        for (int job = 0; job < 4; ++job) c.finish(c.only(c.sim.step()), JobState::succeeded);   // the tests, then the part
        const auto acts = c.refused(1, c.only(c.sim.step()));
        CHECK(acts.size() == 1 && started(acts, "referee") == 1 && acts[0].job.item == c.dev);
        const std::string judging = c.only(acts);
        std::string prompt;
        CHECK_EQ(c.judge({{reply({{"test", "no one can type that text into it", replaced(c.failing()[0].text, "'1,5'", "'1e'")}})}}, &prompt), 0);
        CHECK(prompt.contains("# The draft: " + code) && prompt.contains(written.substr(0, 80)));
        c.finish(judging, JobState::succeeded);
        const auto applied = c.sim.step();
        CHECK(ofKind(applied, Kind::amendTests) == 1 && started(applied, "gate") == 1 && ofKind(applied, Kind::sendDown) == 0);
        c.finish(c.only(applied), JobState::succeeded);
        CHECK(c.text().contains("'1e'") && c.sim.wfs.find("w-000001")->decisions.empty());
    }
    return finish();
}
