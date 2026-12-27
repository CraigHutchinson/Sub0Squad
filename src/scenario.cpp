#include "sub0squad/run_record.hpp"
#include "sub0squad/scenario.hpp"
#include "sub0squad/paths.hpp"

#include "file_util.hpp"
#include "job_args.hpp"
#include "json_util.hpp"
#include "sub0squad/fixtures.hpp"
#include "sub0squad/kit_process.hpp"
#include "sub0squad/kit_gate.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0platform/proc.hpp"
#include "sub0squad/scenario_compare.hpp"

#include <print>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <thread>

namespace sub0squad {

namespace fs = std::filesystem;
using files::copyTree;
using files::slurp;
using files::writeFile;

namespace {

struct PlatformDef { const char* platform; const char* blueprint; const char* tester; const char* dev; const char* appTester; const char* appDev; };
const std::vector<PlatformDef>& platforms()
{
    static const std::vector<PlatformDef> p = {
        {"cpp", "calculator-cpp", "test-engine", "dev-engine", "test-app", "dev-app"},
        {"py", "calculator-py", "test-engine", "dev-engine", "test-app", "dev-app"},
        {"web", "calculator-web", "test-engine", "dev-engine", "test-ui", "dev-ui"},
    };
    return p;
}

enum class Start { empty, draftSyntax, draftSemantic };
/// A scenario: which item the agent works on, which items are already accepted (with the reference outputs), and the starting draft of the item (if any).
struct Def { const char* element; const char* itemKey; std::vector<const char*> acceptedKeys; Start start; bool oracleJudge; };
const std::vector<Def>& defs()
{
    static const std::vector<Def> d = {
        {"tester", "tester", {}, Start::empty, true},
        {"developer-first", "dev", {"tester"}, Start::empty, false},
        {"developer-repair-syntax", "dev", {"tester"}, Start::draftSyntax, false},
        {"developer-repair-semantic", "dev", {"tester"}, Start::draftSemantic, false},
        {"app-first", "appDev", {"appTester", "dev"}, Start::empty, false},
        {"app-repair", "appDev", {"appTester", "dev"}, Start::draftSemantic, false},
    };
    return d;
}

std::string itemId(const PlatformDef& p, const std::string& key)
{
    return key == "tester" ? p.tester : key == "dev" ? p.dev : key == "appTester" ? p.appTester : p.appDev;
}

std::string selfPath()
{
    const auto self = sub0platform::selfExecutable();
    return self.empty() ? std::string{"sub0squad"} : self.string();
}

/// The sub0squad binary the scenarios drive (its gate and agent commands). Set by the caller: a test binary linking this unit must NOT use its own path (the first
/// version read /proc/self/exe, so the test re-ran itself for every gate call: a fork bomb, 33,000 processes, the host's memory and 107,000 temp directories).
std::string& exeRef() { static std::string e; return e; }
std::string exePath() { return exeRef(); }

/// A program of a scenario, with its whole process tree ended after `seconds`.
ProcResult run(const std::vector<std::string>& argv, const fs::path& cwd, int seconds) { return runTree(argv, cwd, Deadline{std::chrono::seconds(seconds)}); }

/// Accept `exe` only if it really is the sub0squad binary (`--version` says so); also refuse to run nested inside a scenario run.
bool adoptExe(const std::string& exe, std::string& error)
{
    if (std::getenv("SUB0SQUAD_SCENARIO_ACTIVE")) { error = "refusing to run a scenario inside a scenario run"; return false; }
    sub0platform::setEnvironment("SUB0SQUAD_SCENARIO_ACTIVE", "1");   // set BEFORE anything is executed: children inherit it, so a scenario started from inside one is refused
    if (exe.empty() || !fs::exists(exe)) { sub0platform::unsetEnvironment("SUB0SQUAD_SCENARIO_ACTIVE"); error = "the sub0squad binary '" + exe + "' does not exist"; return false; }
    const ProcResult v = run({fs::absolute(exe).string(), "--version"}, ".", 10);
    if (v.exitCode != 0 || v.output.rfind("sub0squad", 0) != 0) { sub0platform::unsetEnvironment("SUB0SQUAD_SCENARIO_ACTIVE"); error = "'" + exe + "' is not the sub0squad binary (--version said: " + v.output.substr(0, 60) + ")"; return false; }
    exeRef() = fs::absolute(exe).string();   // absolute: every command changes directory before it starts
    return true;
}

/// A stray token line appended to a source file: the compile or parse slip small models make (the real 35B run: a stray `();`).
std::string breakSyntax(const std::string& text, const std::string& platform)
{
    return text + (platform == "py" ? "\ndef (:\n" : "\n();\n");
}

struct Fixture
{
    fs::path dir;
    Plan plan;
    const KitFixture* fixture = nullptr;
    const PlatformDef* platform = nullptr;
    mutable std::string lastGateOutput;   ///< what the last gate run printed: the evidence when a reference fails
    std::vector<std::string>* record = nullptr;
    std::string name;                     ///< "platform/element"
};

bool makeFixture(const PlatformDef& pd, const Def& def, const fs::path& dir, Fixture& fx, std::string& err)
{
    fx.platform = &pd;
    fx.fixture = findFixture(pd.blueprint);
    if (!fx.fixture) { err = "no blueprint"; return false; }
    auto plan = Plan::fromJson(fx.fixture->plan);
    if (!plan) { err = "blueprint: " + plan.error(); return false; }
    fx.plan = *plan;
    fx.dir = dir;
    (void)sub0platform::removeTree(dir);
    if (const auto written = writeArtefact(dir, artefact::plan, {}, fx.plan.toJson(), "scenario"); !written) { err = written.error(); return false; }
    if (const auto taken = snapshotKits(builtinKits(), dir); !taken) { err = "kits: " + taken.error(); return false; }
    for (const char* key : def.acceptedKeys) {   // the reference outputs of the items this one depends on, as if already accepted
        const WorkItem* it = fx.plan.find(itemId(pd, key));
        if (!it) { err = std::string("no item ") + itemId(pd, key); return false; }
        ProjectTexts reference;
        for (const auto& f : it->files) {
            const std::string text = fx.fixture->file(f, false);
            if (text.empty()) { err = "no reference file for " + f; return false; }
            reference[f] = text;
        }
        if (auto held = accept(dir, it->id, reference, "scenario"); !held) { err = held.error(); return false; }
        if (const auto done = writeArtefact(dir, artefact::acceptance, {it->id}, "{\"item\":\"" + it->id + "\",\"attempt\":1}", "scenario"); !done) { err = done.error(); return false; }
    }
    return true;
}

/// Run the gate on an attempt without publishing; true when it passes.
bool gatePasses(const Fixture& fx, const std::string& item, int attempt)
{
    const ProcResult c = run({exePath(), "kit-gate", "--workflow-dir", fx.dir.string(), "--item", item, "--attempt", std::to_string(attempt), "--no-publish", "1"}, fx.dir, 300);
    fx.lastGateOutput = c.output;
    if (fx.record) {
        const auto verdict = verdictFromJson(readArtefact(fx.dir, artefact::verdict, {item, attempt}));
        const std::string said = !verdict ? "no verdict" : verdict->outcome == Outcome::pass ? "pass" : std::string{toString(verdict->cls)};
        fx.record->push_back(fx.name + " " + item + " " + std::to_string(attempt) + " " + said);
    }
    return c.exitCode == 0;
}

void writeAttempt(const Fixture& fx, const std::string& item, int attempt, const std::map<std::string, std::string>& files)
{
    for (const auto& [path, text] : files) writeFile(WorkflowLayout{fx.dir}.passDir(item, attempt) / "out" / path, text);
}

std::map<std::string, std::string> referenceFiles(const Fixture& fx, const WorkItem& it, bool buggy)
{
    std::map<std::string, std::string> m;
    for (const auto& f : it.files) {
        const bool useBug = buggy && f == fx.fixture->bugTarget(it.id);
        m[f] = fx.fixture->file(f, useBug);
    }
    return m;
}

/// The judge. A tester's tests must pass the gate AND be correct: the same tests against the reference implementation must pass. Anything else: the gate.
bool judge(const Fixture& fx, const Def& def, const std::string& item, int attempt)
{
    if (!gatePasses(fx, item, attempt)) return false;
    if (!def.oracleJudge) return true;
    // Oracle: accept the candidate's tests, put the reference engine in an attempt of the engine item, and run that item's gate over both.
    const WorkItem* tester = fx.plan.find(item);
    const WorkItem* dev = fx.plan.find(fx.platform->dev);
    if (!tester || !dev) return false;
    std::error_code ec;
    ProjectTexts candidate;
    const fs::path produced = WorkflowLayout{fx.dir}.passDir(item, attempt) / "out";
    if (fs::is_directory(produced, ec))
        for (const std::string& path : files::filesUnder(produced)) candidate[path] = slurp(produced / path);
    if (!accept(fx.dir, item, candidate, "scenario")) return false;
    writeAttempt(fx, dev->id, 900, referenceFiles(fx, *dev, false));
    return gatePasses(fx, dev->id, 900);
}

/// How much of the final files differs from the draft, as a share of lines (0 = identical, 1 = everything new): the patching skill, not only the pass.
double changedShare(const std::map<std::string, std::string>& draft, const fs::path& outDir, const WorkItem& it)
{
    long total = 0, changed = 0;
    for (const auto& f : it.files) {
        std::multiset<std::string> had;
        std::istringstream d(draft.count(f) ? draft.at(f) : std::string{});
        for (std::string l; std::getline(d, l);) had.insert(l);
        std::istringstream n(slurp(outDir / f));
        for (std::string l; std::getline(n, l);) {
            ++total;
            const auto h = had.find(l);
            if (h == had.end()) ++changed; else had.erase(h);
        }
    }
    return total ? static_cast<double>(changed) / static_cast<double>(total) : 1.0;
}

struct Trial { bool generated = false, passed = false; double seconds = 0, tokensIn = 0, tokensOut = 0, changed = -1; };

double numberAfter(const std::string& text, const char* key) { const auto p = text.find(key); return p == std::string::npos ? 0.0 : std::atof(text.c_str() + p + std::string{key}.size()); }

}  // namespace

double wilsonLowerBound(int k, int n)
{
    if (n <= 0) return 0.0;
    const double z = 1.959964, p = static_cast<double>(k) / n, z2 = z * z;
    return (p + z2 / (2 * n) - z * std::sqrt((p * (1 - p) + z2 / (4 * n)) / n)) / (1 + z2 / n);
}

std::vector<ScenarioInfo> scenarioCatalogue()
{
    std::vector<ScenarioInfo> out;
    for (const auto& pd : platforms()) for (const auto& d : defs()) out.push_back({d.element, d.element, pd.platform});
    return out;
}

std::vector<std::string> scenarioSelfTest(const std::string& only, const std::string& exe, std::vector<std::string>* record)
{
    std::vector<std::string> problems;
    if (std::string err; !adoptExe(exe, err)) return {err};
    for (const auto& pd : platforms()) {
        for (const auto& d : defs()) {
            const std::string name = std::string(pd.platform) + "/" + d.element;
            if (!only.empty() && only != d.element && only != pd.platform && only != name) continue;
            Fixture fx;
            fx.record = record;
            fx.name = name;
            std::string err;
            const fs::path dir = fs::temp_directory_path() / ("s0q-scenario-" + std::string(pd.platform) + "-" + d.element + "-" + std::to_string(sub0platform::currentProcess()));
            if (!makeFixture(pd, d, dir, fx, err)) { problems.push_back(name + ": fixture: " + err); continue; }
            const std::string item = itemId(pd, d.itemKey);
            const WorkItem* it = fx.plan.find(item);
            if (!it) { problems.push_back(name + ": no item " + item); continue; }
            // 1. The starting state must not pass: a broken draft, or (a tester) a file that tests nothing.
            if (d.start == Start::empty && d.oracleJudge) {
                writeAttempt(fx, item, 1, {{it->files.front(), "// no tests\n"}});
                if (judge(fx, d, item, 1)) problems.push_back(name + ": a file with no tests passes the judge");
            } else if (d.start != Start::empty) {
                auto draft = referenceFiles(fx, *it, d.start == Start::draftSemantic);
                if (d.start == Start::draftSyntax) for (auto& [path, text] : draft) text = breakSyntax(text, pd.platform);
                writeAttempt(fx, item, 1, draft);
                if (gatePasses(fx, item, 1)) problems.push_back(name + ": the broken draft passes the gate (the scenario would pass with no agent)");
            }
            // 2. The reference solution must pass the judge.
            writeAttempt(fx, item, 2, referenceFiles(fx, *it, false));
            if (!judge(fx, d, item, 2))
                problems.push_back(name + ": the reference solution does not pass the judge (the fixture or the reference is wrong); the gate said:\n" +
                                   fx.lastGateOutput.substr(fx.lastGateOutput.size() > 1500 ? fx.lastGateOutput.size() - 1500 : 0));
            (void)sub0platform::removeTree(dir);
        }
    }
    return problems;
}

int runScenarioCommand(const std::vector<std::string>& args)
{
    if (args.empty() || args[0] == "list") {
        for (const auto& s : scenarioCatalogue()) std::println("{:<12} {}", s.platform, s.element);
        return 0;
    }
    if (args[0] == "compare") {   // two result files side by side; exit 1 when B is worse than A beyond chance, so a script can gate on it
        if (args.size() != 3) { std::println(stderr, "scenario compare A.json B.json   (each a scenario-results.json written by `scenario run --out DIR`)"); return 64; }
        const auto slurp = [](const std::string& path) { std::ifstream in(path, std::ios::binary); std::stringstream ss; ss << in.rdbuf(); return ss.str(); };
        for (int k = 1; k <= 2; ++k) if (!std::ifstream(args[static_cast<std::size_t>(k)])) { std::println(stderr, "scenario compare: cannot read {}", args[static_cast<std::size_t>(k)]); return 64; }
        const auto c = compareScenarioResults(slurp(args[1]), slurp(args[2]));
        if (!c) { std::println(stderr, "scenario compare: {}", c.error()); return 64; }
        std::fputs(c->text().c_str(), stdout);
        return c->regressions ? 1 : 0;
    }
    const std::vector<std::string> options(args.begin() + 1, args.end());
    const std::string only = jobArg(options, "only", "");
    if (args[0] == "selftest") {
        const auto problems = scenarioSelfTest(only, selfPath());
        for (const auto& p : problems) std::println("PROBLEM {}", p);
        if (problems.empty()) std::println("every scenario fixture is valid: the reference passes and the starting state does not");
        else std::println("{} problem(s)", problems.size());
        return problems.empty() ? 0 : 1;
    }
    if (args[0] != "run") { std::println(stderr, "scenario: list | selftest | run | compare A.json B.json"); return 64; }
    const std::string engine = jobArg(options, "engine", "");
    if (engine.empty()) { std::println(stderr, "scenario run: --engine is required"); return 64; }
    const int trials = std::max(1, std::atoi(jobArg(options, "trials", "10").c_str()));
    const int parallel = std::max(1, std::atoi(jobArg(options, "parallel", "2").c_str()));
    const double minLower = std::atof(jobArg(options, "min-lower", "0.6").c_str());
    const std::string executor = jobArg(options, "executor", "session");
    const std::string treatment = jobArg(options, "treatment", "baseline"), repairTurns = jobArg(options, "repair-turns", "2"), maxTokens = jobArg(options, "max-tokens", "3500");
    const std::string stance = jobArg(options, "stance", "baseline");   // stance.hpp: an arm of docs/proving/experiments.md E1
    if (stance != "baseline" && stance != "specialist") { std::println(stderr, "scenario run: --stance must be baseline or specialist"); return 64; }
    const fs::path outDir = jobArg(options, "out", "out/scenarios");
    const long baseSeed = std::atol(jobArg(options, "seed", "1000").c_str());
    if (std::string err; !adoptExe(selfPath(), err)) { std::println(stderr, "scenario run: {}", err); return 64; }
    const std::string exe = exePath();
    const ProcResult ver = run({exe, "--version"}, ".", 10);
    std::string build = ver.output;
    while (!build.empty() && (build.back() == '\n' || build.back() == ' ')) build.pop_back();

    json::Writer w;
    w.beginObject().kv("schema", "scenario-results-1").kv("build", build).kv("engine", engine).kv("treatment", treatment).kv("stance", stance).kv("executor", executor).kv("trials", trials).kv("minLower", minLower).key("results").beginArray();
    std::println("{:<12} {:<27} {:>8} {:>7} {:>7} {:>8} {:>9} {:>8}  {}", "platform", "element", "passed", "rate", "lower95", "seconds", "tokens", "changed", "verdict");
    int unreliable = 0;
    for (const auto& pd : platforms()) {
        for (const auto& d : defs()) {
            const std::string name = std::string(pd.platform) + "/" + d.element;
            if (!only.empty() && only != d.element && only != pd.platform && only != name) continue;
            const std::string item = itemId(pd, d.itemKey);
            std::vector<Trial> results(static_cast<std::size_t>(trials));
            std::atomic<int> next{0};
            const auto worker = [&]() {
                for (;;) {
                    const int i = next.fetch_add(1);
                    if (i >= trials) return;
                    Trial& t = results[static_cast<std::size_t>(i)];
                    Fixture fx;
                    std::string err;
                    const fs::path dir = outDir / "work" / (std::string(pd.platform) + "-" + d.element + "-" + std::to_string(i));
                    if (!makeFixture(pd, d, dir, fx, err)) continue;
                    const WorkItem* it = fx.plan.find(item);
                    int attempt = 1;
                    std::map<std::string, std::string> draft;
                    if (d.start != Start::empty) {   // an earlier attempt that failed: the agent's attempt 2 starts from it and the gate's own words
                        draft = referenceFiles(fx, *it, d.start == Start::draftSemantic);
                        if (d.start == Start::draftSyntax) for (auto& [path, text] : draft) text = breakSyntax(text, pd.platform);
                        writeAttempt(fx, item, 1, draft);
                        (void)gatePasses(fx, item, 1);   // writes the gate text the agent will be shown
                        attempt = 2;
                    }
                    const auto began = std::chrono::steady_clock::now();
                    const ProcResult c = run({exe, "llm-agent", "--workflow-dir", dir.string(), "--item", item, "--tier", "local", "--attempt", std::to_string(attempt), "--engine", engine + ",seed=" + std::to_string(baseSeed + i),
                                       "--max-tokens", maxTokens, "--treatment", treatment, "--stance", stance, "--repair-turns", repairTurns, "--timeout", "1700", "--executor", executor}, dir, 2400);
                    t.generated = c.exitCode == 0;
                    if (t.generated) t.passed = judge(fx, d, item, attempt);
                    t.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
                    const std::string metrics = slurp(WorkflowLayout{dir}.passDir(item, attempt) / "agent.json");
                    t.tokensIn = numberAfter(metrics, "\"tokensIn\":");
                    t.tokensOut = numberAfter(metrics, "\"tokensOut\":");
                    if (t.generated && d.start != Start::empty) t.changed = changedShare(draft, WorkflowLayout{dir}.passDir(item, attempt) / "out", *it);
                }
            };
            std::vector<std::jthread> pool;
            const int count = std::min(parallel, trials);
            pool.reserve(static_cast<std::size_t>(std::max(0, count)));
            for (int k = 0; k < count; ++k) pool.emplace_back(worker);
            int ok = 0, changedN = 0;
            double secs = 0, tok = 0, changed = 0;
            for (const auto& t : results) { ok += t.passed; secs += t.seconds; tok += t.tokensIn + t.tokensOut; if (t.changed >= 0) { changed += t.changed; ++changedN; } }
            const double lower = wilsonLowerBound(ok, trials);
            const bool reliable = lower >= minLower;
            unreliable += reliable ? 0 : 1;
            std::println("{:<12} {:<27} {:5}/{:<2} {:6.0f}% {:7.2f} {:8.0f} {:9.0f} {:>8}  {}", pd.platform, d.element, ok, trials, 100.0 * ok / trials, lower, secs / trials, tok / trials, changedN ? (std::to_string(static_cast<int>(100 * changed / changedN)) + "%").c_str() : "-", reliable ? "RELIABLE" : "not proven");
            std::fflush(stdout);
            w.beginObject().kv("platform", pd.platform).kv("element", d.element).kv("passed", ok).kv("trials", trials).kv("lower95", lower).kv("meanSeconds", secs / trials).kv("meanTokens", tok / trials)
                .kv("meanChangedShare", changedN ? changed / changedN : -1.0).kvBool("reliable", reliable).endObject();
        }
    }
    w.endArray().endObject();
    writeFile(outDir / "scenario-results.json", w.take());
    std::println("\n{} scenario(s) not proven (95% lower bound below {:.2f}); results in {}", unreliable, minLower, (outDir / "scenario-results.json").string());
    return unreliable == 0 ? 0 : 1;
}

}  // namespace sub0squad
