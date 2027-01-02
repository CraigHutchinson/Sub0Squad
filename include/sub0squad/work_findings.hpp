#pragma once
/// @file work_findings.hpp
/// The findings of a run's work, told as the run goes: its history (run_history.hpp) passes through the table that `replay findings` uses (finding_replay.hpp), and
/// each entry is kept on the run's desk (`FindingDesk`, writer `work`). Every step has a name, so telling the whole history again adds only what is new, and a
/// daemon killed anywhere goes on from what is on disk. The engine reads what it may still ask (`TestsStanding`), and a worker what was asked of it (`askedOf`).

#include "sub0squad/finding_replay.hpp"
#include "sub0squad/journal.hpp"
#include "sub0squad/review.hpp"

#include <expected>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

struct WorkflowRecord;

/// The desk's writers: `work` for delegation/test/refusal findings, `review` for settled node-review findings, `validation` for visual/system-test/journey/harness findings.
inline constexpr std::string_view kWorkDesk = "work";
inline constexpr std::string_view kReviewDesk = "review";
inline constexpr std::string_view kValidationDesk = "validation";

/// How the work of a run stands with its findings.
struct WorkStanding
{
    std::map<std::string, TestsStanding, std::less<>> tests;         ///< by the node whose gate the tests are part of
    std::map<std::string, RefusalStanding, std::less<>> refusals;    ///< by node: static gate rules put on trial
    std::string problem;                                             ///< what could not be read or kept; the standing holds all the same, and the next telling tries again

    /// Of `node`; a node of which nothing failed has nobody to ask.
    [[nodiscard]] const TestsStanding& of(std::string_view node) const;
    /// Static gate rule trials of `node`; empty when no rule was put on trial.
    [[nodiscard]] const RefusalStanding& refusalsOf(std::string_view node) const;
};

/// Tells the desk of `workflow` whatever `journal` and the run's record hold that it was not told, and returns how things stand. With no run folder nothing is
/// kept (a test that drives the engine alone).
[[nodiscard]] WorkStanding tellWork(const WorkflowRecord& workflow, std::span<const JournalRecord> journal);

/// Reads the refusal-trial standing of `node` directly from `kWorkDesk` (used by `viewOf` when `WorkStanding` is not passed).
[[nodiscard]] RefusalStanding refusalStandingOf(const std::filesystem::path& workflowDir, std::string_view node);

/// A test that was set aside, with the node it was set aside for.
struct Gap { std::string node; SetAside test; };
/// Every test the desk says was set aside (its finding went to the owner), in the order they were.
[[nodiscard]] std::vector<Gap> setAsideTests(const std::filesystem::path& workflowDir);
/// Those of `item` that are still skipped in the accepted tests: what nothing checks.
[[nodiscard]] std::vector<SetAside> openGaps(const std::filesystem::path& workflowDir, const Plan& plan, std::string_view item);

/// What a node was asked to do again, as whoever works on it or judges it is told.
struct SentBack
{
    std::string text;   ///< "" when nothing was asked
    bool now = false;   ///< it has not answered yet: its pass is for this
};
/// What is asked of `node` and not answered; with nothing, what was asked last (`asBackground`).
[[nodiscard]] SentBack askedOf(const std::filesystem::path& workflowDir, std::string_view node);
/// What `node` was asked last, as background to work done since: "" when nothing was. Who judges or changes that work has to know why it is as it is: a right
/// change may depart from a contract line that cannot hold, and would be taken back.
[[nodiscard]] std::string asBackground(const std::filesystem::path& workflowDir, std::string_view node);

/// Records the decide stage's settled node-review findings onto the run's findings desk (`kReviewDesk`). Idempotent by cause so restart/kill recovery
/// produces the same desk. Replaces the retired `review-settled.json` artefact.
[[nodiscard]] std::expected<void, std::string> recordSettledReview(const std::filesystem::path& workflowDir, const ReviewSettlement& settlement);

/// Advances `node`'s settled-review epoch on `kReviewDesk` when `project retry` resets its passes to 1, withdrawing prior open hand-offs for that node.
[[nodiscard]] std::expected<void, std::string> withdrawSettledReviews(const std::filesystem::path& workflowDir, std::string_view node);

/// Reads the settled review for `(node, pass)` (in `node`'s current epoch) from the findings desk (`kReviewDesk`), containing only the findings handed off to
/// the author (`now`). Returns nullopt when `(node, pass)` has not been settled in the current epoch yet.
[[nodiscard]] std::optional<Review> settledReviewOf(const std::filesystem::path& workflowDir, std::string_view node, int pass);

// ---- Validation desk (`kValidationDesk`): visual reviews, system tests, journeys, harness faults, and validation session facts ----------------------------

/// One screenshot file name and its content key (pixels + drive lines + rubric), passed to `kValidationDesk`.
struct ShotRef
{
    std::string file;   ///< screenshot filename (e.g. `drive-a.png`)
    std::string key;    ///< content id of pixels, drive lines, and rubric
    bool operator==(const ShotRef&) const = default;
};

/// One visual-review judgement on `kValidationDesk`: a finding about one or more shot keys, or an empty finding for a clean judged screenshot.
struct VisualShotRecord
{
    std::set<std::string> shots;   ///< screenshot content keys this judgement covers
    std::string finding;           ///< `VISUAL_FINDING | ...` line; empty for a clean judged-shot marker
    bool operator==(const VisualShotRecord&) const = default;
};

/// A visual finding withdrawn on dispute, with the repair engineer's answer that caused the reviewer to drop it.
struct WithdrawnVisual
{
    std::string line;
    std::string reason;
    bool operator==(const WithdrawnVisual&) const = default;
};

/// Records a visual review batch onto `kValidationDesk`: closes any open `visual` findings on shots in `sent` (`shot-passed`), raises the new findings in
/// `findings`, and updates judged-shot session facts. Cause-idempotent and kill-safe after any desk entry.
[[nodiscard]] std::expected<void, std::string> recordVisualJudgement(const std::filesystem::path& workflowDir, std::span<const ShotRef> sent,
                                                                     std::span<const VisualShotRecord> findings);

/// Loads all judged screenshot markers and currently open `visual` findings (with their remaining unmet shot keys) from `kValidationDesk`.
[[nodiscard]] std::vector<VisualShotRecord> loadVisualJudgements(const std::filesystem::path& workflowDir);

/// Records a visual finding withdrawn on dispute onto `kValidationDesk` via `handOff -> giveBack(reason) -> withdraw(visual-reviewer, reason)`.
/// Cause-idempotent and kill-safe after any desk entry.
[[nodiscard]] std::expected<void, std::string> recordWithdrawnVisual(const std::filesystem::path& workflowDir, std::string_view line, std::string_view reason);

/// Reads all disputed `visual` findings withdrawn on `kValidationDesk`, in the order they were recorded.
[[nodiscard]] std::vector<WithdrawnVisual> withdrawnVisualFindings(const std::filesystem::path& workflowDir);

/// Returns formatted `VISUAL_FINDING` lines (newline-terminated) for all currently open `visual` findings on `kValidationDesk` that hold for the latest
/// judged screenshot keys. Replaces the retired `visual-findings.txt` file for `enhance` and `run_history`.
[[nodiscard]] std::string openVisualFindings(const std::filesystem::path& workflowDir);

/// Kind of a validation finding recorded on `kValidationDesk` (`system-test` or `journey`).
enum class ValidationIssueKind { systemTest, journey };

/// Records an open `system-test` or `journey` finding on `kValidationDesk` (replaces `issues/val-r<n>`).
/// `subject` is the test id (or file/test name) for `systemTest`, or the journey id for `journey`. Cause-idempotent per `(kind, subject, round)`.
[[nodiscard]] std::expected<std::string, std::string> recordValidationIssue(const std::filesystem::path& workflowDir, ValidationIssueKind kind,
                                                                            std::string_view subject, std::string_view summary, int round,
                                                                            std::string_view evidenceKey = {});

/// Closes an open `system-test` (`test-passed`) or `journey` (`journey-passed`) finding for `subject` on `kValidationDesk`. No-op when none is open.
[[nodiscard]] std::expected<void, std::string> closeValidationIssue(const std::filesystem::path& workflowDir, ValidationIssueKind kind,
                                                                    std::string_view subject, std::string_view detail, int round,
                                                                    std::string_view evidenceKey = {});

/// Closes every currently open `system-test` or `journey` finding on `kValidationDesk` with `detail`.
[[nodiscard]] std::expected<void, std::string> closeOpenValidationIssues(const std::filesystem::path& workflowDir, ValidationIssueKind kind,
                                                                         std::string_view detail, int round, std::string_view evidenceKey = {});

/// Records a `harness` finding on `kValidationDesk` (e.g. browser failed to start or drive did not complete). Cause-idempotent per `(faultKey, detail)`.
[[nodiscard]] std::expected<std::string, std::string> recordHarnessFinding(const std::filesystem::path& workflowDir, std::string_view faultKey,
                                                                           std::string_view detail, std::string_view evidenceKey = {},
                                                                           std::string_view raisedByRole = "validator");

/// Closes an open `harness` finding for `faultKey` on `kValidationDesk` with `harness-cleared`. No-op when none is open.
[[nodiscard]] std::expected<void, std::string> closeHarnessFinding(const std::filesystem::path& workflowDir, std::string_view faultKey,
                                                                   std::string_view detail, std::string_view evidenceKey = {});

/// Checks corrected by the validator's check judge, persisted as session facts on `kValidationDesk` (replaces `validator/judged-checks` and `validator/corrections`).
struct JudgedChecks
{
    std::set<std::string> journeys;
    std::set<std::string> files;
    std::string corrections;
    bool operator==(const JudgedChecks&) const = default;
};

/// Loads `JudgedChecks` from `kValidationDesk` session facts.
[[nodiscard]] JudgedChecks loadJudgedChecks(const std::filesystem::path& workflowDir);

/// Persists `JudgedChecks` into `kValidationDesk` session facts (no-op when unchanged).
[[nodiscard]] std::expected<void, std::string> saveJudgedChecks(const std::filesystem::path& workflowDir, const JudgedChecks& checks);

/// A repair edit refused in an earlier round, invalidated when any check file it depended on changes its content hash.
struct RefusedEditRecord
{
    std::string note;
    std::map<std::string, std::string> checkHashes;   ///< check file path -> `sub0canvas::contentId(fileText)`
    bool operator==(const RefusedEditRecord&) const = default;
};

/// Loads `RefusedEditRecord`s from `kValidationDesk` session facts.
[[nodiscard]] std::vector<RefusedEditRecord> loadRefusedEdits(const std::filesystem::path& workflowDir);

/// Persists `RefusedEditRecord`s into `kValidationDesk` session facts (no-op when unchanged).
[[nodiscard]] std::expected<void, std::string> saveRefusedEdits(const std::filesystem::path& workflowDir, std::span<const RefusedEditRecord> edits);

}  // namespace sub0squad
