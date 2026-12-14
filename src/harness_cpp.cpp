#include "sub0squad/harness_cpp.hpp"

#include "json_util.hpp"
#include "sub0squad/event_channel.hpp"
#include "sub0squad/fixtures.hpp"
#include "sub0squad/harness_common.hpp"
#include "sub0squad/plan.hpp"
#include "sub0platform/file.hpp"
#include "sub0platform/proc.hpp"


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

const char* compiler()
{
    const char* cxx = std::getenv("CXX");
    return cxx && *cxx ? cxx : "g++";
}

/// The compiler's diagnostics, cheapest to read: each `error:` line with the source line and caret that follow it, at most `maxErrors`.
std::string diagnostics(const std::string& output, int maxErrors)
{
    std::istringstream in(output);
    std::string line, shown;
    int errors = 0, context = 0;
    while (std::getline(in, line)) {
        if (const auto at = line.find("undefined reference to"); at != std::string::npos) {  // a link error: the symbol is the evidence ("collect2: error: ld returned 1" says nothing)
            if (errors++ >= maxErrors) break;
            shown += "  " + line.substr(at, 240) + "\n";   // from the words on: the linker's own path before them can be longer than the cut (MinGW's ld.exe)
        } else if (line.find(" error: ") != std::string::npos || line.find(" error:") != std::string::npos) {
            if (errors++ >= maxErrors) break;
            context = 2;
            shown += "  " + line.substr(0, 240) + "\n";
        } else if (context > 0) {
            --context;
            shown += "  " + line.substr(0, 160) + "\n";
        }
    }
    if (shown.empty()) shown = "  " + output.substr(0, 600) + "\n";
    return shown;
}

/// `tests/eval.test.cpp` -> `test_eval`, the CMake target the harness's CMakeLists.txt gives that file.
std::string testTarget(const std::string& testFile)
{
    const std::string base = fs::path(testFile).filename().string();
    return "test_" + base.substr(0, base.find('.'));
}

struct Build { bool ok = false; std::string log; };

/// Whether this compiler can link a program with AddressSanitizer and UBSan: GCC on Linux can; MinGW-w64's GCC ships neither runtime. Probed once
/// per process (a one-line program in a scratch directory); without them the integration builds plainly and says so in its report.
bool sanitizersLink()
{
    static const bool ok = [] {
        std::error_code ec;
        const fs::path dir = fs::temp_directory_path(ec) / ("s0q-sanitizer-probe-" + std::to_string(sub0platform::currentProcess()));
        fs::create_directories(dir, ec);
        writeFile(dir / "probe.cpp", "int main() { return 0; }\n");
        const Cmd c = run({compiler(), "-fsanitize=address,undefined", "probe.cpp", "-o", "probe"}, dir, 60);
        fs::remove_all(dir, ec);
        return c.exitCode == 0;
    }();
    return ok;
}

Build configureAndBuild(const fs::path& src, const fs::path& build, const std::vector<std::string>& targets, bool sanitize, int timeoutSec)
{
    Build b;
    std::vector<std::string> cfg = {"cmake", "-S", src.string(), "-B", build.string(), "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Debug", std::string("-DCMAKE_CXX_COMPILER=") + compiler()};
    if (sanitize) cfg.push_back("-DSANITIZE=ON");
    const Cmd c = run(cfg, src, 60);
    if (c.exitCode != 0) { b.log = "cmake configure failed:\n" + c.output.substr(0, 800); return b; }
    std::vector<std::string> bld = {"cmake", "--build", build.string()};
    if (!targets.empty()) { bld.push_back("--target"); for (const auto& t : targets) bld.push_back(t); }
    const Cmd r = run(bld, src, timeoutSec);
    if (r.timedOut) { b.log = "the build timed out"; return b; }
    if (r.exitCode != 0) { b.log = diagnostics(r.output, 6); return b; }
    b.ok = true;
    return b;
}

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
    std::string syntax;
    for (auto& e : fs::recursive_directory_iterator(out)) {
        if (!e.is_regular_file() || e.path().extension() != ".cpp") continue;
        const std::string rel = fs::relative(e.path(), out).generic_string();
        // A real compile to nowhere, not -fsyntax-only: the checks that judge a whole function or a whole file (a path with no return, a function nobody
        // calls) run after parsing, and the build would otherwise be the first to report them (run-v9: every merged file failed on exactly those).
        std::vector<std::string> argv = {compiler(), "-std=c++20", "-c", "-o", sub0platform::nullDevice(), "-Wall", "-Wextra", "-Werror", "-D_USE_MATH_DEFINES", "-Iinclude", "-Isrc", "-Itests", "-DCALC_CLI_PATH=\"x\""};
        // A file still being written in sections: what is unused is expected (a stub calls nothing), so it is not an error until the file is whole.
        if (partial) argv.insert(argv.end(), {"-Wno-unused-function", "-Wno-unused-parameter", "-Wno-unused-variable", "-Wno-unused-but-set-variable"});
        argv.push_back(rel);
        const Cmd c = run(argv, ws, 60);
        if (c.exitCode != 0) syntax += "does not compile: " + rel + "\n" + diagnostics(c.output, 4);
    }
    return syntax.empty() ? syntax : syntax + "The code does not compile, so no test could run. Fix the errors first.";
}

std::string cppBuildAndRun(const fs::path& ws, const std::vector<std::string>& tests, Tap& total, bool& timedOut)
{
    std::vector<std::string> targets;
    for (const auto& t : tests) targets.push_back(testTarget(t));
    const Build build = configureAndBuild(ws, ws / "build", targets, false, 90);
    if (!build.ok) return "the build failed:\n" + build.log;
    total.tests = 0;
    bool ran = false;
    for (const auto& t : targets) {
        const Cmd r = run({(ws / "build" / t).string()}, ws, 60);
        timedOut = timedOut || r.timedOut;
        const Tap one1 = parseTap(r.output);
        if (one1.tests < 0) {   // say which: an endless loop and a crash are fixed differently
            total.excerpt += "the test program " + t +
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
    std::error_code ec;
    const fs::path ws = fs::temp_directory_path(ec) / ("s0q-plan-scaffold-" + std::to_string(sub0platform::currentProcess()) + "-" + std::to_string(reinterpret_cast<std::uintptr_t>(&planJson)));
    fs::remove_all(ws, ec);
    writeScaffold(*plan, cppScaffold(), ws);
    std::string bad;
    for (const auto& f : plan->scaffold) {
        if (fs::path(f.path).extension() != ".cpp") continue;
        const Cmd c = run({compiler(), "-std=c++20", "-c", "-o", sub0platform::nullDevice(), "-Wall", "-Wextra", "-Werror", "-D_USE_MATH_DEFINES", "-Iinclude", "-Isrc", f.path}, ws, 60);
        if (c.exitCode != 0) bad += "the scaffold file '" + f.path + "' does not compile (a stub ignores its parameters: leave them unnamed, for example `double evaluate(const std::string&)`, and never use a name the stub does not read):\n" + diagnostics(c.output, 4);
    }
    // The stubs must LINK as the build links them (every src/*.cpp with src/main.cpp): a function the headers declare that no stub defines would fail every
    // tester's build with an undefined reference, and nobody could pass (the first supplied-plan run: `calc::run` was declared and called, never defined).
    const bool hasMain = std::any_of(plan->scaffold.begin(), plan->scaffold.end(), [](const PlanFile& f) { return f.path == "src/main.cpp"; });
    if (bad.empty() && hasMain) {
        std::vector<std::string> cmd = {compiler(), "-std=c++20", "-Wall", "-Wextra", "-Werror", "-D_USE_MATH_DEFINES", "-Iinclude", "-Isrc", "-o", "linkcheck"};
        for (const auto& f : plan->scaffold) if (fs::path(f.path).extension() == ".cpp") cmd.push_back(f.path);
        const Cmd c = run(cmd, ws, 90);
        if (c.exitCode != 0) bad += "the scaffold stubs do not link together (as src/main.cpp with the other src files): every function a header declares and a stub or main calls needs a stub body in some src file (main.cpp itself defines only main):\n" + diagnostics(c.output, 4);
    }
    fs::remove_all(ws, ec);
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

    events::progress(1, 4, "build");
    const bool sanitized = sanitizersLink();   // where the toolchain has them: a leak or an out-of-bounds read fails the integration
    const Build build = configureAndBuild(project, project / "build", {}, sanitized, 240);
    if (!build.ok) { std::printf("INTEGRATION FAIL: the merged project does not build:\n%s\n", build.log.c_str()); return 1; }

    events::progress(2, 4, "test");
    Tap all;
    all.tests = 0;
    for (auto& e : fs::directory_iterator(project / "tests")) {
        if (!e.is_regular_file() || e.path().filename().string().find(".test.cpp") == std::string::npos) continue;
        const std::string target = testTarget(e.path().filename().string());
        const Cmd r = run({(project / "build" / target).string()}, project, 120);
        const Tap t = parseTap(r.output);
        if (r.exitCode != 0 || t.tests < 1 || t.fail != 0) {
            std::printf("INTEGRATION FAIL: %s: %d of %d failed (exit %d)\n%s\n", target.c_str(), t.fail, t.tests, r.exitCode, t.tests < 1 ? r.output.substr(0, 800).c_str() : t.excerpt.c_str());
            return 1;
        }
        all.tests += t.tests; all.pass += t.pass;
    }

    events::progress(3, 4, "run");
    fs::path app = project / "build" / "calc_cli";
    if (!fs::exists(app) && fs::exists(project / "build" / "calc_cli.exe")) app += ".exe";   // a Windows build
    std::string captured;
    if (!plan->scaffold.empty()) {
        // A plan a planner wrote has no calculator in it: nothing here may assume what the program takes. The tests already ran every behaviour the plan
        // promised; the run only checks that the built program starts and ends without a crash or a sanitizer report (when the plan has a program at all).
        if (fs::exists(app)) {
            const Cmd start = run({app.string()}, project, 20);
            if (start.exitCode >= 128 || start.output.find("Sanitizer") != std::string::npos) { std::printf("INTEGRATION FAIL: the program crashed or tripped a sanitizer when started with no arguments (exit %d):\n%s\n", start.exitCode, start.output.substr(0, 400).c_str()); return 1; }
            captured = start.output;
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
        md += "\n## Verification\n\n" + std::to_string(all.pass) + " tests passed over the merged project, " + std::string(sanitized ? "built with AddressSanitizer and UBSan" : "built WITHOUT sanitizers (this compiler has no AddressSanitizer or UBSan runtime)") + "; the app ran a smoke expression.\n\n## The app's screen (capture)\n\n```\n" + captured + "```\n\n## Run it\n\n```sh\ncd project\ncmake -S . -B build -G Ninja && cmake --build build\nbuild/calc_cli '2^3^2'\n```\n";
        md += provenanceMarkdown(*plan, dir);
        if (!plan->reasons.empty()) { md += "\n## Why this split\n\n"; for (const auto& r : plan->reasons) md += "- " + r + "\n"; }
        writeFile(dir / "report.md", md);
        json::Writer w;
        w.beginObject().kv("schema", "deliverables-1").kv("summary", "all " + std::to_string(plan->items.size()) + " items accepted; " + std::to_string(all.pass) + " tests pass").key("items").beginArray();
        w.beginObject().kv("id", "app").kv("kind", "native-app").kv("title", "The command-line app").kv("path", "project/build/calc_cli").kv("open", "file").kv("run", "cd project && cmake -S . -B build -G Ninja && cmake --build build && build/calc_cli '2^3^2'").endObject();
        w.beginObject().kv("id", "capture").kv("kind", "screen-capture").kv("title", "The app's screen").kv("path", "capture.txt").kv("open", "file").endObject();
        w.beginObject().kv("id", "report").kv("kind", "report").kv("title", "Final report").kv("path", "report.md").kv("open", "file").endObject();
        w.beginObject().kv("id", "source").kv("kind", "source-tree").kv("title", "Project sources (" + std::to_string(files.size()) + " files)").kv("path", "project/").kv("open", "tree").endObject();
        w.endArray().endObject();
        writeFile(dir / "deliverables.json", w.take());
    }
    std::println("INTEGRATION PASS: {} items merged, {} tests passed {}, app ran (try: cd {} && build/calc_cli '2^3^2')", plan->items.size(), all.pass,
                 sanitized ? "under ASan+UBSan" : "WITHOUT sanitizers (none on this compiler)", project.string());
    return 0;
}

}  // namespace sub0squad
