#pragma once
/// @file finding_desk.hpp
/// The live half of the findings core (findings.hpp): the one way to raise, hand off, answer or close a finding of a run. An entry is an item of the run
/// store's `findings` layer, written before anybody acts on it; opening the desk folds them. So a job run again knows what is open, who was asked and what each
/// answered, and it tells its steps again without asking whether they were told: a step has a name (`cause`), and one that is on record is not told twice.
///
/// Findings belong to a session: one piece of work on one text, such as the review of a plan. A session that is not concluded is taken up again; a new one
/// begins with no finding, and ids go on from the last one's, so an id names one finding of the run (`F12` of the plan's desk, `Fw12` of the work's). One desk writes
/// a segment at a time.

#include "sub0squad/findings.hpp"
#include "sub0squad/run_store.hpp"

#include <expected>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// The layer the desk's items are on.
inline constexpr const char* kFindingsLayer = "findings";

/// A piece of work whose findings belong together.
struct FindingSession
{
    int number = 0;                                             ///< 0: none was begun
    std::string outcome;                                        ///< how it ended; empty while it has not
    std::map<std::string, std::string, std::less<>> facts;      ///< what its owner needs to know to take it up again
    [[nodiscard]] bool isOpen() const { return number > 0 && outcome.empty(); }
};

class FindingDesk
{
public:
    /// Opens the desk of `writer` (`plan`, say) in a run's store with the last session's entries. Fails on an entry that cannot be read.
    [[nodiscard]] static std::expected<FindingDesk, std::string> open(const std::filesystem::path& workflowDir, std::string_view writer);

    /// The same to read only: nothing is written and no segment is opened for writing, so any process may ask while the desk's own writes. Whatever is told is refused.
    [[nodiscard]] static std::expected<FindingDesk, std::string> read(const std::filesystem::path& workflowDir, std::string_view writer);

    [[nodiscard]] const FindingSession& session() const { return session_; }
    /// Begins a new session, with no finding.
    [[nodiscard]] std::expected<void, std::string> begin(std::map<std::string, std::string, std::less<>> facts);
    /// Sets a fact of the session.
    [[nodiscard]] std::expected<void, std::string> note(const std::string& name, std::string value);
    /// Says how the session ended; empty: it goes on after all.
    [[nodiscard]] std::expected<void, std::string> conclude(std::string outcome);

    /// Records `entry` as a raise of a finding of the type its raiser and marks make it, and returns the finding's id. Attaches by an id or by the same words
    /// (`FindingRegister::raise`). The id alone when `cause` is on record.
    [[nodiscard]] std::expected<std::string, std::string> raise(const std::string& cause, FindingEntry entry);
    /// Records any other entry about the finding `id`. The refusal, when the rules refuse it or it cannot be written; what is on record under `cause` is not told again.
    std::optional<FindingRefusal> tell(const std::string& id, const std::string& cause, FindingEntry entry);

    [[nodiscard]] const std::vector<FindingRecord>& all() const { return register_.all(); }
    [[nodiscard]] const FindingRecord* find(std::string_view id) const;
    [[nodiscard]] const FindingType& typeOf(const FindingRecord& record) const { return findingTypes().at(record.type); }
    /// Whether the step `cause` is on record.
    [[nodiscard]] bool told(std::string_view cause) const { return byCause_.contains(cause); }
    /// The entry told at the step `cause`, as it is on record; nullptr when none was.
    [[nodiscard]] const FindingEntry* entryOf(std::string_view cause) const;
    /// The step an entry was told at.
    [[nodiscard]] const std::string& causeOf(const FindingEntry& entry) const;

private:
    FindingDesk() = default;
    [[nodiscard]] std::expected<void, std::string> fold(const sub0canvas::Store& store);
    [[nodiscard]] std::expected<void, std::string> write(const FindingEntry& entry, const std::string& cause);
    [[nodiscard]] std::expected<void, std::string> writeSession();

    std::unique_ptr<RunStoreWriter> writer_;   ///< null: it is only read
    FindingSession session_;
    FindingRegister register_;
    std::map<std::string, std::string, std::less<>> byCause_;   ///< the entry's key, by its step
    std::map<std::string, std::string, std::less<>> causes_;    ///< the reverse
    std::uint64_t at_ = 0;      ///< the last entry's place in the run
    int lastId_ = 0;            ///< the number of the last finding, of any session
    std::string prefix_;        ///< what the desk's ids have before their number
};

/// The findings the run's plan was accepted with that the author of `node` (`dev-app-main`; a part of it, `dev-app-main.input`, too) carries and nothing has closed:
/// what that author and its tester are shown, and what the node still lacks when it is accepted. Empty where no plan review was recorded.
[[nodiscard]] std::expected<std::vector<FindingRecord>, std::string> carriedBy(const std::filesystem::path& workflowDir, std::string_view node);

/// What the run's plan review found and nothing has closed since: whatever nobody was asked about, what the plan was accepted with, and what the work carried. One
/// that is alike an earlier one here (`FindingRecord::possibly`) is left out. Empty where no plan review was recorded.
[[nodiscard]] std::expected<std::vector<FindingRecord>, std::string> leftOpen(const std::filesystem::path& workflowDir);

/// Told the key of each entry once it is on disk: where the test of a job that is killed stops it. Empty by default.
void onFindingEntry(std::function<void(const std::string& key)> told);

}  // namespace sub0squad
