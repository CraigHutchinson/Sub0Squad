#include "sub0squad/harness_py.hpp"

#include "sub0squad/event_channel.hpp"
#include "sub0squad/fixtures.hpp"
#include "sub0squad/plan.hpp"

#include <print>
#include <algorithm>
#include <filesystem>
#include <sstream>

namespace sub0squad {

namespace fs = std::filesystem;
using namespace harnessutil;

namespace {

/// The kit this harness runs (registry/kits).
constexpr std::string_view kKit = "py/app@1";

std::string precheck(const fs::path& out, const fs::path& ws)
{
    // The cheapest check that names a file and a line: does every Python file the attempt wrote compile?
    RunRequest req = requestFor(kKit, ws);
    req.perCheck = std::chrono::seconds(30);
    std::string syntax;
    for (const CheckFault& f : runnerOf(kKit).check(req, filesUnder(out), false)) syntax += "syntax error in " + f.excerpt;
    return syntax.empty() ? syntax : syntax + "The code does not parse, so no test could run. Fix the syntax first.";
}

std::string buildAndRun(const fs::path& ws, const std::vector<std::string>& tests, Tap& total, bool& timedOut)
{
    RunRequest req = requestFor(kKit, ws);
    req.tests = tests;
    req.perStep = std::chrono::seconds(60);   // one test file
    const Execution done = runnerOf(kKit).execute(req);
    total.tests = 0;
    bool ran = false;
    for (const Program& p : done.programs) {
        const ProcResult& r = p.proc;
        timedOut = timedOut || r.timedOut;
        const Tap one1 = parseTap(r.output);
        if (one1.tests < 0) { total.excerpt += "the test file " + p.file + " produced no result (it failed while loading or crashed):\n" + r.output.substr(std::min<std::size_t>(r.output.size() > 700 ? r.output.size() - 700 : 0, r.output.size())) + "\n"; continue; }
        ran = true;
        total.tests += one1.tests; total.pass += one1.pass; total.fail += one1.fail;
        total.excerpt += one1.excerpt;
        total.all += one1.all;
        total.passed.insert(total.passed.end(), one1.passed.begin(), one1.passed.end());
    }
    return ran ? std::string{} : total.excerpt;
}

}  // namespace

// ---- what the kit and its default fixture supply ------------------------------------------------------------------------------------
const std::vector<HarnessFile>& pyScaffold()
{
    static const std::vector<HarnessFile> files = builtinScaffold(kKit);
    return files;
}

std::size_t pyScaffoldBytes()
{
    std::size_t n = 0;
    for (const auto& f : pyScaffold()) n += f.content.size();
    return n;
}

std::string pyHarnessBrief() { return builtinKit(kKit).brief; }
std::string pyHarnessFacts() { return builtinKit(kKit).facts; }
std::string pyMockFile(const std::string& path, bool buggy) { return defaultFixture(kKit).file(path, buggy); }
std::string pyMockBugTarget(const std::string& item) { return defaultFixture(kKit).bugTarget(item); }

bool pyClaimsTask(const std::string& lowercaseTask)
{
    return std::ranges::any_of(builtinKit(kKit).requestWords, [&](const std::string& word) { return lowercaseTask.contains(word); });
}
std::string pyBlueprintJson(const std::string& name) { return canonicalFixturePlan(kKit, name); }

namespace {
const GateHooks& pyHooks() { static const GateHooks hooks = {&pyScaffold, &precheck, &buildAndRun}; return hooks; }
}  // namespace

int runPyGate(const std::vector<std::string>& args) { return runGateFlow(pyHooks(), args); }
std::string runPyPrecheck(const std::vector<std::string>& args) { return runPrecheckFlow(pyHooks(), args); }

int runPyIntegrate(const std::vector<std::string>& args)
{
    const auto a = parseArgs(args);
    const fs::path dir = one(a, "workflow-dir", "");
    auto plan = Plan::fromJson(slurp(dir / "plan.json"));
    if (!plan) { std::printf("INTEGRATION FAIL: %s\n", plan.error().c_str()); return 1; }
    const fs::path project = dir / "project";
    std::error_code ec;
    fs::remove_all(project, ec);
    events::progress(0, 3, "merge");
    writeScaffold(*plan, pyScaffold(), project);
    for (const auto& it : plan->items) {
        const fs::path acc = dir / "items" / it.id / "accepted";
        if (!fs::exists(acc)) { std::printf("INTEGRATION FAIL: item '%s' has no accepted output\n", it.id.c_str()); return 1; }
        copyTree(acc, project);
    }

    RunRequest req = requestFor(kKit, project);
    req.tests = testFilesIn(project, builtinKit(kKit).testSuffix);
    req.perStep = std::chrono::seconds(120);   // one test file
    req.onPhase = [](std::string_view) { events::progress(1, 3, "test"); };
    const Delivery done = runnerOf(kKit).deliver(req);
    if (!done.ok) {
        const Program* test = done.program(done.failed);
        const std::string name = fs::path(done.failed).filename().string();
        const Tap t = parseTap(test ? test->proc.output : std::string{});
        std::printf("INTEGRATION FAIL: %s: %d of %d failed (exit %d)\n%s\n", name.c_str(), t.fail, t.tests, test ? test->proc.exitCode : -1,
                    test && t.tests < 1 ? test->proc.output.substr(0, 800).c_str() : t.excerpt.c_str());
        return 1;
    }

    events::progress(2, 3, "run");
    const Cmd smoke = run({"python3", "-B", "-m", "calc", "2^3^2"}, project, 20);
    if (smoke.exitCode != 0 || smoke.output.find("512") == std::string::npos) { std::printf("INTEGRATION FAIL: the app gave '%s' for 2^3^2 (exit %d)\n", smoke.output.substr(0, 200).c_str(), smoke.exitCode); return 1; }
    const Cmd frame = run({"python3", "-B", "-m", "calc", "--screen", "2^3^2"}, project, 20);
    if (frame.exitCode != 0 || frame.output.empty()) { std::printf("INTEGRATION FAIL: the app's --screen frame is empty (exit %d)\n", frame.exitCode); return 1; }
    writeFile(dir / "capture.txt", frame.output);

    events::progress(3, 3, "integrated");
    {
        std::vector<std::string> files;
        for (const char* sub : {"calc", "tests"})
            for (auto& e : fs::recursive_directory_iterator(project / sub)) if (e.is_regular_file() && e.path().extension() == ".py") files.push_back(fs::relative(e.path(), project).generic_string());
        std::sort(files.begin(), files.end());
        std::string md = "# " + (plan->project.empty() ? std::string{"Project"} : plan->project) + "\n\nRequest: " + plan->task + "\n\n## What was built\n\n| item | persona | files |\n|---|---|---|\n";
        for (const auto& it : plan->items) {
            md += "| " + it.id + " | " + it.persona + " | ";
            for (std::size_t i = 0; i < it.files.size(); ++i) md += (i ? ", " : "") + it.files[i];
            md += " |\n";
        }
        md += "\n## Verification\n\n" + std::to_string(done.passed) + " tests passed over the merged project in Python development mode with warnings as errors; the app ran a smoke expression.\n\n## The app's screen (capture)\n\n```\n" + frame.output + "```\n\n## Run it\n\n```sh\ncd project\npython3 -m calc '2^3^2'\n```\n";
        md += provenanceMarkdown(*plan, dir);
        if (!plan->reasons.empty()) { md += "\n## Why this split\n\n"; for (const auto& r : plan->reasons) md += "- " + r + "\n"; }
        writeFile(dir / "report.md", md);
        writeFile(dir / "deliverables.json", deliverablesJson("all " + std::to_string(plan->items.size()) + " items accepted; " + std::to_string(done.passed) + " tests pass", {
            {"app", "native-app", "The command-line app", "project/calc/__main__.py", "file", "cd project && python3 -m calc '2^3^2'"},
            {"capture", "screen-capture", "The app's screen", "capture.txt", "file", {}},
            {"report", "report", "Final report", "report.md", "file", {}},
            {"source", "source-tree", "Project sources (" + std::to_string(files.size()) + " files)", "project/", "tree", {}},
        }));
    }
    std::println("INTEGRATION PASS: {} items merged, {} tests passed (dev mode, warnings as errors), app ran (try: cd {} && python3 -m calc '2^3^2')", plan->items.size(), done.passed, project.string());
    return 0;
}

}  // namespace sub0squad
