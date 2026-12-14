#include "sub0squad/harness_cpp.hpp"

#include "sub0squad/event_channel.hpp"
#include "sub0squad/fixtures.hpp"
#include "sub0squad/harness_common.hpp"
#include "sub0squad/plan.hpp"


#include <print>
#include <algorithm>
#include <format>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <set>
#include <sstream>

namespace sub0squad {

namespace fs = std::filesystem;
using namespace harnessutil;

namespace {

/// The kit this harness runs (registry/kits).
constexpr std::string_view kKit = "cpp/app@1";

}  // namespace

// ---- what the kit and its default fixture supply ------------------------------------------------------------------------------------
const std::vector<HarnessFile>& cppScaffold()
{
    static const std::vector<HarnessFile> files = builtinScaffold(kKit);
    return files;
}

std::size_t cppScaffoldBytes()
{
    std::size_t n = 0;
    for (const auto& f : cppScaffold()) n += f.content.size();
    return n;
}

std::string cppHarnessBrief() { return builtinKit(kKit).brief; }
std::string cppHarnessFacts() { return builtinKit(kKit).facts; }
std::string cppOwnScaffoldBrief() { return builtinKit(kKit).ownScaffoldBrief; }
std::string cppMockFile(const std::string& path, bool buggy) { return defaultFixture(kKit).file(path, buggy); }
std::string cppMockBugTarget(const std::string& item) { return defaultFixture(kKit).bugTarget(item); }

bool cppClaimsTask(const std::string& lowercaseTask)
{
    return std::ranges::any_of(builtinKit(kKit).requestWords, [&](const std::string& word) { return lowercaseTask.contains(word); });
}
std::string cppBlueprintJson(const std::string& name) { return canonicalFixturePlan(kKit, name); }

// ---- gate: the shared flow with C++ hooks -------------------------------------------------------------------------------------------
namespace {

std::string cppCheck(const fs::path& out, const fs::path& ws, bool partial)
{
    // The cheapest check that names a file and a line: does every translation unit the attempt wrote compile on its own?
    RunRequest req = requestFor(kKit, ws);
    req.perCheck = std::chrono::seconds(60);
    std::string syntax;
    for (const CheckFault& f : runnerOf(kKit).check(req, filesUnder(out), partial)) syntax += "does not compile: " + f.file + "\n" + f.excerpt;
    return syntax.empty() ? syntax : syntax + "The code does not compile, so no test could run. Fix the errors first.";
}

std::string cppBuildAndRun(const fs::path& ws, const std::vector<std::string>& tests, Tap& total, bool& timedOut)
{
    RunRequest req = requestFor(kKit, ws);
    req.tests = tests;
    req.perStep = std::chrono::seconds(90);    // the configure, the build
    req.perTest = std::chrono::seconds(60);    // one test program
    const Execution done = runnerOf(kKit).execute(req);
    if (!done.buildLog.empty()) return "the build failed:\n" + done.buildLog;
    total.tests = 0;
    bool ran = false;
    for (const Program& p : done.programs) {
        const ProcResult& r = p.proc;
        timedOut = timedOut || r.timedOut;
        const Tap one1 = parseTap(r.output);
        if (one1.tests < 0) {   // say which: an endless loop and a crash are fixed differently
            total.excerpt += "the test program " + p.name +
                             (r.timedOut ? " did not finish within 60 s: a test hangs (look for a loop that never ends)"
                                         : std::format(" crashed (exit code {}) before it reported a result", r.exitCode)) +
                             (r.output.empty() ? std::string{".\n"} : ". It printed:\n" + r.output.substr(0, 600) + "\n");
            continue;
        }
        ran = true;
        total.tests += one1.tests; total.pass += one1.pass; total.fail += one1.fail;
        total.excerpt += one1.excerpt;
        total.all += one1.all;
        total.passed.insert(total.passed.end(), one1.passed.begin(), one1.passed.end());
    }
    return ran ? std::string{} : total.excerpt;
}

}  // namespace

namespace {
std::string cppPrecheck(const fs::path& out, const fs::path& ws) { return cppCheck(out, ws, false); }
std::string cppPrecheckPartial(const fs::path& out, const fs::path& ws) { return cppCheck(out, ws, true); }
const GateHooks& cppHooks() { static const GateHooks hooks = {&cppScaffold, &cppPrecheck, &cppBuildAndRun, nullptr, &cppPrecheckPartial}; return hooks; }
}  // namespace

std::string cppCheckPlanScaffold(const std::string& planJson)
{
    auto plan = Plan::fromJson(planJson);
    if (!plan) return "the plan does not parse: " + plan.error();
    const CheckDirectory scratch;
    const fs::path ws = scratch.path() / "ws";
    writeScaffold(*plan, cppScaffold(), ws);
    std::vector<std::string> units;
    for (const auto& f : plan->scaffold)
        if (fs::path(f.path).extension() == ".cpp") units.push_back(f.path);
    RunRequest req = requestFor(kKit, ws);
    req.ws.scratch = scratch.path() / "tmp";
    req.perCheck = std::chrono::seconds(60);
    const ScratchDir temporary{req.ws};
    std::string bad;
    for (const CheckFault& f : runnerOf(kKit).check(req, units, false))
        bad += "the scaffold file '" + f.file + "' does not compile (a stub ignores its parameters: leave them unnamed, for example `double evaluate(const std::string&)`, and never use a name the stub does not read):\n" + f.excerpt;
    // The stubs must LINK as the build links them (every src/*.cpp with src/main.cpp): a function the headers declare that no stub defines would fail every
    // tester's build with an undefined reference, and nobody could pass (the first supplied-plan run: `calc::run` was declared and called, never defined).
    const bool hasMain = std::any_of(plan->scaffold.begin(), plan->scaffold.end(), [](const PlanFile& f) { return f.path == "src/main.cpp"; });
    if (bad.empty() && hasMain) {
        std::vector<std::string> cmd = {programFor("cxx", "g++"), "-std=c++20", "-Wall", "-Wextra", "-Werror", "-D_USE_MATH_DEFINES", "-Iinclude", "-Isrc", "-o", "linkcheck"};
        cmd.insert(cmd.end(), units.begin(), units.end());
        const ProcResult c = runTree(cmd, ws, Deadline{std::chrono::seconds(90)}, temporaryFilesIn(temporary.path()));
        if (c.exitCode != 0) bad += "the scaffold stubs do not link together (as src/main.cpp with the other src files): every function a header declares and a stub or main calls needs a stub body in some src file (main.cpp itself defines only main):\n" + compilerExcerpt(c.output, 4);
    }
    return bad;
}

int runCppGate(const std::vector<std::string>& args) { return runGateFlow(cppHooks(), args); }
std::string runCppPrecheck(const std::vector<std::string>& args) { return runPrecheckFlow(cppHooks(), args); }

// ---- integrator -------------------------------------------------------------------------------------------------------------------
int runCppIntegrate(const std::vector<std::string>& args)
{
    const auto a = parseArgs(args);
    const fs::path dir = one(a, "workflow-dir");
    auto plan = Plan::fromJson(slurp(dir / "plan.json"));
    if (!plan) { std::printf("INTEGRATION FAIL: %s\n", plan.error().c_str()); return 1; }
    const fs::path project = dir / "project";
    std::error_code ec;
    fs::remove_all(project, ec);
    events::progress(0, 4, "merge");
    writeScaffold(*plan, cppScaffold(), project);
    for (const auto& it : plan->items) {
        const fs::path acc = dir / "items" / it.id / "accepted";
        if (!fs::exists(acc)) { std::printf("INTEGRATION FAIL: item '%s' has no accepted output\n", it.id.c_str()); return 1; }
        copyTree(acc, project);
    }

    RunRequest req = requestFor(kKit, project);
    req.tests = testFilesIn(project, builtinKit(kKit).testSuffix);
    req.perStep = std::chrono::seconds(240);   // the configure, the build
    req.perTest = std::chrono::seconds(120);   // one test program
    req.perCheck = std::chrono::seconds(20);   // starting the program
    // A plan a planner wrote has no calculator in it: nothing here may assume what the program takes, so the runner only starts it.
    req.startProgram = !plan->scaffold.empty();
    req.onPhase = [](std::string_view phase) {
        if (phase == "build") events::progress(1, 4, "build");
        else if (phase == "test") events::progress(2, 4, "test");
        else events::progress(3, 4, "run");
    };
    const Delivery done = runnerOf(kKit).deliver(req);
    if (done.failed == "build") { std::printf("INTEGRATION FAIL: the merged project does not build:\n%s\n", done.buildLog.c_str()); return 1; }
    if (!done.ok && done.failed != "start") {
        const Program* test = done.program(done.failed);
        const Tap t = parseTap(test ? test->proc.output : std::string{});
        std::printf("INTEGRATION FAIL: %s: %d of %d failed (exit %d)\n%s\n", done.failed.c_str(), t.fail, t.tests, test ? test->proc.exitCode : -1,
                    test && t.tests < 1 ? test->proc.output.substr(0, 800).c_str() : t.excerpt.c_str());
        return 1;
    }
    const int passed = done.passed;
    const bool sanitized = done.sanitized;
    const fs::path app = done.executable.empty() ? project / "build" / "calc_cli" : done.executable;
    std::string captured;
    if (!plan->scaffold.empty()) {
        if (const Program* start = done.program("start")) {
            if (start->proc.exitCode >= 128 || start->proc.output.find("Sanitizer") != std::string::npos) { std::printf("INTEGRATION FAIL: the program crashed or tripped a sanitizer when started with no arguments (exit %d):\n%s\n", start->proc.exitCode, start->proc.output.substr(0, 400).c_str()); return 1; }
            captured = start->proc.output;
            writeFile(dir / "capture.txt", captured);
        }
    } else {
    const Cmd smoke = run({app.string(), "2^3^2"}, project, 20);
    if (smoke.exitCode != 0 || smoke.output.find("512") == std::string::npos) { std::printf("INTEGRATION FAIL: the app gave '%s' for 2^3^2 (exit %d)\n", smoke.output.substr(0, 200).c_str(), smoke.exitCode); return 1; }
    const Cmd frame = run({app.string(), "--screen", "2^3^2"}, project, 20);
    if (frame.exitCode != 0 || frame.output.empty()) { std::printf("INTEGRATION FAIL: the app's --screen frame is empty (exit %d)\n", frame.exitCode); return 1; }
    captured = frame.output;
    writeFile(dir / "capture.txt", captured);
    }

    events::progress(4, 4, "integrated");
    {
        std::vector<std::string> files;
        for (auto& e : fs::recursive_directory_iterator(project / "src")) if (e.is_regular_file()) files.push_back(fs::relative(e.path(), project).generic_string());
        for (auto& e : fs::recursive_directory_iterator(project / "tests")) if (e.is_regular_file()) files.push_back(fs::relative(e.path(), project).generic_string());
        std::sort(files.begin(), files.end());
        std::string md = "# " + (plan->project.empty() ? std::string{"Project"} : plan->project) + "\n\nRequest: " + plan->task + "\n\n## What was built\n\n| item | persona | files |\n|---|---|---|\n";
        for (const auto& it : plan->items) {
            md += "| " + it.id + " | " + it.persona + " | ";
            for (std::size_t i = 0; i < it.files.size(); ++i) md += (i ? ", " : "") + it.files[i];
            md += " |\n";
        }
        md += "\n## Verification\n\n" + std::to_string(passed) + " tests passed over the merged project, " + std::string(sanitized ? "built with AddressSanitizer and UBSan" : "built WITHOUT sanitizers (this compiler has no AddressSanitizer or UBSan runtime)") + "; the app ran a smoke expression.\n\n## The app's screen (capture)\n\n```\n" + captured + "```\n\n## Run it\n\n```sh\ncd project\ncmake -S . -B build -G Ninja && cmake --build build\nbuild/calc_cli '2^3^2'\n```\n";
        md += provenanceMarkdown(*plan, dir);
        if (!plan->reasons.empty()) { md += "\n## Why this split\n\n"; for (const auto& r : plan->reasons) md += "- " + r + "\n"; }
        writeFile(dir / "report.md", md);
        writeFile(dir / "deliverables.json", deliverablesJson("all " + std::to_string(plan->items.size()) + " items accepted; " + std::to_string(passed) + " tests pass", {
            {"app", "native-app", "The command-line app", "project/build/calc_cli", "file", "cd project && cmake -S . -B build -G Ninja && cmake --build build && build/calc_cli '2^3^2'"},
            {"capture", "screen-capture", "The app's screen", "capture.txt", "file", {}},
            {"report", "report", "Final report", "report.md", "file", {}},
            {"source", "source-tree", "Project sources (" + std::to_string(files.size()) + " files)", "project/", "tree", {}},
        }));
    }
    std::println("INTEGRATION PASS: {} items merged, {} tests passed {}, app ran (try: cd {} && build/calc_cli '2^3^2')", plan->items.size(), passed,
                 sanitized ? "under ASan+UBSan" : "WITHOUT sanitizers (none on this compiler)", project.string());
    return 0;
}

}  // namespace sub0squad
