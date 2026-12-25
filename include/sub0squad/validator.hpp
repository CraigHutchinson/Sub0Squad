#pragma once
/// @file validator.hpp
/// Post-build multi-granularity integration & system validation (`sub0squad llm-validate`):
/// audits the merged `product/` for L2 integration wiring and L3 system runtime blind spots,
/// authors targeted `tests/sys-*` suites, executes the full suite (L1 + L2 + L3), repairs real
/// integration defects in `product/` while protecting L1 unit tests, and re-delivers `standalone.html`.

#include "sub0squad/design.hpp"
#include "sub0squad/test_report.hpp"

#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace sub0squad {

/// What a repair reply does to the product: the files it changes or creates (with their new text), and every part that could not apply, each named.
struct RepairEdits
{
    std::map<std::string, std::string> changed;
    std::vector<std::string> problems;
    bool hasEdits = false;   ///< the reply held an edit or file block at all (false: it was reads or prose)
};

/// One row for each observable of the design (`o1` is the first): by the drive, proved (a journey that names it passed and none failed), failed, or not
/// exercised; and, when `byTests` gives it (one entry per observable, "" for none), what its module's own tests did. What a report claims is then what was
/// run: an observable of a module no journey reaches is not read as untested when its module's tests ran (calc-haiku-8: o1 to o7).
[[nodiscard]] std::string observableTable(const std::vector<std::string>& observables, const std::string& driven, const std::vector<std::string>& byTests = {});

/// One row for each obligation of the design brief (`obligationsOf`) with the leaves whose `Covers` name it, or "no module": the report shows what nothing owns.
[[nodiscard]] std::string obligationTable(const std::vector<Obligation>& obligations, const std::vector<DesignModule>& leaves);

/// The drive's screenshots in `project` for the visual review, as (file name, data URI): `drive.png` first, then every `drive-*.png` by name, all of them.
[[nodiscard]] std::vector<std::pair<std::string, std::string>> collectDriveImages(const std::filesystem::path& project);

/// When in the drive the screenshot `file` was taken, for whoever judges it: a final state read as the first one was reported as a blank page missing
/// (calc-haiku-10).
[[nodiscard]] std::string shotMoment(std::string_view file);

/// What a run did with the test file `file`, in a few words: how many of its tests passed or failed, that it did not load, or that it did not run.
[[nodiscard]] std::string testFileReading(const RunReport& run, const std::string& file);

/// A product source, ranked for a prompt: what failures name first, then what imports or is imported by that, then where the program starts, then what most
/// files import. `focused` marks those a view is made around: the ones the failures name and where the program starts.
struct RankedSource
{
    std::string path, body;
    int score = 0;
    bool focused = false;
};
[[nodiscard]] std::vector<RankedSource> rankSources(const std::map<std::string, std::string>& sources, const std::string& hint);

/// A repair reply read by the library's parser (every reply form it reads) and applied part by part to `files`: a part that cannot apply never costs the ones beside it.
/// Files in `protectedFiles` (the accepted unit tests) and paths that leave the product are refused, and so is an edit that leaves a validation check file with less
/// to fail, project checks that cover less (`droppedCoverage`) or a journey whose actions change (`rewrittenJourneys`).
[[nodiscard]] RepairEdits applyRepairReply(const std::string& reply, const std::map<std::string, std::string>& files, const std::set<std::string>& protectedFiles);

/// A check validation wrote itself (a `sys-*` test or `project-checks.json`): the only files a wrong expectation may be corrected in.
[[nodiscard]] bool isCheckFile(const std::string& path);

/// How many assertions, test cases and journey expectations a check file holds.
[[nodiscard]] std::size_t checkCount(std::string_view text);

/// What a `project-checks.json` covers: each observable a journey names in `covers`, and `journey:<id>` for a journey that names none. Empty when the text
/// is not a checks object.
[[nodiscard]] std::set<std::string> checksCoverage(std::string_view checks);

/// What `after`, a later version of the project checks `before`, no longer covers (`checksCoverage`), sorted. A later version never drops it: a check the
/// runner could not read is corrected in its form, never taken away (calc-haiku-3 narrowed seven journeys to two and passed). A journey that named no
/// `covers` (`journey:<id>`) is kept while a journey of that id stays, whatever it now names.
[[nodiscard]] std::vector<std::string> droppedCoverage(std::string_view before, std::string_view after);

/// The journeys of `before` (by id) whose actions `after` changes: the steps but `wait` and `screenshot`, in order, by kind. A journey's actions are the
/// state its expectation is checked in, so a correction that adds, removes or reorders one checks another state under the same `covers`.
[[nodiscard]] std::vector<std::string> rewrittenJourneys(std::string_view before, std::string_view after);

/// `after` as the next version of the checks `before`, covering at least what `before` covered: `after` itself when it does; else `after` with each journey
/// of `before` that covers what it dropped appended, their ids in `carried`; `before` whole when `after` cannot be read.
[[nodiscard]] std::string keepCoverage(std::string_view before, std::string_view after, std::vector<std::string>& carried);

/// The product's sources as one turn of validation is given them: every file whole when they all fit `room` tokens (at `charsPerToken`), else one view of
/// them (the composer's view section, view.hpp): the focused files (`rankSources` over `hint`) with the lines the hint names open, the others raised in rank
/// order while the view is under half its room. Nothing is cut: a folded region says what it hides and can be READ.
[[nodiscard]] std::string productSources(const std::map<std::string, std::string>& sources, const std::string& hint, std::size_t room, double charsPerToken);

/// The answers to the `=== READ:` requests of a repair reply over the product's `files`, by the one READ answer of every worker (view.hpp). A request in `seen`
/// is not answered again; empty when there is nothing new to show. `room`: the characters a whole file may take before it is folded.
[[nodiscard]] std::vector<std::string> answerProductReads(const std::string& reply, const std::map<std::string, std::string>& files, std::set<std::string>& seen,
                                                          std::size_t room);

/// The severity field of a `VISUAL_FINDING | severity | file | description` line: `blocking`, `major` or `minor`; empty when it is none of those.
/// Only the field counts, so a description that says "major" does not raise a minor finding.
[[nodiscard]] std::string visualFindingSeverity(const std::string& line);

/// What a visual review's reply judged. `notRun` is set, and nothing passes, when the reply judged nothing: it has no `VISUAL_VERDICT:` line, or it was cut
/// off at its limit (`finishReason` `length`). The verdict is its first word (`pass` or `fail`), so "pass (nothing would fail)" passes.
struct VisualReading
{
    bool judged = false;
    bool passed = false;
    int severityScore = 0;   ///< blocking = 3, major = 1; at least 1 for a failed verdict
    std::string findings;    ///< the `VISUAL_FINDING` lines, as a list
    std::string notRun;      ///< why the reply judged nothing
};
[[nodiscard]] VisualReading readVisualReview(const std::string& content, const std::string& finishReason);

/// `llm-validate --workflow-dir DIR --engine PROFILE --request TEXT [--validation-rounds N] [--repair-attempts N] [--max-tokens N] [--timeout SEC] [--drive-strict 0|1]`
/// Exit 0 when all L1 + L2 + L3 tests and final delivery pass; 1 when unresolved integration/system defects remain; 2 on engine failure; 64 on usage error.
[[nodiscard]] int runLlmValidator(const std::vector<std::string>& args);

}  // namespace sub0squad
