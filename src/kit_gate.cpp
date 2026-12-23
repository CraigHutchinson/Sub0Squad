#include "sub0squad/kit_gate.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0squad/paths.hpp"

#include "file_util.hpp"
#include "job_args.hpp"
#include "json_util.hpp"
#include "report_json.hpp"
#include "sub0canvas/content_id.hpp"
#include "sub0platform/file.hpp"
#include "sub0platform/proc.hpp"
#include "sub0squad/attempt_failure.hpp"
#include "sub0squad/build_id.hpp"
#include "sub0squad/contract.hpp"
#include "sub0squad/event_channel.hpp"
#include "sub0squad/fixtures.hpp"
#include "sub0squad/gate_records.hpp"
#include "sub0squad/kit_process.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/plan_checks.hpp"
#include "sub0squad/qa.hpp"

#include <algorithm>
#include <cstdio>
#include <format>
#include <print>
#include <regex>
#include <sstream>

namespace sub0squad {

namespace {

namespace fs = std::filesystem;
using std::chrono::milliseconds;
using files::copyTree;
using files::slurp;
using files::writeFile;

constexpr milliseconds kDefaultIntegrateBudget{290'000};
constexpr double kPrecheckShare = 0.2;

[[nodiscard]] fs::path attemptDirOf(const fs::path& dir, const std::string& item, int attempt)
{
    return WorkflowLayout{dir}.passDir(item, attempt);
}

[[nodiscard]] std::vector<std::string> sortedFilesUnder(const fs::path& dir)
{
    std::vector<std::string> files = files::filesUnder(dir);
    std::ranges::sort(files);
    return files;
}

[[nodiscard]] bool networkAllowed() { return sub0platform::getEnvironment("SUB0SQUAD_WEB_NETWORK").value_or("") == "1"; }

[[nodiscard]] Diagnostic finding(FailureClass cls, std::string message, std::string file = {})
{
    Diagnostic d;
    d.cls = cls;
    d.message = std::move(message);
    d.file = std::move(file);
    return d;
}

[[nodiscard]] std::expected<void, std::string> writeFiles(const std::map<std::string, std::string>& files, const fs::path& root)
{
    for (const auto& [path, content] : files)
        if (!writeFile(root / path, content)) return std::unexpected("cannot write '" + (root / path).generic_string() + "'");
    return {};
}

/// The plan, the item and its kit, as every entry point needs them.
struct Loaded
{
    Plan plan;
    const WorkItem* item = nullptr;
    KitManifest kit;
    const IRunner* runner = nullptr;
};

[[nodiscard]] std::expected<std::unique_ptr<Loaded>, std::string> load(const fs::path& dir, const std::string& itemId)
{
    registerBuiltinRunners();
    auto loaded = std::make_unique<Loaded>();
    auto plan = Plan::fromJson(slurp(dir / "plan.json"));
    if (!plan) return std::unexpected("cannot load the plan: " + plan.error());
    loaded->plan = std::move(*plan);
    if (!itemId.empty()) {
        loaded->item = loaded->plan.find(itemId);
        if (!loaded->item) return std::unexpected("there is no item '" + itemId + "' in the plan");
    }
    auto kit = kitOfItem(dir, loaded->plan, itemId);
    if (!kit) return std::unexpected(kit.error());
    loaded->kit = std::move(*kit);
    loaded->runner = findRunner(loaded->kit.runner);
    if (!loaded->runner) return std::unexpected("no runner is called '" + loaded->kit.runner + "'");
    return loaded;
}

// ---- what a run saw, kept by content ------------------------------------------------------------------------------------------

struct Seen
{
    std::vector<Diagnostic> precheck;
    std::optional<RunReport> run;
    std::optional<RunReport> baseline;   ///< the test-intent rule's run before the change (loop-core.md 5.7)
};

void writeSeen(json::Writer& w, const Seen& seen)
{
    w.key("precheck").beginArray();
    for (const auto& d : seen.precheck) json::writeDiagnostic(w, d);
    w.endArray();
    if (seen.baseline) w.kv("baseline", toJson(*seen.baseline));
    if (!seen.run) return;
    w.kv("run", toJson(*seen.run)).key("failingTests").beginArray();
    for (const auto& name : failingTestNames(*seen.run)) w.str(name);
    w.endArray();
}

/// An `observation-1` file; nullopt when there is none or it cannot be read (it is then observed again).
[[nodiscard]] std::optional<Seen> readSeen(const fs::path& file, std::vector<std::string>* failing = nullptr)
{
    const std::string text = slurp(file);
    if (text.empty()) return std::nullopt;
    Seen seen;
    std::string schema;
    try {
        bool bad = false;
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string key{json::keyOf(f)};
                if (key == "schema") schema = json::toString(f.value());
                else if (key == "precheck") { for (auto e : f.value().get_array()) seen.precheck.push_back(json::readDiagnostic(e.get_object())); }
                else if (key == "run") {
                    auto run = runReportFromJson(json::toString(f.value()));
                    if (run) seen.run = std::move(*run);
                    else bad = true;
                } else if (key == "baseline") {
                    auto run = runReportFromJson(json::toString(f.value()));
                    if (run) seen.baseline = std::move(*run);
                    else bad = true;
                } else if (key == "failingTests" && failing) {
                    for (auto e : f.value().get_array()) failing->push_back(json::toString(e.value()));
                }
            }
        });
        if (bad) return std::nullopt;
    } catch (const simdjson::simdjson_error&) { return std::nullopt; }
    if (schema != "observation-1") return std::nullopt;
    return seen;
}

/// The files of a workspace by content, as a run depends on them (the scratch directory is not part of it).
void addTree(std::string& all, const fs::path& ws)
{
    for (const auto& file : sortedFilesUnder(ws))
        if (!file.starts_with(".s0q/")) all += file + " " + sub0canvas::contentId(slurp(ws / file)) + "\n";
}

/// What a run depends on: the harness build, kit, rules, runner, network, tests and every byte of the workspace and baseline.
[[nodiscard]] std::string observationKey(const Loaded& l, const JudgeRules& rules, const fs::path& ws, const fs::path* baseline)
{
    std::string all = std::format("{}\n{}\n{}\n{}\n{}\n{}\n", buildId(), l.kit.contentHash, rules.id(), l.runner->id(), networkAllowed(), toString(workOf(*l.item)));
    for (const auto& t : l.item->gate.tests) all += "test " + t + "\n";
    addTree(all, ws);
    if (baseline) {
        all += "baseline\n";
        addTree(all, *baseline);
    }
    std::string key = sub0canvas::contentId(all);
    std::ranges::replace(key, ':', '-');
    return key;
}

/// Only what would come out the same again is kept: nothing that ran out of time and nothing the harness did wrong.
[[nodiscard]] bool keepable(const Seen& seen)
{
    for (const auto& d : seen.precheck)
        if (failureCategory(d.cls) == FailureCategory::harness || d.message.ends_with("in time") || d.message.starts_with("no time was left")) return false;
    for (const auto* run : {&seen.run, &seen.baseline})
        if (*run && ((*run)->timedOut || (*run)->infra || std::ranges::any_of((*run)->tests, &TestResult::infra))) return false;
    return true;
}

struct Timings { std::int64_t prepare = 0, precheck = 0, run = 0; };

/// Everything a verdict leaves behind: verdict.json, gate.txt, failures.txt, the mend, the accepted outputs and the job's result.
void conclude(const GateRequest& req, const Loaded* l, const GateObservation& seen, const std::string& key, const Timings& took, GateOutcome& out)
{
    Verdict& v = out.verdict;
    const fs::path attemptDir = attemptDirOf(req.workflowDir, req.itemId, req.attempt);
    const bool developer = l && writesCode(workOf(*l->item));

    if (v.outcome == Outcome::pass && req.ratchet && seen.role != Role::tests && seen.run) {
        std::vector<std::string> passed;
        for (const auto& t : seen.run->tests)
            if (t.outcome == TestOutcome::passed) passed.push_back(t.name);
        if (const std::string missing = suiteRatchet(req.workflowDir, req.itemId, passed, req.publish); !missing.empty()) {
            v.outcome = Outcome::fail;
            v.cls = FailureClass::testFailure;
            v.findings = {finding(FailureClass::testFailure, "test removed without a decision: " + missing)};
            v.forWorker = "GATE FAIL: test removed without a decision: " + missing + "\nNext: restore the test, or record the decision in suite-removals.txt.\n";
        }
    }

    const fs::path mendFile = attemptDir / "mend.json";
    if (v.outcome == Outcome::fail && developer &&
        (seen.unacceptedSections.empty() || !isUnusedConsequence(firstErrorLine(v.forWorker)))) {
        const auto start = startingFiles(l->kit, l->plan);
        out.mend = gateMend(req.workflowDir, attemptDir, *l->item, v.forWorker, [&](const std::string& file) { return contractIn(start, file); });
        if (out.mend) writeFile(mendFile, "{\"mend\":" + out.mend->toJson() + "}\n");
    }

    out.verdictFile = attemptDir / "verdict.json";
    {
        json::Writer w;
        w.beginObject().kv("item", req.itemId).kv("attempt", req.attempt);
        if (l) w.kv("kit", l->kit.id.str()).kv("kitHash", l->kit.contentHash);
        w.kv("role", seen.role == Role::tests ? "tests" : seen.role == Role::compose ? "compose" : "code");
        if (!key.empty()) w.kv("observation", std::format("{}/observation.json", WorkflowLayout::passDirName(req.attempt))).kvBool("reused", out.reused);
        if (seen.run && !seen.run->rawId.empty()) w.kv("rawId", seen.run->rawId);
        w.key("durationMs").beginObject().kv("prepare", took.prepare).kv("precheck", took.precheck).kv("run", took.run).endObject().endObject();
        std::string text = toJson(v);
        text.pop_back();   // the closing brace: the gate's context follows in the same object
        text += "," + w.take().substr(1);
        writeFile(out.verdictFile, text + "\n");
    }
    writeFile(attemptDir / "gate.txt", v.forWorker);
    if (v.outcome == Outcome::fail && developer && v.failed != 0 && v.cls != FailureClass::interfaceGap && seen.run) writeFile(attemptDir / "failures.txt", std::format("{} of {} tests failed\n{}", v.failed, v.tests, allFailuresText(*seen.run)));

    if (!req.publish) return;
    if (v.outcome == Outcome::pass && l) {
        publishAccepted(l->plan, *l->item, req.attempt, req.workflowDir, v.tests, v.failed, {{"kit", l->kit.id.str()}, {"kitHash", l->kit.contentHash}, {"gate", l->kit.runner}});
        clearAttemptFailure(attemptDir);
    } else if (v.outcome == Outcome::fail) {
        const std::string first = firstErrorLine(v.forWorker);
        recordAttemptFailure(attemptDir, "gate", v.cls,
                             v.forWorker.substr(0, v.forWorker.find('\n')) + (first.empty() || v.forWorker.starts_with(first) ? std::string{} : "\n" + first));
    }
    if (req.runDir.empty()) return;
    // A test file that failed while loading ran and failed, as far as "did any test of this item ever fail" goes.
    const bool broke = seen.run && !seen.run->loadErrors.empty();
    const bool ran = seen.run && !seen.run->timedOut && (seen.run->leafCount() > 0 || broke);
    json::Writer w;
    w.beginObject();
    if (out.mend) w.kvRaw("mend", out.mend->toJson());
    w.kvBool("testsRan", ran);
    if (ran) w.kv("tests", std::max(v.tests, broke ? 1 : 0)).kv("failed", std::max(v.failed, broke ? 1 : 0));
    w.key("verdict").beginObject().kv("outcome", v.outcome == Outcome::pass ? "pass" : v.outcome == Outcome::fail ? "fail" : "infra");
    if (v.outcome != Outcome::pass) w.kv("class", toString(v.cls));
    w.kv("tests", v.tests).kv("failed", v.failed).endObject().endObject();
    writeFile(req.runDir / "result.json", w.take() + "\n");
}

/// A directory removed when the object goes.
struct RemovedAtEnd
{
    fs::path path;
    ~RemovedAtEnd() { (void)sub0platform::removeTree(path); }
};

[[nodiscard]] std::int64_t sinceMs(std::chrono::steady_clock::time_point from)
{
    return static_cast<std::int64_t>(std::chrono::duration_cast<milliseconds>(std::chrono::steady_clock::now() - from).count());
}

/// What an earlier gate that was killed left behind: the scratch directories of this item's attempts.
void sweep(const fs::path& itemDir)
{
    std::error_code ec;
    for (fs::directory_iterator it(itemDir, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_directory(ec) || !WorkflowLayout::isPassDirName(it->path().filename().string())) continue;
        (void)sub0platform::removeTree(it->path() / "ws" / ".s0q");
        (void)sub0platform::removeTree(it->path() / "ws-pre");
        (void)sub0platform::removeTree(it->path() / "ws-base");
    }
}

/// The names the test files import from the project, one line per import ("tests/a.test.mjs imports { x, y } from ../src/f.js"), for JavaScript and
/// Python tests (a Python module is the project's when the workspace holds it). Handed to the developer so the names to provide are exact, not guessed.
[[nodiscard]] std::vector<std::string> importedLines(const fs::path& ws, const std::vector<std::string>& tests)
{
    static const std::regex js(R"(import\s*\{([^}]*)\}\s*from\s*['"]([^'"]+)['"])");
    static const std::regex py(R"(from\s+([\w.]+)\s+import\s+([\w, ]+))");
    const auto ofProject = [&](std::string module) {
        std::ranges::replace(module, '.', '/');
        std::error_code ec;
        return fs::exists(ws / (module + ".py"), ec) || fs::is_directory(ws / module, ec);
    };
    std::vector<std::string> lines;
    for (const auto& t : tests) {
        const std::string text = slurp(ws / t);
        for (std::sregex_iterator it(text.begin(), text.end(), js), end; it != end; ++it) {
            std::string names = (*it)[1].str();
            std::erase_if(names, [](char c) { return c == '\n' || c == '\r'; });
            lines.push_back(t + " imports {" + names + "} from " + (*it)[2].str());
        }
        for (std::sregex_iterator it(text.begin(), text.end(), py), end; it != end; ++it)
            if (ofProject((*it)[1].str())) lines.push_back(t + " imports " + (*it)[2].str() + " from " + (*it)[1].str());
    }
    return lines;
}

/// A test-first run on a module that already exists: the names its tests import that the contract promises and the module does not export yet are stubbed,
/// as a new module's scaffold stubs them, so the tests run and fail instead of the file failing to load. A name the contract never states is left missing.
void stubPromisedNames(const Plan& plan, const WorkItem& item, const fs::path& ws, const std::vector<std::string>& tests)
{
    static const std::regex named(R"(import\s*\{([^}]*)\}\s*from\s*['"]([^'"]+)['"])");
    static const std::regex word(R"([A-Za-z_$][\w$]*)"), entry("[^,]+");
    const auto mentions = [](const std::string& text, const std::string& name) {
        const auto part = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '$'; };
        for (std::size_t at = text.find(name); at != std::string::npos; at = text.find(name, at + 1))
            if ((at == 0 || !part(text[at - 1])) && (at + name.size() == text.size() || !part(text[at + name.size()]))) return true;
        return false;
    };
    for (const auto& t : tests) {
        const std::string text = slurp(ws / t);
        for (std::sregex_iterator it(text.begin(), text.end(), named), end; it != end; ++it) {
            const std::string path = (fs::path{t}.parent_path() / (*it)[2].str()).lexically_normal().generic_string();
            if (std::ranges::find(plan.base, path, &PlanFile::path) == plan.base.end()) continue;
            std::string source = slurp(ws / path), added;
            static const std::regex comment(R"(//[^\n]*|/\*[\s\S]*?\*/)");
            const std::string list = std::regex_replace((*it)[1].str(), comment, " ");
            for (std::sregex_iterator spec(list.begin(), list.end(), entry), last; spec != last; ++spec) {
                const std::string one = spec->str();
                std::smatch first;
                if (!std::regex_search(one, first, word)) continue;   // the name before any `as`
                const std::string name = first.str();
                const std::regex declared("export\\s+(async\\s+)?(function\\*?|const|let|var|class)\\s+" + name + "\\b|export\\s*\\{[^}]*\\b" + name + "\\b[^}]*\\}");
                if (name.find('$') == std::string::npos && !std::regex_search(source, declared) && mentions(item.card.contract, name)) added += "export function " + name + "() {}\n";
            }
            if (!added.empty()) (void)writeFile(ws / path, source + "\n" + added);
        }
    }
}

/// `deliverables.json` (`deliverables-1`).
[[nodiscard]] std::string deliverablesJson(const std::string& summary, const std::vector<DeliverableEntry>& items)
{
    json::Writer w;
    w.beginObject().kv("schema", "deliverables-1").kv("summary", summary).key("items").beginArray();
    for (const auto& i : items) {
        w.beginObject().kv("id", i.id).kv("kind", i.kind).kv("title", i.title).kv("path", i.path).kv("open", i.open);
        if (!i.run.empty()) w.kv("run", i.run);
        w.endObject();
    }
    w.endArray().endObject();
    return w.take();
}

/// The names of the tests that passed in the item's last accepted verdict: the latest earlier attempt whose verdict passed, read from what it observed.
[[nodiscard]] std::vector<std::string> lastPassingBefore(const fs::path& workflowDir, const std::string& item, int attempt)
{
    for (int earlier = attempt - 1; earlier >= 1; --earlier) {
        const fs::path dir = attemptDirOf(workflowDir, item, earlier);
        const auto verdict = verdictFromJson(slurp(dir / "verdict.json"));
        if (!verdict || verdict->outcome != Outcome::pass) continue;
        std::vector<std::string> names;
        if (const auto before = readSeen(dir / "observation.json"); before && before->run)
            for (const auto* t : before->run->leaves())
                if (t->outcome == TestOutcome::passed) names.push_back(t->name);
        return names;
    }
    return {};
}

void gate(const GateRequest& req, GateOutcome& out, std::unique_ptr<Loaded>& l, GateObservation& seen)
{
    const Deadline total{req.budget};
    const auto began = std::chrono::steady_clock::now();
    Timings took;
    std::string key;
    const fs::path attemptDir = attemptDirOf(req.workflowDir, req.itemId, req.attempt);
    std::error_code ec;
    for (const char* stale : {"mend.json", "verdict.json", "observation.json", "failures.txt"}) fs::remove(attemptDir / stale, ec);

    JudgeRules rules;
    const auto done = [&] {
        events::progress(3, 4, "judge");
        out.verdict = judge(seen, rules);
        conclude(req, l.get(), seen, key, took, out);
        if (out.verdict.outcome == Outcome::pass) events::progress(4, 4, "accepted");
    };

    auto loaded = load(req.workflowDir, req.itemId);
    if (!loaded) {
        seen.precheck = {finding(FailureClass::workspaceCorrupt, loaded.error())};
        return done();
    }
    l = std::move(*loaded);
    const WorkItem& item = *l->item;
    const bool coordinator = workOf(item) == Work::compose;   // writes nothing: its tests run over the merged outputs of its parts
    rules = l->kit.judge;
    seen = observationOf(item, req.attempt, attemptDir);
    seen.item = req.itemId;
    const fs::path mine = attemptDir / "out";
    if (req.attempt > 1) {
        const fs::path before = attemptDirOf(req.workflowDir, req.itemId, req.attempt - 1);
        GateObservation::Previous previous;
        (void)readSeen(before / "observation.json", &previous.failingTests);
        previous.sameFiles = std::ranges::all_of(item.files, [&](const std::string& f) { return slurp(mine / f) == slurp(before / "out" / f); });
        seen.previous = std::move(previous);
    }
    if (req.attempt > 1 && !seen.ownTests.empty()) seen.lastPassing = lastPassingBefore(req.workflowDir, req.itemId, req.attempt);
    ScopedRunStore store(req.workflowDir, req.itemId, req.attempt, false);
    sweep(WorkflowLayout{req.workflowDir}.nodeDir(req.itemId));

    events::progress(0, 4, "allowlist");
    if (!coordinator) {
        if (!fs::exists(mine, ec)) seen.scope.push_back(finding(FailureClass::formatError, "the agent wrote nothing"));
        else {
            for (const auto& rel : sortedFilesUnder(mine))
                if (std::ranges::find(item.files, rel) == item.files.end())
                    seen.scope.push_back(finding(FailureClass::scopeViolation, "'" + rel + "' is outside the item's editable files (" + item.files.front() + "...)", rel));
            for (const auto& f : item.files)
                if (!fs::exists(mine / f, ec) || fs::file_size(mine / f, ec) == 0)
                    seen.scope.push_back(finding(FailureClass::formatError, "expected file '" + f + "' is missing or empty", f));
        }
        if (!seen.scope.empty()) return done();
    }

    const Workspace ws{attemptDir / "ws", {}};
    fs::remove_all(ws.root, ec);
    if (const auto built = buildWorkspace(l->kit, l->plan, req.itemId, req.workflowDir, ws); !built) {
        seen.precheck = {finding(FailureClass::workspaceCorrupt, built.error())};
        return done();
    }
    if (!coordinator) copyTree(mine, ws.root);
    if (seen.role == Role::tests) stubPromisedNames(l->plan, item, ws.root, seen.ownTests);
    const ScratchDir scratch{ws};

    if (std::vector<Diagnostic> missing = l->runner->probe(l->kit); !missing.empty()) {
        seen.precheck = std::move(missing);
        return done();
    }
    if (seen.role == Role::tests)
        for (const auto& file : seen.ownTests)
            if (const std::string why = unpassablePageTest(l->plan, file, slurp(mine / file)); !why.empty()) {
                seen.precheck = {finding(FailureClass::intentMismatch, why)};
                return done();
            }
    // The test-intent rule's baseline (loop-core.md 5.7): a node that wrote tests and code has its own tests run before its change as well. A tester's own run
    // against the stubs is its baseline; a node that wrote no test has none.
    std::vector<std::string> baselineTests;
    if (!coordinator && seen.role != Role::tests)
        for (const auto& t : seen.ownTests)
            if (std::ranges::find(item.gate.tests, t) != item.gate.tests.end()) baselineTests.push_back(t);
    const Workspace baseWs{attemptDir / "ws-base", {}};
    const RemovedAtEnd baseCleanup{baseWs.root};
    std::optional<ScratchDir> baseScratch;
    if (!baselineTests.empty()) {
        fs::remove_all(baseWs.root, ec);
        if (const auto built = buildBaseline(l->kit, l->plan, req.itemId, req.workflowDir, mine, seen.ownTests, baseWs); !built) {
            seen.precheck = {finding(FailureClass::workspaceCorrupt, built.error())};
            return done();
        }
        baseScratch.emplace(baseWs);
    }
    key = observationKey(*l, rules, ws.root, baselineTests.empty() ? nullptr : &baseWs.root);
    const fs::path kept = WorkflowLayout{req.workflowDir}.nodeDir(req.itemId) / "observations" / (key + ".json");
    took.prepare = sinceMs(began);

    RunRequest run;
    run.kit = &l->kit;
    run.ws = ws;
    run.tests = item.gate.tests;
    run.network = networkAllowed();
    run.stubRun = seen.role == Role::tests;
    // Named `ws`, like an attempt's workspace: what walks a workflow's files passes over it.
    run.keep = WorkflowLayout{req.workflowDir}.nodeDir(req.itemId) / "ws";
    run.deadline = total;
    run.onPhase = [](std::string_view) { events::progress(2, 4, "test"); };

    Seen observed;
    events::progress(1, 4, "check");
    if (auto before = l->runner->reusesObservations() ? readSeen(kept) : std::nullopt) {
        observed = std::move(*before);
        out.reused = true;
    } else {
        if (!baselineTests.empty()) {   // first, so that the run a replay reads back from the store is the one after the change
            RunRequest before = run;
            before.ws = baseWs;
            before.tests = baselineTests;
            before.stubRun = true;
            before.keep = run.keep / "baseline";
            before.deadline = total.share(0.3, std::chrono::seconds(2));
            Observed base = observeWorkspace(*l->runner, before, {});
            took.run += base.runMs;
            observed.baseline = std::move(base.run);
        }
        Observed now = observeWorkspace(*l->runner, run, coordinator ? std::vector<std::string>{} : sortedFilesUnder(mine));
        took.precheck = now.precheckMs;
        took.run += now.runMs;
        if (!now.missing.empty()) {
            seen.scope = std::move(now.missing);
            return done();
        }
        observed.precheck = std::move(now.precheck);
        observed.run = std::move(now.run);
    }
    seen.precheck = observed.precheck;
    if (observed.precheck.empty()) {
        seen.run = observed.run;
        seen.baseline = observed.baseline;
    }
    {
        json::Writer w;
        w.beginObject().kv("schema", "observation-1").kv("item", req.itemId).kv("attempt", req.attempt).kv("key", key);
        writeSeen(w, observed);
        const std::string text = w.endObject().take() + "\n";
        writeFile(attemptDir / "observation.json", text);
        if (l->runner->reusesObservations() && !out.reused && keepable(observed)) writeFile(kept, text);
    }
    describeSources(seen, ws.root, item.gate.tests);
    // Shift-left per-node Chrome drive gate for web app entry nodes (owning index.html):
    // catches runtime JS errors (with stack locations) and dead/unreachable modules right at the authoring node instead of deferring to final validate.
    const bool isEntryNode = seen.role != Role::tests && std::ranges::find(item.files, "index.html") != item.files.end();
    const bool hasChromeKit = std::ranges::find(l->kit.needs, "chrome") != l->kit.needs.end();
    const bool testsGreen = seen.precheck.empty() && seen.run && seen.run->complete && seen.run->leafFailed() == 0 && seen.run->loadErrors.empty() && seen.run->buildErrors.empty();
    if (isEntryNode && hasChromeKit && testsGreen && !std::getenv("SUB0SQUAD_SKIP_ENTRY_DRIVE")) {
        RunRequest dreq;
        dreq.kit = &l->kit;
        dreq.ws = ws;
        dreq.tests = {};
        dreq.deadline = total.share(0.25, std::chrono::seconds(20));
        dreq.perStep = std::chrono::seconds(30);
        dreq.perTest = std::chrono::seconds(15);
        dreq.perCheck = std::chrono::seconds(15);
        dreq.startProgram = false;
        dreq.network = networkAllowed();
        dreq.drive = true;
        const Delivery driven = l->runner->deliver(dreq);
        if (!driven.driven.empty() && driven.driven.find("drive: not checked:") == std::string::npos) {
            writeFile(attemptDir / "drive.txt", driven.driven);
            std::error_code ec;
            if (fs::exists(ws.root / "drive.png", ec)) fs::copy_file(ws.root / "drive.png", attemptDir / "drive.png", fs::copy_options::overwrite_existing, ec);
            std::vector<std::string> entryDefects;
            if (const auto pos = driven.driven.find("drive: errors: "); pos != std::string::npos) {
                const int errs = std::atoi(driven.driven.c_str() + pos + 15);
                if (errs > 0) entryDefects.push_back(std::format("{} runtime browser error(s) on live index.html load", errs));
            }
            if (const auto pos = driven.driven.find("WARNING: unreachable/dead modules: "); pos != std::string::npos) {
                const auto eol = driven.driven.find('\n', pos);
                entryDefects.push_back(driven.driven.substr(pos, eol == std::string::npos ? std::string::npos : eol - pos));
            }
            if (!entryDefects.empty()) {
                std::string msg = "entry-node live Chrome drive check failed:";
                for (const auto& d : entryDefects) msg += "\n  - " + d;
                msg += "\n" + driven.driven;
                seen.precheck.push_back(finding(FailureClass::testFailure, std::move(msg), "index.html"));
            }
        }
    }
    done();
}

}  // namespace

GateObservation observationOf(const WorkItem& item, int attempt, const std::filesystem::path& attemptDir)
{
    GateObservation seen;
    seen.item = item.id;
    seen.attempt = attempt;
    const Work work = workOf(item);
    seen.role = work == Work::tests ? Role::tests : work == Work::compose ? Role::compose : Role::code;
    seen.minTests = item.gate.minTests;
    seen.statementIds = statementIds(item);
    for (const auto& f : item.files)
        if (isTestPath(f)) seen.ownTests.push_back(f);
    if (writesCode(work))
        if (const std::string sections = unacceptedSections(slurp(attemptDir / "fork.json")); !sections.empty()) seen.unacceptedSections = {sections};
    return seen;
}

void describeSources(GateObservation& seen, const std::filesystem::path& ws, const std::vector<std::string>& tests)
{
    if (seen.role != Role::tests) seen.importedNames = importedLines(ws, tests);
    if (seen.role == Role::tests || !seen.ownTests.empty() || !seen.statementIds.empty())
        for (const auto& t : tests) seen.testSources.push_back(slurp(ws / t));
}

std::expected<void, std::string> buildBaseline(const KitManifest& kit, const Plan& plan, const std::string& itemId, const std::filesystem::path& workflowDir,
                                               const std::filesystem::path& out, const std::vector<std::string>& ownTests, const Workspace& ws)
{
    if (auto built = buildWorkspace(kit, plan, itemId, workflowDir, ws); !built) return built;
    copyTree(WorkflowLayout{workflowDir}.acceptedDir(itemId), ws.root);   // what the node itself last had accepted
    for (const auto& t : ownTests)
        if (!writeFile(ws.root / t, slurp(out / t))) return std::unexpected("cannot write '" + (ws.root / t).generic_string() + "'");
    return {};
}

Observed observeWorkspace(const IRunner& runner, const RunRequest& request, const std::vector<std::string>& files)
{
    Observed seen;
    RunRequest run = request;
    const auto precheckBegan = std::chrono::steady_clock::now();
    if (!files.empty()) {
        run.deadline = request.deadline.share(kPrecheckShare, std::chrono::seconds(5));
        seen.precheck = runner.precheck(run, files, false);
    }
    seen.precheckMs = sinceMs(precheckBegan);
    if (!seen.precheck.empty()) return seen;
    std::error_code ec;
    for (const auto& t : request.tests)
        if (!fs::exists(run.ws.root / t, ec)) seen.missing.push_back(finding(FailureClass::formatError, "gate test file '" + t + "' does not exist in the workspace", t));
    if (!seen.missing.empty()) return seen;
    if (run.onPhase) run.onPhase("test");
    const auto runBegan = std::chrono::steady_clock::now();
    run.deadline = request.deadline.share(1.0, std::chrono::seconds(1));
    run.perTest = perTestLimit(run.deadline);
    const Execution execution = runner.execute(run);
    RunReport report = reportOf(execution, run.ws.root);
    if (!execution.buildLog.empty() && report.buildErrors.empty() && !report.timedOut && !report.infra)
        report.buildErrors = {finding(FailureClass::compileError, execution.buildLog.substr(0, 600))};
    seen.run = std::move(report);
    seen.runMs = sinceMs(runBegan);
    return seen;
}

GateOutcome runGate(const GateRequest& req)
{
    GateOutcome out;
    std::unique_ptr<Loaded> l;
    GateObservation seen;
    seen.item = req.itemId;
    seen.attempt = req.attempt;
    try {
        gate(req, out, l, seen);
    } catch (const std::exception& e) {
        GateObservation broken;
        broken.item = req.itemId;
        broken.attempt = req.attempt;
        broken.precheck = {finding(FailureClass::harnessDefect, std::string{"the gate stopped: "} + e.what())};
        out.verdict = judge(broken, JudgeRules{});
        conclude(req, nullptr, broken, {}, {}, out);
    }
    return out;
}

namespace {

/// The scratch workspace of a commit check, with `check(loaded, request, files)` run over it. A check that cannot be set up gives `refused(finding)`.
template <class Check, class Refused>
[[nodiscard]] auto checkedWorkspace(const GateRequest& req, Check&& check, Refused&& refused)
{
    auto loaded = load(req.workflowDir, req.itemId);
    if (!loaded || !(*loaded)->item) return refused(finding(FailureClass::workspaceCorrupt, loaded ? std::string{"no item is named"} : loaded.error()));
    const Loaded& l = **loaded;
    const fs::path attemptDir = attemptDirOf(req.workflowDir, req.itemId, req.attempt);
    const fs::path files = req.candidateDir.value_or(attemptDir / "out");
    std::error_code ec;
    if (!fs::exists(files, ec)) return refused(finding(FailureClass::formatError, "there are no files to check"));
    const Workspace ws{attemptDir / "ws-pre", {}};
    fs::remove_all(ws.root, ec);
    const RemovedAtEnd scratchWorkspace{ws.root};
    if (const auto built = buildWorkspace(l.kit, l.plan, req.itemId, req.workflowDir, ws); !built) return refused(finding(FailureClass::workspaceCorrupt, built.error()));
    copyTree(files, ws.root);
    ScopedRunStore store(req.workflowDir, req.itemId, req.attempt, true);
    RunRequest run;
    run.kit = &l.kit;
    run.ws = ws;
    run.deadline = Deadline{req.budget};
    run.perCheck = std::chrono::seconds(60);
    run.network = networkAllowed();
    return check(l, run, sortedFilesUnder(files));
}

}  // namespace

std::vector<Diagnostic> runPrecheck(const GateRequest& req)
{
    return checkedWorkspace(
        req, [&](const Loaded& l, const RunRequest& run, const std::vector<std::string>& files) { return l.runner->precheck(run, files, req.partial); },
        [](Diagnostic refused) { return std::vector<Diagnostic>{std::move(refused)}; });
}

std::string runPrecheckText(const GateRequest& req)
{
    return checkedWorkspace(
        req, [&](const Loaded& l, const RunRequest& run, const std::vector<std::string>& files) { return l.runner->checkText(l.runner->check(run, files, req.partial)); },
        [](const Diagnostic& refused) { return "the check could not run: " + refused.message; });
}

std::map<std::string, std::string> startingFiles(const KitManifest& kit, const Plan& plan)
{
    std::map<std::string, std::string> files;
    for (const KitFile& f : kit.files) files[f.path] = f.content;
    if (plan.scaffold.empty() && plan.base.empty())
        for (const KitFixture& fixture : builtinFixtures())
            if (fixture.isDefault && fixture.kit == kit.id)
                for (const auto& [path, content] : fixture.stubs) files[path] = content;
    for (const auto* list : {&plan.scaffold, &plan.given, &plan.base})
        for (const auto& f : *list) files[f.path] = f.content;
    return files;
}

std::string workerBrief(const KitManifest& kit, const Plan& plan)
{
    if (!plan.scaffold.empty() || !plan.base.empty()) return kit.ownScaffoldBrief.empty() ? kit.brief : kit.ownScaffoldBrief;
    for (const KitFixture& fixture : builtinFixtures())
        if (fixture.isDefault && fixture.kit == kit.id && !fixture.brief.empty()) return kit.brief + "\n" + fixture.brief;
    return kit.brief;
}

std::expected<void, std::string> buildWorkspace(const KitManifest& kit, const Plan& plan, const std::string& itemId, const std::filesystem::path& workflowDir,
                                                const Workspace& ws)
{
    if (auto written = writeFiles(startingFiles(kit, plan), ws.root); !written) return written;
    for (const auto& dep : plan.dependencyClosure(itemId)) copyTree(WorkflowLayout{workflowDir}.acceptedDir(dep), ws.root);
    return {};
}

void writeReport(const Plan& plan, const KitManifest& kit, const Delivery& delivery, const std::filesystem::path& workflowDir)
{
    std::string md = "# " + (plan.project.empty() ? std::string{"Project"} : plan.project) + "\n\nRequest: " + plan.task +
                     "\n\n## What was built\n\n| item | work | files |\n|---|---|---|\n";
    for (const auto& it : plan.items) {
        md += "| " + it.id + " | " + std::string{toString(workOf(it))} + " | ";
        for (std::size_t i = 0; i < it.files.size(); ++i) md += (i ? ", " : "") + it.files[i];
        md += " |\n";
    }
    md += "\n## Verification\n\n" + delivery.verification + "\n";
    if (!delivery.capture.empty()) {
        writeFile(workflowDir / "capture.txt", delivery.capture);
        md += "\n## The app's screen (capture)\n\n```\n" + delivery.capture + (delivery.capture.ends_with('\n') ? "" : "\n") + "```\n";
    }
    md += "\n## Run it\n\n" + delivery.runIt + "\n";
    if (kit.sourceGlob.contains("js")) {   // Quality (advisory): duplicated blocks, helpers declared twice, long functions. Never a gate.
        const std::string q = qaText(qaScan(WorkflowLayout{workflowDir}.productDir() / "src"));
        writeFile(workflowDir / "qa.txt", q);
        md += "\n## Quality findings (advisory)\n\n" + (q.empty() ? std::string{"none\n"} : "```\n" + q + "```\n");
    }
    md += provenanceMarkdown(plan, workflowDir);
    if (!plan.reasons.empty()) {
        md += "\n## Why this split\n\n";
        for (const auto& r : plan.reasons) md += "- " + r + "\n";
    }
    writeFile(workflowDir / "report.md", md);
    std::vector<DeliverableEntry> items = delivery.items;
    if (!delivery.capture.empty()) {
        const auto report = std::ranges::find(items, "report", &DeliverableEntry::id);
        items.insert(report, {"capture", "screen-capture", "The app's screen", "capture.txt", "file", {}});
    }
    writeFile(workflowDir / "deliverables.json",
              deliverablesJson(std::format("all {} items accepted; {} tests pass", plan.items.size(), delivery.passed), items));
}

/// Pin the runner's delivery manifest and retain the corresponding flat binary bundle before publishing its Canvas reference.
[[nodiscard]] static std::expected<void, std::string> publishDeliveryEvidence(const Delivery& delivery, const fs::path& workflowDir)
{
    if (delivery.evidencePath.empty()) return {};
    const fs::path relative{delivery.evidencePath};
    if (relative.is_absolute() || relative.parent_path().has_parent_path() ||
        relative.parent_path().empty() || relative.parent_path() == "." || relative.parent_path() == ".." ||
        relative.filename().empty() || relative.filename() == "." || relative.filename() == "..")
        return std::unexpected("delivery evidence must name a manifest in a product subdirectory");
    const fs::path manifest = WorkflowLayout{workflowDir}.productDir() / relative;
    const std::string body = slurp(manifest);
    if (body.empty()) return std::unexpected("delivery evidence manifest is missing or empty");
    const fs::path store = workflowDir / "store";
    const std::string bodyId = storeBody(store, body);
    if (bodyId.empty()) return std::unexpected("could not store the delivery evidence manifest");
    const fs::path bundlePath = fs::path{"artefacts"} / bodyId;
    const fs::path bundle = store / bundlePath;
    std::error_code ec;
    if (!fs::exists(bundle, ec)) {
        const fs::path pending = bundle.string() + ".pending";
        const RemovedAtEnd cleanup{pending};
        if (!sub0platform::removeTree(pending)) return std::unexpected("could not reset staged delivery evidence");
        fs::create_directories(pending, ec);
        if (ec) return std::unexpected("could not stage delivery evidence: " + ec.message());
        for (fs::directory_iterator it(manifest.parent_path(), ec), end; !ec && it != end; it.increment(ec)) {
            if (it->symlink_status(ec).type() != fs::file_type::regular)
                return std::unexpected("delivery evidence includes a non-regular file");
            fs::copy_file(it->path(), pending / it->path().filename(), ec);
            if (ec) break;
        }
        if (ec) return std::unexpected("could not copy delivery evidence: " + ec.message());
        fs::rename(pending, bundle, ec);
        if (ec) return std::unexpected("could not retain delivery evidence: " + ec.message());
    }
    if (slurp(bundle / manifest.filename()) != body)
        return std::unexpected("retained delivery evidence does not match its manifest");
    const auto segment = RunStoreWriter::segmentPath(store, "delivery-evidence");
    RunStoreWriter writer(segment, workflowDir.filename().string(), "delivery-evidence");
    json::Writer metadata;
    metadata.beginObject().kv("manifestId", bodyId).kv("bundle", bundlePath.generic_string())
        .kv("manifest", manifest.filename().string()).endObject();
    sub0canvas::ItemInput item;
    item.item = {"control", 0, "delivery-evidence", "Accepted delivery evidence", {}, {}, "delivery/evidence/" + bodyId};
    item.data = metadata.take();
    if (auto published = writer.putItem("control", "squad-kit", item); !published)
        return std::unexpected(published.error());
    return {};
}

int runIntegrate(const std::filesystem::path& workflowDir, std::chrono::milliseconds budget, bool drive, bool driveStrict)
{
    const auto fail = [](const std::string& why) {
        std::println("INTEGRATION FAIL: {}", why);
        return 1;
    };
    const Deadline total{budget};
    auto loaded = load(workflowDir, {});
    if (!loaded) return fail(loaded.error());
    const Loaded& l = **loaded;
    const fs::path project = WorkflowLayout{workflowDir}.productDir();
    std::error_code ec;
    fs::remove_all(project, ec);
    events::progress(0, 3, "merge");
    if (auto written = writeFiles(startingFiles(l.kit, l.plan), project); !written) return fail(written.error());
    for (const auto& it : l.plan.items) {
        const fs::path accepted = WorkflowLayout{workflowDir}.acceptedDir(it.id);
        if (!fs::exists(accepted, ec)) return fail("item '" + it.id + "' has no accepted output");
        copyTree(accepted, project);
    }
    if (const std::vector<Diagnostic> missing = l.runner->probe(l.kit); !missing.empty()) return fail(missing.front().message);

    RunRequest req;
    req.kit = &l.kit;
    req.ws.root = project;
    req.tests = testFilesIn(project, l.kit.testSuffix);
    req.deadline = total.share(1.0, std::chrono::seconds(1));
    req.perStep = budget * 4 / 5;
    req.perTest = std::min<milliseconds>(std::chrono::seconds(120), budget / 2);
    req.perCheck = std::min<milliseconds>(std::chrono::seconds(30), budget / 4);
    // A plan that brought no scaffold took the default fixture's stubs (startingFiles), so the integrated project is that fixture's and must do what
    // it declares; its program then needs no bare start.
    if (l.plan.scaffold.empty())
        for (const KitFixture& fixture : builtinFixtures())
            if (fixture.isDefault && fixture.kit == l.kit.id) req.acceptance = fixture.acceptance;
    req.startProgram = req.acceptance.empty();
    req.network = networkAllowed();
    req.drive = drive;
    req.onPhase = [](std::string_view phase) { events::progress(phase == "build" || phase == "test" ? 1 : 2, 3, phase); };
    const Delivery done = l.runner->deliver(req);
    const fs::path base = workflowDir / kEnhancementBase;
    if (!done.ok && fs::exists(base, ec)) {
        // An improvement never costs a working product: put back what each redone item had accepted and integrate that.
        for (fs::directory_iterator it(base, ec), end; !ec && it != end; it.increment(ec)) {
            const fs::path accepted = WorkflowLayout{workflowDir}.acceptedDir(it->path().filename().string());
            fs::remove_all(accepted, ec);
            copyTree(it->path(), accepted);
        }
        fs::remove_all(base, ec);
        std::println("ENHANCEMENT ROLLED BACK: the improved whole did not integrate ({}): {}", done.failed,
                     done.problems.empty() ? std::string{} : done.problems.front().message);
        return runIntegrate(workflowDir, budget, drive, driveStrict);
    }
    fs::remove_all(base, ec);
    if (!done.ok) {
        if (done.failed == "build") return fail("the merged project does not build:\n" + done.buildLog);
        std::string why = done.failed + ": " + (done.problems.empty() ? std::string{"the delivery checks did not finish"} : done.problems.front().message);
        if (const Program* program = done.program(done.failed)) {
            const RunReport report = parseTap(program->proc.output, fs::absolute(project).generic_string());
            if (report.leafFailed() > 0) {
                why += std::format("\n{} of {} tests failed", report.leafFailed(), report.leafCount());
                for (const auto* t : report.leaves())
                    if (t->outcome == TestOutcome::failed) why += "\nFAIL " + t->name + ": " + t->message;
            } else why += "\n" + program->proc.output.substr(0, 800);
        }
        return fail(why);
    }
    if (!done.warning.empty()) std::println("WARNING: {}", done.warning);
    if (req.drive) {
        writeFile(workflowDir / "drive.txt", done.driven);
        std::print("{}", done.driven);
        if (driveStrict && !done.driven.empty() && done.driven.find("drive: not checked:") == std::string::npos) {
            std::vector<std::string> driveDefects;
            if (const auto pos = done.driven.find("drive: errors: "); pos != std::string::npos) {
                const int errs = std::atoi(done.driven.c_str() + pos + 15);
                if (errs > 0) driveDefects.push_back(std::format("{} runtime browser error(s)", errs));
            }
            const bool hasProjectChecks = done.driven.find("\ncheck ") != std::string::npos || done.driven.starts_with("check ");
            if (done.driven.find("WARNING: low-resolution") != std::string::npos)
                driveDefects.push_back("visible <canvas> rendered at low backing-buffer resolution relative to CSS layout");
            if (!hasProjectChecks && done.driven.find("WARNING: canvas obscured") != std::string::npos)
                driveDefects.push_back("visible <canvas> remains obscured by an interactive overlay after clicking start/mode buttons");
            if (done.driven.find("WARNING: canvas blank/monochrome") != std::string::npos)
                driveDefects.push_back("visible <canvas> rendered blank/monochrome (no multi-colour scene geometry)");
            if (const auto pos = done.driven.find("WARNING: unreachable/dead modules: "); pos != std::string::npos) {
                const auto eol = done.driven.find('\n', pos);
                driveDefects.push_back(done.driven.substr(pos, eol == std::string::npos ? std::string::npos : eol - pos));
            }
            {
                std::istringstream din(done.driven);
                for (std::string line; std::getline(din, line);) {
                    if (line.starts_with("check ") && line.find(": FAIL") != std::string::npos)
                        driveDefects.push_back("project check failed: " + line);
                }
            }
            const bool anyChanged = done.driven.find(": changed") != std::string::npos;
            const bool anyNeverChanged = done.driven.find(": never changed") != std::string::npos;
            const bool domUnchanged = done.driven.find("domChanged: false") != std::string::npos;
            if (anyNeverChanged && !anyChanged && domUnchanged)
                driveDefects.push_back("interactive page remained completely static (no post-start canvas pixel change and no DOM text change after driving buttons/keys)");
            if (!driveDefects.empty()) {
                std::string msg = "system-level browser drive check failed:";
                for (const auto& d : driveDefects) msg += "\n  - " + d;
                msg += "\nSee drive.txt and drive.png:\n" + done.driven;
                return fail(msg);
            }
        }
    }
    if (auto saved = publishDeliveryEvidence(done, workflowDir); !saved) return fail(saved.error());
    writeReport(l.plan, l.kit, done, workflowDir);
    events::progress(3, 3, "integrated");
    std::println("INTEGRATION PASS: {} items merged, {} tests passed (project: {})", l.plan.items.size(), done.passed, project.string());
    return 0;
}

int runKitGate(const std::vector<std::string>& args)
{
    const JobArgs a = parseJobArgs(args);
    GateRequest req;
    req.workflowDir = jobArg(a, "workflow-dir");
    req.itemId = jobArg(a, "item");
    req.attempt = std::atoi(jobArg(a, "attempt", "1").c_str());
    req.publish = jobArg(a, "no-publish").empty();
    req.ratchet = jobArg(a, "ratchet") == "1";
    if (const std::string budget = jobArg(a, "budget-ms"); !budget.empty()) req.budget = milliseconds{std::atoll(budget.c_str())};
    req.runDir = sub0platform::getEnvironment("SUB0SQUAD_RUN_DIR").value_or("");
    if (req.workflowDir.empty() || req.itemId.empty()) {
        std::println("usage: sub0squad kit-gate --workflow-dir D --item I --attempt N [--no-publish 1] [--ratchet 1] [--budget-ms B]");
        return 1;
    }
    const GateOutcome out = runGate(req);
    std::print("{}", out.verdict.forWorker);
    if (out.mend) std::println("mend available: {} ({}) for {}", out.mend->name, out.mend->action, out.mend->symbol);
    return out.verdict.outcome == Outcome::pass ? 0 : 1;
}

int runKitIntegrate(const std::vector<std::string>& args)
{
    const JobArgs a = parseJobArgs(args);
    const std::string budget = jobArg(a, "budget-ms");
    return runIntegrate(jobArg(a, "workflow-dir"), budget.empty() ? kDefaultIntegrateBudget : milliseconds{std::atoll(budget.c_str())},
                        jobArg(a, "drive") == "1", jobArg(a, "drive-strict") == "1");
}

}  // namespace sub0squad
