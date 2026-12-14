#pragma once
/// @file harness_common.hpp
/// What every project harness needs and none should copy: argument parsing, file helpers, running a command with a timeout, reading a TAP report
/// into counts and a failure excerpt, copying trees and walking a plan's dependency closure.

#include "sub0squad/mends.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/runner.hpp"

#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace sub0squad {

/// One file the harness provides itself.
struct HarnessFile { std::string path; std::string content; };

/// The files every workspace of the built-in kit `kit` starts from on this path: the kit's own, then the stubs of its default fixture.
[[nodiscard]] std::vector<HarnessFile> builtinScaffold(std::string_view kit);
/// The plan of the task `name` as its fixture gives it, when that fixture builds with `kit`; else "".
[[nodiscard]] std::string fixturePlan(std::string_view kit, std::string_view name);
/// As fixturePlan, in the canonical one-line form `Plan::toJson` writes.
[[nodiscard]] std::string canonicalFixturePlan(std::string_view kit, std::string_view name);

struct Harness;
struct ContractFunction;
/// The contract of the item file `path` on `harness` (contract.hpp): the functions its scaffold stub defines, with the signatures the scaffold's headers
/// declare. Empty when the harness has no stub for the file.
[[nodiscard]] std::vector<ContractFunction> contractOf(const Harness* harness, const Plan* plan, const std::string& path);
/// As contractOf, over the files a workspace starts with (path: text): the functions the stub at `path` defines, with the signatures the headers declare.
[[nodiscard]] std::vector<ContractFunction> contractIn(const std::map<std::string, std::string>& files, const std::string& path);
/// Write a workspace's scaffold: the harness's files, and the files the PLAN supplies (its interface headers and stubs) over them. A C++ plan with its own
/// scaffold keeps only the harness's instruments (CMakeLists.txt, tests/helpers/).
void writeScaffold(const Plan& plan, const std::vector<HarnessFile>& harnessFiles, const std::filesystem::path& ws);
/// The text every workspace starts with, by path, as `writeScaffold` lays it out: the harness's files (only its instruments when a C++ plan brings its
/// own scaffold), the plan's scaffold over them, then the author's given tests. A canvas worker's first attempt starts from these, not from nothing.
[[nodiscard]] std::map<std::string, std::string> startingFiles(const Harness* harness, const Plan& plan);

}  // namespace sub0squad

namespace sub0squad::harnessutil {

using Args = std::map<std::string, std::vector<std::string>>;

/// `--key value` pairs of a job command line (a key may repeat).
[[nodiscard]] Args parseArgs(const std::vector<std::string>& args);
/// The last value of `k`, or `d`.
[[nodiscard]] std::string one(const Args& m, const std::string& k, const std::string& d = {});
[[nodiscard]] std::string slurp(const std::filesystem::path& p);
/// Write `text` to `p`, creating parent directories; false on failure.
bool writeFile(const std::filesystem::path& p, const std::string& text);

/// Result of running a command: exit code (-1 if it did not exit), whether the timeout killed it, and its merged stdout and stderr (tail-limited).
struct Cmd { int exitCode = -1; bool timedOut = false; std::string output; };
/// Run `argv` in `cwd` with a wall-clock timeout: runTree (kit_process.hpp), so the whole process tree ends with it.
[[nodiscard]] Cmd run(const std::vector<std::string>& argv, const std::filesystem::path& cwd, int timeoutSec);

/// The runner of the built-in kit `kit`: the old gates and integrators start every program through it (runner.hpp).
[[nodiscard]] const IRunner& runnerOf(std::string_view kit);
/// A request of the built-in kit `kit` in the workspace `ws`, with the network open only under SUB0SQUAD_WEB_NETWORK=1.
[[nodiscard]] RunRequest requestFor(std::string_view kit, const std::filesystem::path& ws);
/// Every file under `dir`, relative to it with generic separators, in the directory's own order.
[[nodiscard]] std::vector<std::string> filesUnder(const std::filesystem::path& dir);

/// A directory of its own for a check that belongs to no attempt (a plan's scaffold, a page): under the job's run directory, else the state
/// directory, never the system's temporary one. It goes, with what was made on the way to it, when this object does.
class CheckDirectory
{
public:
    CheckDirectory();
    ~CheckDirectory();
    CheckDirectory(const CheckDirectory&) = delete;
    CheckDirectory& operator=(const CheckDirectory&) = delete;
    [[nodiscard]] const std::filesystem::path& path() const { return path_; }

private:
    std::filesystem::path path_;
    std::vector<std::filesystem::path> parents_;  ///< made for it, deepest first
};

/// `deliverables.json` (`deliverables-1`).
[[nodiscard]] std::string deliverablesJson(const std::string& summary, const std::vector<DeliverableEntry>& items);

/// A TAP report in brief: counts (-1 tests when none were found) and an excerpt of the first failures with expected and actual values.
struct Tap
{
    int tests = -1, pass = 0, fail = 0;
    std::string excerpt;   ///< the first failures, clipped to what a verdict can carry
    std::vector<std::string> passed;  ///< the names of the tests that passed, as the runner printed them
    std::string note;      ///< extra runner output shown when too few tests ran
    std::string all;       ///< EVERY leaf failure in the excerpt's form, unclipped: what the issues layer reads (Sub0Canvas docs/LAYERED_DOCUMENT.md)
};
[[nodiscard]] Tap parseTap(const std::string& out);
/// Tests failed and tests run, from a gate's text (`GATE FAIL: 2 of 22 tests failed`, `GATE PASS: ... (22 tests, ...`); {-1, -1} when it says neither (the
/// file did not build, or nothing ran). Only a number right after "GATE FAIL: " counts: a compiler error that happens to contain " of " (`binding reference of
/// type`) is not "0 failing", which once ranked a draft that did not compile as the best one to restart from.
[[nodiscard]] std::pair<int, int> gateTestCounts(const std::string& gateText);

/// Recursive copy that overwrites; a missing source is not an error.
void copyTree(const std::filesystem::path& from, const std::filesystem::path& to);
/// Who built an ACCEPTED item (catalogue row 31: an item accepted by the frontier stub says nothing about the model): "model" (a model-driven attempt),
/// "stub" (the frontier stub tier wrote the reference), "mock" (the mock agent, no model at all), "parts" (a coordinator: its parts built it) or "" (not accepted).
/// Read from the accepted attempt's `agent.json`, so it is a fact of the files, not of the workflow's settings.
[[nodiscard]] std::string builtBy(const std::filesystem::path& workflowDir, const std::string& itemId);
/// A markdown section "How each item was built" for the final report: one row per item and a sentence that says how much of the project a model wrote.
[[nodiscard]] std::string provenanceMarkdown(const Plan& plan, const std::filesystem::path& workflowDir);
/// Ids of every item `id` depends on, directly or not.
[[nodiscard]] std::set<std::string> closure(const Plan& plan, const std::string& id);


/// Whether a gate failure is about the INTERFACE between modules (a name a test or caller needs that the module does not provide) rather than a wrong result:
/// a missing export, import, member or symbol. Such a failure cannot be fixed by retrying the one file; the contract that should name it is the next scope up.
[[nodiscard]] bool interfaceGap(const std::string& gateText);
/// The names the given test files import from the project, one line per test file ("tests/a.test.mjs imports { x, y } from ../src/f.js"), for JavaScript
/// and Python tests; empty when nothing is recognised. Handed to the developer so the names to provide are exact, not guessed.
/// `pythonModule` says which `from X import` modules are the project's; empty: those whose name starts with "calc".
[[nodiscard]] std::string importedNames(const std::filesystem::path& ws, const std::vector<std::string>& testFiles,
                                        const std::function<bool(std::string_view)>& pythonModule = {});

/// The contract of one of an item's files (contractOf or contractIn).
using ContractOfFile = std::function<std::vector<ContractFunction>(const std::string&)>;
/// The mend the workflow's table (the built-in one and `<workflow>/mends.json`) has for the failure text of a developer's attempt: the first whose
/// pattern matches the first error and whose requirement holds for the attempt's files (`attemptDir/out`).
[[nodiscard]] std::optional<MendMatch> gateMend(const std::filesystem::path& workflowDir, const std::filesystem::path& attemptDir, const WorkItem& item,
                                                const std::string& failure, const ContractOfFile& contract);
/// The test-name ratchet (docs/sessions/design-first.md 5.2 H1): the names once accepted for the item that are neither in `ran` nor recorded as removed
/// ("; " between them). When none is missing and `keep`, `ran` becomes the item's list.
[[nodiscard]] std::string suiteRatchet(const std::filesystem::path& workflowDir, const std::string& itemId, const std::vector<std::string>& ran, bool keep);
/// Publish an accepted attempt: `items/<id>/accepted/` and `accepted.json` (provenance; `extra` adds string fields).
void publishAccepted(const Plan& plan, const WorkItem& item, int attempt, const std::filesystem::path& workflowDir, int tests, int failing,
                     const std::vector<std::pair<std::string, std::string>>& extra = {});

/// What a gate hook may need to know about the attempt being judged.
struct GateContext
{
    const WorkItem* item = nullptr;
    std::filesystem::path dir, attemptDir, out, ws;
    int attempt = 1;
};

/// The parts of a gate that differ between toolchains; everything else (allowlist, workspace, judging, publishing) is shared by `runGateFlow`.
struct GateHooks
{
    const std::vector<HarnessFile>& (*scaffold)() = nullptr;
    /// The cheapest check of the files the attempt wrote (a syntax or compile check that names file and line), run over the workspace; "" when fine.
    std::string (*precheck)(const std::filesystem::path& out, const std::filesystem::path& ws) = nullptr;
    /// Build what the gate's test files need and run them, filling `tap`; returns a failure text (a build error, a crash) or "". Sets `timedOut`.
    std::string (*buildAndRun)(const std::filesystem::path& ws, const std::vector<std::string>& tests, Tap& tap, bool& timedOut) = nullptr;
    /// Optional extra judgement of a tester's tests that already fail against the stubs (the test oracle); returns a failure text or "".
    std::string (*afterTesterJudged)(const GateContext& ctx, const Tap& tap) = nullptr;
    /// The same check for a file that is still being written in sections (`--partial 1`): a skeleton's stubs leave helpers uncalled and parameters unused,
    /// which is not an error until the file is whole (row 46). Null: the ordinary precheck serves.
    std::string (*precheckPartial)(const std::filesystem::path& out, const std::filesystem::path& ws) = nullptr;
};

/// The precheck alone, over candidate files in `--files-dir` (default: the attempt's `out`): a scratch workspace (`attempt-N/ws-pre`: scaffold, the accepted
/// outputs of the item's dependencies, the candidate files) is built and `hooks.precheck` run over it. Returns "" when the files pass, else the located
/// diagnostic. Nothing is judged, published or written to `gate.txt`: it is the commit gate of a canvas transaction, cheap enough to run on every edit.
[[nodiscard]] std::string runPrecheckFlow(const GateHooks& hooks, const std::vector<std::string>& args);

/// The common gate: allowlist, workspace (scaffold, dependencies' accepted outputs, the attempt), precheck, build and run, then judge (minimum tests,
/// tests must fail against stubs for testers, near pass exit 3, same-failures exit 5, a near pass on the same files as the last attempt exit 7, a failure of a fork attempt that left a section unaccepted exit 8) and publish. `args` are those of the gate command.
[[nodiscard]] int runGateFlow(const GateHooks& hooks, const std::vector<std::string>& args);

}  // namespace sub0squad::harnessutil
