#pragma once
/// @file findings.hpp
/// One accountable record for everything raised about the work (docs/architecture/findings.md): who said it, who was asked, what each answered and what that
/// answer rested on. Pure: no file, clock or model. Entries are folded into a `FindingRecord`, whose state no caller can set; an entry the rules refuse is kept
/// with the reason and changes nothing. What a type of finding is comes from data (`registry/findings/<type>.json`); what holds of every type is here:
///
///   1 a repeat attaches, and nobody is asked again unless what the last answer rested on has changed: a text, or once more a measurement;
///   2 it never goes back to a holder that returned it on the same grounds;
///   3 only evidence closes it, shown by whoever measures it, never by whoever did or ruled on the work; who raised it may withdraw it once a holder has
///     returned it, and the harness one that asks for what the harness itself sets;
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
    std::vector<std::string> raisedBy;   ///< the roles whose raises can be of the type
    std::vector<std::string> restsOn;    ///< the texts and measurements an answer rests on: only a change in one of these reopens a question
    std::vector<std::string> holders;    ///< who may be asked, in order
    std::vector<std::string> closedBy;   ///< the evidence that closes one
    std::vector<std::string> mayAmend;   ///< the texts a ruling on one may change
    std::string shownAs;                 ///< the prompt that shows one to whoever is asked

    /// Reads a type file strictly: a key it does not have, a word outside the closed lists, a word given twice or an empty list is an error that names it.
    [[nodiscard]] static std::expected<FindingType, std::string> fromJson(std::string_view text);
    bool operator==(const FindingType&) const = default;
};

using FindingTypes = std::map<std::string, FindingType, std::less<>>;
/// The registered types, by name. Throws std::runtime_error naming the file for one that cannot be read or is not called what its file is.
[[nodiscard]] const FindingTypes& findingTypes();

/// The closed lists a type file chooses from. A new word is one row of the tables in findings.cpp.
struct FindingWords
{
    std::vector<std::string> subjects, raisers, grounds, holders, evidence, amends;
};
[[nodiscard]] FindingWords findingWords();
/// Whether `role` may overturn an answer and withdraw a finding: a referee, an arbitrator, the owner.
[[nodiscard]] bool isJudge(std::string_view role);
/// Whether `role` may rule: a judge, and whoever may change the contract. Never who writes the work or the tests.
[[nodiscard]] bool mayRule(std::string_view role);
/// Whether `ground` is measured anew at each pass, where the others are texts that somebody has to change.
[[nodiscard]] bool isMeasured(std::string_view ground);

// ---- Identity ---------------------------------------------------------------------------------------------------------------------------------------------

/// What marks two raises as one matter, strongest first. Text that only resembles another is no mark.
enum class MarkKind
{
    finding,      ///< the id of the finding, as whoever speaks of it was shown it
    testId,       ///< `TestBlock::id`
    test,         ///< `<file> <title>` of a test
    values,       ///< what an assertion expected and what it got, both in words
    statement,    ///< `<node> <statement id> <question>`
    planRule,     ///< `PlanProblem::key`: a check of the harness, on the items it failed for
    direction,    ///< what somebody who may say so asked of a node: the record of its words, and the node
    shot,         ///< a drive screenshot judged by the visual reviewer, by content key
    journey,      ///< a validation journey of `project-checks.json`, by id
    refusal,      ///< a static gate rule put on trial for a node
    harnessFault, ///< a fault of the harness or host reported during a run
    span,         ///< the words of a card or brief, quoted: where a fault is, not which, so it only suggests (`FindingRecord::possibly`)
    fingerprint   ///< `fingerprintOf`: a job run again says it in the same words
};
struct Mark
{
    MarkKind kind = MarkKind::fingerprint;
    std::string value;
    auto operator<=>(const Mark&) const = default;
};
/// What a kind of evidence is (a row of the table in findings.cpp).
struct EvidenceWord
{
    std::string_view name;
    MarkKind about = MarkKind::testId;   ///< the kind of mark it is about
    std::string_view shownBy{};          ///< the role that records it: nobody else's word closes
    std::string_view raisedBy{};         ///< the role that raises the matter again when the same measurement fails
    bool ruledSubject = false;           ///< it counts only for a subject that a ruling put there (a test that replaced another)
    bool whole = false;                  ///< it is about the finding itself, named by its id: a reading, so it says what decides it
    bool carried = false;                ///< it counts only for a finding the plan was accepted with
};
/// The row of `name`, nullptr when there is none.
[[nodiscard]] const EvidenceWord* evidenceWord(std::string_view name);
/// The type a raise by `role` with `marks` is of: of the types whose raises that role makes, the one whose subject is the strongest mark given; without such a
/// mark, one whose subject can be the work or the text as a whole. nullptr when no type covers it.
[[nodiscard]] const FindingType* typeFor(const FindingTypes& types, std::string_view role, std::span<const Mark> marks);
/// The kind of mark the subject of `type` is.
[[nodiscard]] MarkKind subjectKind(const FindingType& type);
/// `<kind>:<value>`: how evidence names its subject.
[[nodiscard]] std::string toString(const Mark& mark);
/// The mark that names the finding with the id `id`: the subject of evidence that is `whole`.
[[nodiscard]] Mark markOf(std::string_view id);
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

/// What an entry does. A caller names what happened; the state follows. `carry`: the plan is accepted with the finding open, and the author of a node has it from here.
enum class FindingEvent { raise, handOff, check, giveBack, rule, amend, close, withdraw, reopen, carry };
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
    std::string key;                        ///< the entry's own key: unique in the run. One told again changes nothing
    std::string type{}, about{};            ///< in a register: the type of a raise; for any other entry, the key of a raise of its finding
    Actor by{};
    std::string text{};                     ///< what was said: the words of a raise, the reason of an answer
    std::vector<std::string> evidence{};    ///< record keys
    Grounds grounds{};                      ///< what it saw of what answers rest on

    Disposition disposition = Disposition::now;   ///< raise
    std::vector<Mark> marks{};                    ///< raise: what the matter is known by. rule: the subjects it puts in place
    std::optional<Actor> to{};                    ///< handOff, carry: who is asked. raise, giveBack: whose the matter is said to be, tried first
    bool blocking = false;                        ///< handOff to the owner: the request holds the work
    std::vector<std::string> amends{};            ///< rule: the texts it changes
    std::string overturns{};                      ///< rule, check by a judge: the key of an answer it finds wrong, of a holder the type asks before it, who may then be asked again
    std::string refused{};                        ///< amend: why the text's own checks refused the edit, empty when it was made
    std::string closing{}, subject{};             ///< close: the kind of evidence, and the mark it is about (`toString(Mark)`). withdraw by the harness: `kFixedByHarness`
};

/// What the harness says when it withdraws a finding: the thing at fault is one it sets itself, so no holder can change it. The entry's evidence is the rule or the
/// refusal that says so. Said again, or with its card changed, such a finding stays withdrawn; a measurement that fails again opens it, or a `reopen`.
inline constexpr std::string_view kFixedByHarness = "fixed-by-harness";
/// ... or when what it was found in is not what the run goes on with (a revision put back). The evidence is what was taken instead. Raised again, it is open again.
inline constexpr std::string_view kNotTaken = "not-taken";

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
    bool voided = false;     ///< a ruling whose edit was refused: it does not stand, and its author has had its say
};

/// A finding with its whole history. Made and changed only by `tell`.
struct FindingRecord
{
    std::string id, type;
    sub0canvas::ItemState state = sub0canvas::ItemState::open;
    Disposition disposition = Disposition::registered;
    std::optional<Actor> holder;           ///< who has to answer now
    std::optional<Actor> named;            ///< whose the matter was last said to be, not asked yet
    std::optional<Actor> carriedBy;        ///< the author the plan was accepted with it for: the only one who is asked while it is carried
    std::vector<Mark> marks;
    std::vector<Mark> subjects;            ///< what it was raised about, of each kind evidence can be about: a mark that attached later is no subject
    std::set<std::string> ruledSubjects;   ///< put there by a ruling that stands
    std::set<std::string> shownMet;        ///< the subjects evidence was given for since it was last opened: it closes when none is left
    std::vector<ToldEntry> history;
    std::string possibly;                  ///< in a register: the id of an earlier finding whose raise quotes the same words or is alike (`sameMatter`). Never a merge

    /// The raise that began it.
    [[nodiscard]] const FindingEntry& first() const;
    /// How many raises attached to it.
    [[nodiscard]] int repeats() const;
    /// Everyone who was asked, in order, each once.
    [[nodiscard]] std::vector<Actor> asked() const;
};

// ---- The rules --------------------------------------------------------------------------------------------------------------------------------------------

/// Adds `entry` to the history and, unless it is refused, does what it says. The refusal, when there is one. The history is in the order of `at` and `key`
/// whatever order it is told in: an entry that arrives late is put in its place and what follows it is told again; one told twice changes nothing.
std::optional<FindingRefusal> tell(const FindingType& type, FindingRecord& record, FindingEntry entry);
/// The record `entries` make, whatever order they are given in: writers do not wait for each other.
[[nodiscard]] FindingRecord foldFinding(const FindingType& type, std::string id, std::vector<FindingEntry> entries);

/// Whether anything the answer at `history[answer]` rested on has changed since, by a hand other than `except`'s: since it was asked, where the answer still
/// rests on what stood then. `kind` narrows it to the texts or to the measurements.
enum class GroundKind { any, texts, measurements };
[[nodiscard]] bool groundsChanged(const FindingType& type, const FindingRecord& record, std::size_t answer, const Actor& except = {}, GroundKind kind = GroundKind::any);
/// Why `holder` may not be asked now; nullopt when it may.
[[nodiscard]] std::optional<FindingRefusal> whyNotAsk(const FindingType& type, const FindingRecord& record, const Actor& holder);
[[nodiscard]] inline bool mayAsk(const FindingType& type, const FindingRecord& record, const Actor& holder) { return !whyNotAsk(type, record, holder); }
/// Who is asked next: the author it is carried by; else whose it was last said to be, then the type's holders in order. `roster` says who fills each role for this finding; a role it does not
/// fill is passed over. nullopt when nobody is left.
[[nodiscard]] std::optional<Actor> nextHolder(const FindingType& type, const FindingRecord& record, std::span<const Actor> roster);
/// Whether it is a gap: open, to be acted on, with nobody asked and nobody left to ask.
[[nodiscard]] bool isGap(const FindingType& type, const FindingRecord& record, std::span<const Actor> roster);
/// Whether it still waits for an answer or for evidence.
[[nodiscard]] bool isOpen(const FindingRecord& record);

/// The findings of a run: a raise finds its matter here or begins a new one. What it holds depends on its entries, not on the order they arrive in: one that
/// arrives late is put in its place and the rest are told again, after which indices may differ. Ids hold: `F<key>` names the finding that has the raise `key`.
class FindingRegister
{
public:
    explicit FindingRegister(const FindingTypes& types = findingTypes()) : types_(&types) {}

    /// Records an entry: a raise by its `type` and marks, any other by the finding `about` names. The refusal, when there is one.
    std::optional<FindingRefusal> add(FindingEntry entry);
    /// Records a raise under the finding of `type` that a mark of it names, the strongest mark first, else as a new one. A mark another finding is known by
    /// stays that one's. Its index.
    std::size_t raise(const FindingType& type, FindingEntry entry);
    std::optional<FindingRefusal> tell(std::size_t finding, FindingEntry entry);
    /// The finding of `type` one of `marks` names, the strongest mark first; one named by its id, whatever its type. Quoted words name none.
    [[nodiscard]] std::optional<std::size_t> find(std::string_view type, std::span<const Mark> marks) const;

    [[nodiscard]] const std::vector<FindingRecord>& all() const { return records_; }
    [[nodiscard]] const FindingType& typeOf(std::size_t finding) const;
    /// The open findings raised by, held for or carried by `node`.
    [[nodiscard]] std::vector<std::size_t> openAt(std::string_view node) const;

private:
    std::optional<FindingRefusal> place(FindingEntry entry);
    [[nodiscard]] std::string alike(const FindingEntry& raise) const;

    const FindingTypes* types_;
    std::vector<FindingEntry> log_;                              ///< every entry as it was given, in order
    std::map<std::string, std::size_t, std::less<>> raises_;    ///< the finding of each raise
    std::vector<FindingRecord> records_;
};

/// The finding as whoever is asked sees it: the type's `shownAs` prompt with what was raised and every earlier answer.
[[nodiscard]] std::string shown(const FindingType& type, const FindingRecord& record);

}  // namespace sub0squad
