#include "sub0squad/harness_web.hpp"
#include "sub0squad/harness_common.hpp"
#include "sub0squad/qa.hpp"

#include "sub0platform/proc.hpp"
#include "sub0squad/engine.hpp"
#include "sub0squad/event_channel.hpp"
#include "sub0squad/fixtures.hpp"
#include "sub0squad/plan.hpp"

#include <print>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace sub0squad {

namespace fs = std::filesystem;
using namespace harnessutil;

namespace {

/// The kit this harness runs (registry/kits).
constexpr std::string_view kKit = "web/app@1";

}  // namespace

std::string webFailureExcerpt(const std::string& tapOutput) { return parseTap(tapOutput).excerpt; }

namespace {

/// The syntax faults of a check as a worker has always read them.
std::string syntaxText(const std::vector<CheckFault>& faults)
{
    std::string text;
    for (const CheckFault& f : faults) {
        text += "syntax error in " + f.file;
        if (f.script > 0) {
            const int line = f.findings.front().line;
            text += ", script " + std::to_string(f.script) + (line > 0 ? ", line " + std::to_string(line) : std::string{});
        }
        text += ":\n" + f.excerpt;
    }
    return text;
}

}  // namespace

std::string pageScriptSyntax(const fs::path& root, const std::string& rel)
{
    if (!rel.ends_with(".html") && !rel.ends_with(".htm")) return {};
    const CheckDirectory scratch;
    RunRequest req = requestFor(kKit, root);
    req.ws.scratch = scratch.path();
    req.perCheck = std::chrono::seconds(15);
    return syntaxText(runnerOf(kKit).check(req, std::vector<std::string>{rel}, false));
}

// ---- what the kit and its default fixture supply (nothing here names a project: a plan supplies the stubs of its own modules) ----------
const std::vector<HarnessFile>& webScaffold()
{
    static const std::vector<HarnessFile> files = builtinScaffold(kKit);
    return files;
}

std::size_t webScaffoldBytes()
{
    std::size_t n = 0;
    for (const auto& f : webScaffold()) n += f.content.size();
    return n;
}

std::string webHarnessBrief() { return builtinKit(kKit).brief; }
std::string webHarnessFacts() { return builtinKit(kKit).facts; }
std::string webMockFile(const std::string& path, bool buggy) { return defaultFixture(kKit).file(path, buggy); }
std::string webMockBugTarget(const std::string& item) { return defaultFixture(kKit).bugTarget(item); }
std::string blueprintJson(const std::string& name) { return fixturePlan(kKit, name); }

// ---- gate: the shared flow with web hooks ----------------------------------------------------------------------------------------
namespace {

std::string webPrecheck(const fs::path& out, const fs::path& ws)
{
    // The cheapest check first: does every file the attempt wrote even parse? `node --check` names the file, the line and the token, where a test run only says
    // "1 test ran" (the first real failures were truncated and mixed-format files that no test could load).
    RunRequest req = requestFor(kKit, ws);
    req.perCheck = std::chrono::seconds(15);
    const std::string syntax = syntaxText(runnerOf(kKit).check(req, filesUnder(out), false));
    return syntax.empty() ? syntax : syntax + "The code does not parse, so no test could run. Fix the syntax first.";
}

std::string webBuildAndRun(const fs::path& ws, const std::vector<std::string>& tests, Tap& tap, bool& timedOut)
{
    RunRequest req = requestFor(kKit, ws);
    req.tests = tests;
    req.deadline = Deadline{std::chrono::seconds(100)};   // under the gate job's own limit (process-1 leaf.wallSeconds.gate, 120 s), so a timeout is still reported
    req.perTest = perTestLimit(req.deadline);
    const Execution done = runnerOf(kKit).execute(req);
    if (done.programs.empty()) return "the test runner produced no result:\n" + (done.infra ? done.infra->message : std::string{});
    const ProcResult& r = done.programs.front().proc;
    timedOut = r.timedOut;
    tap = parseTap(r.output);
    if (r.timedOut) return {};
    if (tap.tests < 0) return "the test runner produced no result:\n" + r.output.substr(0, 700);
    // A test file that crashes while loading (a read at the top of the file, an import that does not exist) counts as one failed test with the message
    // "test failed": say what the runner actually reported, or the model cannot know what to fix.
    int shown = 0;
    std::istringstream in(r.output);
    for (std::string line; std::getline(in, line) && shown < 4;)
        if (line.find("Error") != std::string::npos || line.find("ENOENT") != std::string::npos || line.find("Cannot find") != std::string::npos) { tap.note += "  " + line.substr(0, 200) + "\n"; ++shown; }
    // A passing near-miss is judged by the shared flow; a run that exited non-zero with no failing test is still a failure.
    if (r.exitCode != 0 && tap.fail == 0) tap.fail = 1;
    return {};
}

}  // namespace

namespace {
const GateHooks& webHooks() { static const GateHooks hooks = {&webScaffold, &webPrecheck, &webBuildAndRun}; return hooks; }
}  // namespace

std::string checkWebPlanScaffold(const std::string& planJson)
{
    const auto plan = Plan::fromJson(planJson);
    if (!plan) return {};   // the plan's own checks say what is wrong with it
    std::string missing;
    for (const auto& item : plan->items) {
        if (item.persona != "developer") continue;
        for (const auto& file : item.files) {
            if (!file.ends_with(".js") && !file.ends_with(".mjs")) continue;
            if (std::none_of(plan->scaffold.begin(), plan->scaffold.end(), [&](const PlanFile& f) { return f.path == file; }))
                missing += "the plan has no stub for '" + file + "' (item '" + item.id + "'): add a scaffold file block for it that exports every name the tests import, with bodies that do nothing and never throw\n";
        }
    }
    const bool page = std::any_of(plan->items.begin(), plan->items.end(), [](const WorkItem& i) {
        return i.persona == "developer" && std::find(i.files.begin(), i.files.end(), "index.html") != i.files.end(); });
    if (!page)
        missing += "no developer item writes index.html: it is the page a person opens, and nothing assembles it after the items. Add it to a developer item (with its "
                   "tester item; the tests read index.html as text) that depends on the modules it loads; when the request asks for a single file, one item writes "
                   "all of index.html with its CSS and script embedded, and it loads no module\n";
    // A developer item is written with sight of what it depends on only: one that wires modules without depending on their items writes them blind.
    // The page depends on every module's item; any other item on those its card says it imports from.
    const auto reaches = [&](const WorkItem& from, const std::string& id) {
        std::vector<std::string> todo = from.deps;
        for (std::size_t n = 0; n < todo.size(); ++n) {
            if (todo[n] == id) return true;
            for (const auto& i : plan->items) {
                if (i.id != todo[n]) continue;
                for (const auto& d : i.deps)
                    if (std::find(todo.begin(), todo.end(), d) == todo.end()) todo.push_back(d);
            }
        }
        return false;
    };
    for (const auto& item : plan->items) {
        if (item.persona != "developer") continue;
        const bool wiresAll = std::find(item.files.begin(), item.files.end(), "index.html") != item.files.end();
        const std::string card = item.card.context + "\n" + item.card.contract;
        for (const auto& other : plan->items) {
            if (other.id == item.id || other.persona != "developer") continue;
            for (const auto& file : other.files) {
                if (!file.ends_with(".js") && !file.ends_with(".mjs")) continue;
                const bool named = card.find("from " + file) != std::string::npos || card.find("from '" + file) != std::string::npos || card.find("from './" + file) != std::string::npos;
                if ((wiresAll || named) && !reaches(item, other.id))
                    missing += "item '" + item.id + "' loads '" + file + "' but does not depend on item '" + other.id + "': add it to deps\n";
            }
        }
    }
    if (!missing.empty() || plan->scaffold.empty()) return missing;
    const CheckDirectory scratch;
    const fs::path ws = scratch.path() / "ws";
    writeScaffold(*plan, webScaffold(), ws);
    std::vector<std::string> stubs;
    for (const auto& f : plan->scaffold)
        if (f.path.ends_with(".js") || f.path.ends_with(".mjs")) stubs.push_back(f.path);
    RunRequest req = requestFor(kKit, ws);
    req.perCheck = std::chrono::seconds(15);
    std::string broken;
    for (const CheckFault& f : runnerOf(kKit).check(req, stubs, false)) broken += "the stub '" + f.file + "' does not parse:\n" + f.output.substr(0, 400) + "\n";
    return broken;
}

int runHarnessGate(const std::vector<std::string>& args) { return runGateFlow(webHooks(), args); }
std::string runWebPrecheck(const std::vector<std::string>& args) { return runPrecheckFlow(webHooks(), args); }

// ---- integrator -----------------------------------------------------------------------------------------------------------------
int runHarnessIntegrate(const std::vector<std::string>& args)
{
    const auto a = parseArgs(args);
    const fs::path dir = one(a, "workflow-dir");
    auto plan = Plan::fromJson(slurp(dir / "plan.json"));
    if (!plan) { std::printf("INTEGRATION FAIL: %s\n", plan.error().c_str()); return 1; }
    const fs::path project = dir / "project";
    std::error_code ec;
    fs::remove_all(project, ec);
    events::progress(0, 3, "merge");
    writeScaffold(*plan, webScaffold(), project);
    for (const auto& it : plan->items) {
        const fs::path acc = dir / "items" / it.id / "accepted";
        if (!fs::exists(acc)) { std::printf("INTEGRATION FAIL: item '%s' has no accepted output\n", it.id.c_str()); return 1; }
        copyTree(acc, project);
    }
    RunRequest req = requestFor(kKit, project);
    req.tests = testFilesIn(project, builtinKit(kKit).testSuffix);
    req.deadline = Deadline{std::chrono::seconds(300)};   // the integrator job's
    req.perStep = std::chrono::seconds(240);
    req.perCheck = std::chrono::seconds(30);
    // web.drive (SUB0SQUAD_WEB_DRIVE=1, off by default): drive the built page in headless Chrome and write what was seen to drive.txt.
    req.drive = sub0platform::getEnvironment("SUB0SQUAD_WEB_DRIVE").value_or("") == "1";
    req.onPhase = [](std::string_view phase) {
        if (phase == "test") events::progress(1, 3, "test");
        else events::progress(2, 3, "serve");
    };
    const Delivery done = runnerOf(kKit).deliver(req);
    if (!done.ok) {
        const Program* suite = done.failed == "tests" ? done.program("tests") : nullptr;
        if (suite) {
            const Tap tap = parseTap(suite->proc.output);
            std::printf("INTEGRATION FAIL: the whole suite: %d of %d failed\n%s\n", tap.fail, tap.tests, tap.excerpt.c_str());
        } else
            std::printf("INTEGRATION FAIL: %s\n", done.problems.empty() ? "the delivery checks did not finish" : done.problems.front().message.c_str());
        return 1;
    }
    if (!done.warning.empty()) std::printf("WARNING: %s\n", done.warning.c_str());
    if (req.drive) {
        std::ofstream(dir / "drive.txt", std::ios::binary) << done.driven;
        std::printf("%s", done.driven.c_str());
    }
    events::progress(3, 3, "integrated");
    // The deliverables manifest and the final report: what the run produced and how to open it.
    {
        std::string md = "# " + (plan->project.empty() ? std::string{"Project"} : plan->project) + "\n\nRequest: " + plan->task + "\n\n## What was built\n\n| item | persona | files |\n|---|---|---|\n";
        for (const auto& it : plan->items) {
            md += "| " + it.id + " | " + it.persona + " | ";
            for (std::size_t i = 0; i < it.files.size(); ++i) md += (i ? ", " : "") + it.files[i];
            md += " |\n";
        }
        md += "\n## Verification\n\n" + done.verification + "\n\n## Run it\n\n" + done.runIt + "\n";
        {   // Quality (advisory): duplicated blocks, helpers declared twice, long functions. Never a gate; findings go into the report and qa.txt for the next iteration.
            const std::string q = qaText(qaScan(project / "src"));
            writeFile(dir / "qa.txt", q);
            md += "\n## Quality findings (advisory)\n\n" + (q.empty() ? std::string{"none\n"} : "```\n" + q + "```\n");
        }
        md += provenanceMarkdown(*plan, dir);
        if (!plan->reasons.empty()) { md += "\n## Why this split\n\n"; for (const auto& r : plan->reasons) md += "- " + r + "\n"; }
        writeFile(dir / "report.md", md);
        writeFile(dir / "deliverables.json", deliverablesJson("all " + std::to_string(plan->items.size()) + " items accepted; " + std::to_string(done.passed) + " tests pass", done.items));
    }
    std::println("INTEGRATION PASS: {} items merged, {} tests passed, page served (try: cd {} && node serve.mjs 8080)", plan->items.size(), done.passed, project.string());
    return 0;
}

}  // namespace sub0squad
