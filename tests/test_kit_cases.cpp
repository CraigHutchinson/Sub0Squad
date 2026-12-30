// The scripted ways a gate ends, on every platform; the planted defect of each platform repaired by the daemon's workflow; and a project with a library
// part, from plan to delivered module. The scenarios, the CLI ladder
// and the README's commands have their own tests (test_scenarios, test_e2e, test_readme). argv[1] is the program.
#include "e2e.hpp"
#include "kit_run.hpp"
#include "recorded.hpp"

#include "sub0squad/run_record.hpp"
#include "sub0squad/fixtures.hpp"
#include "sub0squad/journal.hpp"
#include "sub0squad/runner.hpp"
#include "sub0squad/workflow.hpp"

#include <map>

using namespace e2e;
using namespace sub0squad;
namespace fs = std::filesystem;

namespace {

/// How a gate ended: kitGateCode's answer, or a verdict's outcome or class, in one set of words.
std::string bucket(const std::string& said)
{
    if (said == "0" || said == "pass") return "pass";
    if (said == "3" || said == "near_pass") return "near_pass";
    if (said == "5" || said == "same_failures") return "same_failures";
    if (said == "6" || said == "interface_gap") return "interface_gap";
    if (said == "7" || said == "stuck_near_pass") return "stuck_near_pass";
    if (said == "8" || said == "unaccepted_section") return "unaccepted_section";
    if (said == "1" || said == "test_failure" || said == "compile_error" || said == "format_error" || said == "scope_violation") return "fail";
    return "not judged: " + said;
}

/// Per case or item, how its gates ended, in order.
using Sequences = std::map<std::string, std::vector<std::string>>;

/// How often each way of ending was recorded: "fail=4 pass=18 ...".
std::string tally(const Sequences& runs)
{
    std::map<std::string, int> ended;
    for (const auto& [key, run] : runs)
        for (const auto& said : run) ++ended[said];
    std::string counts;
    for (const auto& [said, n] : ended) counts += (counts.empty() ? "" : " ") + said + "=" + std::to_string(n);
    return counts;
}

/// What the journal of `home` says every item's gates, every integration and every workflow came to.
Sequences journalled(const fs::path& home)
{
    Sequences out;
    const auto replay = Journal::replay(home / "state" / "journal");
    CHECK(replay.has_value());
    if (!replay) return out;
    JobStore jobs;
    WorkflowStore workflows;
    for (const auto& record : replay->records) {
        jobs.apply(record);
        workflows.apply(record);
    }
    const auto after = [](const std::string& text, const std::string& key) {
        const auto at = text.find(key);
        if (at == std::string::npos) return std::string{};
        const auto begin = at + key.size();
        return text.substr(begin, text.find_first_of("\",}", begin) - begin);
    };
    for (const auto& job : jobs.jobs()) {
        if (job.spec.workflow.empty()) continue;
        if (job.spec.role == "gate") {
            CHECK_EQ(job.spec.tool, std::string{"kit-gate"});
            const std::string verdict = job.exitJson.substr(std::min(job.exitJson.size(), job.exitJson.find("\"verdict\":")));
            const std::string outcome = after(verdict, "\"outcome\":\"");
            out[job.spec.workflow + " " + job.spec.item].push_back(bucket(outcome == "pass" ? outcome : after(verdict, "\"class\":\"")));
        } else if (job.spec.item.empty() && job.spec.tool.find("integrate") != std::string::npos) {
            CHECK_EQ(job.spec.tool, std::string{"kit-integrate"});
            out[job.spec.workflow + " (integrate)"].push_back(job.state == JobState::succeeded ? "pass" : "fail");
        }
    }
    for (const auto& wf : workflows.workflows()) out[wf.id + " (workflow)"] = {toString(wf.state)};
    return out;
}

/// The planted defect of each platform, once or twice: the workflow repairs it.
void defects(const std::string& exe)
{
    Squad sq(exe, "kit-defects");
    sq.startDaemon(2);
    const std::vector<std::vector<std::string>> submits = {
        {"project", "submit", "--task", "calculator-web", "--inject", "dev-engine", "--loop-script", sq.productFault("dev-engine", "return Math.pow(b, postfix());")},
        {"project", "submit", "--task", "calculator-py", "--inject", "dev-engine:2", "--inject", "dev-app", "--loop-script", sq.productFault("dev-app", "result = format(evaluate(expr, degrees), \".2f\")")},
        {"project", "submit", "--task", "calculator-cpp", "--inject", "dev-engine", "--loop-script", sq.productFault("dev-engine", "v = v / d;")},
    };
    int n = 0;
    for (const auto& submit : submits) {
        CHECK_EQ(sq.cli(submit, true).exitCode, 0);
        const std::string id = "w-00000" + std::to_string(++n);
        CHECK_EQ(sq.cli({"project", "wait", id, "--timeout", "500"}).exitCode, 0);
    }
    sq.stopDaemon();
    const Sequences out = journalled(sq.home());
    CHECK_EQ(out.size(), std::size_t{18});
    const std::string counts = tally(out), expected = "fail=5 near_pass=6 pass=21 stuck_near_pass=9 succeeded=3";   // the tester is asked once more after the card its tests rest on was rewritten
    CHECK_EQ(counts, expected);
    if (counts != expected)
        for (const auto& [key, run] : out) {
            std::fprintf(stderr, "%s:", key.c_str());
            for (const auto& said : run) std::fprintf(stderr, " %s", said.c_str());
            std::fprintf(stderr, "\n");
        }
}

// ---- scripted cases: the ways of ending the recorded runs above do not reach ------------------------------------------------

struct CasePlatform
{
    const char* task;
    const char* kit;
    const char* engine;        ///< the engine item's file
    const char* syntaxError;   ///< a text of that file that does not compile
    const char* other;         ///< one that compiles and provides none of the names the tests import
    const char* comment;       ///< a line comment's opening
};

const CasePlatform kCasePlatforms[] = {
    {"calculator-py", "py/app@1", "calc/engine.py", "def broken(:\n", "def other(expr, degrees=False):\n    return 0\n", "#"},
    {"calculator-cpp", "cpp/app@1", "src/calc.cpp", "int broken( {\n", "int unrelated() { return 1; }\n", "//"},
    {"calculator-web", "web/app@1", "src/calc.js", "export function calculate( {\n", "export function other() { return 0; }\n", "//"},
};

/// One workflow directory of the kit `kit`: its plan, the kit snapshot, and the attempts the case writes into it.
struct Case
{
    fs::path dir = makeTempDir("kit-case");
    const KitManifest& kit;
    Sequences said;

    Case(const char* kitId, const std::string& planJson) : kit(builtinKit(kitId))
    {
        recorded::put(dir / "plan.json", planJson);
        CHECK(snapshotKits(builtinKits(), dir).has_value());
    }
    Case(const Case&) = delete;
    ~Case() { removeTree(dir); }
    void write(const std::string& file, const std::string& text) const { CHECK(sub0platform::writeFile(dir / file, text).has_value()); }
    void attempt(const std::string& item, int n, const std::map<std::string, std::string>& files) const
    {
        for (const auto& [path, text] : files) write("nodes/" + item + "/pass-" + std::to_string(n) + "/out/" + path, text);
    }
    /// Run the gate; `expected` is what it must say (bucket()'s words).
    void gate(const std::string& item, int n, const std::string& expected, const std::string& what)
    {
        const std::string got = bucket(std::to_string(kitGateCode({"--workflow-dir", dir.string(), "--item", item, "--attempt", std::to_string(n)})));
        said[item].push_back(got);
        if (got != expected) {
            std::fprintf(stderr, "case '%s' (%s): expected %s, the gate said %s\n", what.c_str(), kit.id.str().c_str(), expected.c_str(), got.c_str());
            CHECK(false);
        }
    }
    /// Integrate; it must pass as `passes` says, and a program's delivery captures its screen.
    void integrate(bool passes, const std::string& what)
    {
        const bool ok = runKitIntegrate({"--workflow-dir", dir.string()}) == 0;
        said["(integrate)"].push_back(ok ? "pass" : "fail");
        if (ok != passes) {
            std::fprintf(stderr, "integration '%s' (%s): it %s\n", what.c_str(), kit.id.str().c_str(), ok ? "passed" : "failed");
            CHECK(false);
        }
        if (passes && kit.id.str() != "web/app@1") CHECK(!slurp(dir / "capture.txt").empty());
    }
};

void cases(Sequences& out)
{
    const auto keep = [&](const Case& run, const std::string& name) {
        for (const auto& [key, v] : run.said) out[name + " " + key] = v;
    };
    for (const CasePlatform& platform : kCasePlatforms) {
        const KitFixture* fixture = findFixture(platform.task);
        CHECK(fixture != nullptr);
        if (!fixture) continue;
        const auto plan = Plan::fromJson(fixture->plan);
        CHECK(plan.has_value());
        if (!plan) continue;
        Case pair(platform.kit, fixture->plan);
        const auto stubs = startingFiles(pair.kit, *plan);
        const auto reference = [&](const std::string& item, bool buggy = false) {
            std::map<std::string, std::string> files;
            for (const auto& f : plan->find(item)->files) files[f] = fixture->file(f, buggy && f == fixture->bugTarget(item));
            return files;
        };
        const std::string engine = platform.engine;
        const auto text = [&](const std::string& t) { return std::map<std::string, std::string>{{engine, t}}; };
        const std::string bug = reference("dev-engine", true).at(engine);

        // The tester: a file that tests nothing is refused, then the reference tests are accepted.
        pair.attempt("test-engine", 1, {{plan->find("test-engine")->files.front(), std::string{platform.comment} + " no tests\n"}});
        pair.gate("test-engine", 1, "fail", "a test file with no tests");
        pair.attempt("test-engine", 2, reference("test-engine"));
        pair.gate("test-engine", 2, "pass", "the reference tests");

        pair.attempt("dev-engine", 1, {{engine, platform.syntaxError}, {"stray.txt", "x"}});
        pair.gate("dev-engine", 1, "fail", "a file outside the item's is left out, and the item's own judged");
        pair.attempt("dev-engine", 2, text(""));
        pair.gate("dev-engine", 2, "fail", "an empty file");
        pair.attempt("dev-engine", 3, text(platform.syntaxError));
        pair.gate("dev-engine", 3, "fail", "a file that does not compile");
        pair.attempt("dev-engine", 4, text(platform.other));
        pair.gate("dev-engine", 4, "interface_gap", "none of the names the tests import");
        pair.attempt("dev-engine", 5, text(bug));
        pair.gate("dev-engine", 5, "near_pass", "one defect");
        pair.attempt("dev-engine", 6, text(bug + platform.comment + " again\n"));
        pair.gate("dev-engine", 6, "same_failures", "the same defect in a changed file");
        pair.attempt("dev-engine", 7, text(bug + platform.comment + " again\n"));
        pair.gate("dev-engine", 7, "stuck_near_pass", "the same file again");
        pair.write("nodes/dev-engine/pass-8/fork.json", "{\"failure\":\"sections-missing\",\"error\":\"sections never accepted: evaluate\"}");
        // A stub where the section should be, so most tests fail: the verdict stays `unaccepted_section`, never a near pass or the same failures.
        pair.attempt("dev-engine", 8, text(stubs.contains(engine) ? stubs.at(engine) : std::string{"export function evaluate() { return 0; }\n"}));   // the web kit supplies no stub
        pair.gate("dev-engine", 8, "unaccepted_section", "a section never accepted");
        pair.attempt("dev-engine", 9, reference("dev-engine"));
        pair.gate("dev-engine", 9, "pass", "the reference");

        for (const WorkItem& item : plan->items) {   // the rest of the plan (each platform names its own), in its order
            if (item.id == "test-engine" || item.id == "dev-engine") continue;
            pair.attempt(item.id, 1, reference(item.id));
            pair.gate(item.id, 1, "pass", "the reference");
        }
        // The integrators, their delivery checks included (the web kit has no calculator run).
        pair.integrate(true, "the references");
        if (std::string_view{platform.kit} != "web/app@1") {
            // Tests that pass whatever the program prints, over an app that gets 2^3^2 wrong: only the delivery run can refuse it.
            const auto accepted = [&](const std::string& item, const std::map<std::string, std::string>& files) {
                for (const auto& [path, content] : files) CHECK(sub0squad::amendAccepted(pair.dir, item, path, content, "test").has_value());
            };
            const bool py = std::string_view{platform.kit} == "py/app@1";
            for (const char* item : {"test-engine", "test-app"})
                accepted(item, {{plan->find(item)->files.front(), py ? "import unittest\n\n\nclass Nothing(unittest.TestCase):\n    def test_nothing(self):\n        pass\n"
                                                                     : "#include \"helpers/check.hpp\"\nTEST(nothing) { CHECK(true); }\n"}});
            accepted("dev-app", {{plan->find("dev-app")->files.front(), py ? "print('1')\n" : "#include <cstdio>\nint main() { std::puts(\"1\"); return 0; }\n"}});
            pair.integrate(false, "an app that gets 2^3^2 wrong");
        }
        keep(pair, platform.kit);
    }
    // Rung L0 of the fixture ladder (hello world, its recorded plan): the tester's and the developer's gates.
    {
        const std::string planJson = slurp(fs::path{SUB0SQUAD_SOURCE_DIR} / "tests" / "data" / "ladder" / "l0-hello.plan.json");
        Case pair("cpp/app@1", planJson);
        const std::string head = "#include \"helpers/check.hpp\"\n#include \"hello/hello.hpp\"\n";
        pair.attempt("test-hello", 1, {{"tests/hello.test.cpp", head + "TEST(text) { CHECK_EQ(hello::greeting(), std::string(\"Hello, world!\")); }\n"
                                                                       "TEST(size) { CHECK_EQ(hello::greeting().size(), std::size_t{13}); }\n"
                                                                       "TEST(start) { CHECK(hello::greeting().starts_with(\"Hello\")); }\n"}});
        pair.gate("test-hello", 1, "pass", "L0 tests");
        pair.attempt("dev-hello", 1, {{"src/hello.cpp", "#include \"hello/hello.hpp\"\nnamespace hello { std::string greeting() { return \"Hello\"; } }\n"}});
        pair.gate("dev-hello", 1, "fail", "L0, a wrong greeting");
        pair.attempt("dev-hello", 2, {{"src/hello.cpp", "#include \"hello/hello.hpp\"\nnamespace hello { std::string greeting() { return \"Hello, world!\"; } }\n"}});
        pair.gate("dev-hello", 2, "pass", "L0, the reference");
        keep(pair, "ladder-l0");
    }
}

/// A test-first gate on a module that already exists: a new name the contract promises is stubbed, so the tests run and fail; one it never states is not.
void changedModule()
{
    const std::string plan = R"({"schema":"plan-4","task":"t","kit":"web/app@1","project":"p","reasons":["r"],"scaffold":[],)"
        R"("base":[{"path":"src/sum.js","content":"export function add(a, b) { return a + b; }\n"}],)"
        R"("items":[{"id":"test-sum","title":"t","goal":"g","complexity":1,"card":{"context":"c","contract":"add(a, b) stays; LIMIT is 3.","acceptance":["a"]},)"
        R"("gate":{"tests":["tests/sum.test.mjs"],"minTests":1},"files":["tests/sum.test.mjs"],"deps":[],"rev":1}]})";
    const std::string head = "import test from 'node:test';\nimport assert from 'node:assert/strict';\n";
    Case one("web/app@1", plan);
    one.attempt("test-sum", 1, {{"tests/sum.test.mjs", head + "import {\n  // Kept from before\n  add,\n  /* New limit */ LIMIT,\n} from '../src/sum.js';\ntest('limit', () => assert.equal(LIMIT, add(1, 2)));\n"}});
    one.gate("test-sum", 1, "pass", "a promised name the module does not export yet");
    one.attempt("test-sum", 2, {{"tests/sum.test.mjs", head + "import { add, other } from '../src/sum.js';\ntest('other', () => assert.equal(other, add(1, 2)));\n"}});
    one.gate("test-sum", 2, "interface_gap", "a name the contract never states");
}

/// The library kit from plan to delivered module, with scripted workers only: a web/app@1 project whose counting module is a web/library@1 part of it.
/// The part's items are gated by the library's instruments, a planted defect is repaired, and the delivered project holds the module the page imports.
void library(const std::string& exe)
{
    Squad sq(exe, "kit-library");
    // The commands that say which kits there are.
    const auto list = sq.cli({"kit", "list"});
    CHECK_EQ(list.exitCode, 0);
    CHECK(list.out.find("web/library@1") != std::string::npos && list.out.find("cpp/app@1") != std::string::npos);
    const auto shown = sq.cli({"kit", "show", "web/library@1"});
    CHECK_EQ(shown.exitCode, 0);
    CHECK(shown.out.find("runner: node-test") != std::string::npos && shown.out.find("tests/helpers/net-guard.mjs") != std::string::npos);
    CHECK(sq.cli({"kit", "show", "web/gadget@1"}).exitCode != 0);
    sq.startDaemon(2);
    CHECK_EQ(sq.cli({"project", "submit", "--task", "text-stats-web", "--inject", "dev-stats:1"}, true).exitCode, 0);
    CHECK_EQ(sq.cli({"project", "wait", "w-000001", "--timeout", "300"}).exitCode, 0);
    sq.stopDaemon();
    const Sequences out = journalled(sq.home());
    const auto ran = [&](const char* key) { return out.contains(key) ? out.at(key) : std::vector<std::string>{}; };
    CHECK_EQ(ran("w-000001 test-stats"), (std::vector<std::string>{"pass"}));
    CHECK_EQ(ran("w-000001 dev-stats"), (std::vector<std::string>{"near_pass", "pass"}));   // one failure of a small suite
    CHECK_EQ(ran("w-000001 test-page"), (std::vector<std::string>{"pass"}));
    CHECK_EQ(ran("w-000001 dev-page"), (std::vector<std::string>{"pass"}));
    CHECK_EQ(ran("w-000001 (integrate)"), (std::vector<std::string>{"pass"}));
    CHECK_EQ(ran("w-000001 (workflow)"), (std::vector<std::string>{"succeeded"}));

    const fs::path dir = sq.home() / "state" / "workflows" / "w-000001";
    const auto plan = Plan::fromJson(slurp(dir / "plan.json"));
    CHECK(plan.has_value());
    if (!plan) return;
    CHECK_EQ(plan->kit, std::string{"web/app@1"});
    CHECK_EQ(plan->kitOf(*plan->find("dev-stats")), std::string{"web/library@1"});
    CHECK_EQ(plan->kitOf(*plan->find("dev-page")), std::string{"web/app@1"});
    // The library's part was judged in the library's workspace: its package, no page and no server.
    const fs::path part = dir / "nodes" / "dev-stats" / "pass-1" / "ws";
    CHECK(slurp(part / "package.json").find("web-library") != std::string::npos);
    CHECK(!fs::exists(part / "serve.mjs") && !fs::exists(part / "tests" / "helpers" / "browser.mjs"));
    // Delivered: the module, as its reference is, beside the page that imports it, and the report says every test passed.
    const KitFixture* fixture = findFixture("text-stats-web");
    CHECK(fixture != nullptr);
    if (fixture) CHECK_EQ(slurp(dir / "product" / "src" / "stats.js"), fixture->file("src/stats.js", false));
    CHECK(slurp(dir / "product" / "src" / "page.js").find("from './stats.js'") != std::string::npos);
    CHECK(fs::exists(dir / "product" / "standalone.html") || fs::exists(dir / "product" / "index.html"));
    CHECK(slurp(dir / "report.md").find("8 tests passed over the merged project") != std::string::npos);
    for (const auto& entry : fs::recursive_directory_iterator(dir)) CHECK(entry.path().filename() != "calls.ndjson");   // no model was called
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc < 2) { std::fprintf(stderr, "usage: test_kit_cases <sub0squad>\n"); return 2; }
    registerBuiltinRunners();
    defects(fs::absolute(argv[1]).string());
    library(fs::absolute(argv[1]).string());
    changedModule();
    Sequences said;
    cases(said);
    CHECK_EQ(said.size(), std::size_t{17});
    CHECK_EQ(tally(said), std::string{"fail=15 interface_gap=3 near_pass=3 pass=17 same_failures=3 stuck_near_pass=3 unaccepted_section=3"});
    return finish();
}
