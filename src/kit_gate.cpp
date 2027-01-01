#include "sub0squad/work_findings.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0squad/finding_route.hpp"
#include "sub0squad/kit_gate.hpp"
#include "part_check.hpp"
#include "sub0squad/supplied.hpp"
#include "sub0squad/enhance.hpp"
#include "sub0squad/stubs.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0squad/run_artefacts.hpp"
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
#include "sub0squad/drive_report.hpp"
#include "sub0squad/event_channel.hpp"
#include "sub0squad/finding_desk.hpp"
#include "sub0squad/fixtures.hpp"
#include "sub0squad/gate_records.hpp"
#include "sub0squad/kit_process.hpp"
#include "sub0squad/last_verdict.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/plan_checks.hpp"
#include "sub0squad/qa.hpp"
#include "sub0squad/referee.hpp"
#include "sub0squad/review.hpp"
#include "sub0squad/sandbox.hpp"
#include "sub0squad/surface.hpp"
#include "sub0squad/test_source.hpp"
#include "sub0squad/verdict.hpp"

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
    PartMount parts;
    const WorkItem* item = nullptr;
    KitManifest kit;
    const IRunner* runner = nullptr;
};

[[nodiscard]] std::expected<std::unique_ptr<Loaded>, std::string> load(const fs::path& dir, const std::string& itemId)
{
    registerBuiltinRunners();
    auto loaded = std::make_unique<Loaded>();
    auto plan = Plan::fromJson(readArtefact(dir, artefact::plan, {}));
    if (!plan) return std::unexpected("cannot load the plan: " + plan.error());
    loaded->plan = std::move(*plan);
    auto mount = resolveParts(dir, loaded->plan, PartAction::verify, {}, itemId);
    if (!mount) return std::unexpected(mount.error());
    loaded->parts = std::move(*mount);
    if ((!loaded->parts.sources.empty() || developsParts(loaded->plan)) && networkAllowed())
        return std::unexpected("disable SUB0SQUAD_WEB_NETWORK for local parts");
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

/// An `observation-1`; nullopt when there is none or it cannot be read (it is then observed again).
[[nodiscard]] std::optional<Seen> readSeen(const std::string& text, std::vector<std::string>* failing = nullptr)
{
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

/// Records one artefact of the pass being judged. What could not be written is said: the judgement stands, and its readers would find an older one.
void leave(const GateRequest& req, const ArtefactKind& kind, std::string_view text)
{
    if (const auto done = writeArtefact(req.workflowDir, kind, {req.itemId, req.attempt}, text, "gate"); !done) std::println(stderr, "gate: {}", done.error());
}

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
    if (v.outcome == Outcome::fail && developer && !v.outside &&
        (seen.unacceptedSections.empty() || !isUnusedConsequence(firstErrorLine(v.forWorker)))) {
        const auto start = startingFiles(l->kit, l->plan);
        out.mend = gateMend(req.workflowDir, attemptDir, *l->item, v.forWorker, [&](const std::string& file) { return contractIn(start, file); });
        if (out.mend) writeFile(mendFile, "{\"mend\":" + out.mend->toJson() + "}\n");
    }

    out.verdictFile = req.workflowDir / artefactPath(artefact::verdict, {req.itemId, req.attempt});
    {
        json::Writer w;
        w.beginObject().kv("item", req.itemId).kv("attempt", req.attempt);
        if (l) w.kv("kit", l->kit.id.str()).kv("kitHash", l->kit.contentHash);
        w.kv("role", seen.role == Role::tests ? "tests" : seen.role == Role::compose ? "compose" : "code");
        if (!key.empty()) w.kv("observation", std::format("{}/observation.json", WorkflowLayout::passDirName(req.attempt))).kvBool("reused", out.reused);
        if (seen.run && !seen.run->rawId.empty()) w.kv("rawId", seen.run->rawId);
        if (l && !key.empty()) {   // the tests it was judged by: a verdict holds while they stand (last_verdict.hpp)
            w.key("testIds").beginObject();
            for (const auto& [path, id] : judgedTestIds(*l->item, attemptDir / "ws")) w.kv(path, id);
            w.endObject();
            if (v.outcome == Outcome::pass) {
                w.kv("contractId", judgedContractId(l->plan, *l->item));
                const auto deps = l->plan.dependencyClosure(req.itemId);
                std::set<std::string> paths(l->item->files.begin(), l->item->files.end());
                for (const auto& dep : l->plan.items)
                    if (deps.contains(dep.id)) paths.insert(dep.files.begin(), dep.files.end());
                w.key("inputIds").beginObject();
                for (const auto& path : paths) w.kv(path, sub0canvas::contentId(slurp(attemptDir / "ws" / path)));
                w.endObject();
            }
        }
        w.key("durationMs").beginObject().kv("prepare", took.prepare).kv("precheck", took.precheck).kv("run", took.run).endObject().endObject();
        std::string text = toJson(v);
        text.pop_back();   // the closing brace: the gate's context follows in the same object
        text += "," + w.take().substr(1);
        leave(req, artefact::verdict, text + "\n");
    }
    leave(req, artefact::gateText, v.forWorker);
    if (v.outcome == Outcome::fail && developer && v.failed != 0 && v.cls != FailureClass::interfaceGap && seen.run) leave(req, artefact::failures, std::format("{} of {} tests failed\n{}", v.failed, v.tests, allFailuresText(*seen.run)));

    if (!req.publish) return;
    if (v.outcome == Outcome::pass && req.accepted) clearAttemptFailure(attemptDir);
    else if (v.outcome == Outcome::pass && l) {
        if (const auto stored = publishAccepted(l->plan, *l->item, req.attempt, req.workflowDir, v.tests, v.failed, {{"kit", l->kit.id.str()}, {"kitHash", l->kit.contentHash}, {"gate", l->kit.runner}}); !stored) {
            v.outcome = Outcome::infra;   // nothing was wrong with the work
            v.cls = FailureClass::workspaceCorrupt;
            v.forWorker = "GATE NOT RUN: " + stored.error() + "\n";
            leave(req, artefact::gateText, v.forWorker);
        } else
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
    if (ran && !broke && v.outcome == Outcome::fail && v.failed == 0 && !seen.precheck.empty() && seen.precheck.front().cls == FailureClass::testFailure) w.kvBool("refusedByDrive", true);
    w.key("verdict").beginObject().kv("outcome", v.outcome == Outcome::pass ? "pass" : v.outcome == Outcome::fail ? "fail" : "infra");
    if (v.outcome != Outcome::pass) w.kv("class", toString(v.cls));
    w.kv("tests", v.tests).kv("failed", v.failed);
    if (v.onTrial) w.kvRaw("onTrial", toJson(*v.onTrial));
    if (v.outside) w.kvRaw("outside", toJson(*v.outside));
    w.endObject().endObject();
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
        (void)sub0platform::removeTree(it->path() / kWithoutWorkspace);
    }
}

/// The names the test files import from the project, one line per import ("tests/a.test.mjs imports { x, y } from ../src/f.js"), by the kit's import form (a
/// dotted module is the project's when the workspace holds it). Handed to the developer so the names to provide are exact, not guessed.
[[nodiscard]] std::vector<std::string> importedLines(const KitManifest& kit, const fs::path& ws, const std::vector<std::string>& tests)
{
    const bool dotted = !kit.moduleFiles.empty();
    std::vector<std::string> lines;
    for (const auto& t : tests)
        for (const ImportLine& line : importsOf(kit, t, slurp(ws / t))) {
            std::error_code ec;
            if (dotted && !std::ranges::any_of(line.paths, [&](const std::string& path) { return fs::exists(ws / path, ec) || fs::is_directory((ws / path).parent_path() / fs::path{path}.stem(), ec); }))
                continue;
            std::string names;
            for (const auto& name : line.names) names += (names.empty() ? "" : ", ") + name;
            lines.push_back(t + " imports " + (dotted ? names : "{ " + names + " }") + " from " + line.module);
        }
    return lines;
}

[[nodiscard]] std::expected<void, std::string> copyAccepted(const std::map<std::string, AcceptedFile>& files, const fs::path& to)
{
    for (const auto& [path, file] : files) {
        if (!writeFile(to / path, file.text)) return std::unexpected("cannot write '" + path + "' of item '" + file.item + "'");
    }
    return {};
}

/// A test-first run on a module that already exists: the names its tests import that the contract promises and the module does not have yet are stubbed,
/// as a new module's scaffold stubs them, so the tests run and fail instead of the file failing to load. A name the contract never states is left missing.
void stubPromisedNames(const KitManifest& kit, const Plan& plan, const WorkItem& item, const fs::path& ws, const std::vector<std::string>& tests,
                       const fs::path& workflowDir, int attempt)
{
    Canvas canvas;   // the gate workspace's files the harness mends, each change a transaction
    for (const auto& t : tests)
        for (const ImportLine& line : importsOf(kit, t, slurp(ws / t))) {
            const auto path = std::ranges::find_if(line.paths, [&](const std::string& p) { return std::ranges::find(plan.base, p, &PlanFile::path) != plan.base.end(); });
            if (path == line.paths.end()) continue;
            if (!canvas.has(*path)) canvas.addFile(*path, slurp(ws / *path));
            std::vector<std::string> added;
            if (const std::string stubs = promisedStubs(kit, *path, canvas.text(*path), item.card.contract, line.names, added); !stubs.empty() && appendStubs(canvas, *path, "\n" + stubs))
                (void)writeFile(ws / *path, canvas.text(*path));
        }
    if (!canvas.log().empty()) AttemptLog(workflowDir, "mend-" + item.id, attempt).record(canvas);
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
        const auto verdict = verdictFromJson(readArtefact(workflowDir, artefact::verdict, {item, earlier}));
        if (!verdict || verdict->outcome != Outcome::pass) continue;
        std::vector<std::string> names;
        if (const auto before = readSeen(readArtefact(workflowDir, artefact::observation, {item, earlier})); before && before->run)
            for (const auto* t : before->run->leaves())
                if (t->outcome == TestOutcome::passed) names.push_back(t->name);
        return names;
    }
    return {};
}

/// The files of the plan that `item` does not write. A stub is one of the scaffold's whose writer `item`'s build does not include (`buildWorkspace`): its
/// finished text is not there, whatever has been accepted.
[[nodiscard]] std::vector<OtherFile> filesOfOthers(const Plan& plan, const WorkItem& item)
{
    std::vector<OtherFile> out;
    const auto built = plan.dependencyClosure(item.id);
    const auto add = [&](const std::string& path) {
        const auto writer = fileOwner(plan, item, path);
        if (!writer || std::ranges::contains(out, path, &OtherFile::path)) return;
        const bool finished = std::ranges::any_of(plan.items, [&](const WorkItem& other) { return built.contains(other.id) && std::ranges::contains(other.files, path); });
        const bool stub = !writer->empty() && !finished && std::ranges::contains(plan.scaffold, path, &PlanFile::path) && !std::ranges::contains(plan.base, path, &PlanFile::path);
        out.push_back({path, *writer, stub});
    };
    for (const auto* supplied : {&plan.scaffold, &plan.given})
        for (const PlanFile& file : *supplied) add(file.path);
    for (const WorkItem& other : plan.items)
        for (const std::string& file : other.files) add(file);
    return out;
}

/// Where every error is in files `seen.item` does not write: which of them fail the runner's check in the item's workspace without its work, and use none of
/// it, so are broken whatever it writes. A file that uses the item's is never shown to be: an interface the item has yet to supply looks the same. Nor is one
/// the runner cannot check by itself (a header) that no other source of the workspace uses.
void markBroken(const Loaded& l, const GateRequest& req, RunRequest run, GateObservation& seen)
{
    const std::vector<std::string> blamed = errorsInOthers(seen);
    if (blamed.empty()) return;
    run.ws = GateWorkspace{attemptDirOf(req.workflowDir, req.itemId, req.attempt) / kWithoutWorkspace, {}};
    const RemovedAtEnd cleanup{run.ws.root};
    std::error_code ec;
    (void)sub0platform::removeTree(run.ws.root);
    if (!buildWorkspace(l.kit, l.plan, req.itemId, req.workflowDir, run.ws)) return;
    run.deadline = run.deadline.share(0.5, std::chrono::seconds(5));
    std::vector<std::string> planFiles = seen.files, rest;
    for (const OtherFile& other : seen.others) {
        planFiles.push_back(other.path);
        if (!std::ranges::contains(blamed, other.path) && fs::exists(run.ws.root / other.path, ec)) rest.push_back(other.path);
    }
    const auto look = [&](const std::vector<std::string>& files) {
        bool found = false;
        for (const CheckFault& fault : l.runner->check(run, files, false))
            for (const Diagnostic& d : fault.findings) {
                const auto file = std::ranges::find(seen.others, d.file, &OtherFile::path);
                if (d.line <= 0 || file == seen.others.end() || file->broken || !std::ranges::contains(blamed, d.file)) continue;
                const auto used = filesUsed(run.ws.root, d.file, planFiles);
                if (std::ranges::any_of(used, [&](const std::string& f) { return std::ranges::contains(seen.files, f); })) continue;
                for (const std::string& f : used)
                    if (const auto writer = fileOwner(l.plan, *l.item, f); writer && !writer->empty() && !std::ranges::contains(file->uses, *writer)) file->uses.push_back(*writer);
                file->broken = found = true;
            }
        return found;
    };
    if (!look(blamed)) (void)look(rest);
}

/// The first few failed tests are run again each on its own, which also shows what the pages of that one test were given (`TestResult::served`).
/// One that then passes is failed by what the tests before it left behind (focus, field values,
/// timers): a fact neither the developer nor the tester can read from the failure, and the two answers to it are different (calc-12: eleven tests typed into
/// whatever the first had left focused). It is said, and judged as before: code that keeps state it should clear fails the same way.
void runAlone(const IRunner& runner, const RunRequest& run, RunReport& report)
{
    constexpr int kTried = 3;
    if (!report.complete || report.timedOut || report.infra) return;
    if (report.leafCount() == 1)   // it was on its own
        for (auto& only : report.tests)
            if (only.leaf && only.outcome == TestOutcome::failed) only.served = report.served;
    if (report.leafCount() < 2) return;
    int tried = 0;
    for (auto& failed : report.tests) {
        if (tried == kTried) break;
        if (!failed.leaf || failed.outcome != TestOutcome::failed || failed.file.empty()) continue;
        ++tried;
        RunRequest one = run;
        one.tests = {failed.file};
        one.only = failed.name;
        one.keep.clear();
        one.onPhase = {};
        one.deadline = run.deadline.share(0.2, std::chrono::seconds(10));
        const RunReport alone = reportOf(runner.execute(one), one.ws.root);
        if (alone.complete && !alone.timedOut && alone.leafFailed() == 1) failed.served = alone.served;
        if (!alone.complete || alone.leafFailed() != 0) continue;
        if (std::ranges::any_of(alone.tests, [&](const TestResult& t) { return t.leaf && t.name == failed.name && t.outcome == TestOutcome::passed; }))
            failed.message += " [run on its own this test PASSES: what an earlier test left behind fails it (the code is at fault if it should have cleared that)]";
    }
}

void gate(const GateRequest& req, GateOutcome& out, std::unique_ptr<Loaded>& l, GateObservation& seen)
{
    const Deadline total{req.budget};
    const auto began = std::chrono::steady_clock::now();
    Timings took;
    std::string key;
    const fs::path attemptDir = attemptDirOf(req.workflowDir, req.itemId, req.attempt);
    std::error_code ec;
    fs::remove(attemptDir / "mend.json", ec);
    for (const ArtefactKind& stale : {artefact::verdict, artefact::failures, artefact::refusals, artefact::observation})   // what an earlier check of this pass said is history
        if (const auto done = withdrawArtefact(req.workflowDir, stale, {req.itemId, req.attempt}, "gate", "the pass is judged again"); !done) std::println(stderr, "gate: {}", done.error());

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
    const fs::path mine = attemptDir / (req.accepted ? "accepted" : "out");
    if (req.accepted) {
        (void)sub0platform::removeTree(mine);
        if (const auto written = writeAccepted(req.workflowDir, req.itemId, mine); !written) {
            seen.precheck = {finding(FailureClass::workspaceCorrupt, written.error())};
            return done();
        }
    }
    // What failed under other tests is no sign that a repair changed nothing.
    if (req.attempt > 1 && ItemVerdicts{req.workflowDir, req.itemId}.at(req.attempt - 1).current()) {
        const fs::path before = attemptDirOf(req.workflowDir, req.itemId, req.attempt - 1);
        GateObservation::Previous previous;
        (void)readSeen(readArtefact(req.workflowDir, artefact::observation, {req.itemId, req.attempt - 1}), &previous.failingTests);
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
            // A file that is not the item's is left out and said: the rest of the pass is still judged.
            std::string dropped;
            for (const auto& rel : sortedFilesUnder(mine)) {
                if (l->parts.sources.contains(rel)) seen.scope.push_back(finding(FailureClass::formatError, "part is read-only: " + rel, rel));
                if (std::ranges::find(item.files, rel) == item.files.end()) dropped += rel + "\n";
            }
            if (!dropped.empty()) {
                writeFile(attemptDir / "dropped.txt", dropped);
                std::print("gate: left out, not the item's files:\n{}", dropped);
            }
            for (const auto& f : item.files)
                if (!fs::exists(mine / f, ec) || fs::file_size(mine / f, ec) == 0)
                    seen.scope.push_back(finding(FailureClass::formatError, "expected file '" + f + "' is missing or empty", f));
        }
        if (!seen.scope.empty()) return done();
    }

    const GateWorkspace ws{attemptDir / "ws", {}};
    (void)sub0platform::removeTree(ws.root);
    if (const auto built = buildWorkspace(l->kit, l->plan, req.itemId, req.workflowDir, ws); !built) {
        seen.precheck = {finding(FailureClass::workspaceCorrupt, built.error())};
        return done();
    }
    if (!coordinator)
        for (const auto& file : item.files) {
            std::error_code copyError;
            fs::create_directories((ws.root / file).parent_path(), copyError);
            fs::copy_file(mine / file, ws.root / file, fs::copy_options::overwrite_existing, copyError);
            if (copyError) {
                seen.precheck = {finding(FailureClass::workspaceCorrupt, "cannot copy '" + file + "' into the gate's workspace: " + copyError.message())};
                return done();
            }
        }
    if (seen.role == Role::tests) stubPromisedNames(l->kit, l->plan, item, ws.root, seen.ownTests, req.workflowDir, req.attempt);
    const ScratchDir scratch{ws};

    if (std::vector<Diagnostic> missing = l->runner->probe(l->kit); !missing.empty()) {
        seen.precheck = std::move(missing);
        return done();
    }
    // The static rules (refusal.hpp) refuse a test that can pass against no program when it is written, not after a developer has tried: one that opens a
    // page written later or tests a copy of the page (rows 187 and the hosted keyboard run), one that relies on what a supplied file lacks (calc-haiku-1:
    // `serve.serveStatic`; the supplied files are read only). Each refusal names its rule and line, and is kept so a repeat can be seen: a disputed rule
    // that refuses changed work for the same thing again is put on trial, and the owner judges it (calc-haiku-4: nine identical refusals, row 213).
    if (!seen.ownTests.empty()) {
        RefusedPass refused;
        refused.attempt = req.attempt;
        std::string files;
        for (const auto& file : seen.ownTests) {
            const std::string source = slurp(mine / file);
            files += file + '\0' + source + '\0';
            if (auto page = unpassablePageTest(l->plan, file, source)) refused.refusals.push_back(std::move(*page));
            for (auto& r : unsuppliedUses(l->kit, file, source)) refused.refusals.push_back(std::move(r));
            for (auto& r : skippedStepRefusals(file, source)) refused.refusals.push_back(std::move(r));
        }
        refused.filesId = sub0canvas::contentId(files);
        const std::string concerns = readArtefact(req.workflowDir, artefact::concerns, {req.itemId, req.attempt});
        for (const Refusal& r : refused.refusals)
            if (std::ranges::find(refused.disputed, r.rule) == refused.disputed.end() && disputes(concerns, r.rule)) refused.disputed.push_back(r.rule);
        leave(req, artefact::refusals, toJson(refused));
        if (!refused.refusals.empty()) {
            std::vector<RefusedPass> before;
            for (int k = 1; k < req.attempt; ++k)
                if (auto pass = refusedPassFromJson(readArtefact(req.workflowDir, artefact::refusals, {req.itemId, k}))) before.push_back(std::move(*pass));
            const auto suspect = suspectRefusal(refused, before);
            if (suspect) seen.onTrial = RuleOnTrial{suspect->refusal.rule, {suspect->attempts.begin(), suspect->attempts.end() - 1}};
            std::string why;
            for (const Refusal& r : refused.refusals) why += (why.empty() ? "" : "\n") + describe(r);
            if (std::ranges::any_of(refused.refusals, [](const Refusal& r) { return r.rule == "supplied-uses"; }))
                why += "\nThe supplied files are read only and nothing any item writes can add to them: use what they provide. If the item's acceptance asks for "
                       "something they lack, raise a CONCERN that says so.";
            if (suspect)
                why += std::format("\nYou disputed rule {} and it refused changed work for the same thing again: the owner judges the rule before another attempt. "
                                   "If they find it wrong, the attempts it refused are charged to no one.", suspect->refusal.rule);
            else
                why += "\nIf a rule has misread your file, raise a CONCERN of kind wrong that names the rule (for example `rule " + refused.refusals.front().rule +
                       "`): if it refuses your changed work for the same thing again, the owner judges the rule, and a rule found wrong charges you nothing.";
            seen.precheck = {finding(FailureClass::intentMismatch, why, refused.refusals.front().path)};
            seen.precheck.front().line = refused.refusals.front().line;
            return done();
        }
    }
    // The test-intent rule's baseline (loop-core.md 5.7): a node that wrote tests and code has its own tests run before its change as well. A tester's own run
    // against the stubs is its baseline; a node that wrote no test has none.
    std::vector<std::string> baselineTests;
    if (!coordinator && seen.role != Role::tests)
        for (const auto& t : seen.ownTests)
            if (std::ranges::find(item.gate.tests, t) != item.gate.tests.end()) baselineTests.push_back(t);
    const GateWorkspace baseWs{attemptDir / "ws-base", {}};
    const RemovedAtEnd baseCleanup{baseWs.root};
    std::optional<ScratchDir> baseScratch;
    if (!baselineTests.empty()) {
        (void)sub0platform::removeTree(baseWs.root);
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
    if (auto before = l->runner->reusesObservations() ? readSeen(slurp(kept)) : std::nullopt) {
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
        if (req.scaleBudget && req.maxBudget > req.budget && now.run && now.run->timedOut && now.precheck.empty()) {
            int declared = 0;
            for (const std::string& t : item.gate.tests) declared += static_cast<int>(testsIn(slurp(ws.root / t)).size());
            const auto nextBudget = scaledGateBudget(*now.run, declared, req.budget, req.maxBudget);
            if (nextBudget > req.budget) {
                RunRequest extended = run;
                extended.deadline = Deadline{nextBudget};
                Observed again = observeWorkspace(*l->runner, extended, {});
                took.run += again.runMs;
                if (again.run) now.run = std::move(again.run);
            }
        }
        observed.precheck = std::move(now.precheck);
        observed.run = std::move(now.run);
        if (seen.role != Role::tests && observed.run && l->kit.runner == "node-test") runAlone(*l->runner, run, *observed.run);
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
        leave(req, artefact::observation, text);
        if (l->runner->reusesObservations() && !out.reused && keepable(observed)) writeFile(kept, text);
    }
    describeSources(l->kit, seen, ws.root, item.gate.tests);
    seen.others = filesOfOthers(l->plan, item);
    if (!coordinator) markBroken(*l, req, run, seen);
    // Shift-left drive gate for the node that owns what a person opens (surface.hpp): what fails as it opens, and modules nothing reaches, are found right at
    // the authoring node instead of deferring to final validate.
    const Surface* surface = surfaceOf(l->kit);
    const bool isEntryNode = surface && seen.role != Role::tests && std::ranges::contains(item.files, surface->entryFile);
    const bool testsGreen = seen.precheck.empty() && seen.run && seen.run->complete && seen.run->leafFailed() == 0 && seen.run->loadErrors.empty() && seen.run->buildErrors.empty();
    // A passing predecessor suite cannot vouch for a skipped change test.
    if (testsGreen) {
        for (const auto& choice : item.parts) {
            if (choice.outputRef.empty()) continue;
            if (std::ranges::none_of(seen.run->tests, [&](const TestResult& t) {
                    return t.leaf && t.file == choice.test && t.outcome == TestOutcome::passed &&
                           t.name != t.file && !t.name.ends_with("/" + t.file);
                }))
                seen.precheck.push_back(finding(FailureClass::intentMismatch, "no passing change test in " + choice.test, choice.test));
        }
    }
    if (isEntryNode && testsGreen && !std::getenv("SUB0SQUAD_SKIP_ENTRY_DRIVE")) {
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
        if (surface->kind == Surface::Kind::window) (void)sub0platform::removeTree(ws.root / "build");   // made for this drive: the attempts' own build is kept apart
        // A drive that did not check the product refuses nothing here: the node's own tests passed, and the validator drives the whole product and answers for it.
        if (!driven.driven.empty()) {
            leave(req, artefact::passDrive, driven.driven);
            std::error_code ec;
            if (fs::exists(ws.root / "drive.png", ec)) fs::copy_file(ws.root / "drive.png", attemptDir / "drive.png", fs::copy_options::overwrite_existing, ec);
            std::vector<std::string> entryDefects;
            for (const DriveDefect& d : readDrive(driven.driven).defects) {
                if (d.kind == DriveDefect::Kind::runtimeErrors) entryDefects.push_back(std::format("{} {}", d.count, surface->opened));
                else if (d.kind == DriveDefect::Kind::deadModules || d.kind == DriveDefect::Kind::failedCheck) entryDefects.push_back(d.text);
            }
            if (!entryDefects.empty()) {
                std::string msg;   // what is wrong on the first line, then the report it was read from
                for (const auto& d : entryDefects) msg += (msg.empty() ? "" : "; ") + d;
                msg += std::format("\nThe {} drive of the finished item reports:\n{}", surface->driver, driven.driven);
                seen.precheck.push_back(finding(FailureClass::testFailure, std::move(msg), std::string{surface->entryFile}));
            }
        }
    }
    if (auto checked = l->parts.check(ws.root); !checked)
        seen.precheck.push_back(finding(FailureClass::workspaceCorrupt, checked.error()));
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
    seen.files = item.files;
    seen.statementIds = statementIds(item);
    for (const auto& f : item.files)
        if (isTestPath(f)) seen.ownTests.push_back(f);
    if (writesCode(work))
        if (const std::string sections = unacceptedSections(slurp(attemptDir / "fork.json")); !sections.empty()) seen.unacceptedSections = {sections};
    return seen;
}

void describeSources(const KitManifest& kit, GateObservation& seen, const std::filesystem::path& ws, const std::vector<std::string>& tests)
{
    if (seen.role != Role::tests) seen.importedNames = importedLines(kit, ws, tests);
    if (seen.role == Role::tests || !seen.ownTests.empty() || !seen.statementIds.empty())
        for (const auto& t : tests) seen.testSources.push_back(slurp(ws / t));
    for (const auto& t : tests) seen.declaredTests += declaredTestCount(slurp(ws / t));
}

std::expected<void, std::string> buildBaseline(const KitManifest& kit, const Plan& plan, const std::string& itemId, const std::filesystem::path& workflowDir,
                                               const std::filesystem::path& out, const std::vector<std::string>& ownTests, const GateWorkspace& ws)
{
    if (auto built = buildWorkspace(kit, plan, itemId, workflowDir, ws); !built) return built;
    if (auto copied = writeAccepted(workflowDir, itemId, ws.root); !copied) return copied;   // what the node itself last had accepted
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
    const GateWorkspace ws{attemptDir / "ws-pre", {}};
    (void)sub0platform::removeTree(ws.root);
    const RemovedAtEnd scratchWorkspace{ws.root};
    if (const auto built = buildWorkspace(l.kit, l.plan, req.itemId, req.workflowDir, ws); !built) return refused(finding(FailureClass::workspaceCorrupt, built.error()));
    if (const auto copied = copyTree(files, ws.root); !copied) return refused(finding(FailureClass::workspaceCorrupt, copied.error()));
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

std::string workerBrief(const KitManifest& kit, const Plan& plan, SuppliedSeen seen)
{
    // What the supplied files provide, read from them: no brief lists a helper's methods, so none can name one the helper does not have.
    const std::string supplied = seen == SuppliedSeen::told ? suppliedView(kit, SuppliedDetail::signatures, kSuppliedRoom)
                                 : suppliedFiles(kit).empty()      ? std::string{}
                                                                   : std::string{"The kit's files are in the workspace: do not recreate them."};
    // The test rule is the judge's: said once, in its words, after what the kit says of its own.
    const auto withSupplied = [&](const std::string& brief) { return onNextLine(onNextLine(brief, describeTestRule(kit)), supplied); };
    if (!plan.scaffold.empty() || !plan.base.empty()) return withSupplied(kit.ownScaffoldBrief.empty() ? kit.brief : kit.ownScaffoldBrief);
    for (const KitFixture& fixture : builtinFixtures())
        if (fixture.isDefault && fixture.kit == kit.id && !fixture.brief.empty()) return withSupplied(kit.brief + "\n" + fixture.brief);
    return withSupplied(kit.brief);
}

std::expected<void, std::string> buildWorkspace(const KitManifest& kit, const Plan& plan, const std::string& itemId, const std::filesystem::path& workflowDir,
                                                const GateWorkspace& ws)
{
    auto mount = resolveParts(workflowDir, plan, PartAction::verify, {}, itemId);
    if (!mount) return std::unexpected(mount.error());
    if (auto written = writeFiles(startingFiles(kit, plan), ws.root); !written) return written;
    if (auto written = writeFiles(mount->sources, ws.root); !written) return written;
    const auto closure = plan.dependencyClosure(itemId);
    if (auto copied = copyAccepted(acceptedFiles(plan, workflowDir, &closure), ws.root); !copied) return copied;
    return mount->check(ws.root);
}

namespace {

/// The findings of the plan review that nothing has closed, for the report; "" when there are none.
std::string openPlanFindings(const std::filesystem::path& workflowDir)
{
    const auto open = leftOpen(workflowDir);
    if (!open) return "\n## Open plan findings\n\nThey could not be read: " + open.error() + "\n";
    std::string out;
    for (const FindingRecord& record : *open) {
        const FindingEntry& raised = record.first();
        std::string item = "brief";
        for (const auto& [name, ground] : raised.grounds)
            if (name.starts_with("card-line/") && name != "card-line/brief") item = name.substr(10);
        if (const auto rule = std::ranges::find(raised.marks, MarkKind::planRule, &Mark::kind); rule != raised.marks.end()) item = rule->value.substr(0, rule->value.find(' '));   // a check of the harness is told by its name
        const std::string_view was = record.disposition == Disposition::registered ? "noted" : record.carriedBy ? "given to its author with the plan" : "to be put right";
        out += std::format("- `{}` ({}, {}): {}\n", item, record.id, was, raised.text);
    }
    return out.empty() ? out : "\n## Open plan findings\n\nThe plan review and the checks of the plan raised these, and nothing on record says that they are settled:\n" + out;
}

}  // namespace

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
    if (usesParts(plan)) {
        md += "\n## Module decisions\n\n";
        for (const auto& item : plan.items)
            for (const auto& choice : item.parts) {
                md += "- " + item.id + " " + choice.decision + " `" + choice.module + "` " + choice.reason + "\n";
                if (!choice.outputRef.empty()) {
                    md += "  Proposed release `" + choice.outputRef + "` awaits operator capture.\n";
                    if (!choice.ref.empty()) md += "  Based on `" + choice.ref + "` at `" + choice.sha256 + "`.\n";
                    if (!choice.migration.empty()) md += "  Migration guidance follows. " + choice.migration + "\n";
                } else if (!choice.ref.empty()) md += "  Producer tests passed for `" + choice.ref + "` at `" + choice.sha256 + "`.\n";
                if (!choice.test.empty()) md += std::string(choice.outputRef.empty() ? "  Consumer" : "  Change") + " test passed in `" + choice.test + "`.\n";
                for (const auto& why : choice.rejected) md += "  - Rejected " + why + "\n";
            }
    }
    std::string gaps;
    for (const auto& it : plan.items)
        for (const SetAside& gap : openGaps(workflowDir, plan, it.id)) gaps += "- `" + gap.name + "` (" + gap.file + ", checks " + it.id + "): " + gap.why + "\n";
    if (!gaps.empty()) md += "\n## Known gaps\n\nThese tests were set aside, so nothing checks what they cover:\n" + gaps;
    md += openPlanFindings(workflowDir);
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
    for (const auto& [path, _] : l.parts.sources)
        if (fs::exists(fs::symlink_status(workflowDir / "repairs" / path)))
            return fail("repair would overwrite locked part: " + path);
    for (const auto& [name, package] : l.parts.selected) {
        try { (void)checkLibraryPart(workflowDir, package, l.parts); }
        catch (const std::exception& e) { return fail("producer checks for " + name + ": " + e.what()); }
        std::println("PART PASS: {} {} ({} tests)", name, package.revision.digest(), package.revision.tests);
    }
    std::error_code ec;
    (void)sub0platform::removeTree(project);
    events::progress(0, 3, "merge");
    if (auto written = writeFiles(startingFiles(l.kit, l.plan), project); !written) return fail(written.error());
    if (auto written = writeFiles(l.parts.sources, project); !written) return fail(written.error());
    for (const auto& it : l.plan.items)
        if (!hasAccepted(workflowDir, it.id)) return fail("item '" + it.id + "' has no accepted output");
    const auto accepted = acceptedFiles(l.plan, workflowDir);
    if (const auto copied = copyAccepted(accepted, project); !copied) return fail(copied.error());
    if (const fs::path repairs = workflowDir / "repairs"; fs::exists(repairs, ec))
        for (const std::string& path : files::filesUnder(repairs))
            if (!accepted.contains(path))
                if (!writeFile(project / path, slurp(repairs / path))) return fail("cannot lay the validated repair of '" + path + "' over the product");
    if (auto checked = l.parts.check(project); !checked) return fail(checked.error());
    for (const auto& item : l.plan.items) {
        for (const auto& choice : item.parts) {
            if (choice.decision != "reuse" || l.kit.id.str() == "web/app@1") continue;
            auto owners = l.plan.dependencyClosure(item.id);
            owners.insert(item.id);
            bool imported = false;
            for (const auto& [path, file] : accepted) {
                if (!owners.contains(file.item) || isTestPath(path)) continue;
                for (const auto& line : importsOf(l.kit, path, file.text))
                    if (std::ranges::contains(line.paths, choice.module)) imported = true;
            }
            if (!imported) return fail("no named import of " + choice.module + " in consumer " + item.id);
        }
    }
    if (const std::vector<Diagnostic> missing = l.runner->probe(l.kit); !missing.empty()) return fail(missing.front().message);

    RunRequest req;
    req.kit = &l.kit;
    req.ws.root = project;
    req.tests = testFilesIn(project, l.kit.testSuffix);
    std::optional<PartStage> evidence;
    if (!l.parts.sources.empty() && l.kit.id.str() == "web/app@1") {
        evidence.emplace(workflowDir);
        req.browserCoverage = fs::absolute(evidence->path / "calls");
    }
    req.deadline = total.share(1.0, std::chrono::seconds(1));
    req.perStep = budget * 4 / 5;
    req.perTest = std::min<milliseconds>(std::chrono::seconds(120), budget / 2);
    req.perCheck = std::min<milliseconds>(std::chrono::seconds(30), budget / 4);
    // A plan that brought no scaffold took the default fixture's stubs (startingFiles), so the integrated project is that fixture's and must do what
    // it declares; its program then needs no bare start.
    if (l.plan.scaffold.empty() && l.parts.sources.empty())
        for (const KitFixture& fixture : builtinFixtures())
            if (fixture.isDefault && fixture.kit == l.kit.id) req.acceptance = fixture.acceptance;
    req.startProgram = req.acceptance.empty();
    req.network = networkAllowed();
    req.drive = drive;
    req.onPhase = [](std::string_view phase) { events::progress(phase == "build" || phase == "test" ? 1 : 2, 3, phase); };
    Delivery done = l.runner->deliver(req);
    const auto failedPart = [&](std::string why) {
        done.ok = false;
        done.failed = "parts";
        done.problems.insert(done.problems.begin(), Diagnostic{});
        done.problems.front().message = std::move(why);
    };
    if (auto checked = l.parts.check(project); !checked) failedPart(checked.error());
    if (done.ok && evidence) {
        std::istringstream calls(slurp(req.browserCoverage));
        std::set<std::string> seen;
        for (std::string line; std::getline(calls, line);) seen.insert(line);
        for (const auto& item : l.plan.items)
            for (const auto& choice : item.parts) {
                if (choice.decision != "reuse") continue;
                if (!seen.contains(choice.test + "\t" + choice.module))
                    failedPart(choice.test + " did not exercise " + choice.module + " in the browser");
            }
    }
    const fs::path base = workflowDir / kEnhancementBase;
    if (!done.ok && fs::exists(base, ec)) {
        // An improvement never costs a working product: put back what each redone item had accepted and integrate that.
        for (fs::directory_iterator it(base, ec), end; !ec && it != end; it.increment(ec)) {
            if (const auto restored = restoreAccepted(workflowDir, it->path().filename().string(), it->path(), "enhancement rolled back"); !restored)
                return fail("the enhancement could not be taken back (what had passed is listed under enhancement-base): " + restored.error());
        }
        (void)sub0platform::removeTree(base);
        noteEnhancementRolledBack(workflowDir);
        std::println("ENHANCEMENT ROLLED BACK: the improved whole did not integrate ({}): {}", done.failed,
                     done.problems.empty() ? std::string{} : done.problems.front().message);
        return runIntegrate(workflowDir, budget, drive, driveStrict);
    }
    (void)sub0platform::removeTree(base);
    if (!done.ok) {
        if (done.failed == "build") return fail("the merged project does not build:\n" + done.buildLog);
        std::string why = done.failed + ": " + (done.problems.empty() ? std::string{"the delivery checks did not finish"} : done.problems.front().message);
        if (const Program* program = done.program(done.failed)) {
            const RunReport report = parseTap(program->proc.output, fs::absolute(project).generic_string(), program->pointFiles);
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
        (void)keepArtefact(workflowDir, artefact::drive, {}, done.driven, "gate");
        std::print("{}", done.driven);
        const DriveReading seen = readDrive(done.driven);
        const Surface* surface = surfaceOf(l.kit);
        const std::string drove = surface ? surface->driveWord() : std::string{"browser"};
        if (driveStrict) {
            std::string defects;
            for (const DriveDefect& d : seen.defects)
                if (d.kind != DriveDefect::Kind::measured) defects += "\n  - " + d.text;   // a measurement is the validator's to confirm and repair
            if (!defects.empty()) return fail("system-level " + drove + " drive check failed:" + defects + "\nSee drive.txt and drive.png:\n" + done.driven);
            if (!seen.notChecked.empty()) {   // asked to be checked and was not: no pass, and no fault of the product's to send back
                (void)publishResult(R"({"failureClass":"harness_defect"})");
                return fail("the " + drove + " drive did not check the product: " + seen.notChecked);
            }
        }
    }
    if (auto saved = publishDeliveryEvidence(done, workflowDir); !saved) return fail(saved.error());
    writeReport(l.plan, l.kit, done, workflowDir);
    events::progress(3, 3, "integrated");
    std::println("INTEGRATION PASS: {} items merged, {} tests passed (project: {})", l.plan.items.size(), done.passed, project.string());
    return 0;
}

std::expected<void, std::string> keepValidated(const fs::path& workflowDir, const Plan& plan, const std::set<std::string>& repaired)
{
    const fs::path project = WorkflowLayout{workflowDir}.productDir();
    auto mount = resolveParts(workflowDir, plan);
    if (!mount) return std::unexpected(mount.error());
    if (auto checked = mount->check(project); !checked) return checked;
    const auto accepted = acceptedFiles(plan, workflowDir);
    const auto kit = kitOfItem(workflowDir, plan, "");
    if (!kit) return std::unexpected(kit.error());
    const auto starting = startingFiles(*kit, plan);
    std::error_code ec;
    for (const std::string& path : repaired) {
        if (mount->sources.contains(path)) continue;
        if (!fs::is_regular_file(project / path, ec)) continue;
        const auto owned = accepted.find(path);
        const std::string text = slurp(project / path);
        if (const auto start = starting.find(path); owned == accepted.end() && start != starting.end() && start->second == text) continue;   // rolled back
        if (owned != accepted.end()) {
            if (owned->second.text != text)
                if (auto kept = amendAccepted(workflowDir, owned->second.item, path, text, "validator"); !kept) return kept;
        } else if (const fs::path to = workflowDir / "repairs" / path; slurp(to) != text && !writeFile(to, text))
            return std::unexpected("cannot keep the validated repair of '" + path + "'");
    }
    // Staged and swapped: a validator killed while copying must not leave half a product to be put back as the validated one.
    const fs::path staged = workflowDir / "validated-product.next";
    (void)sub0platform::removeTree(staged);
    if (auto copied = copyTree(project, staged); !copied) return copied;
    (void)sub0platform::removeTree(workflowDir / "validated-product");
    fs::rename(staged, workflowDir / "validated-product", ec);
    if (ec) return std::unexpected("cannot keep the validated product: " + ec.message());
    // The report of what was proved, to be delivered again if a later improvement is taken back.
    for (const char* name : {"report.md", "deliverables.json"})
        if (fs::is_regular_file(workflowDir / name, ec) && !writeFile(workflowDir / (std::string{"validated-"} + name), slurp(workflowDir / name)))
            return std::unexpected(std::string{"cannot keep the validated "} + name);
    if (const std::string said = readArtefact(workflowDir, artefact::validationReport, {}); !said.empty() && !writeFile(workflowDir / "validated-validation-report.md", said))
        return std::unexpected("cannot keep the validation report of the validated product");
    fs::remove(workflowDir / kEnhancementUnproved, ec);
    return {};
}

std::expected<bool, std::string> restoreValidated(const fs::path& workflowDir, const Plan& plan, std::string_view keepAs, const std::vector<std::string>& discarded)
{
    const fs::path kept = workflowDir / "validated-product";
    std::error_code ec;
    if (!fs::exists(workflowDir / kEnhancementUnproved, ec) || !fs::exists(kept, ec)) return false;
    auto mount = resolveParts(workflowDir, plan);
    if (!mount) return std::unexpected(mount.error());
    if (auto checked = mount->check(kept); !checked) return std::unexpected(checked.error());
    const fs::path project = WorkflowLayout{workflowDir}.productDir();
    if (!keepAs.empty()) {
        (void)sub0platform::removeTree(workflowDir / keepAs);
        if (auto copied = copyTree(project, workflowDir / keepAs); !copied) return std::unexpected(copied.error());
    }
    (void)sub0platform::removeTree(project);
    if (auto copied = copyTree(kept, project); !copied) return std::unexpected(copied.error());
    for (const auto& [path, file] : acceptedFiles(plan, workflowDir))
        if (fs::is_regular_file(kept / path, ec) && file.text != slurp(kept / path))
            if (!amendAccepted(workflowDir, file.item, path, slurp(kept / path), "harness"))
                return std::unexpected("cannot put back '" + path + "' of item '" + file.item + "'");
    fs::remove(workflowDir / kEnhancementUnproved, ec);
    // The reports are of what is delivered again, and say what was taken back and why.
    std::string taken = "\n## Enhancement taken back\n\nAn improved version did not pass validation. What is delivered, and what this report describes, is the version validated before it.\n";
    if (!discarded.empty()) {
        taken += "\nWhat did not pass in the version taken back:\n\n";
        for (const std::string& one : discarded) taken += "- " + one + "\n";
    }
    for (const char* name : {"report.md", "deliverables.json"}) {
        const fs::path was = workflowDir / (std::string{"validated-"} + name);
        if (!fs::is_regular_file(was, ec)) continue;
        if (!writeFile(workflowDir / name, slurp(was) + (std::string_view{name} == "report.md" ? taken : std::string{})))
            return std::unexpected(std::string{"cannot put back "} + name);
    }
    if (const std::string was = slurp(workflowDir / "validated-validation-report.md"); !was.empty())
        (void)keepArtefact(workflowDir, artefact::validationReport, {}, was + taken, "harness");
    noteEnhancementRolledBack(workflowDir);
    return true;
}

std::chrono::milliseconds scaledGateBudget(const RunReport& report, int declaredTests, std::chrono::milliseconds currentBudget, std::chrono::milliseconds maxBudget)
{
    if (!report.timedOut || maxBudget <= currentBudget || currentBudget.count() <= 0) return std::chrono::milliseconds{0};
    const int ran = report.leafCount();
    if (ran <= 0 || declaredTests <= ran) return std::chrono::milliseconds{0};
    const std::int64_t tookMs = report.took.count() > 0 ? report.took.count() : currentBudget.count();
    const std::int64_t perTestMs = std::max<std::int64_t>(1, (tookMs + ran - 1) / ran);
    const std::int64_t neededMs = perTestMs * declaredTests * 3 / 2;
    const auto clamped = std::min(maxBudget, std::chrono::milliseconds{neededMs});
    return clamped > currentBudget ? clamped : std::chrono::milliseconds{0};
}

int runKitGate(const std::vector<std::string>& args)
{
    GateRequest req;
    req.workflowDir = jobArg(args, "workflow-dir");
    req.itemId = jobArg(args, "item");
    req.attempt = std::atoi(jobArg(args, "attempt", "1").c_str());
    req.publish = jobArg(args, "no-publish").empty();
    req.ratchet = jobArg(args, "ratchet") == "1";
    req.accepted = jobArg(args, "accepted") == "1";
    if (const std::string budget = jobArg(args, "budget-ms"); !budget.empty()) req.budget = milliseconds{std::atoll(budget.c_str())};
    req.scaleBudget = jobArg(args, "scale-budget") == "1";
    if (const std::string cap = jobArg(args, "max-budget-ms"); !cap.empty()) req.maxBudget = milliseconds{std::atoll(cap.c_str())};
    req.runDir = sub0platform::getEnvironment("SUB0SQUAD_RUN_DIR").value_or("");
    if (req.workflowDir.empty() || req.itemId.empty()) {
        std::println("usage: sub0squad kit-gate --workflow-dir D --item I --attempt N [--no-publish 1] [--ratchet 1] [--accepted 1] [--budget-ms B] [--scale-budget 1] [--max-budget-ms M]");
        return 1;
    }
    const GateOutcome out = runGate(req);
    std::print("{}", out.verdict.forWorker);
    if (out.mend) std::println("mend available: {} ({}) for {}", out.mend->name, out.mend->action, out.mend->symbol);
    return out.verdict.outcome == Outcome::pass ? 0 : 1;
}

int runKitIntegrate(const std::vector<std::string>& args)
{
    const std::string budget = jobArg(args, "budget-ms");
    return runIntegrate(jobArg(args, "workflow-dir"), budget.empty() ? kDefaultIntegrateBudget : milliseconds{std::atoll(budget.c_str())},
                        jobArg(args, "drive") == "1", jobArg(args, "drive-strict") == "1");
}

}  // namespace sub0squad
