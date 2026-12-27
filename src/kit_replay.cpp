#include "sub0squad/kit_replay.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "file_util.hpp"

#include "report_json.hpp"
#include "sub0platform/file.hpp"
#include "sub0squad/kit_gate.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0squad/node.hpp"

#include <algorithm>
#include <chrono>
#include <format>
#include <map>
#include <print>
#include <sstream>

namespace sub0squad {

namespace {

namespace fs = std::filesystem;
using std::chrono::milliseconds;

constexpr milliseconds kObserveBudget{110'000};

/// One program a recorded gate ran, with what it wrote.
struct Command
{
    std::vector<std::string> argv;
    std::string cwd;
    ProcResult proc;
};

/// The commands the gate of one attempt ran (its commit checks left out), in the order first run; one that was run again keeps the later result.
[[nodiscard]] std::vector<Command> recordedCommands(const fs::path& workflow, const std::string& item, int attempt)
{
    const fs::path store = workflow / "store";
    const std::string text = files::slurp(RunStoreWriter::segmentPath(store, std::format("gate-{}-a{}", item, attempt)));
    std::vector<Command> commands;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        Command c;
        std::string outputId;
        bool precheck = false;
        try {
            json::withObject(line, [&](simdjson::ondemand::object& event) {
                simdjson::ondemand::object data = event["payload"]["data"].get_object();
                for (auto f : data) {
                    const std::string key{json::keyOf(f)};
                    if (key == "argv") { for (auto e : f.value().get_array()) c.argv.push_back(json::toString(e.value())); }
                    else if (key == "cwd") c.cwd = json::toString(f.value());
                    else if (key == "precheck") precheck = f.value().get_bool();
                    else if (key == "exitCode") c.proc.exitCode = static_cast<int>(f.value().get_int64());
                    else if (key == "timedOut") c.proc.timedOut = f.value().get_bool();
                    else if (key == "durationMs") c.proc.took = milliseconds{static_cast<std::int64_t>(f.value().get_int64())};
                    else if (key == "outputTextId") outputId = json::toString(f.value());
                }
            });
        } catch (const simdjson::simdjson_error&) { continue; }   // the header line, and anything that is not a command
        if (fs::path{c.cwd}.filename() == kWithoutWorkspace) continue;   // a check of what other items write
        // A failed test run again on its own to be told from leftovers is not part of what was judged: merging it in would count that test twice.
        if (c.argv.empty() || precheck || std::ranges::any_of(c.argv, [](const std::string& a) { return a.starts_with("--test-name-pattern="); })) continue;
        const auto body = readBody(store, outputId);
        if (!body) continue;
        c.proc.output = *body;
        const auto same = std::ranges::find(commands, c.argv, &Command::argv);
        if (same == commands.end()) commands.push_back(std::move(c));
        else *same = std::move(c);
    }
    return commands;
}

[[nodiscard]] bool isTestRun(const Command& c)
{
    return std::ranges::find(c.argv, "--test") != c.argv.end() || fs::path(c.argv.front()).filename().string().starts_with("test_") ||
           std::ranges::any_of(c.argv, [](const std::string& a) { return a.ends_with("tap.py"); });
}

/// What the recorded gate saw; false when it kept no output to judge.
[[nodiscard]] bool recordedObservation(const fs::path& workflow, const WorkItem& item, int attempt, GateObservation& seen)
{
    Execution execution;
    fs::path root;
    for (Command& c : recordedCommands(workflow, item.id, attempt)) {
        if (isTestRun(c)) {
            root = c.cwd;
            Program p;
            p.name = fs::path(c.argv.front()).filename().string();
            if (item.gate.tests.size() == 1) p.file = item.gate.tests.front();
            p.proc = std::move(c.proc);
            execution.programs.push_back(std::move(p));
        } else if (c.proc.exitCode != 0) {
            Diagnostic d;
            d.cls = FailureClass::compileError;
            d.message = c.proc.output.substr(0, 600);
            if (fs::path(c.argv.front()).filename().string().starts_with("cmake")) execution.buildErrors.push_back(std::move(d));
            else seen.precheck.push_back(std::move(d));
        }
    }
    if (!seen.precheck.empty()) return true;
    if (execution.programs.empty() && execution.buildErrors.empty()) return false;
    seen.run = reportOf(execution, root.empty() ? fs::path{"."} : root);
    return true;
}

/// Today's runner and instruments over a copy of the workspace the gate kept; "" and `seen` filled, else why it could not be done.
[[nodiscard]] std::string observedObservation(const fs::path& attemptDir, const fs::path& scratch, const KitManifest& kit, const IRunner& runner,
                                              const WorkItem& item, const fs::path& keep, GateObservation& seen, std::int64_t& ms)
{
    const fs::path kept = attemptDir / "ws";
    std::error_code ec;
    if (!fs::is_directory(kept, ec)) return "no workspace was kept";
    if (const auto missing = runner.probe(kit); !missing.empty()) return missing.front().message;
    const auto began = std::chrono::steady_clock::now();
    const fs::path root = scratch / "ws";
    (void)sub0platform::removeTree(root);
    fs::create_directories(root, ec);
    for (fs::directory_iterator it(kept, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        if (name == "build" || name == ".s0q") continue;
        fs::copy(it->path(), root / name, fs::copy_options::recursive, ec);
    }
    for (const KitFile& f : kit.files)
        if (f.role == KitFile::Role::instrument) files::writeFile(root / f.path, f.content);

    RunRequest run;
    run.kit = &kit;
    run.ws = GateWorkspace{root, {}};
    run.tests = item.gate.tests;
    run.stubRun = seen.role == Role::tests;
    run.keep = keep;
    run.deadline = Deadline{kObserveBudget};
    std::vector<std::string> mine = files::filesUnder(attemptDir / "out");
    std::ranges::sort(mine);
    if (seen.role == Role::compose) mine.clear();
    Observed now = observeWorkspace(runner, run, mine);
    ms = std::chrono::duration_cast<milliseconds>(std::chrono::steady_clock::now() - began).count();
    seen.precheck = std::move(now.precheck);
    seen.scope = std::move(now.missing);
    seen.run = std::move(now.run);
    describeSources(kit, seen, root, item.gate.tests);
    (void)sub0platform::removeTree(root);
    return {};
}

/// The workflow directories at and under `top`: those with a plan.json and a nodes directory.
[[nodiscard]] std::vector<fs::path> workflowsUnder(const fs::path& top)
{
    std::vector<fs::path> found;
    const auto take = [&](const fs::path& dir) {
        std::error_code ec;
        if (fs::is_regular_file(dir / "plan.json", ec) && fs::is_directory(WorkflowLayout{dir}.nodesDir(), ec)) found.push_back(dir);
    };
    take(top);
    std::error_code ec;
    for (fs::recursive_directory_iterator it(top, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_directory(ec)) continue;
        const std::string name = it->path().filename().string();
        if (name == WorkflowLayout::nodesDirName() || name == ".bodies" || name == "node_modules" || name == "_deps") {
            it.disable_recursion_pending();
            continue;
        }
        take(it->path());
    }
    std::ranges::sort(found);
    return found;
}

[[nodiscard]] std::vector<int> attemptsOf(const fs::path& itemDir)
{
    std::vector<int> attempts;
    std::error_code ec;
    for (fs::directory_iterator it(itemDir, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        if (const int n = WorkflowLayout::passOfDirName(name); n > 0) attempts.push_back(n);
    }
    std::ranges::sort(attempts);
    return attempts;
}

/// The test files of a tester's attempt, by path: the suite a developer can be accepted against.
using Suite = std::map<std::string, std::string>;

[[nodiscard]] Suite suiteOf(const fs::path& attemptDir, const WorkItem& item)
{
    Suite suite;
    std::error_code ec;
    for (const auto& t : item.gate.tests)
        if (fs::is_regular_file(attemptDir / "out" / t, ec)) suite.emplace(t, files::slurp(attemptDir / "out" / t));
    return suite;
}

/// Whether some developer attempt that passed its gate ran exactly this suite.
[[nodiscard]] bool acceptedAgainst(const fs::path& workflow, const Plan& plan, const Suite& suite)
{
    const RunArtefacts record = RunArtefacts::load(workflow);
    for (const WorkItem& dev : plan.items) {
        if (workOf(dev) == Work::tests || std::ranges::none_of(dev.gate.tests, [&](const std::string& t) { return suite.contains(t); })) continue;
        const fs::path itemDir = WorkflowLayout{workflow}.nodeDir(dev.id);
        for (const int attempt : attemptsOf(itemDir)) {
            const fs::path dir = itemDir / WorkflowLayout::passDirName(attempt);
            if (!record.text(artefact::gateText, {dev.id, attempt}).starts_with("GATE PASS")) continue;
            const bool same = std::ranges::all_of(dev.gate.tests, [&](const std::string& t) {
                const auto it = suite.find(t);
                return it == suite.end() || files::slurp(dir / "ws" / t) == it->second;
            });
            if (same) return true;
        }
    }
    return false;
}

void replayItem(const fs::path& workflow, const Plan& plan, const WorkItem& item, const ReplayOptions& options, const fs::path& scratch,
                const std::string& run, ReplayReport& report)
{
    const KitManifest* kit = builtinKits().find(plan.kitOf(item));
    const IRunner* runner = kit ? findRunner(kit->runner) : nullptr;
    const fs::path itemDir = WorkflowLayout{workflow}.nodeDir(item.id);
    const std::vector<int> attempts = attemptsOf(itemDir);
    const RunArtefacts record = RunArtefacts::load(workflow, item.id);
    std::map<int, std::vector<std::string>> failing;   // per attempt, for the one that follows it
    for (const int attempt : attempts) {
        const fs::path dir = itemDir / WorkflowLayout::passDirName(attempt);
        const std::string gate = record.text(artefact::gateText, {item.id, attempt});
        if (gate.empty()) {
            ++report.ungated;
            continue;
        }
        ReplayRow row;
        row.run = run;
        row.item = item.id;
        row.attempt = attempt;
        row.recorded = gate.substr(0, gate.find('\n'));
        row.recordedPass = gate.starts_with("GATE PASS");
        GateObservation seen = observationOf(item, attempt, dir);
        row.role = seen.role;
        if (seen.role != Role::tests) seen.ownTests.clear();   // no baseline run was kept: a node that wrote tests and code is judged as a developer here

        if (!runner) row.note = "no built-in kit is called '" + plan.kitOf(item) + "'";
        else if (options.observe) row.note = observedObservation(dir, scratch, *kit, *runner, item, scratch / "kept" / std::to_string(report.workflows) / item.id, seen, row.ms);
        else if (!recordedObservation(workflow, item, attempt, seen)) row.note = "no output was kept (--observe runs the workspace again)";
        else describeSources(*kit, seen, dir / "ws", item.gate.tests);
        row.judged = row.note.empty();

        if (row.judged) {
            if (const auto before = failing.find(attempt - 1); before != failing.end()) {
                GateObservation::Previous previous;
                previous.failingTests = before->second;
                const fs::path last = itemDir / WorkflowLayout::passDirName(attempt - 1) / "out";
                previous.sameFiles = std::ranges::all_of(item.files, [&](const std::string& f) { return files::slurp(dir / "out" / f) == files::slurp(last / f); });
                seen.previous = std::move(previous);
            }
            if (seen.run) failing.emplace(attempt, failingTestNames(*seen.run));
            for (const std::string& rule : report.rules) {
                JudgeRules rules = kit->judge;
                rules.testRule = rule;
                row.verdicts.push_back(judge(seen, rules));
            }
        }
        if (seen.role == Role::tests) {
            row.passesOnStub = seen.run && seen.run->leafCount() > 0 && seen.run->leafFailed() == 0;
            const Suite suite = suiteOf(dir, item);
            row.developerAccepted = !suite.empty() && acceptedAgainst(workflow, plan, suite);
            row.revised = row.recordedPass && std::ranges::any_of(attempts, [&](int later) {
                if (later <= attempt) return false;
                const Suite next = suiteOf(itemDir / WorkflowLayout::passDirName(later), item);
                return !next.empty() && next != suite;
            });
        }
        report.rows.push_back(std::move(row));
    }
}

[[nodiscard]] std::string_view roleName(Role role) { return role == Role::tests ? "tester" : role == Role::compose ? "coord" : "developer"; }

[[nodiscard]] std::string shortVerdict(const Verdict& v) { return v.outcome == Outcome::pass ? std::string{"pass"} : std::string{toString(v.cls)}; }

}  // namespace

ReplayReport replayRuns(const ReplayOptions& options)
{
    registerBuiltinRunners();
    ReplayReport report;
    report.rules = options.rules;
    if (report.rules.empty()) report.rules.assign(1, std::string{kTestRule});
    report.observed = options.observe;
    std::optional<CheckDirectory> scratch;
    if (options.observe) scratch.emplace();
    for (const fs::path& given : options.dirs) {
        const fs::path top = fs::path(given).lexically_normal();
        for (const fs::path& workflow : workflowsUnder(top)) {
            const auto plan = Plan::fromJson(readArtefact(workflow, artefact::plan, {}));
            if (!plan) continue;
            ++report.workflows;
            const std::string under = workflow.lexically_relative(top).generic_string();
            std::string name = (top.has_filename() ? top.filename() : top.parent_path().filename()).generic_string();
            if (under != ".") name += "/" + under;
            std::error_code ec;
            std::vector<std::string> items;
            for (fs::directory_iterator it(WorkflowLayout{workflow}.nodesDir(), ec), end; !ec && it != end; it.increment(ec))
                if (it->is_directory(ec)) items.push_back(it->path().filename().string());
            std::ranges::sort(items);
            for (const std::string& id : items) {
                if (const WorkItem* item = plan->find(id)) replayItem(workflow, *plan, *item, options, scratch ? scratch->path() : fs::path{}, name, report);
                else report.unplanned += static_cast<int>(attemptsOf(WorkflowLayout{workflow}.nodeDir(id)).size());
            }
        }
    }
    return report;
}

std::string replayText(const ReplayReport& report)
{
    std::string out = "| run | item | att | role | recorded |";
    for (const auto& rule : report.rules) out += " " + rule + " |";
    out += " failed/tests | dev accepted | revised |" + std::string{report.observed ? " ms |" : ""} + "\n";
    out += "|";
    const std::size_t columns = 5 + report.rules.size() + 3 + (report.observed ? 1 : 0);
    for (std::size_t i = 0; i < columns; ++i) out += "---|";
    out += "\n";
    for (const ReplayRow& row : report.rows) {
        out += std::format("| {} | {} | {} | {} | {} |", row.run, row.item, row.attempt, roleName(row.role), row.recordedPass ? "pass" : "fail");
        for (std::size_t i = 0; i < report.rules.size(); ++i) out += std::format(" {} |", i < row.verdicts.size() ? shortVerdict(row.verdicts[i]) : "-");
        const std::string counts = row.verdicts.empty() ? std::string{"-"} : std::format("{}/{}", row.verdicts.front().failed, row.verdicts.front().tests);
        out += std::format(" {} | {} | {} |", counts, row.developerAccepted ? "yes" : "", row.revised ? "yes" : "");
        if (report.observed) out += std::format(" {} |", row.ms);
        if (!row.note.empty()) out += " " + row.note;
        out += "\n";
    }

    out += std::format("\n{} workflow(s), {} attempt(s); {} without a gate.txt, {} of items no longer in the plan.\n", report.workflows, report.rows.size(),
                       report.ungated, report.unplanned);
    out += "\n| rule | tester suites judged | accepted | refused | of those: a developer was accepted against it, unrevised | suites passing wholly on the stub: refused |\n"
           "|---|---|---|---|---|---|\n";
    for (std::size_t i = 0; i < report.rules.size(); ++i) {
        int judged = 0, accepted = 0, lost = 0, vacuous = 0, vacuousRefused = 0;
        for (const ReplayRow& row : report.rows) {
            if (row.role != Role::tests || !row.judged || row.verdicts[i].outcome == Outcome::infra) continue;
            const bool passed = row.verdicts[i].outcome == Outcome::pass;
            ++judged;
            accepted += passed ? 1 : 0;
            lost += !passed && row.developerAccepted && !row.revised ? 1 : 0;
            vacuous += row.passesOnStub ? 1 : 0;
            vacuousRefused += row.passesOnStub && !passed ? 1 : 0;
        }
        out += std::format("| {} | {} | {} | {} | {} | {} of {} |\n", report.rules[i], judged, accepted, judged - accepted, lost, vacuousRefused, vacuous);
    }

    int compared = 0, agreed = 0;
    for (const ReplayRow& row : report.rows) {
        if (row.role == Role::tests || !row.judged) continue;
        ++compared;
        agreed += (row.verdicts.front().outcome == Outcome::pass) == row.recordedPass ? 1 : 0;
    }
    out += std::format("\nDeveloper attempts judged: {}, {} with the recorded pass or fail.\n", compared, agreed);

    if (!report.observed) return out;
    out += "\n| role | gates timed | median ms | worst ms |\n|---|---|---|---|\n";
    for (const Role role : {Role::code, Role::tests, Role::compose}) {
        std::vector<std::int64_t> times;
        for (const ReplayRow& row : report.rows)
            if (row.role == role && row.judged) times.push_back(row.ms);
        if (times.empty()) continue;
        std::ranges::sort(times);
        const std::size_t mid = times.size() / 2;
        const std::int64_t median = times.size() % 2 ? times[mid] : (times[mid - 1] + times[mid]) / 2;
        out += std::format("| {} | {} | {} | {} |\n", roleName(role), times.size(), median, times.back());
    }
    return out;
}

std::string replayJson(const ReplayReport& report)
{
    json::Writer w;
    w.beginObject().kv("schema", "replay-1").kvBool("observed", report.observed).key("rules").beginArray();
    for (const auto& rule : report.rules) w.str(rule);
    w.endArray().kv("workflows", report.workflows).kv("ungated", report.ungated).kv("unplanned", report.unplanned).key("rows").beginArray();
    for (const ReplayRow& row : report.rows) {
        w.beginObject().kv("run", row.run).kv("item", row.item).kv("attempt", row.attempt).kv("role", roleName(row.role)).kv("recorded", row.recorded)
            .kvBool("recordedPass", row.recordedPass).kvBool("judged", row.judged).kv("note", row.note).key("verdicts").beginArray();
        for (const Verdict& v : row.verdicts) w.str(shortVerdict(v));
        w.endArray().kvBool("passesOnStub", row.passesOnStub).kvBool("developerAccepted", row.developerAccepted).kvBool("revised", row.revised)
            .kv("ms", row.ms).endObject();
    }
    w.endArray().endObject();
    return w.take() + "\n";
}

int runKitReplay(const std::vector<std::string>& args)
{
    ReplayOptions options;
    bool asJson = false, bad = false;
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--observe") options.observe = true;
        else if (args[i] == "--json") asJson = true;
        else if (args[i] == "--rules" && i + 1 < args.size()) {
            std::istringstream in(args[++i]);
            for (std::string rule; std::getline(in, rule, ',');) {
                if (rule != kTestRule) bad = true;
                options.rules.push_back(rule);
            }
        } else if (args[i].starts_with("--")) bad = true;
        else options.dirs.emplace_back(args[i]);
    }
    if (bad || options.dirs.empty()) {
        std::println("usage: sub0squad kit replay <workflow-dir>... [--rules intent] [--observe] [--json]");
        return 2;
    }
    for (const fs::path& dir : options.dirs)
        if (const std::string refused = WorkflowLayout::checkTree(dir); !refused.empty()) { std::println(stderr, "kit replay: {}", refused); return 1; }
    for (const fs::path& dir : options.dirs)
        for (const fs::path& workflow : workflowsUnder(dir))
            if (const std::string refused = checkRecorded(workflow); !refused.empty()) { std::println(stderr, "kit replay: {}", refused); return 1; }
    const ReplayReport report = replayRuns(options);
    std::print("{}", asJson ? replayJson(report) : replayText(report));
    return report.rows.empty() ? 1 : 0;
}

}  // namespace sub0squad
