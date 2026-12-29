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
        return tell(FindingEvent::raise, {"reviewer", "n"}, [&](FindingEntry& e) { e.disposition = disposition; e.marks = {kTest}; }, changedBy);
    }
    std::optional<FindingRefusal> ask(const Actor& holder) { return tell(FindingEvent::handOff, {"harness", ""}, [&](FindingEntry& e) { e.to = holder; }); }
    std::optional<FindingRefusal> giveBack(const Actor& holder) { return tell(FindingEvent::giveBack, holder); }
    std::optional<FindingRefusal> close(const std::string& with, const Mark& subject)
    {
        return tell(FindingEvent::close, {"gate", ""}, [&](FindingEntry& e) { e.closing = with; e.subject = toString(subject); e.evidence = {"gate/n/p1/verdict@r1"}; });
    }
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

/// Invariant 3: only the type's own evidence, about the matter's own subject, closes it.
void onlyEvidenceCloses(const FindingType& type)
{
    for (const std::string& evidence : findingWords().evidence) {
        Told t{type};
        (void)t.raise();
        const bool known = std::ranges::contains(type.closedBy, evidence);
        CHECK_EQ(invariant(t.tell(FindingEvent::close, {"harness", ""})), 3);                                                      // silence
        CHECK_EQ(invariant(t.tell(FindingEvent::close, {"gate", ""}, [&](FindingEntry& e) { e.closing = evidence; e.subject = toString(kTest); })), 3);   // no record
        CHECK_EQ(invariant(t.close(evidence, kReplaced)), 3);                                                                       // about something else
        CHECK(t.record.state == ItemState::open);
        if (!known) { CHECK_EQ(invariant(t.close(evidence, kTest)), 3); continue; }
        if (!needsRuledSubject(evidence)) {
            CHECK(!t.close(evidence, kTest));
        } else {
            CHECK_EQ(invariant(t.close(evidence, kTest)), 3);
            const Actor judge{type.holders.front(), "n"};
            (void)t.ask(judge);
            CHECK(!t.tell(FindingEvent::rule, judge, [&](FindingEntry& e) { e.amends = {type.mayAmend.front()}; e.marks = {kReplaced}; }));
            CHECK(!t.close(evidence, kReplaced));
        }
        CHECK(t.record.state == ItemState::verified);
        CHECK_EQ(invariant(t.close(evidence, kTest)), 0);
        // Raised again with nothing changed it stays closed and attaches; it opens when what it rested on has changed.
        CHECK(!t.raise());
        CHECK(t.record.state == ItemState::verified);
        CHECK_EQ(invariant(t.tell(FindingEvent::reopen, {"harness", ""})), 1);
        ++t.versions[type.restsOn.front()];
        CHECK(!t.raise());
        CHECK(t.record.state == ItemState::open);
    }
    Told t{type};
    (void)t.raise();
    const auto direct = std::ranges::find_if(type.closedBy, [](const std::string& e) { return !needsRuledSubject(e); });
    CHECK(direct != type.closedBy.end());   // else nothing could close one that nobody ruled on
    if (direct == type.closedBy.end()) return;
    (void)t.close(*direct, kTest);
    ++t.versions[type.restsOn.back()];
    CHECK(!t.tell(FindingEvent::reopen, {"harness", ""}));
    CHECK(t.record.state == ItemState::open);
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
    const Actor ruler{type.holders.back(), "n"};
    for (const std::string& text : findingWords().amends) {
        Told t{type};
        (void)t.raise();
        CHECK_EQ(invariant(t.tell(FindingEvent::rule, ruler)), 0);   // nobody asked it
        (void)t.ask(ruler);
        const bool may = std::ranges::contains(type.mayAmend, text);
        CHECK_EQ(invariant(t.tell(FindingEvent::rule, ruler, [&](FindingEntry& e) { e.amends = {text}; })), may ? -1 : 0);
        CHECK(t.record.state == (may ? ItemState::done : ItemState::open));
        if (!may) continue;
        // The edit is made: the ruling rests on the text as it is now.
        ++t.versions[type.restsOn.front()];
        CHECK(!t.tell(FindingEvent::amend, ruler));
        CHECK(!t.raise());
        CHECK(t.record.state == ItemState::done);
        CHECK_EQ(invariant(t.ask({type.holders.front(), "n"})), 1);
        ++t.versions[type.restsOn.front()];
        CHECK(!t.raise());
        CHECK(t.record.state == ItemState::open);
    }
    // The edit is refused by the text's own checks: the ruling does not stand, and its author has the finding again.
    Told t{type};
    (void)t.raise();
    (void)t.ask(ruler);
    (void)t.tell(FindingEvent::rule, ruler, [&](FindingEntry& e) { e.amends = {type.mayAmend.front()}; e.marks = {kReplaced}; });
    CHECK(!t.tell(FindingEvent::amend, ruler, [](FindingEntry& e) { e.refused = "the card is too long"; }));
    CHECK(t.record.state == ItemState::open);
    CHECK(t.record.holder == ruler);
    CHECK(t.record.ruledSubjects.empty());
    CHECK(shown(type, t.record).contains("it does not stand"));   // whoever is asked next sees that it was tried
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
    // Another holder finds the return wrong: the first may be asked again.
    const std::string returned = t.entries.back().key;
    CHECK(!mayAsk(type, t.record, holder));
    (void)t.ask(other);
    CHECK(!t.tell(FindingEvent::check, other, [&](FindingEntry& e) { e.evidence = {"x"}; e.overturns = returned; }));
    CHECK(mayAsk(type, t.record, holder));
}

void withdrawn(const FindingType& type)
{
    Told t{type};
    (void)t.raise();
    CHECK_EQ(invariant(t.tell(FindingEvent::withdraw, {"author", "n"})), 3);
    CHECK(!t.tell(FindingEvent::withdraw, {"author", "n"}, [](FindingEntry& e) { e.supersededBy = "F2"; }));
    CHECK(t.record.state == ItemState::dropped);
    CHECK_EQ(invariant(t.ask({type.holders.front(), "n"})), 0);
    Told judged{type};
    (void)judged.raise();
    CHECK(!judged.tell(FindingEvent::withdraw, {"arbitrator", ""}));
    CHECK(judged.record.state == ItemState::dropped);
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
            const auto event = static_cast<FindingEvent>(random() % 9);
            const FindingRecord before = t.record;
            const auto refusal = t.tell(event, by, [&](FindingEntry& e) {
                e.to = event == FindingEvent::handOff || random() % 2 ? std::optional{someone} : std::nullopt;
                e.marks = {event == FindingEvent::rule ? kReplaced : kTest};
                if (random() % 4 != 0) e.evidence = {"x"};
                e.closing = pick(words.evidence);
                e.subject = toString(random() % 2 ? kTest : kReplaced);
                e.amends = {pick(words.amends)};
                if (random() % 4 == 0) e.refused = "refused";
                if (random() % 4 == 0) e.disposition = Disposition::registered;
            });
            CHECK_EQ(t.record.history.size(), before.history.size() + 1);
            if (refusal) CHECK(t.record.state == before.state && t.record.holder == before.holder && t.record.disposition == before.disposition);
            if (!refusal && event == FindingEvent::handOff) {
                CHECK(before.state == ItemState::open && !before.holder && before.disposition == Disposition::now);
                // Nobody is asked what it has answered while every ground of the type is as it was then.
                std::map<std::string, std::string, std::less<>> now;
                for (const auto& [name, ground] : t.entries.back().grounds) now[name] = ground.id;
                for (std::size_t i = before.history.size(); i-- > 0;) {
                    const ToldEntry& told = before.history[i];
                    if (told.refusal || told.voided || told.entry.by != someone) continue;
                    if (told.entry.event != FindingEvent::giveBack && told.entry.event != FindingEvent::check && told.entry.event != FindingEvent::rule) continue;
                    CHECK(std::ranges::any_of(type.restsOn, [&](const std::string& name) { return told.entry.grounds.at(name).id != now.at(name); }));
                    break;
                }
            }
            if (t.record.state == ItemState::verified && before.state != ItemState::verified) CHECK(event == FindingEvent::close && !t.entries.back().evidence.empty());
        }
        std::vector<FindingEntry> entries = t.entries;
        entries.push_back(t.entries.front());   // read twice
        std::ranges::shuffle(entries, random);
        CHECK_EQ(summary(foldFinding(type, "F1", entries)), summary(t.record));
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
    anyHistory(type);
    if (gFailures != before) std::fprintf(stderr, "the finding type '%s' does not conform\n", type.name.c_str());
}

// ---- Type files and identity ----------------------------------------------------------------------------------------------------------------------------------

void typeFiles()
{
    const std::string good = R"({"schema":"finding-type-1","name":"x","version":1,"subject":"test-id","restsOn":["card-line"],"holders":["author"],"closedBy":["test-passed"],"mayAmend":["card"],"shownAs":"finding/review"})";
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
    refused("[\"author\"]", "[\"planner\"]", "planner");
    refused("[\"author\"]", "[\"author\",\"author\"]", "twice");
    refused("[\"author\"]", "[]", "holders");
    refused("test-passed", "accepted", "accepted");
    refused("card-line", "test-text", "test-text");
    refused("\"subject\":\"test-id\",", "", "subject");
    refused("\"mayAmend\":[\"card\"]", "\"mayAmend\":[\"request\"]", "request");
    refused("\"shownAs\":\"finding/review\"", "\"shownAs\":\"\"", "shownAs");
    CHECK(!FindingType::fromJson("{").has_value());
    for (const char* name : {"failing-test", "plan", "review"}) CHECK(findingTypes().contains(name));
}

void identity()
{
    const FindingType& type = findingTypes().at("review");
    FindingRegister all;
    const auto raise = [&](std::vector<Mark> marks, const char* node = "n") {
        static std::uint64_t at = 0;
        FindingEntry entry;
        entry.at = ++at;
        entry.key = std::to_string(at);
        entry.by = {"reviewer", node};
        entry.marks = std::move(marks);
        return all.raise(type, std::move(entry));
    };
    CHECK_EQ(raise({{MarkKind::span, "the result is centred on the page"}}), 0u);
    CHECK_EQ(raise({{MarkKind::span, "centred on the page"}}, "m"), 0u);      // part of what was quoted
    CHECK_EQ(raise({{MarkKind::fingerprint, "centred on the page"}}), 1u);    // the same words as another kind of mark are not the same mark
    CHECK_EQ(raise({{MarkKind::statement, "n a1 wrong"}}), 2u);
    CHECK_EQ(raise({{MarkKind::statement, "n a1 depth"}}), 3u);               // doubt means a new finding
    CHECK_EQ(raise({{MarkKind::statement, "n a1 wrong"}, {MarkKind::finding, "F2"}}), 1u);   // the id it was shown comes first
    CHECK_EQ(raise({{MarkKind::finding, "F99"}}), 4u);                        // an id that is none is a new finding
    CHECK_EQ(raise({}), 5u);
    CHECK_EQ(raise({}), 6u);
    CHECK_EQ(all.openAt("m").size(), 1u);
    CHECK_EQ(all.openAt("n").size(), 7u);
}

}  // namespace

int main()
{
    typeFiles();
    CHECK(!findingTypes().empty());
    for (const auto& [name, type] : findingTypes()) conformance(type);
    identity();
    return finish();
}
