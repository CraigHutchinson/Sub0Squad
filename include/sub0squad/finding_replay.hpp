#pragma once
/// @file finding_replay.hpp
/// `replay findings`: a finished run's history (run_history.hpp) told to the findings core (findings.hpp) as if it had been there, so that what was raised
/// again, who was asked and what the rules would have refused can be counted. It reads a history and changes nothing; no live run uses it. How a statement, a
/// gate and a decision become entries of a finding is a table of adapters here, one row a kind of event.

#include "sub0squad/findings.hpp"
#include "sub0squad/run_history.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace sub0squad {

/// One model's statement, and the finding it was put under.
struct ReplayedStatement
{
    std::string by, where, text;   ///< `where`: `<node>/p<pass>`, or `r<round>` of the plan review
    std::size_t finding = 0;
    bool repeat = false;           ///< a model had raised the matter before
    std::string possibly{};        ///< the id of the finding it may be the same as (`FindingRecord::possibly`), where it began one of its own
};

/// One time the run asked somebody to act on a finding.
struct ReplayedHandOff
{
    std::size_t finding = 0;
    Actor to;
    std::string how, where;           ///< `tests sent back`, `question`, `card rewritten`, `enhancement`, `judged`; `taken`, `tried again`, `plan revised` within a loop's own turns
    std::optional<FindingRefusal> refusal;   ///< what the core says to it
    std::optional<Actor> instead;     ///< who the core would have asked then; nullopt when nobody is left
    bool again = false;               ///< the same holder had been asked about it before
    bool returned = false;            ///< the matter came back: it was raised again, and nothing the holder did had closed it
    [[nodiscard]] bool delegated() const { return how != "taken" && how != "tried again" && how != "plan revised"; }
};

/// What a history makes of itself.
struct FindingReplay
{
    FindingRegister findings{findingTypes()};
    std::vector<ReplayedStatement> statements;
    std::vector<ReplayedHandOff> handOffs;
    std::vector<std::size_t> gaps;   ///< findings with nobody left to ask
    int silenced = 0;                ///< requests the harness closed with no evidence
    int answered = 0;                ///< requests answered at all
    int untyped = 0;                 ///< statements of a kind no type covers yet

    /// The matters models raised, and how often one of them was raised again.
    [[nodiscard]] int matters() const;
    [[nodiscard]] int repeats() const { return static_cast<int>(statements.size()) - matters(); }
};

/// `types` must outlive the replay. A type given there is replayed like any other: nothing here knows a type by its name.
[[nodiscard]] FindingReplay replayFindings(const std::vector<HistoryEvent>& history, const FindingTypes& types = findingTypes());

/// The replay as text: the counts, the first hand-off each invariant refuses of each finding, then every matter that was raised again or handed on.
[[nodiscard]] std::string toText(const FindingReplay& replay);

}  // namespace sub0squad
