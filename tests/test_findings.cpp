// The findings core (docs/architecture/findings.md, section 3). One conformance suite is driven over EVERY type in registry/findings: each invariant, every
// holder returning, each closing evidence missing and given, grounds changed and unchanged, reopening, and the entries folded in any writer's order. A new type
// file is covered by being there. Beside it: what a type file may say, and what makes two raises one matter.
#include "check.hpp"
#include "sub0squad/findings.hpp"

#include <algorithm>
#include <format>
#include <functional>
#include <random>
#include <string>

using namespace sub0squad;
using sub0canvas::ItemState;

namespace {

const Mark kTest{MarkKind::testId, "abc"};
const Mark kReplaced{MarkKind::testId, "def"};
const std::vector<Mark> kMatter{kTest, {MarkKind::statement, "n a1 wrong"}, {MarkKind::span, "as the card says"}, {MarkKind::planRule, "card-budget | dev-a |"},
                                {MarkKind::direction, "journal/7 dev-a"}, {MarkKind::shot, "shot-1"}, {MarkKind::journey, "journey-1"},
                                {MarkKind::refusal, "n supplied-uses"}, {MarkKind::harnessFault, "browser-start"}};   // a subject for every kind of evidence

/// The subject `evidence` is about, of a matter raised with `kMatter` as the finding `F1`.
Mark subjectOf(const EvidenceWord& evidence) { return evidence.whole ? markOf("F1") : *std::ranges::find(kMatter, evidence.about, &Mark::kind); }
/// The first piece of evidence of a type that needs no ruling.
const EvidenceWord& direct(const FindingType& type)
{
    return *evidenceWord(*std::ranges::find_if(type.closedBy, [](const std::string& name) { return !evidenceWord(name)->ruledSubject; }));
}
/// The last judge a type asks.
Actor topJudge(const FindingType& type) { return {*std::ranges::find_last_if(type.holders, isJudge).begin(), "n"}; }

/// A finding of one type, told entry by entry; every ground the type's answers rest on is seen in a version of its own.
struct Told
{
    const FindingType& type;
    FindingRecord record{};
    std::vector<FindingEntry> entries{};
    std::map<std::string, int, std::less<>> versions{};

    explicit Told(const FindingType& t) : type(t) { record.id = "F1"; }

    [[nodiscard]] Grounds grounds(const std::string& by = {}) const
    {
        Grounds out;
        for (const std::string& name : findingWords().grounds) {
            const auto at = versions.find(name);
            out[name] = {std::format("{}-{}", name, at == versions.end() ? 0 : at->second), by};
        }
        return out;
    }
    std::optional<FindingRefusal> tell(FindingEvent event, const Actor& by, const std::function<void(FindingEntry&)>& with = {}, const std::string& changedBy = {})
    {
        FindingEntry entry;
        entry.event = event;
        entry.at = entries.size() + 1;
        entry.key = std::format("e{}", entry.at);
        entry.by = by;
        entry.text = "said";
        entry.grounds = grounds(changedBy);
        if (with) with(entry);
        entries.push_back(entry);
        return sub0squad::tell(type, record, std::move(entry));
    }
    std::optional<FindingRefusal> raise(Disposition disposition = Disposition::now, const std::string& changedBy = {})
    {
        return tell(FindingEvent::raise, {"somebody", "n"}, [&](FindingEntry& e) { e.disposition = disposition; e.marks = kMatter; }, changedBy);
    }
    std::optional<FindingRefusal> ask(const Actor& holder) { return tell(FindingEvent::handOff, {"harness", ""}, [&](FindingEntry& e) { e.to = holder; }); }
    std::optional<FindingRefusal> giveBack(const Actor& holder) { return tell(FindingEvent::giveBack, holder); }
    /// The measurement behind `evidence` fails again.
    std::optional<FindingRefusal> failAgain(const EvidenceWord& evidence)
    {
        return tell(FindingEvent::raise, {std::string{evidence.raisedBy}, "n"}, [&](FindingEntry& e) { e.marks = kMatter; e.evidence = {"record"}; });
    }
    std::optional<FindingRefusal> close(const EvidenceWord& with, const Mark& subject, const std::function<void(FindingEntry&)>& but = {})
    {
        return tell(FindingEvent::close, {std::string{with.shownBy}, ""}, [&](FindingEntry& e) {
            e.closing = with.name;
            e.subject = toString(subject);
            e.evidence = {"gate/n/p1/verdict@r1"};
            if (but) but(e);
        });
    }
    std::optional<FindingRefusal> carry(const Actor& to)
    {
        return tell(FindingEvent::carry, {"harness", ""}, [&](FindingEntry& e) { e.to = to; e.evidence = {"planning/plan@r4"}; });
    }
    std::optional<FindingRefusal> rule(const Actor& by) { return tell(FindingEvent::rule, by, [&](FindingEntry& e) { e.amends = {type.mayAmend.front()}; }); }
};

std::vector<Actor> everyone(const FindingType& type)
{
    std::vector<Actor> out;
    for (const std::string& role : type.holders) out.push_back({role, "n"});
    std::ranges::reverse(out);   // the order is the type's, not the roster's
    return out;
}

int invariant(const std::optional<FindingRefusal>& refusal) { return refusal ? refusal->invariant : -1; }

// ---- The suite ------------------------------------------------------------------------------------------------------------------------------------------------

/// Invariants 1, 2, 4 and 5: every holder is asked once, in the type's order, and returns it; then it is a gap that names them all.
void everyHolderReturns(const FindingType& type)
{
    Told t{type};
    CHECK(!t.raise());
    const std::vector<Actor> roster = everyone(type);
    for (const std::string& role : type.holders) {
        const auto next = nextHolder(type, t.record, roster);
        CHECK(next && next->role == role);
        if (!next) return;
        CHECK(!isGap(type, t.record, roster));
        CHECK(!t.ask(*next));
        CHECK_EQ(invariant(whyNotAsk(type, t.record, *next)), 1);   // it has it
        CHECK(!t.giveBack(*next));
        CHECK_EQ(invariant(whyNotAsk(type, t.record, *next)), 2);
        CHECK(!t.raise());   // raised again in between: it attaches, and opens nothing
        CHECK_EQ(invariant(t.ask(*next)), 2);
    }
    CHECK(!nextHolder(type, t.record, roster));
    CHECK(isGap(type, t.record, roster));
    CHECK(t.record.state == ItemState::open);
    CHECK_EQ(t.record.asked().size(), type.holders.size());
    CHECK_EQ(static_cast<std::size_t>(t.record.repeats()), type.holders.size());
    CHECK_EQ(t.record.history.size(), t.entries.size());   // the refused ones too
    const std::string text = shown(type, t.record);
    for (const std::string& role : type.holders) CHECK(text.contains(role + ":n, return: said"));
}

/// Only a change in what an answer rested on opens the question again, and not one the holder made itself.
void changedGrounds(const FindingType& type)
{
    const Actor holder{type.holders.front(), "n"}, other{"somebody", "else"};
    for (const FindingEvent answer : {FindingEvent::giveBack, FindingEvent::check})
        for (const std::string& name : findingWords().grounds)
            for (const std::string& by : {std::string{}, toString(other), toString(holder)}) {
                Told t{type};
                (void)t.raise();
                (void)t.ask(holder);
                CHECK(!t.tell(answer, holder, [](FindingEntry& e) { e.evidence = {"x"}; }));
                ++t.versions[name];
                (void)t.raise(Disposition::now, by);
                const bool opens = std::ranges::contains(type.restsOn, name) && by != toString(holder);
                CHECK_EQ(mayAsk(type, t.record, holder), opens);
                CHECK_EQ(invariant(t.ask(holder)), opens ? -1 : answer == FindingEvent::giveBack ? 2 : 1);
            }
    // A ground nobody had seen when the answer was given is learned, not changed; one that changed and changed back is as it was.
    Told t{type};
    (void)t.raise();
    (void)t.ask(holder);
    (void)t.giveBack(holder);
    (void)t.tell(FindingEvent::raise, {"reviewer", "n"}, [&](FindingEntry& e) { e.grounds = {{type.restsOn.front() + "/another", {"new", ""}}}; });
    CHECK(!mayAsk(type, t.record, holder));
    ++t.versions[type.restsOn.front()];
    (void)t.raise();
    CHECK(mayAsk(type, t.record, holder));
    --t.versions[type.restsOn.front()];
    (void)t.raise();
    CHECK(!mayAsk(type, t.record, holder));
}

/// Invariant 3: only the type's own evidence closes it: shown by whoever measures it, about what was raised, and saying what it rests on.
void onlyEvidenceCloses(const FindingType& type)
{
    for (const std::string& name : findingWords().evidence) {
        const EvidenceWord& evidence = *evidenceWord(name);
        const Mark subject = subjectOf(evidence);
        Told t{type};
        (void)t.raise();
        CHECK_EQ(invariant(t.tell(FindingEvent::close, {"harness", ""})), 3);   // silence
        CHECK_EQ(invariant(t.close(evidence, subject, [](FindingEntry& e) { e.evidence.clear(); })), 3);
        CHECK_EQ(invariant(t.close(evidence, subject, [](FindingEntry& e) { e.grounds.clear(); })), 3);
        CHECK_EQ(invariant(t.close(evidence, {subject.kind, "another"})), 3);
        for (const std::string& role : findingWords().holders) CHECK_EQ(invariant(t.close(evidence, subject, [&](FindingEntry& e) { e.by = {role, "n"}; })), 3);
        CHECK(t.record.state == ItemState::open);
        if (!std::ranges::contains(type.closedBy, name)) { CHECK_EQ(invariant(t.close(evidence, subject)), 3); continue; }
        if (evidence.whole) CHECK_EQ(invariant(t.close(evidence, subject, [](FindingEntry& e) { e.text.clear(); })), 3);   // it says what decides it
        if (evidence.carried) {
            CHECK_EQ(invariant(t.close(evidence, subject)), 3);
            (void)t.ask(topJudge(type));
            (void)t.giveBack(topJudge(type));
            CHECK(!t.carry({"author", "n"}));
            CHECK(!t.close(evidence, subject));
        } else if (!evidence.ruledSubject) {
            CHECK(!t.close(evidence, subject));
        } else {
            CHECK_EQ(invariant(t.close(evidence, subject)), 3);
            (void)t.ask(topJudge(type));
            CHECK(!t.tell(FindingEvent::rule, topJudge(type), [&](FindingEntry& e) { e.amends = {type.mayAmend.front()}; e.marks = {kReplaced}; }));
            CHECK(!t.close(evidence, kReplaced));
        }
        CHECK(t.record.state == ItemState::verified);
        CHECK_EQ(invariant(t.close(evidence, subject)), 0);
        // Said again with nothing changed it stays closed and attaches; it opens when what it rested on has changed.
        CHECK(!t.raise());
        CHECK(t.record.state == ItemState::verified);
        CHECK_EQ(invariant(t.tell(FindingEvent::reopen, {"harness", ""})), 1);
        ++t.versions[type.restsOn.front()];
        CHECK(!t.raise());
        CHECK(t.record.state == ItemState::open);
    }
    Told t{type};
    (void)t.raise();
    (void)t.close(direct(type), subjectOf(direct(type)));
    ++t.versions[type.restsOn.back()];
    CHECK(!t.tell(FindingEvent::reopen, {"harness", ""}));
    CHECK(t.record.state == ItemState::open);
}

/// A subject that attached later (a test its author wrote anew under the same name) closes nothing; one raised with several closes when each is met.
void onlyItsSubjectsClose(const FindingType& type)
{
    const EvidenceWord& evidence = direct(type);
    const Mark first = subjectOf(evidence), later{evidence.about, "written later"};
    Told t{type};
    if (evidence.whole) {   // the finding itself, by its own id and no other, whatever it was raised about
        (void)t.raise();
        CHECK_EQ(invariant(t.close(evidence, later)), 3);
        for (const Mark& mark : kMatter) CHECK_EQ(invariant(t.close(evidence, mark)), 3);
        CHECK(!t.close(evidence, first));
        CHECK(t.record.state == ItemState::verified);
        return;
    }
    (void)t.raise();
    (void)t.tell(FindingEvent::raise, {"somebody", "n"}, [&](FindingEntry& e) { e.marks = {first, later}; });
    CHECK(std::ranges::contains(t.record.marks, later));
    CHECK_EQ(invariant(t.close(evidence, later)), 3);
    CHECK(!t.close(evidence, first));
    CHECK(t.record.state == ItemState::verified);

    Told both{type};
    (void)both.tell(FindingEvent::raise, {"somebody", "n"}, [&](FindingEntry& e) { e.marks = {first, later}; });
    CHECK(!both.close(evidence, first));
    CHECK(both.record.state == ItemState::open);
    CHECK(!both.close(evidence, later));
    CHECK(both.record.state == ItemState::verified);
}

/// What fails again is not hidden by a ruling or by an earlier pass, though nothing it rests on has changed: it opens, whoever ruled is not asked again, and
/// it comes to a gap in the end.
void failingAgainIsSeen(const FindingType& type)
{
    const EvidenceWord& evidence = direct(type);
    const std::vector<Actor> roster = everyone(type);
    Told t{type};
    (void)t.raise();
    std::size_t asked = 0;
    for (; asked < 100; ++asked) {
        const auto next = nextHolder(type, t.record, roster);
        if (!next) break;
        CHECK(!t.ask(*next));
        if (!mayRule(next->role)) { (void)t.giveBack(*next); continue; }
        CHECK(!t.rule(*next));
        CHECK(t.record.state == ItemState::done);
        CHECK(!t.raise());
        CHECK(t.record.state == ItemState::done);   // only said again
        CHECK(!t.failAgain(evidence));
        CHECK(t.record.state == ItemState::open);
    }
    CHECK_EQ(asked, roster.size());
    CHECK(isGap(type, t.record, roster));

    Told closed{type};
    (void)closed.raise();
    (void)closed.close(evidence, subjectOf(evidence));
    CHECK(!closed.failAgain(evidence));
    CHECK(closed.record.state == ItemState::open);
}

/// Nobody is asked for ever: a measurement that differs at every pass is worth one more look, a text that somebody changed a new one.
void askingEnds(const FindingType& type)
{
    const std::vector<Actor> roster = everyone(type);
    for (const std::string& name : type.restsOn) {
        Told t{type};
        (void)t.raise();
        std::size_t asked = 0;
        for (; asked < 200; ++asked) {
            const auto next = nextHolder(type, t.record, roster);
            if (!next) break;
            CHECK(!t.ask(*next));
            if (asked % 2) CHECK(!t.tell(FindingEvent::check, *next, [](FindingEntry& e) { e.evidence = {"x"}; }));
            else CHECK(!t.giveBack(*next));
            if (isMeasured(name)) ++t.versions[name];
            (void)t.failAgain(direct(type));
        }
        CHECK_EQ(asked, roster.size() * (isMeasured(name) ? 2 : 1));
        CHECK(isGap(type, t.record, roster));
    }
}

/// An answer given on what stood when it was asked, after somebody had seen it change: the question is open again at once. Asked anew, it cannot give the old
/// one for ever.
void lateAnswers(const FindingType& type)
{
    const Actor holder{type.holders.front(), "n"};
    const std::string& name = type.restsOn.front();
    Told t{type};
    (void)t.raise();
    (void)t.ask(holder);
    const Grounds old = t.grounds();
    ++t.versions[name];
    (void)t.raise();
    CHECK(!t.tell(FindingEvent::giveBack, holder, [&](FindingEntry& e) { e.grounds = old; }));
    CHECK(mayAsk(type, t.record, holder));
    CHECK(!t.ask(holder));
    CHECK(!t.tell(FindingEvent::giveBack, holder, [&](FindingEntry& e) { e.grounds = old; }));
    CHECK(!mayAsk(type, t.record, holder));
    // A ruling made so does not stand in the way.
    const Actor judge = topJudge(type);
    Told ruled{type};
    (void)ruled.raise();
    (void)ruled.ask(judge);
    ++ruled.versions[name];
    (void)ruled.raise();
    CHECK(!ruled.tell(FindingEvent::rule, judge, [&](FindingEntry& e) { e.grounds = old; }));
    CHECK(ruled.record.state == ItemState::open);
    CHECK(mayAsk(type, ruled.record, judge));
}

/// Entries are what they are in whatever order they come, each once.
void anyOrder(const FindingType& type)
{
    const Actor holder{type.holders.front(), "n"};
    Told t{type};
    CHECK_EQ(invariant(t.ask(holder)), 0);
    CHECK_EQ(invariant(t.tell(FindingEvent::withdraw, topJudge(type))), 0);   // twice before anything was raised
    CHECK(!t.raise());
    CHECK(t.record.state == ItemState::open);
    CHECK(!t.ask(holder));
    CHECK(!t.giveBack(holder));
    const FindingEntry returned = t.entries.back();
    ++t.versions[type.restsOn.front()];
    (void)t.raise();
    const std::size_t entries = t.record.history.size();
    CHECK(!sub0squad::tell(type, t.record, returned));   // read again: what became of it, and nothing else
    CHECK_EQ(t.record.history.size(), entries);
    CHECK(mayAsk(type, t.record, holder));
}

/// Invariant 6.
void registeredWaits(const FindingType& type)
{
    for (const Disposition disposition : {Disposition::registered, Disposition::declined}) {
        Told t{type};
        (void)t.raise(disposition);
        for (const std::string& role : type.holders) CHECK_EQ(invariant(t.ask({role, "n"})), 6);
        CHECK(!nextHolder(type, t.record, everyone(type)));
        CHECK(!isGap(type, t.record, everyone(type)));
        CHECK(!t.raise());   // taken up
        CHECK(mayAsk(type, t.record, {type.holders.front(), "n"}));
        (void)t.raise(Disposition::registered);   // a later, weaker raise takes nothing back
        CHECK(mayAsk(type, t.record, {type.holders.front(), "n"}));
    }
}

void rulings(const FindingType& type)
{
    // Who does the work or writes the tests answers for it and rules on nothing; who may change the contract puts no test in another's place.
    for (const std::string& role : type.holders) {
        Told t{type};
        (void)t.raise();
        (void)t.ask({role, "n"});
        CHECK_EQ(invariant(t.tell(FindingEvent::rule, {role, "n"}, [&](FindingEntry& e) { e.marks = {kReplaced}; })), isJudge(role) ? -1 : 3);
        if (!isJudge(role)) CHECK_EQ(invariant(t.rule({role, "n"})), mayRule(role) ? -1 : 3);
    }
    const Actor ruler = topJudge(type);
    for (const std::string& text : findingWords().amends) {
        Told t{type};
        (void)t.raise();
        CHECK_EQ(invariant(t.tell(FindingEvent::rule, ruler)), 0);   // nobody asked it
        (void)t.ask(ruler);
        const bool may = std::ranges::contains(type.mayAmend, text);
        CHECK_EQ(invariant(t.tell(FindingEvent::rule, ruler, [&](FindingEntry& e) { e.amends = {text}; })), may ? -1 : 0);
        CHECK(t.record.state == (may ? ItemState::done : ItemState::open));
        if (!may) continue;
        // The edit is made, once and by its author: the ruling rests on the text as it is now.
        CHECK_EQ(invariant(t.tell(FindingEvent::amend, {"stranger", "z"})), 0);
        ++t.versions[type.restsOn.front()];
        CHECK(!t.tell(FindingEvent::amend, ruler));
        CHECK(!t.raise());
        CHECK(t.record.state == ItemState::done);
        CHECK_EQ(invariant(t.ask({type.holders.front(), "n"})), 1);
        ++t.versions[type.restsOn.front()];
        CHECK_EQ(invariant(t.tell(FindingEvent::amend, ruler)), 1);
        CHECK(!t.raise());
        CHECK(t.record.state == ItemState::open);
    }
    Told silent{type};
    (void)silent.raise();
    (void)silent.ask(ruler);
    CHECK(!silent.tell(FindingEvent::rule, ruler));
    CHECK_EQ(invariant(silent.tell(FindingEvent::amend, ruler)), 0);   // it changes no text
    // The edit is refused by the text's own checks: the ruling does not stand, its author has had its say, and the next holder sees that it was tried.
    Told t{type};
    (void)t.raise();
    (void)t.ask(ruler);
    (void)t.tell(FindingEvent::rule, ruler, [&](FindingEntry& e) { e.amends = {type.mayAmend.front()}; e.marks = {kReplaced}; });
    CHECK(!t.tell(FindingEvent::amend, ruler, [](FindingEntry& e) { e.refused = "the card is too long"; }));
    CHECK(t.record.state == ItemState::open);
    CHECK(!t.record.holder);
    CHECK(t.record.ruledSubjects.empty());
    CHECK_EQ(invariant(t.ask(ruler)), 2);
    CHECK(shown(type, t.record).contains("it does not stand"));
}

void answersAreTheHolders(const FindingType& type)
{
    const Actor holder{type.holders.front(), "n"}, other{type.holders.back(), "m"};
    Told t{type};
    (void)t.raise();
    CHECK_EQ(invariant(t.ask({"nobody", "n"})), 0);
    CHECK_EQ(invariant(t.tell(FindingEvent::handOff, {"harness", ""})), 0);
    CHECK(!t.ask(holder));
    CHECK_EQ(invariant(t.ask(other)), 1);                                                                 // one at a time
    CHECK_EQ(invariant(t.giveBack(other)), 0);                                                            // not asked
    CHECK_EQ(invariant(t.tell(FindingEvent::check, holder)), 3);                                          // no evidence
    CHECK_EQ(invariant(t.tell(FindingEvent::giveBack, holder, [](FindingEntry& e) { e.text.clear(); })), 0);
    // A return may say whose the matter is: that one is next, before the type's order, unless it is no holder.
    CHECK(!t.tell(FindingEvent::giveBack, holder, [&](FindingEntry& e) { e.to = other; }));
    CHECK(nextHolder(type, t.record, everyone(type)) == other);
    // A judge asked later finds the return wrong: the first may be asked again. Nobody else can, nor the first of its judge.
    if (type.holders.size() > 1) {
        const std::string returned = t.entries.back().key;
        CHECK(!mayAsk(type, t.record, holder));
        (void)t.ask(other);
        const auto finds = [&](const Actor& by, const std::string& wrong) {
            return t.tell(FindingEvent::check, by, [&](FindingEntry& e) { e.evidence = {"x"}; e.overturns = wrong; });
        };
        CHECK_EQ(invariant(finds(other, "no such answer")), 2);
        CHECK(!finds(other, returned));
        const std::string judged = t.entries.back().key;
        CHECK(mayAsk(type, t.record, holder));
        (void)t.ask(holder);
        CHECK_EQ(invariant(finds(holder, judged)), 2);
        CHECK(!mayAsk(type, t.record, other));
    }
    for (const std::string& role : type.holders) {   // nor any judge of its own answer, or of one asked after it: two would find each other wrong for ever
        if (!isJudge(role)) continue;
        Told u{type};
        (void)u.raise();
        (void)u.ask(topJudge(type));
        (void)u.giveBack(topJudge(type));
        const std::string last = u.entries.back().key;
        ++u.versions[type.restsOn.front()];
        CHECK(!u.ask({role, "n"}));
        CHECK_EQ(invariant(u.tell(FindingEvent::check, {role, "n"}, [&](FindingEntry& e) { e.evidence = {"x"}; e.overturns = last; })), 2);
    }
    for (const std::string& role : type.holders) {   // of an answer asked for before it, whoever is no judge
        if (isJudge(role) || role == type.holders.front()) continue;
        Told u{type};
        (void)u.raise();
        (void)u.ask(holder);
        (void)u.giveBack(holder);
        const std::string first = u.entries.back().key;
        (void)u.ask({role, "n"});
        CHECK_EQ(invariant(u.tell(FindingEvent::check, {role, "n"}, [&](FindingEntry& e) { e.evidence = {"x"}; e.overturns = first; })), 2);
        CHECK(!mayAsk(type, u.record, holder));
    }
}

void withdrawn(const FindingType& type)
{
    Told t{type};
    (void)t.raise();
    for (const std::string& role : findingWords().holders)
        if (!isJudge(role) || !std::ranges::contains(type.holders, role)) CHECK_EQ(invariant(t.tell(FindingEvent::withdraw, {role, "n"})), 3);
    CHECK_EQ(invariant(t.tell(FindingEvent::withdraw, {"somebody", "n"})), 3);   // who raised it
    const Actor judge = topJudge(type);
    CHECK_EQ(invariant(t.tell(FindingEvent::withdraw, judge, [](FindingEntry& e) { e.text.clear(); })), 3);
    CHECK(!t.tell(FindingEvent::withdraw, judge));
    CHECK(t.record.state == ItemState::dropped);
    CHECK_EQ(invariant(t.ask({type.holders.front(), "n"})), 0);
    // It fails all the same: it is open again, and that judge has had its say.
    CHECK(!t.failAgain(direct(type)));
    CHECK(t.record.state == ItemState::open);
    CHECK_EQ(invariant(t.tell(FindingEvent::withdraw, judge)), 1);
    CHECK(!mayAsk(type, t.record, judge));
}

/// Who raised it takes it back only once a holder has returned it, only its own, and only where it is the one that measures the type.
void takenBack(const FindingType& type)
{
    const Actor holder{type.holders.front(), "n"};
    for (const std::string& role : findingWords().raisers) {
        if (isJudge(role) && std::ranges::contains(type.holders, role)) continue;   // the owner says there is no fault as a judge of it (`withdrawn`)
        const Actor raiser{role, "n"};
        const bool measures = std::ranges::any_of(type.closedBy, [&](const std::string& name) { return evidenceWord(name)->shownBy == role; });
        const auto takeBack = [&](Told& t, const Actor& by) { return invariant(t.tell(FindingEvent::withdraw, by)); };
        Told t{type};
        (void)t.tell(FindingEvent::raise, raiser, [&](FindingEntry& e) { e.marks = kMatter; e.evidence = {"record"}; });
        CHECK_EQ(takeBack(t, raiser), 3);
        (void)t.ask(holder);
        CHECK_EQ(takeBack(t, raiser), 3);
        (void)t.giveBack(holder);
        CHECK_EQ(takeBack(t, {role, "another"}), 3);
        CHECK_EQ(invariant(t.tell(FindingEvent::withdraw, raiser, [](FindingEntry& e) { e.text.clear(); })), 3);
        CHECK_EQ(takeBack(t, raiser), measures ? -1 : 3);
        if (!measures) continue;
        CHECK(t.record.state == ItemState::dropped);
        // It says it again: open, and the return it gave way to counts once.
        CHECK(!t.tell(FindingEvent::raise, raiser, [&](FindingEntry& e) { e.marks = kMatter; e.evidence = {"record"}; }));
        CHECK(t.record.state == ItemState::open);
        CHECK_EQ(takeBack(t, raiser), 3);

        Told checked{type};   // work done is no reason to take it back: that is what its evidence says
        (void)checked.tell(FindingEvent::raise, raiser, [&](FindingEntry& e) { e.marks = kMatter; });
        (void)checked.ask(holder);
        (void)checked.tell(FindingEvent::check, holder, [](FindingEntry& e) { e.evidence = {"x"}; });
        CHECK_EQ(takeBack(checked, raiser), 3);
    }
}

/// The harness withdraws what it sets itself, citing what says so. Said again, or with a text changed, it stays withdrawn; a measurement that fails is seen.
void fixedByTheHarness(const FindingType& type)
{
    const Actor harness{"harness", ""};
    const auto fixed = [&](Told& t, const std::function<void(FindingEntry&)>& but = {}) {
        return t.tell(FindingEvent::withdraw, harness, [&](FindingEntry& e) {
            e.closing = kFixedByHarness;
            e.evidence = {"refusal/plan-deps"};
            if (but) but(e);
        });
    };
    Told t{type};
    (void)t.raise();
    (void)t.ask({type.holders.front(), "n"});   // whoever has it: its edit was refused
    CHECK_EQ(invariant(fixed(t, [](FindingEntry& e) { e.closing.clear(); })), 3);
    CHECK_EQ(invariant(fixed(t, [](FindingEntry& e) { e.evidence.clear(); })), 3);
    CHECK_EQ(invariant(fixed(t, [](FindingEntry& e) { e.text.clear(); })), 3);
    CHECK_EQ(invariant(fixed(t, [&](FindingEntry& e) { e.by = {type.holders.front(), "n"}; })), 3);   // nobody else says so
    CHECK(!fixed(t));
    CHECK(t.record.state == ItemState::dropped && !t.record.holder);
    CHECK_EQ(invariant(fixed(t)), 0);
    ++t.versions[type.restsOn.front()];
    CHECK(!t.raise());
    CHECK(t.record.state == ItemState::dropped);
    CHECK_EQ(invariant(t.ask({type.holders.back(), "n"})), 0);
    CHECK(shown(type, t.record).contains("harness, withdraw: said"));
    CHECK(!t.failAgain(direct(type)));
    CHECK(t.record.state == (direct(type).whole ? ItemState::dropped : ItemState::open));   // a reading of the finding is no measurement
}

/// A plan is accepted with a finding open: its author has it, nobody else is asked, and the review of the work closes it.
void carriedIntoTheWork(const FindingType& type)
{
    const Actor holder{type.holders.front(), "n"}, author{"author", "built"}, reviewer{"reviewer", "built"};
    const auto closes = std::ranges::find_if(type.closedBy, [](const std::string& name) { return evidenceWord(name)->carried; });
    Told t{type};
    (void)t.raise();
    if (closes == type.closedBy.end()) {   // nothing would ever close it
        (void)t.ask(holder);
        (void)t.giveBack(holder);
        CHECK_EQ(invariant(t.carry(author)), 3);
        return;
    }
    const EvidenceWord& evidence = *evidenceWord(*closes);
    const Mark subject = subjectOf(evidence);
    CHECK_EQ(invariant(t.carry(author)), 0);   // whoever could settle it was not asked
    (void)t.ask(holder);
    CHECK_EQ(invariant(t.carry(author)), 1);   // nor has answered
    (void)t.giveBack(holder);
    CHECK_EQ(invariant(t.carry({"author", ""})), 0);
    CHECK_EQ(invariant(t.carry({"reviewer", "built"})), 0);
    CHECK_EQ(invariant(t.tell(FindingEvent::carry, {"harness", ""}, [&](FindingEntry& e) { e.to = author; })), 3);   // which plan was accepted
    CHECK(!t.carry(author));
    CHECK(t.record.disposition == Disposition::carried && t.record.holder == author && t.record.state == ItemState::open);
    CHECK_EQ(invariant(t.carry({"author", "another"})), 1);
    CHECK(!t.raise());   // said again: it is still that author's
    CHECK(t.record.disposition == Disposition::carried);
    CHECK(!t.tell(FindingEvent::check, author, [](FindingEntry& e) { e.evidence = {"work"}; }));
    for (const std::string& role : type.holders) CHECK_EQ(invariant(whyNotAsk(type, t.record, {role, "n"})), 0);
    CHECK(!nextHolder(type, t.record, everyone(type)));
    CHECK(isGap(type, t.record, everyone(type)));   // left open to the end it is reported
    const std::size_t before = t.record.history.size();
    CHECK(!t.close(evidence, subject));
    CHECK(t.record.state == ItemState::verified && t.record.history.size() == before + 1);
    CHECK(!t.tell(FindingEvent::raise, reviewer, [&](FindingEntry& e) { e.marks = kMatter; e.evidence = {"record"}; }));
    CHECK(t.record.state == ItemState::open && t.record.disposition == Disposition::carried);

    // Its author cannot settle it in the work: it goes back to those who may change the plan, past the one that has had its say.
    Told back{type};
    (void)back.raise();
    (void)back.ask(holder);
    (void)back.giveBack(holder);
    (void)back.carry(author);
    CHECK(!back.giveBack(author));
    CHECK(back.record.disposition == Disposition::now && !back.record.carriedBy);
    CHECK(nextHolder(type, back.record, everyone(type)) == (Actor{type.holders[1], "n"}));

    Told minor{type};
    (void)minor.raise(Disposition::registered);
    CHECK_EQ(invariant(minor.carry(author)), 6);
    Told said{type};   // nobody makes it carried by saying so
    (void)said.raise(Disposition::carried);
    CHECK(said.record.disposition == Disposition::now && !said.record.carriedBy);
}

std::string summary(const FindingRecord& r)
{
    std::string out = std::format("{}|{}|{}|{}|", sub0canvas::stateName(r.state), r.holder ? toString(*r.holder) : "", r.named ? toString(*r.named) : "", toString(r.disposition));
    for (const ToldEntry& told : r.history) out += std::format("{}{}{}{};", told.entry.key, told.refusal ? "-" + std::to_string(told.refusal->invariant) : "", told.attached ? "a" : "", told.voided ? "v" : "");
    return out;
}

/// Long histories of any entries at all: the state is always one the rules allow, checked here by reading the history alone; and the same entries make the
/// same record in whatever order their writers' files are read.
void anyHistory(const FindingType& type)
{
    const FindingWords words = findingWords();
    std::mt19937 random{7};
    const auto pick = [&](const auto& list) { return list[random() % list.size()]; };
    for (int history = 0; history < 200; ++history) {
        Told t{type};
        (void)t.raise(random() % 4 == 0 ? Disposition::registered : Disposition::now);
        for (int step = 0; step < 40; ++step) {
            if (random() % 5 == 0) ++t.versions[pick(words.grounds)];
            const Actor someone{pick(words.holders), random() % 2 ? "n" : "m"};
            const Actor by = t.record.holder && random() % 4 != 0 ? *t.record.holder : someone;
            const auto event = static_cast<FindingEvent>(random() % 10);
            const FindingRecord before = t.record;
            const auto refusal = t.tell(event, by, [&](FindingEntry& e) {
                e.to = event == FindingEvent::carry ? std::optional{Actor{"author", someone.node}} : event == FindingEvent::handOff || random() % 2 ? std::optional{someone} : std::nullopt;
                e.marks = event == FindingEvent::rule ? std::vector{kReplaced} : kMatter;
                if (random() % 4 != 0) e.evidence = {"x"};
                e.closing = pick(words.evidence);
                e.subject = toString(random() % 2 ? subjectOf(*evidenceWord(e.closing)) : kReplaced);
                if (event == FindingEvent::close && random() % 4 != 0) e.by.role = evidenceWord(e.closing)->shownBy;
                e.amends = {pick(words.amends)};
                if (random() % 4 == 0) e.refused = "refused";
                if (random() % 4 == 0) e.disposition = Disposition::registered;
            });
            CHECK_EQ(t.record.history.size(), before.history.size() + 1);
            if (refusal) CHECK(t.record.state == before.state && t.record.holder == before.holder && t.record.disposition == before.disposition);
            if (!refusal && event == FindingEvent::handOff) {
                CHECK(before.state == ItemState::open && !before.holder && (before.disposition == Disposition::now || before.carriedBy == t.record.holder));
                // Nobody is asked what it has answered while every ground of the type is as it was then.
                std::map<std::string, std::string, std::less<>> now;
                for (const auto& [name, ground] : t.entries.back().grounds) now[name] = ground.id;
                for (std::size_t i = before.history.size(); i-- > 0;) {
                    const ToldEntry& told = before.history[i];
                    if (told.refusal || told.entry.by != someone) continue;
                    if (told.entry.event != FindingEvent::giveBack && told.entry.event != FindingEvent::check && told.entry.event != FindingEvent::rule) continue;
                    CHECK(std::ranges::any_of(type.restsOn, [&](const std::string& name) { return told.entry.grounds.at(name).id != now.at(name); }));
                    break;
                }
            }
            if (t.record.state == ItemState::verified && before.state != ItemState::verified) CHECK(event == FindingEvent::close && !t.entries.back().evidence.empty() && !std::ranges::contains(words.holders, t.entries.back().by.role));
        }
        std::vector<FindingEntry> entries = t.entries;
        entries.push_back(t.entries.front());   // read twice
        std::ranges::shuffle(entries, random);
        CHECK_EQ(summary(foldFinding(type, "F1", entries)), summary(t.record));
        FindingRecord arrived{};
        arrived.id = "F1";
        for (const FindingEntry& entry : entries) (void)sub0squad::tell(type, arrived, entry);
        CHECK_EQ(summary(arrived), summary(t.record));
    }
}

/// Several findings at once: whatever order the entries arrive in, the same findings with the same histories.
void manyFindings(const FindingType& type)
{
    const FindingTypes types{{type.name, type}};
    std::mt19937 random{11};
    const MarkKind kind = subjectKind(type) == MarkKind::span ? MarkKind::fingerprint : subjectKind(type);   // quoted words join nothing
    for (int run = 0; run < 60; ++run) {
        std::vector<FindingEntry> entries;
        std::vector<std::string> raises;
        for (int i = 0; i < 40; ++i) {
            FindingEntry e;
            e.at = static_cast<std::uint64_t>(i / 2);   // some at one time
            e.key = std::format("k{}", i);
            e.text = "said";
            e.evidence = {"x"};
            e.grounds = {{type.restsOn.front(), {std::to_string(random() % 2), {}}}};
            if (raises.empty() || random() % 2) {
                e.type = type.name;
                e.by = {"somebody", "n"};
                for (int m = 0; m < 1 + static_cast<int>(random() % 2); ++m) e.marks.push_back({kind, std::format("matter {}", random() % 6)});
                if (random() % 4 == 0 && !raises.empty()) e.marks.push_back({MarkKind::finding, "F" + raises[random() % raises.size()]});
                raises.push_back(e.key);
            } else {
                e.about = raises[random() % raises.size()];
                const bool ask = random() % 2;
                const Actor holder{type.holders[random() % type.holders.size()], "n"};
                e.event = ask ? FindingEvent::handOff : FindingEvent::giveBack;
                if (ask) e.to = holder; else e.by = holder;
            }
            entries.push_back(std::move(e));
        }
        const auto told = [&](const std::vector<FindingEntry>& given) {
            FindingRegister all{types};
            for (const FindingEntry& entry : given) (void)all.add(entry);
            std::string out;
            for (const FindingRecord& record : all.all()) out += record.id + " " + summary(record) + "\n";
            for (const std::string& key : raises) out += std::format("{} ", *all.find(type.name, std::vector<Mark>{{MarkKind::finding, "F" + key}}));
            return out;
        };
        const std::string once = told(entries);
        for (int order = 0; order < 3; ++order) {
            std::ranges::shuffle(entries, random);
            entries.push_back(entries.front());
            CHECK_EQ(told(entries), once);
        }
    }
}

void conformance(const FindingType& type)
{
    const int before = gFailures;
    everyHolderReturns(type);
    changedGrounds(type);
    onlyEvidenceCloses(type);
    registeredWaits(type);
    rulings(type);
    answersAreTheHolders(type);
    withdrawn(type);
    takenBack(type);
    fixedByTheHarness(type);
    carriedIntoTheWork(type);
    onlyItsSubjectsClose(type);
    failingAgainIsSeen(type);
    askingEnds(type);
    lateAnswers(type);
    anyOrder(type);
    anyHistory(type);
    manyFindings(type);
    if (gFailures != before) std::fprintf(stderr, "the finding type '%s' does not conform\n", type.name.c_str());
}

// ---- Type files and identity ----------------------------------------------------------------------------------------------------------------------------------

void typeFiles()
{
    const std::string good = R"({"schema":"finding-type-1","name":"x","version":1,"subject":"test-id","raisedBy":["gate"],"restsOn":["card-line"],"holders":["author","owner"],"closedBy":["test-passed"],"mayAmend":["card"],"shownAs":"finding/review"})";
    CHECK(FindingType::fromJson(good).has_value());
    const auto refused = [&](const std::string& from, const std::string& to, const char* says) {
        std::string text = good;
        const auto at = text.find(from);
        CHECK(at != std::string::npos);
        const auto type = FindingType::fromJson(text.replace(at, from.size(), to));
        CHECK(!type.has_value());
        if (!type && !type.error().contains(says)) { std::fprintf(stderr, "'%s' does not say '%s'\n", type.error().c_str(), says); ++gFailures; }
    };
    refused("\"version\":1", "\"version\":1,\"weight\":2", "weight");
    refused("finding-type-1", "finding-type-2", "finding-type-2");
    refused("[\"author\"", "[\"planner\"", "planner");
    refused("[\"author\"", "[\"author\",\"author\"", "twice");
    refused("[\"author\",\"owner\"]", "[]", "holders");
    refused(",\"owner\"", "", "no judge");
    refused("[\"gate\"]", "[\"compiler\"]", "compiler");
    refused("test-passed", "statement-met", "about a 'test-id'");
    refused("test-passed", "carried-resolved", "about a 'test-id'");   // it closes only what a plan was accepted with
    refused("test-passed", "accepted", "accepted");
    refused("card-line", "test-text", "test-text");
    refused("\"subject\":\"test-id\",", "", "subject");
    refused("\"mayAmend\":[\"card\"]", "\"mayAmend\":[\"request\"]", "request");
    refused("\"shownAs\":\"finding/review\"", "\"shownAs\":\"\"", "shownAs");
    CHECK(!FindingType::fromJson("{").has_value());
    for (const char* name : {"failing-test", "plan", "review", "visual", "system-test", "journey", "refusal", "harness"}) CHECK(findingTypes().contains(name));
}

void identity()
{
    const FindingType& type = findingTypes().at("review");
    FindingRegister all;
    std::uint64_t at = 0;
    const auto raise = [&](std::vector<Mark> marks, const char* node = "n", const char* of = "review") {
        FindingEntry entry;
        entry.at = ++at;
        entry.key = std::to_string(at);
        entry.by = {"reviewer", node};
        entry.marks = std::move(marks);
        return all.raise(findingTypes().at(of), std::move(entry));
    };
    CHECK_EQ(raise({{MarkKind::values, "42 | 41"}}), 0u);
    CHECK_EQ(raise({{MarkKind::values, "42 | 41"}}, "m"), 0u);
    CHECK_EQ(raise({{MarkKind::fingerprint, "42 | 41"}}), 1u);                // the same words as another kind of mark are not the same mark
    CHECK_EQ(raise({{MarkKind::statement, "n a1 wrong"}}), 2u);
    CHECK_EQ(raise({{MarkKind::statement, "n a1 depth"}}), 3u);               // doubt means a new finding
    CHECK_EQ(raise({{MarkKind::statement, "n a1 wrong"}, {MarkKind::finding, all.all()[1].id}}), 1u);   // the id it was shown comes first
    CHECK_EQ(raise({{MarkKind::statement, "n a1 wrong"}}), 2u);               // and that one keeps its own words
    CHECK_EQ(raise({{MarkKind::finding, "F99"}}), 4u);                        // an id that is none is a new finding
    CHECK_EQ(raise({}), 5u);
    CHECK_EQ(raise({}), 6u);
    CHECK_EQ(all.openAt("m").size(), 1u);
    CHECK_EQ(all.openAt("n").size(), 7u);
    // It quotes two: it is put under the first, and the second's words still lead to the second.
    CHECK_EQ(raise({{MarkKind::test, "alpha beta"}}), 7u);
    CHECK_EQ(raise({{MarkKind::test, "gamma delta"}}), 8u);
    CHECK_EQ(raise({{MarkKind::test, "alpha beta"}, {MarkKind::test, "gamma delta"}}), 7u);
    CHECK_EQ(raise({{MarkKind::test, "gamma delta"}}), 8u);
    // Another type's finding is not the same one: other evidence closes it.
    CHECK_EQ(raise({{MarkKind::test, "alpha beta"}}, "n", "plan"), 9u);
    CHECK(all.typeOf(9).name == "plan" && all.typeOf(7) == type);
    CHECK(std::ranges::all_of(all.all(), [](const FindingRecord& record) { return record.possibly.empty(); }));
    // Two faults in one quoted line stay two findings (run 23): the quotation says only that they may be one. So do like words.
    CHECK_EQ(raise({{MarkKind::span, "the result is centred on the page"}}, "n", "plan"), 10u);
    CHECK_EQ(raise({{MarkKind::span, "centred on the page"}}, "m", "plan"), 11u);
    CHECK(all.all()[10].possibly.empty() && all.all()[11].possibly == all.all()[10].id);
    CHECK_EQ(raise({{MarkKind::span, "centred on the page"}, markOf(all.all()[10].id)}, "n", "plan"), 10u);   // the id joins
    FindingEntry worded{.at = ++at, .key = std::to_string(at), .by = {"reviewer", "n"}, .text = "`clearToss` and `setSwing` are called in the wrong order"};
    CHECK_EQ(all.raise(type, worded), 12u);
    worded.at = ++at;
    worded.key = std::to_string(at);
    worded.text = "wrong order: `setSwing` comes before `clearToss`";
    CHECK_EQ(all.raise(type, worded), 13u);
    CHECK_EQ(all.all()[13].possibly, all.all()[12].id);
    CHECK_EQ(invariant(all.add({.key = "z", .type = "no-such-type"})), 0);
}

/// What a raise is of follows from who made it and what it marks, as the type files say.
void typeOfARaise()
{
    const auto named = [](std::string_view role, std::vector<Mark> marks) { const FindingType* type = typeFor(findingTypes(), role, marks); return type ? type->name : std::string{}; };
    CHECK_EQ(named("gate", {{MarkKind::test, "f t"}}), std::string{"failing-test"});
    CHECK_EQ(named("gate", {}), std::string{});
    CHECK_EQ(named("reviewer", {{MarkKind::statement, "n a1 gap"}, kTest}), std::string{"failing-test"});
    CHECK_EQ(named("author", {}), std::string{"review"});
    CHECK_EQ(named("plan-reviewer", {kTest}), std::string{"plan"});
    CHECK_EQ(named("visual-reviewer", {}), std::string{});
    CHECK_EQ(named("visual-reviewer", {{MarkKind::shot, "shot-1"}}), std::string{"visual"});
    CHECK_EQ(named("validator", {}), std::string{});
    CHECK_EQ(named("validator", {kTest}), std::string{"system-test"});
    CHECK_EQ(named("validator", {{MarkKind::journey, "journey-1"}}), std::string{"journey"});
    CHECK_EQ(named("gate", {{MarkKind::refusal, "n supplied-uses"}}), std::string{"refusal"});
    CHECK_EQ(named("harness", {{MarkKind::harnessFault, "browser-start"}}), std::string{"harness"});
    CHECK_EQ(named("validator", {{MarkKind::harnessFault, "browser-start"}}), std::string{"harness"});
}

/// A type that is a file and nothing else (docs/architecture/findings.md, phase 5 has the real one).
constexpr const char* kVisual = R"({"schema":"finding-type-1","name":"visual","version":1,"subject":"statement-id","raisedBy":["visual-reviewer"],"restsOn":["card-line","work"],
 "holders":["author","contract-owner","owner"],"closedBy":["statement-met"],"mayAmend":["card"],"shownAs":"finding/review"})";

}  // namespace

int main()
{
    typeFiles();
    CHECK(!findingTypes().empty());
    for (const auto& [name, type] : findingTypes()) conformance(type);
    const auto visual = FindingType::fromJson(kVisual);
    CHECK(visual.has_value());
    if (visual) conformance(*visual);
    typeOfARaise();
    identity();
    return finish();
}
