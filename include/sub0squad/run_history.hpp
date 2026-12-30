#pragma once
/// @file run_history.hpp
/// What happened in a run, as one ordered list of events: the cards as they stood, what each gate saw, what was said and by whom, and what was decided. Read from
/// the run's record and its journal, which stay as they are, when it is finished or as far as it has gone; it takes no view of what any event means. Written as `run-history-1` (a line
/// of JSON an event), trimmed to what findings are read from, so that a recorded run can be kept beside a test.

#include "sub0squad/journal.hpp"
#include "sub0squad/paths.hpp"

#include <expected>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

struct WorkflowRecord;

/// A test as a gate reported it. Of one that passed, `file`, `title` and `id` only. Without a `title` it is its file as a whole: of a gate that failed and named no
/// test, `message` says how it failed.
struct HistoryTest
{
    std::string file{}, title{}, id{};    ///< `id`: `TestBlock::id`; empty when the file does not show the test
    std::string expected{}, actual{}, message{};
    int number = 0, from = 0, to = 0;     ///< what the report calls it, and its lines
    bool operator==(const HistoryTest&) const = default;
};

/// One event. `kind` says which of the fields it has:
///
/// | `card`      | a card or design text as it stands from here on: `node` (or `brief`, `design`), `id`, `files`, `lines` (those a statement quotes) |
/// | `reviewed`  | a round of the plan review begins: `pass` its number                                                                  |
/// | `said`      | a model's statement: `by` its role, `node`, `pass`, `name` its kind or question, `anchor`, `trace`, `text`, `severity`, `owners`; `id` the plan review's own of the finding |
/// | `prior`     | the plan reviewer's answer to a finding it was shown: `id`, `name` resolved, withdrawn or open, `text` why, `pass`       |
/// | `met`       | a review found a statement of the node's contract met and had no finding on it: `id` the statement, `name` `test` when it cites one |
/// | `gate`      | a pass was judged: `name` pass or fail, `tests` that failed, `passed` those that passed and failed at another time       |
/// | `ruled`     | the judge of tests on trial: `name` the ruling (empty: it made none), `tests` the one, `id` that of the test put in its place |
/// | `contract`  | a card was asked to change: `name` revised or declined, `text` the answer, `owners`                                     |
/// | `guided`    | an enhancement round's guidance for `node`: `text`                                                                    |
/// | `began`     | a worker was started on pass `pass` of the node                                                                       |
/// | `stopped`   | that worker ended with nothing for a gate to judge: `pass`, `text` how it ended. A fault that is not its own is none      |
/// | `aside`     | `tests` were set aside for the node at a pass: skipped, and known gaps                                                |
/// | `restarted` | the nodes in `to` begin again from nothing: what was made of them before is put away                                  |
/// | `requested` | a request was raised: `name` its kind, `id`                                                                           |
/// | `replied`   | it was answered: `by`, `id`, `text`, `owners`; `name` the request's kind, `to` the nodes that are to heed the answer (none: it only closed the request) |
/// | `decided`   | the engine's decision on a pass: `name` the action, `text` the reasons, `from` the node whose failure sent this one's work back, `note` what is said to its author |
struct HistoryEvent
{
    std::string kind{}, node{}, name{}, by{}, id{}, key{}, anchor{}, trace{}, severity{}, text{}, from{}, note{};   ///< `key`: the record it comes from
    int pass = 0;
    std::vector<std::string> files{}, lines{};
    std::vector<std::string> owners{};   ///< the nodes that may change what `text` is about, as the live rules say (`findingOwner`, `fileOwner`, `fixOwner`)
    std::vector<std::string> to{};
    std::vector<HistoryTest> tests{}, passed{};
    bool operator==(const HistoryEvent&) const = default;
};

/// The history of the run `target` names (`runFolder`), read from its record and the journal of `home`.
[[nodiscard]] std::expected<std::vector<HistoryEvent>, std::string> readHistory(const RuntimePaths& home, const std::string& target);

/// The history of `workflow`, run in `workflowDir`, as far as `journal` and the record go: what a pass left is told when the job that judged it ends, so a run that
/// goes on is only added to. A run with no folder (a test drives the engine alone) is read from its journal.
[[nodiscard]] std::expected<std::vector<HistoryEvent>, std::string> readHistory(const std::filesystem::path& workflowDir, const WorkflowRecord& workflow, std::span<const JournalRecord> journal);

/// `run-history-1`: a line that names the format, then a line an event, its empty fields left out.
[[nodiscard]] std::string toNdjson(const std::vector<HistoryEvent>& events);
/// Read strictly: a field it does not have is an error that names it and its line.
[[nodiscard]] std::expected<std::vector<HistoryEvent>, std::string> historyFromNdjson(std::string_view text);

/// `text` in lower case with every run of white space as one space: how quoted words are compared.
[[nodiscard]] std::string plainWords(std::string_view text);
/// What `text` quotes, in backticks or quotation marks on one line, as `plainWords`.
[[nodiscard]] std::vector<std::string> quotedIn(std::string_view text);
/// Whether `words` (as `plainWords`) are several: one word is a name, which says nothing of where it stands.
[[nodiscard]] bool severalWords(std::string_view words);

}  // namespace sub0squad
