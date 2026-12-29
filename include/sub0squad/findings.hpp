#pragma once
/// @file findings.hpp
/// One accountable record for everything raised about the work (docs/architecture/findings.md): who said it, who was asked, what each answered and what that
/// answer rested on. Pure: no file, clock or model. Entries are folded into a `FindingRecord`, whose state no caller can set; an entry the rules refuse is kept
/// with the reason and changes nothing. What a type of finding is comes from data (`registry/findings/<type>.json`); what holds of every type is here:
///
///   1 a repeat attaches, and nobody is asked again unless what the last answer rested on has changed;
///   2 it never goes back to a holder that returned it on the same grounds;
///   3 only evidence closes it;
///   4 with no holder left to ask it is a gap;
///   5 every entry stays;
///   6 one that is only registered is never handed off.

#include "sub0canvas/store.hpp"
#include "sub0squad/review.hpp"

#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

// ---- Types: data, its words from closed lists -------------------------------------------------------------------------------------------------------------

/// A type of finding as its file describes it (`finding-type-1`).
struct FindingType
{
    std::string name;
    int version = 1;
    std::string subject;                 ///< what a finding of the type is about: the kind of mark that makes a raise one of it (`FindingWords::subjects`)
    std::vector<std::string> restsOn;    ///< the texts and measurements an answer rests on: only a change in one of these reopens a question
    std::vector<std::string> holders;    ///< who may be asked, in order
    std::vector<std::string> closedBy;   ///< the evidence that closes one
    std::vector<std::string> mayAmend;   ///< the texts a ruling on one may change
    std::string shownAs;                 ///< the prompt that shows one to whoever is asked

    /// Reads a type file strictly: a key it does not have, a word outside the closed lists, a word given twice or an empty list is an error that names it.
    [[nodiscard]] static std::expected<FindingType, std::string> fromJson(std::string_view text);
    bool operator==(const FindingType&) const = default;
};

/// The registered types, by name. Throws std::runtime_error naming the file for one that cannot be read or is not called what its file is.
[[nodiscard]] const std::map<std::string, FindingType, std::less<>>& findingTypes();

/// The closed lists a type file chooses from. A new word is one row of the tables in findings.cpp.
struct FindingWords
{
    std::vector<std::string> subjects, grounds, holders, evidence, amends;
};
[[nodiscard]] FindingWords findingWords();
/// Whether `role` may overturn a finding: a referee, an arbitrator, the owner.
[[nodiscard]] bool isJudge(std::string_view role);
/// Whether `evidence` counts only for a subject that a ruling put there (a test that replaced another).
[[nodiscard]] bool needsRuledSubject(std::string_view evidence);

// ---- Identity ---------------------------------------------------------------------------------------------------------------------------------------------

/// What marks two raises as one matter, strongest first. Text that only resembles another is no mark.
enum class MarkKind
{
    finding,      ///< the id of the finding, as the raiser was shown it
    testId,       ///< `TestBlock::id`
    test,         ///< `<file> <title>` of a test
    values,       ///< what an assertion expected and what it got, both in words
    statement,    ///< `<node> <statement id> <question>`
    span,         ///< the words of a card or brief, quoted
    fingerprint   ///< `fingerprintOf`: a job run again says it in the same words
};
struct Mark
{
    MarkKind kind = MarkKind::fingerprint;
    std::string value;
    auto operator<=>(const Mark&) const = default;
};
/// `<kind>:<value>`: how evidence names its subject.
[[nodiscard]] std::string toString(const Mark& mark);
/// The same mark; of two quoted spans, one that holds the other.
[[nodiscard]] bool sameMark(const Mark& a, const Mark& b);

// ---- Entries ----------------------------------------------------------------------------------------------------------------------------------------------

/// Who acts or is asked: a role, and the node it acts for ("" for one that serves the whole run).
struct Actor
{
    std::string role, node;
    auto operator<=>(const Actor&) const = default;
};
/// `<role>:<node>`, or the role alone.
[[nodiscard]] std::string toString(const Actor& actor);

/// What an entry does. A caller names what happened; the state follows.
enum class FindingEvent { raise, handOff, check, giveBack, rule, amend, close, withdraw, reopen };
[[nodiscard]] std::string_view toString(FindingEvent event);

/// One text or measurement as an entry saw it.
struct Ground
{
    std::string id;     ///< its content id
    std::string by{};   ///< who wrote it (`toString(Actor)`); empty for a measurement. What a holder wrote itself is no new ground for asking it again
    bool operator==(const Ground&) const = default;
};
/// By a word of `FindingWords::grounds`, or `<word>/<which one>` where a finding rests on several: one that was not known when an answer was given is learned later,
/// and is no change.
using Grounds = std::map<std::string, Ground, std::less<>>;

/// One entry of a finding's history, as somebody recorded it.
struct FindingEntry
{
    FindingEvent event = FindingEvent::raise;
    std::uint64_t at = 0;                   ///< its order in the run; entries of one time are ordered by `key`
    std::string key;                        ///< the entry's own key: unique within the finding
    Actor by;
    std::string text{};                     ///< what was said: the words of a raise, the reason of an answer
    std::vector<std::string> evidence{};    ///< record keys
    Grounds grounds{};                      ///< what it saw of what answers rest on

    Disposition disposition = Disposition::now;   ///< raise
    std::vector<Mark> marks{};                    ///< raise: what the matter is known by. rule: the subjects it puts in place
    std::optional<Actor> to{};                    ///< handOff: who is asked. raise, giveBack: whose the matter is said to be, tried first
    bool blocking = false;                        ///< handOff to the owner: the request holds the work
    std::vector<std::string> amends{};            ///< rule: the texts it changes
    std::string overturns{};                      ///< rule, check: the key of an answer it finds wrong, whose holder may then be asked again
    std::string refused{};                        ///< amend: why the text's own checks refused the edit, empty when it was made
    std::string closing{}, subject{};             ///< close: the kind of evidence, and the mark it is about (`toString(Mark)`)
    std::string supersededBy{};                   ///< withdraw: the finding that takes its place
};

/// Why an entry is not accepted: the invariant it would break, 0 for a step the finding's state does not have.
struct FindingRefusal
{
    int invariant = 0;
    std::string why;
};

/// An entry as it was told, and what became of it.
struct ToldEntry
{
    FindingEntry entry;
    std::optional<FindingRefusal> refusal{};
    bool attached = false;   ///< a raise of a matter already on record
    bool voided = false;     ///< a ruling whose edit was refused: it does not stand
};

/// A finding with its whole history. Made and changed only by `tell`.
struct FindingRecord
{
    std::string id, type;
    sub0canvas::ItemState state = sub0canvas::ItemState::open;
    Disposition disposition = Disposition::registered;
    std::optional<Actor> holder;           ///< who has to answer now
    std::optional<Actor> named;            ///< whose the matter was last said to be, not asked yet
    std::vector<Mark> marks;
    std::set<std::string> ruledSubjects;   ///< put there by a ruling that stands
    std::vector<ToldEntry> history;

    /// How many raises attached to it.
    [[nodiscard]] int repeats() const;
    /// Everyone who was asked, in order, each once.
    [[nodiscard]] std::vector<Actor> asked() const;
};

// ---- The rules --------------------------------------------------------------------------------------------------------------------------------------------

/// Adds `entry` to the history and, unless it is refused, does what it says. The refusal, when there is one.
std::optional<FindingRefusal> tell(const FindingType& type, FindingRecord& record, FindingEntry entry);
/// The record `entries` make, whatever order they are given in: writers do not wait for each other.
[[nodiscard]] FindingRecord foldFinding(const FindingType& type, std::string id, std::vector<FindingEntry> entries);

/// Whether anything the answer at `history[answer]` rested on has changed since, by a hand other than `except`'s.
[[nodiscard]] bool groundsChanged(const FindingType& type, const FindingRecord& record, std::size_t answer, const Actor& except = {});
/// Why `holder` may not be asked now; nullopt when it may.
[[nodiscard]] std::optional<FindingRefusal> whyNotAsk(const FindingType& type, const FindingRecord& record, const Actor& holder);
[[nodiscard]] inline bool mayAsk(const FindingType& type, const FindingRecord& record, const Actor& holder) { return !whyNotAsk(type, record, holder); }
/// Who is asked next: whose it was last said to be, then the type's holders in order. `roster` says who fills each role for this finding; a role it does not
/// fill is passed over. nullopt when nobody is left.
[[nodiscard]] std::optional<Actor> nextHolder(const FindingType& type, const FindingRecord& record, std::span<const Actor> roster);
/// Whether it is a gap: open, to be acted on, with nobody asked and nobody left to ask.
[[nodiscard]] bool isGap(const FindingType& type, const FindingRecord& record, std::span<const Actor> roster);
/// Whether it still waits for an answer or for evidence.
[[nodiscard]] bool isOpen(const FindingRecord& record);

/// The findings of a run: a raise finds its matter here or begins a new one.
class FindingRegister
{
public:
    /// Records a raise under the finding a mark of it names, the strongest mark first, else as a new finding `F<n>` of `type`. Its index.
    std::size_t raise(const FindingType& type, FindingEntry entry);
    /// The finding one of `marks` names, the strongest mark first.
    [[nodiscard]] std::optional<std::size_t> find(std::span<const Mark> marks) const;
    std::optional<FindingRefusal> tell(std::size_t finding, FindingEntry entry);

    [[nodiscard]] const std::vector<FindingRecord>& all() const { return records_; }
    [[nodiscard]] const FindingType& typeOf(std::size_t finding) const;
    /// The open findings raised by, or held for, `node`.
    [[nodiscard]] std::vector<std::size_t> openAt(std::string_view node) const;

private:
    std::vector<FindingRecord> records_;
};

/// The finding as whoever is asked sees it: the type's `shownAs` prompt with what was raised and every earlier answer.
[[nodiscard]] std::string shown(const FindingType& type, const FindingRecord& record);

}  // namespace sub0squad
