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

/// The desk's writers: `work` for delegation/test findings, `review` for settled node-review findings.
inline constexpr std::string_view kWorkDesk = "work";
inline constexpr std::string_view kReviewDesk = "review";

/// How the work of a run stands with its findings.
struct WorkStanding
{
    std::map<std::string, TestsStanding, std::less<>> tests;   ///< by the node whose gate the tests are part of
    std::string problem;                                       ///< what could not be read or kept; the standing holds all the same, and the next telling tries again

    /// Of `node`; a node of which nothing failed has nobody to ask.
    [[nodiscard]] const TestsStanding& of(std::string_view node) const;
};

/// Tells the desk of `workflow` whatever `journal` and the run's record hold that it was not told, and returns how things stand. With no run folder nothing is
/// kept (a test that drives the engine alone).
[[nodiscard]] WorkStanding tellWork(const WorkflowRecord& workflow, std::span<const JournalRecord> journal);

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

}  // namespace sub0squad
