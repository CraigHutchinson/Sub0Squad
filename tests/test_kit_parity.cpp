// The safety net of the kit core (docs/architecture/kit-core.md sections 13 step 5 and 14): every scripted scenario that runs a gate (those of
// test_scenarios, test_e2e's and test_readme's, and the planted defects of each platform) is run twice, with the project harnesses and under `kitCore`, and
// each item's gates must end the same way, run by run. A pass, a near pass, the same failures, an interface gap, a stuck near pass and an unaccepted section
// are told apart by both paths and compared as such; the harness gates have one exit code for every other failure, so those compare as "fail".
// argv[1] is the program, argv[2] the README.
#include "e2e.hpp"
#include "kit_run.hpp"
#include "ladder_fixture.hpp"
#include "readme_commands.hpp"

#include "sub0squad/harness.hpp"
#include "sub0squad/harness_registry.hpp"
#include "sub0squad/journal.hpp"
#include "sub0squad/scenario.hpp"
#include "sub0squad/workflow.hpp"

#include <map>

using namespace e2e;
using namespace sub0squad;
namespace fs = std::filesystem;

namespace {

/// How a gate ended, in words both paths share: `said` is a harness gate's exit code, or "pass" or a verdict's class.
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

/// Per scenario or item, how its gates ended, in order.
using Sequences = std::map<std::string, std::vector<std::string>>;

void compare(const char* what, const Sequences& harness, const Sequences& kit)
{
    const auto joined = [](const std::vector<std::string>& v) {
        std::string s;
        for (const auto& x : v) s += (s.empty() ? "" : ", ") + x;
        return s;
    };
    std::size_t gates = 0;
    std::map<std::string, int> ended;   // how often each way of ending was compared, so the log says what the comparison covered
    for (const auto& [key, run] : harness) {
        gates += run.size();
        for (const auto& said : run) ++ended[said];
        const auto it = kit.find(key);
        if (it != kit.end() && it->second == run) continue;
        std::fprintf(stderr, "%s: %s differs: the harness gates said [%s], the kit core [%s]\n", what, key.c_str(), joined(run).c_str(),
                     it == kit.end() ? "nothing" : joined(it->second).c_str());
        CHECK(false);
    }
    CHECK_EQ(harness.size(), kit.size());
    CHECK(!harness.empty());
    std::string counts;
    for (const auto& [said, n] : ended) counts += " " + said + "=" + std::to_string(n);
    std::fprintf(stderr, "%s: %zu sequence(s), %zu entries compared:%s\n", what, harness.size(), gates, counts.c_str());
}

Sequences scenarios(const std::string& exe, bool kitCore)
{
    std::vector<std::string> record;
    sub0platform::unsetEnvironment("SUB0SQUAD_SCENARIO_ACTIVE");   // this program runs the self-test twice itself: neither is nested in the other
    for (const auto& problem : scenarioSelfTest({}, exe, {kitCore, &record})) {
        std::fprintf(stderr, "%s: %s\n", kitCore ? "kit core" : "harness gates", problem.c_str());
        CHECK(false);
    }
    Sequences out;
    for (const auto& line : record) {   // "platform/element item attempt said"
        const auto last = line.rfind(' ');
        out[line.substr(0, last)].push_back(bucket(line.substr(last + 1)));
    }
    return out;
}

/// What the journal of `home` says every item's gates, every integration and every workflow came to; checks that the path asked for is the one that ran.
void addSequences(Sequences& out, const std::string& label, const fs::path& home, bool kitCore)
{
    const auto replay = Journal::replay(home / "state" / "journal");
    CHECK(replay.has_value());
    if (!replay) return;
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
        const std::string wf = label + " " + job.spec.workflow;
        if (job.spec.role == "gate") {
            CHECK_EQ(job.spec.tool == "kit-gate", kitCore);
            std::string said = after(job.exitJson, "\"code\":");
            if (kitCore) {
                const std::string verdict = job.exitJson.substr(std::min(job.exitJson.size(), job.exitJson.find("\"verdict\":")));
                const std::string outcome = after(verdict, "\"outcome\":\"");
                said = outcome == "pass" ? outcome : after(verdict, "\"class\":\"");
            }
            out[wf + " " + job.spec.item].push_back(bucket(said));
        } else if (job.spec.item.empty() && job.spec.tool.find("integrate") != std::string::npos) {
            CHECK_EQ(job.spec.tool == "kit-integrate", kitCore);
            out[wf + " (integrate)"].push_back(job.state == JobState::succeeded ? "pass" : "fail");
        }
    }
    for (const auto& wf : workflows.workflows()) out[label + " " + wf.id + " (workflow)"] = {toString(wf.state)};
}

std::vector<std::string> with(std::vector<std::string> args, bool kitCore)
{
    if (kitCore) args.push_back("--kit-core");
    return args;
}

/// The planted defect of each platform, once or twice: the workflow repairs it.
Sequences defects(const std::string& exe, bool kitCore)
{
    Squad sq(exe, "parity-defects");
    sq.startDaemon(2);
    const std::vector<std::vector<std::string>> submits = {
        {"project", "submit", "--task", "calculator-web", "--inject", "dev-engine"},
        {"project", "submit", "--task", "calculator-py", "--inject", "dev-engine:2", "--inject", "dev-app"},
        {"project", "submit", "--task", "calculator-cpp", "--inject", "dev-engine"},
    };
    int n = 0;
    for (const auto& submit : submits) {
        CHECK_EQ(sq.cli(with(submit, kitCore), true).exitCode, 0);
        const std::string id = "w-00000" + std::to_string(++n);
        CHECK_EQ(sq.cli({"project", "wait", id, "--timeout", "500"}).exitCode, 0);
    }
    sq.stopDaemon();
    Sequences out;
    addSequences(out, "defects", sq.home(), kitCore);
    return out;
}

/// test_e2e's "cli-ladder": a provider fault, a failover to a second engine, then the gates.
Sequences ladder([[maybe_unused]] const std::string& exe, [[maybe_unused]] bool kitCore)
{
    Sequences out;
#ifndef _WIN32
    Squad sq(exe, "parity-ladder");
    const LadderFixture fixture = writeLadderFixture(sq);
    std::ofstream(sq.home() / "release-adapter") << "release\n";
    const auto profile = fixture.adapter.string() + ",kind=cli-adapter";
    sq.startDaemon(1, {"--frontier", "off"});
    CHECK_EQ(sq.cli(with({"project", "submit", "--task", "calculator-py", "--agent", "llm", "--max-local", "1", "--engine", "empty=" + profile,
                          "--engine", "ready=" + profile, "--ladder", fixture.ladder.string()},
                         kitCore), true).exitCode, 0);
    CHECK_EQ(sq.cli({"project", "wait", "w-000001", "--timeout", "90"}).exitCode, 0);
    sq.stopDaemon();
    addSequences(out, "ladder", sq.home(), kitCore);
#endif
    return out;
}

/// test_readme's commands, `do` with the path asked for.
Sequences readme(const std::string& exe, const std::string& text, bool kitCore)
{
    Squad sq(exe, "parity-readme");
    sub0platform::setEnvironment("SUB0SQUAD_PORTAL_PORT", "0");   // as test_readme: never a real portal's port
    const auto commands = firstUseCommands(text, exe);
    CHECK(commands.size() >= 11);
    for (const auto& command : commands) {
        std::vector<std::string> args(command.begin() + 1, command.end());
        const Result r = sq.cli(with(args, kitCore && args.front() == "do"), true);
        if (r.exitCode != 0) std::fprintf(stderr, "README command failed: %s\n%s\n", args.front().c_str(), r.out.c_str());
        CHECK_EQ(r.exitCode, 0);
    }
    (void)sq.cli({"down"});
    CHECK(sq.cli({"ping"}).exitCode != 0);
    Sequences out;
    addSequences(out, "readme", sq.home(), kitCore);
    return out;
}

// ---- scripted cases: the ways of ending the recorded runs above do not reach ------------------------------------------------

struct CasePlatform
{
    const char* blueprint;
    const char* harness;
    const char* engine;        ///< the engine item's file
    const char* syntaxError;   ///< a text of that file that does not compile
    const char* other;         ///< one that compiles and provides none of the names the tests import
    const char* comment;       ///< a line comment's opening
};

const CasePlatform kCasePlatforms[] = {
    {"calculator-py", "py-unittest", "calc/engine.py", "def broken(:\n", "def other(expr, degrees=False):\n    return 0\n", "#"},
    {"calculator-cpp", "cpp-cmake", "src/calc.cpp", "int broken( {\n", "int unrelated() { return 1; }\n", "//"},
    {"calculator-web", "web-static", "src/calc.js", "export function calculate( {\n", "export function other() { return 0; }\n", "//"},
};

void put(const fs::path& path, const std::string& text) { CHECK(sub0platform::writeFile(path, text).has_value()); }

/// One workflow directory per path, given the same files: a gate run is recorded under both and must give the same answer.
struct Pair
{
    fs::path harnessDir, kitDir;
    const Harness* harness = nullptr;
    Sequences said, kitSaid;

    Pair(const Harness* h, const std::string& planJson, const char* tag) : harnessDir(makeTempDir(tag)), kitDir(makeTempDir(tag)), harness(h)
    {
        write("plan.json", planJson);
        CHECK(snapshotKits(builtinKits(), kitDir).has_value());
    }
    ~Pair()
    {
        removeTree(harnessDir);
        removeTree(kitDir);
    }
    void write(const std::string& file, const std::string& text) const
    {
        put(harnessDir / file, text);
        put(kitDir / file, text);
    }
    void attempt(const std::string& item, int n, const std::map<std::string, std::string>& files) const
    {
        for (const auto& [path, text] : files) write("items/" + item + "/attempt-" + std::to_string(n) + "/out/" + path, text);
    }
    /// Run both gates; `expected` is what each must say (bucket()'s words).
    void gate(const std::string& item, int n, const std::string& expected, const std::string& what)
    {
        const auto args = [&](const fs::path& dir) {
            return std::vector<std::string>{"--workflow-dir", dir.string(), "--item", item, "--attempt", std::to_string(n)};
        };
        const std::string old = bucket(std::to_string(harness->gate(args(harnessDir))));
        const std::string kit = bucket(std::to_string(kitGateCode(args(kitDir))));
        said[item].push_back(old);
        kitSaid[item].push_back(kit);
        if (old != expected || kit != expected) {
            std::fprintf(stderr, "case '%s' (%s): expected %s, the harness said %s and the kit core %s\n", what.c_str(), harness->name, expected.c_str(), old.c_str(), kit.c_str());
            CHECK(false);
        }
    }
    /// Integrate both; they must agree, pass as `passes` says, and capture the same screen.
    void integrate(bool passes, const std::string& what)
    {
        const std::string name = harness->integrateCommand;
        const bool old = e2eIntegrate({name, "--workflow-dir", harnessDir.string()});
        const bool kit = runKitIntegrate({"--workflow-dir", kitDir.string()}) == 0;
        said["(integrate)"].push_back(old ? "pass" : "fail");
        kitSaid["(integrate)"].push_back(kit ? "pass" : "fail");
        if (old != passes || kit != passes) {
            std::fprintf(stderr, "integration '%s' (%s): the harness %s, the kit core %s\n", what.c_str(), harness->name, old ? "passed" : "failed", kit ? "passed" : "failed");
            CHECK(false);
        }
        if (passes) CHECK_EQ(slurp(harnessDir / "capture.txt"), slurp(kitDir / "capture.txt"));
    }
    std::string exe{};
    [[nodiscard]] bool e2eIntegrate(std::vector<std::string> args) const
    {
        args.insert(args.begin(), exe);
        const auto ran = sub0platform::runCaptured({.argv = args, .stderrTo = sub0platform::NullDevice{}}, {.timeout = std::chrono::minutes(5), .maxBytes = 16u << 20});
        return ran && ran->status.exited() && ran->status.code == 0;
    }
};

void cases(const std::string& exe, Sequences& harnessOut, Sequences& kitOut)
{
    const auto keep = [&](const Pair& pair, const std::string& name) {
        for (const auto& [key, v] : pair.said) harnessOut[name + " " + key] = v;
        for (const auto& [key, v] : pair.kitSaid) kitOut[name + " " + key] = v;
    };
    for (const CasePlatform& platform : kCasePlatforms) {
        const Harness* h = findHarness(platform.harness);
        CHECK(h && h->blueprint);
        if (!h || !h->blueprint) continue;
        const std::string planJson = h->blueprint(platform.blueprint);
        const auto plan = Plan::fromJson(planJson);
        CHECK(plan.has_value());
        if (!plan) continue;
        Pair pair(h, planJson, "parity-cases");
        pair.exe = exe;
        const auto reference = [&](const std::string& item, bool buggy = false) {
            std::map<std::string, std::string> files;
            for (const auto& f : plan->find(item)->files) files[f] = h->mockFile(f, buggy && f == h->mockBugTarget(item));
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

        pair.attempt("dev-engine", 1, {{engine, reference("dev-engine").at(engine)}, {"stray.txt", "x"}});
        pair.gate("dev-engine", 1, "fail", "a file outside the item's");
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
        pair.write("items/dev-engine/attempt-8/fork.json", "{\"failure\":\"sections-missing\",\"error\":\"sections never accepted: evaluate\"}");
        // A stub where the section should be, so most tests fail: with a near pass or the same failures the harness's code overrides its own 8, where the
        // kit's verdict stays `unaccepted_section` (recorded in the design, section 13).
        pair.attempt("dev-engine", 8, text(h->scaffoldFile(engine).empty() ? std::string{"export function evaluate() { return 0; }\n"} : h->scaffoldFile(engine)));   // the web harness supplies no stub
        pair.gate("dev-engine", 8, "unaccepted_section", "a section never accepted");
        pair.attempt("dev-engine", 9, reference("dev-engine"));
        pair.gate("dev-engine", 9, "pass", "the reference");

        for (const WorkItem& item : plan->items) {   // the rest of the plan (each platform names its own), in its order
            if (item.id == "test-engine" || item.id == "dev-engine") continue;
            pair.attempt(item.id, 1, reference(item.id));
            pair.gate(item.id, 1, "pass", "the reference");
        }
        // The integrators, their delivery checks included (the web harness has no calculator run).
        pair.integrate(true, "the references");
        if (std::string_view{platform.harness} != "web-static") {
            // Tests that pass whatever the program prints, over an app that gets 2^3^2 wrong: only the delivery run can refuse it.
            const auto accepted = [&](const std::string& item, const std::map<std::string, std::string>& files) {
                for (const auto& [path, content] : files) pair.write("items/" + item + "/accepted/" + path, content);
            };
            const bool py = std::string_view{platform.harness} == "py-unittest";
            for (const char* item : {"test-engine", "test-app"})
                accepted(item, {{plan->find(item)->files.front(), py ? "import unittest\n\n\nclass Nothing(unittest.TestCase):\n    def test_nothing(self):\n        pass\n"
                                                                     : "#include \"helpers/check.hpp\"\nTEST(nothing) { CHECK(true); }\n"}});
            accepted("dev-app", {{plan->find("dev-app")->files.front(), py ? "print('1')\n" : "#include <cstdio>\nint main() { std::puts(\"1\"); return 0; }\n"}});
            pair.integrate(false, "an app that gets 2^3^2 wrong");
        }
        keep(pair, platform.harness);
    }
    // Rung L0 of the fixture ladder (hello world, its recorded plan): the tester's and the developer's gates.
    {
        const std::string planJson = slurp(fs::path{SUB0SQUAD_SOURCE_DIR} / "tests" / "data" / "ladder" / "l0-hello.plan.json");
        const Harness* h = findHarness("cpp-cmake");
        Pair pair(h, planJson, "parity-l0");
        pair.exe = exe;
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

}  // namespace

int main(int argc, char** argv)
{
    if (argc < 3) { std::fprintf(stderr, "usage: test_kit_parity <sub0squad> <README.md>\n"); return 2; }
    registerBuiltinHarnesses();
    const std::string exe = fs::absolute(argv[1]).string();
    const std::string text = slurp(argv[2]);
    compare("scenarios", scenarios(exe, false), scenarios(exe, true));
    compare("planted defects", defects(exe, false), defects(exe, true));
#ifndef _WIN32
    compare("cli-ladder", ladder(exe, false), ladder(exe, true));
#endif
    compare("readme", readme(exe, text, false), readme(exe, text, true));
    Sequences harnessCases, kitCases;
    cases(exe, harnessCases, kitCases);
    compare("scripted cases", harnessCases, kitCases);
    return finish();
}
