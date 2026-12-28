#include "sub0squad/runner.hpp"
#include "file_util.hpp"

#include "sub0platform/file.hpp"
#include "sub0platform/proc.hpp"
#include "sub0squad/paths.hpp"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <format>
#include <sstream>

namespace sub0squad {

namespace fs = std::filesystem;
using std::chrono::milliseconds;

namespace {

std::vector<std::unique_ptr<IRunner>>& runners()
{
    static std::vector<std::unique_ptr<IRunner>> all;
    return all;
}

}  // namespace

// ---- the registry -------------------------------------------------------------------------------------------------------------------

const std::vector<JourneyAction>& journeyActions(Surface::Kind surface)
{
    static const std::vector<JourneyAction> page = {
        {"wait", {}},
        {"goto", {{"url|path|query", "string"}}},
        {"click", {{"selector", "string"}}},
        {"clickText", {{"text", "string"}}},
        {"clickAt", {{"x", "number"}, {"y", "number"}}},
        {"move", {{"x", "number"}, {"y", "number"}}},
        {"drag", {{"from", "array"}, {"to", "array"}}},
        {"press", {{"key", "string"}}},
        {"hold", {{"key", "string"}}},
        {"type", {{"selector", "string"}, {"text", "value"}}},
        {"fill", {{"selector", "string"}, {"text", "value"}}},   // the test helper's word for `type`
        {"eval", {{"js", "string"}}},
        {"screenshot", {{"name", "string"}}},
        {"burst", {{"name", "string"}}},
    };
    static const std::vector<JourneyAction> window = [] {   // what a window has no way to do is left out, as is the page helper's `fill`
        std::vector<JourneyAction> out = page;
        std::erase_if(out, [](const JourneyAction& a) { return a.name == "goto" || a.name == "fill" || a.name == "eval" || a.name == "burst"; });
        return out;
    }();
    return surface == Surface::Kind::window ? window : page;
}

void registerRunner(std::unique_ptr<IRunner> runner)
{
    if (runner && !findRunner(runner->id())) runners().push_back(std::move(runner));
}

const IRunner* findRunner(std::string_view id)
{
    for (const auto& r : runners())
        if (r->id() == id) return r.get();
    return nullptr;
}

void registerBuiltinRunners()
{
    static const bool once = [] {
        registerRunner(makeNodeRunner());
        registerRunner(makeCtestRunner());
        registerRunner(makeUnittestRunner());
        registerRunner(makeMeshRunner());
        return true;
    }();
    (void)once;
}

// ---- what every runner shares -------------------------------------------------------------------------------------------------------

CheckDirectory::CheckDirectory()
{
    const std::string run = sub0platform::getEnvironment("SUB0SQUAD_RUN_DIR").value_or("");
    const fs::path base = fs::absolute((run.empty() ? RuntimePaths::fromEnvironment().stateDir : fs::path{run}) / "scratch");
    std::error_code ec;
    for (fs::path p = base; !p.empty() && !fs::exists(p, ec); p = p.parent_path()) parents_.push_back(p);
    fs::create_directories(base, ec);
    static std::atomic<unsigned> made{0};
    path_ = base / std::format("check-{}-{}", sub0platform::currentProcess(), ++made);
    (void)files::resetDir(path_);   // a killed process of the same id may have left one
}

CheckDirectory::~CheckDirectory()
{
    (void)sub0platform::removeTree(path_);
    std::error_code ec;
    for (const fs::path& p : parents_) fs::remove(p, ec);   // only while empty
}

ScratchDir::ScratchDir(const GateWorkspace& ws) : path_(fs::absolute(ws.scratchDir()))
{
    std::error_code ec;
    made_ = fs::create_directories(path_, ec);
}

ScratchDir::~ScratchDir()
{
    if (made_) (void)sub0platform::removeTree(path_);
}

milliseconds perTestLimit(const Deadline& run)
{
    return std::clamp(run.left() / 2, milliseconds{1000}, milliseconds{30'000});
}

Deadline within(const RunRequest& req, milliseconds limit)
{
    if (limit <= milliseconds::zero()) return req.deadline;
    return Deadline{std::min(limit, req.deadline.left())};
}

std::string programFor(std::string_view tool, std::string_view name)
{
    const auto found = hostTool(tool);
    return found ? found->string() : std::string{name};
}

std::vector<std::pair<std::string, std::string>> temporaryFilesIn(const fs::path& dir)
{
    return {{"TMPDIR", dir.string()}, {"TMP", dir.string()}, {"TEMP", dir.string()}};
}

std::vector<std::string> testFilesIn(const fs::path& root, std::string_view suffix)
{
    std::vector<std::string> files;
    std::error_code ec;
    for (fs::directory_iterator it(root / "tests", ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        if (it->is_regular_file(ec) && name.ends_with(suffix)) files.push_back("tests/" + name);
    }
    std::ranges::sort(files);
    return files;
}

int passedInSummary(std::string_view output)
{
    int passed = 0;
    std::istringstream in{std::string{output}};
    for (std::string line; std::getline(in, line);)
        if (line.starts_with("# pass ")) passed += std::atoi(line.c_str() + 7);
    return passed;
}

RunReport reportOf(const Execution& done, const fs::path& root)
{
    RunReport all;
    const std::string base = fs::absolute(root).generic_string();
    all.buildErrors = done.buildErrors;
    all.infra = done.infra;
    if (done.buildTimedOut) {
        all.timedOut = true;
        all.slowest = "the build";
    }
    bool rawFromFailure = false;
    for (const Program& p : done.programs) {
        RunReport one = parseTap(p.proc.output, base, p.pointFiles);
        for (TestResult& t : one.tests)
            if (t.file.empty()) t.file = p.file;   // a point that gives no location (one that passed) is still the file's that was run
        const bool ranOut = p.proc.timedOut;
        if (!ranOut && !one.infra && one.loadErrors.empty()) {
            if (!one.complete) {   // a crash, or a file that failed before any test ran
                Diagnostic d = p.noReport.value_or(Diagnostic{});
                if (d.file.empty()) d.file = p.file;
                if (d.test.empty()) d.test = p.file;
                if (d.message.empty())
                    d.message = std::format("{} ended (exit code {}) before it reported a result", p.name, p.proc.exitCode);
                one.loadErrors.push_back(std::move(d));
            } else if (p.proc.exitCode != 0 && one.leafFailed() == 0) {
                Diagnostic d;
                d.file = p.file;
                d.test = p.file;
                d.message = std::format("{} exited with code {} although no test failed", p.name, p.proc.exitCode);
                one.loadErrors.push_back(std::move(d));
            }
        }
        const bool bad = ranOut || p.proc.exitCode != 0;
        if (all.rawId.empty() || (bad && !rawFromFailure)) all.rawId = p.proc.outputId, rawFromFailure = bad;
        all.took += p.proc.took;
        std::ranges::move(one.tests, std::back_inserter(all.tests));
        std::ranges::copy(p.served, std::back_inserter(all.served));
        std::ranges::move(one.loadErrors, std::back_inserter(all.loadErrors));
        if (!all.infra) all.infra = std::move(one.infra);
        all.complete = all.complete && one.complete;
        all.note += one.note.empty() || all.note.empty() ? one.note : "\n" + one.note;
        if (ranOut && !all.timedOut) {
            all.timedOut = true;
            all.slowest = one.slowest.empty() ? p.file : one.slowest;
        }
    }
    return all;
}

const Program* Delivery::program(std::string_view name) const
{
    const auto it = std::ranges::find(programs, name, &Program::name);
    return it == programs.end() ? nullptr : &*it;
}

bool runAcceptance(const RunRequest& req, std::vector<std::string> program, Delivery& delivery)
{
    const auto stop = [&](std::string message) {
        delivery.failed = "acceptance";
        Diagnostic problem;
        problem.cls = FailureClass::testFailure;
        problem.message = std::move(message);
        delivery.problems.push_back(std::move(problem));
        return false;
    };
    if (req.acceptance.empty()) return true;
    if (program.empty()) return stop("there is no program to run");
    for (const AcceptanceRun& check : req.acceptance) {
        std::vector<std::string> argv = program;
        argv.insert(argv.end(), check.args.begin(), check.args.end());
        std::string said;
        for (const auto& arg : check.args) said += (said.empty() ? "" : " ") + arg;
        delivery.programs.push_back({"acceptance", {}, runTree(argv, req.ws.root, within(req, req.perCheck)), std::nullopt});
        const ProcResult& ran = delivery.programs.back().proc;
        if (ran.exitCode != 0 || !ran.output.contains(check.contains))
            return stop(std::format("the app gave '{}' for {} (exit {})", ran.output.substr(0, 200), said, ran.exitCode));
        if (check.capture) {
            if (ran.output.empty()) return stop(std::format("the app's output for {} is empty (exit {})", said, ran.exitCode));
            delivery.capture = ran.output;
        }
    }
    return true;
}

std::vector<Diagnostic> IRunner::probe(const KitManifest& kit) const
{
    std::vector<std::string_view> needed;
    for (const auto& tool : tools()) needed.push_back(tool);
    for (const auto& tool : kit.needs)
        if (std::ranges::find(needed, tool) == needed.end()) needed.push_back(tool);
    std::vector<Diagnostic> missing;
    for (const auto tool : needed)
        if (const auto found = hostTool(tool); !found) missing.push_back(found.error());
    return missing;
}

std::vector<Diagnostic> IRunner::precheck(const RunRequest& req, std::span<const std::string> files, bool partial) const
{
    std::vector<Diagnostic> findings;
    for (auto& fault : check(req, files, partial)) std::ranges::move(fault.findings, std::back_inserter(findings));
    return findings;
}

std::string IRunner::checkText(std::span<const CheckFault> faults) const
{
    std::string text = faultText(faults);
    if (!text.empty()) text += faultSummary();
    return text;
}

RunReport IRunner::run(const RunRequest& req) const
{
    return reportOf(execute(req), req.ws.root);
}

}  // namespace sub0squad
