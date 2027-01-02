#pragma once
/// @file finding_replay.hpp
/// A run's history (run_history.hpp) told to the findings core (findings.hpp): how a statement, a gate and a decision become entries of a finding is a table of
/// adapters here, one row a kind of event. `replay findings` tells it a finished run, to count what was raised again, who was asked and what the rules would have
/// refused, and changes nothing. A run that goes on is told by the same table (work_findings.hpp), which keeps each entry on the run's desk.

#include "sub0squad/findings.hpp"
#include "sub0squad/referee.hpp"
#include "sub0squad/run_history.hpp"

#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <set>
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
    std::string how, where;           ///< one of `kHow`
    std::optional<FindingRefusal> refusal;   ///< what the core says to it
    std::optional<Actor> instead;     ///< who the core would have asked then; nullopt when nobody is left
    bool again = false;               ///< the same holder had been asked about it before
    bool returned = false;            ///< the matter came back: it was raised again, and nothing the holder did had closed it
    [[nodiscard]] bool delegated() const;
};

/// The ways a finding is handed to somebody. `delegated`: from one node to another; else a loop's own next turn, or what names no fault or asks for nothing.
/// `told`: whoever is asked is given the words of it (`HandingWords`), rather than what its own gate or review says already.
struct How { std::string_view name; bool delegated = true, told = false; };
inline constexpr How kTestsSentBack{"tests sent back", true, true}, kIntegrationFailed{"integration failed", true, true}, kAsked{"asked", false, true}, kQuestion{"question"},
    kCardRewritten{"card rewritten"}, kEnhancement{"enhancement"}, kJudged{"judged"}, kTaken{"taken", false}, kTriedAgain{"tried again", false}, kPlanRevised{"plan revised", false},
    kSetAside{"set aside", false};
inline constexpr How kHow[] = {kTestsSentBack, kIntegrationFailed, kAsked, kQuestion, kCardRewritten, kEnhancement, kJudged, kTaken, kTriedAgain, kPlanRevised, kSetAside};

/// How a node's static gate rule trials stand with the owner (refusal findings on `kWorkDesk`).
struct RefusalStanding
{
    std::set<std::string> upheld;                                   ///< rules the owner upheld for this node: no more trials, attempts stay charged
    std::map<std::pair<std::string, int>, int> asked;               ///< by `(rule, pass)`: trials asked of the owner so far
    std::map<std::pair<std::string, int>, std::string> resolution;  ///< by `(rule, pass)`: latest owner resolution (`""`, `"retry"`, `"uphold"`, `"stop"`)
    std::set<std::pair<std::string, int>> open;                     ///< `(rule, pass)` pairs with an unanswered owner trial open

    [[nodiscard]] bool isUpheld(std::string_view rule) const { return upheld.contains(std::string{rule}); }
    [[nodiscard]] int askedAt(std::string_view rule, int pass) const
    {
        const auto it = asked.find({std::string{rule}, pass});
        return it == asked.end() ? 0 : it->second;
    }
    [[nodiscard]] bool isOpenAt(std::string_view rule, int pass) const { return open.contains({std::string{rule}, pass}); }
    [[nodiscard]] std::string resolutionAt(std::string_view rule, int pass) const
    {
        const auto it = resolution.find({std::string{rule}, pass});
        return it == resolution.end() ? std::string{} : it->second;
    }
    /// Whether the owner found `rule` wrong at pass `pass`: latest answered trial says `retry`, and `rule` was never upheld for this node.
    [[nodiscard]] bool foundWrong(std::string_view rule, int pass) const { return !isUpheld(rule) && resolutionAt(rule, pass) == "retry"; }
};

/// What a history makes of itself.
struct FindingReplay
{
    FindingRegister findings{findingTypes()};
    std::vector<ReplayedStatement> statements;
    std::vector<ReplayedHandOff> handOffs;
    std::vector<std::size_t> gaps;   ///< findings with nobody left to ask
    std::map<std::string, TestsStanding, std::less<>> tests;         ///< by the node whose gate the tests are part of
    std::map<std::string, RefusalStanding, std::less<>> refusals;    ///< by node: static gate rules put on trial
    std::map<std::string, int, std::less<>> restartEpochs;           ///< by node: number of restarts seen in the history
    std::map<std::string, int, std::less<>> given;                   ///< the pass that was begun with what a node was last told (`How::told`); 0 while none was
    int silenced = 0;                ///< requests the harness closed with no evidence
    int answered = 0;                ///< requests answered at all
    int untyped = 0;                 ///< statements of a kind no type covers yet

    /// The matters models raised, and how often one of them was raised again.
    [[nodiscard]] int matters() const;
    [[nodiscard]] int repeats() const { return static_cast<int>(statements.size()) - matters(); }
};

/// Something handed to whoever is to act on it, as its words are made from it.
struct Handing
{
    How how;
    Actor to;
    std::string from;      ///< the node whose failure it is; empty for what somebody asked
    int pass = 0;          ///< and the pass of it
    std::string by, note;  ///< who asked, and what is said beside the failure, or what was asked
    std::vector<const FindingRecord*> findings{};    ///< what it is asked of, and whatever else the author of `from` says of its work
};

/// What a run that goes on adds to a replay.
struct FindingTelling
{
    /// Keeps an entry under the name of its step (`cause`) and gives it back as it is on record: as it was the first time, for a step told before. `about`: the id
    /// of its finding, empty for a raise. `handing`: of a hand-off that carries the words whoever is asked is told, what to make them from; else nullptr.
    std::function<FindingEntry(const std::string& cause, const std::string& about, FindingEntry entry, const Handing* handing)> record;
};

/// `types` must outlive the replay. A type given there is replayed like any other. Pure but for what `telling` does; the same history makes the same entries.
[[nodiscard]] FindingReplay replayFindings(const std::vector<HistoryEvent>& history, const FindingTypes& types = findingTypes(), const FindingTelling& telling = {});

/// The replay as text: the counts, the first hand-off each invariant refuses of each finding, then every matter that was raised again or handed on.
[[nodiscard]] std::string toText(const FindingReplay& replay);

}  // namespace sub0squad
