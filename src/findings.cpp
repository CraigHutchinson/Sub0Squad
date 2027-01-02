#include "sub0squad/findings.hpp"

#include "json_util.hpp"
#include "sub0squad/plan_checks.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/registry_files.hpp"

#include <algorithm>
#include <format>
#include <stdexcept>
#include <tuple>

namespace sub0squad {

using sub0canvas::ItemState;

namespace {

// ---- The closed lists. A type file names rows of these; what a row means to a run is read by whoever records it (finding_replay.cpp) ----------------------

struct SubjectWord { std::string_view name; MarkKind kind; std::optional<MarkKind> or_{}; bool whole = false; };
constexpr SubjectWord kSubjects[] = {
    {"test-id", MarkKind::testId, MarkKind::test},             // a test, by what it does; by its name where its file does not show it
    {"statement-id", MarkKind::statement, std::nullopt, true},   // a statement of the node's contract, or the work as a whole
    {"quoted-span", MarkKind::span, std::nullopt, true},         // the words of a card or the brief, or the text as a whole
    {"plan-rule", MarkKind::planRule},                           // a check of the plan, on the items it failed for
    {"direction", MarkKind::direction},                          // what the owner, the planner or the harness asked of a node, no fault being named
    {"shot", MarkKind::shot},                                    // a screenshot judged by the visual reviewer, by content key
    {"journey", MarkKind::journey},                              // a validation journey of project-checks.json, by id
    {"refusal", MarkKind::refusal},                              // a static gate rule put on trial for a node
    {"harness-fault", MarkKind::harnessFault},                   // a fault of the harness or host reported during a run
};

struct RaiserWord { std::string_view name; };
constexpr RaiserWord kRaisers[] = {{"gate"}, {"author"}, {"tests-author"}, {"reviewer"}, {"plan-reviewer"}, {"visual-reviewer"}, {"validator"}, {"harness"}, {"owner"}};

struct GroundWord { std::string_view name; bool measured = false; };
constexpr GroundWord kGrounds[] = {
    {"card-line"},               // the line of a card or the brief that asks for it; the whole card where no line is quoted
    {"kit-facts"},               // the kit the work is made with
    {"observed-values", true},   // what the gate expected and saw
    {"reading", true},           // what whoever judges a text found in it as it now is
    {"work", true},              // the output that was judged
};

struct HolderWord { std::string_view name; bool rules = false, judge = false; };
constexpr HolderWord kHolders[] = {
    {"author"},                       // who writes the work it was found in
    {"referee", true, true},          // the judge of a test on trial
    {"tests-author"},                 // who writes the test
    {"contract-owner", true},         // whoever may change the text at fault, never "the planner for the asker's card"
    {"arbitrator", true, true},       // the judge of a dispute between author and reviewer
    {"owner", true, true},            // the person who asked for the work
};

constexpr EvidenceWord kEvidence[] = {
    {"test-passed", MarkKind::testId, "gate", "gate"},                        // the same test passed
    {"ruled-test-replaced", MarkKind::testId, "gate", "gate", true},          // the test a ruling put in its place passed
    {"statement-met", MarkKind::statement, "reviewer", "reviewer"},           // a later review found the statement met
    {"raiser-resolved", MarkKind::finding, "plan-reviewer", "plan-reviewer", false, true},   // its reviewer, asked by its id, says the plan no longer has it
    {"check-passed", MarkKind::planRule, "harness", "harness"},               // the same check passed on the same items
    {"asked-work-passed", MarkKind::direction, "harness", "harness"},         // the node it was asked of passed its gate with it in hand
    {"carried-resolved", MarkKind::finding, "reviewer", "reviewer", false, true, true},      // the review of the node that carried it says so of the work
    {"shot-passed", MarkKind::shot, "visual-reviewer", "visual-reviewer"},                   // a later visual review passed the screenshot
    {"journey-passed", MarkKind::journey, "validator", "validator"},                         // a later drive passed the journey
    {"refusal-cleared", MarkKind::refusal, "gate", "gate"},                                  // the gate rule no longer refused the work
    {"harness-cleared", MarkKind::harnessFault, "harness", "harness"},                       // the harness check cleared the fault
};

struct AmendWord { std::string_view name; };
constexpr AmendWord kAmends[] = {{"test"}, {"card"}, {"brief"}};

template <class Row, std::size_t N>
std::vector<std::string> namesOf(const Row (&rows)[N])
{
    std::vector<std::string> out;
    for (const Row& row : rows) out.emplace_back(row.name);
    return out;
}

/// Why `given` is no choice from `words`; empty when it is one.
std::string badChoice(const std::vector<std::string>& given, const std::vector<std::string>& words, std::string_view key)
{
    if (given.empty()) return std::format("'{}' is missing or empty", key);
    for (auto it = given.begin(); it != given.end(); ++it) {
        if (!std::ranges::contains(words, *it)) {
            std::string known;
            for (const std::string& word : words) known += (known.empty() ? "" : ", ") + word;
            return std::format("'{}' has no word '{}' (it knows {})", key, *it, known);
        }
        if (std::find(given.begin(), it, *it) != it) return std::format("'{}' gives '{}' twice", key, *it);
    }
    return {};
}

std::string_view kindName(MarkKind kind)
{
    switch (kind) {
        case MarkKind::finding: return "finding";
        case MarkKind::testId: return "test-id";
        case MarkKind::test: return "test";
        case MarkKind::values: return "values";
        case MarkKind::statement: return "statement";
        case MarkKind::planRule: return "plan-rule";
        case MarkKind::direction: return "direction";
        case MarkKind::shot: return "shot";
        case MarkKind::journey: return "journey";
        case MarkKind::refusal: return "refusal";
        case MarkKind::harnessFault: return "harness-fault";
        case MarkKind::span: return "span";
        case MarkKind::fingerprint: return "fingerprint";
    }
    return "";
}

// ---- Reading a history ------------------------------------------------------------------------------------------------------------------------------------

/// Entries by which somebody has had its say: it is not heard again on the same grounds.
bool isAnswer(FindingEvent event)
{
    return event == FindingEvent::check || event == FindingEvent::giveBack || event == FindingEvent::rule || event == FindingEvent::withdraw;
}

/// Entries that decided the state it is in: what they rested on is what must change before it is opened again.
bool decides(FindingEvent event)
{
    return event == FindingEvent::rule || event == FindingEvent::amend || event == FindingEvent::close || event == FindingEvent::withdraw;
}

bool stands(const ToldEntry& told) { return !told.refusal && !told.voided; }

std::optional<std::size_t> lastDecision(const FindingRecord& record)
{
    for (std::size_t i = record.history.size(); i-- > 0;)
        if (stands(record.history[i]) && decides(record.history[i].entry.event)) return i;
    return std::nullopt;
}

/// Whether a judge has found the answer at `answer` wrong since. An answer whose edit was refused was still given.
bool overturned(const FindingRecord& record, std::size_t answer)
{
    return std::any_of(record.history.begin() + static_cast<std::ptrdiff_t>(answer) + 1, record.history.end(),
                       [&](const ToldEntry& later) { return !later.refusal && later.entry.overturns == record.history[answer].entry.key; });
}

/// Why `holder` is not heard again: it has answered on the texts as they are, and has looked again at a new measurement if there was one. Texts change by
/// rulings; a measurement can differ at every pass for ever, so with nothing else changed it is worth one more look.
/// It reads the first `entries` of the history.
std::optional<FindingRefusal> heardAlready(const FindingType& type, const FindingRecord& record, const Actor& holder, std::size_t entries)
{
    std::vector<std::size_t> onTheseTexts;
    for (std::size_t i = 0; i < entries; ++i) {
        const ToldEntry& told = record.history[i];
        if (told.refusal || !isAnswer(told.entry.event) || told.entry.by != holder || overturned(record, i)) continue;
        if (!groundsChanged(type, record, i, holder, GroundKind::texts)) onTheseTexts.push_back(i);
    }
    if (onTheseTexts.empty()) return std::nullopt;
    const std::size_t last = onTheseTexts.back();
    const bool measured = groundsChanged(type, record, last, holder, GroundKind::measurements);
    if (measured && onTheseTexts.size() == 1) return std::nullopt;
    const ToldEntry& told = record.history[last];
    const bool returned = told.entry.event == FindingEvent::giveBack;
    return FindingRefusal{returned || told.voided ? 2 : 1,
                          std::format("{} {} it, and {}", toString(holder), told.voided ? "ruled on" : returned ? "returned" : "answered",
                                      told.voided ? "the edit was refused" : measured ? "has looked again since the measurement changed; no text has" : "nothing that rested on has changed")};
}

/// Whether `entry` is the measurement that closes findings of the type failing again; `measured` leaves out what is a reading of the finding.
bool failsAgain(const FindingType& type, const FindingEntry& entry, bool measured = false)
{
    return !entry.evidence.empty() && std::ranges::any_of(type.closedBy, [&](const std::string& name) {
        const EvidenceWord& row = *evidenceWord(name);
        return row.raisedBy == entry.by.role && !(measured && row.whole);
    });
}

/// Whether a raise opens again what the entry `decided` had settled.
bool opensAgain(const FindingType& type, const FindingRecord& record, std::size_t decided, const FindingEntry& raise)
{
    if (record.history[decided].entry.closing == kFixedByHarness) return failsAgain(type, raise, true);
    return groundsChanged(type, record, decided) || failsAgain(type, raise);
}

/// Whether `by` raised the finding, measures its type, and the last answer to it before the entry just added is a return.
bool mayTakeBack(const FindingType& type, const FindingRecord& record, const Actor& by)
{
    if (record.first().by != by || std::ranges::none_of(type.closedBy, [&](const std::string& name) { return evidenceWord(name)->shownBy == by.role; })) return false;
    const auto last = std::find_if(record.history.rbegin() + 1, record.history.rend(), [](const ToldEntry& t) { return stands(t) && isAnswer(t.entry.event); });
    return last != record.history.rend() && last->entry.event == FindingEvent::giveBack;
}

bool before(const FindingEntry& a, const FindingEntry& b) { return std::tie(a.at, a.key) < std::tie(b.at, b.key); }

bool toBeActedOn(Disposition disposition) { return disposition == Disposition::now || disposition == Disposition::askParent || disposition == Disposition::carried; }

/// The stronger of two dispositions: one that must be acted on is not made less by a later raise that would only register it, nor a carried one taken from
/// its author by being raised again.
Disposition stronger(Disposition a, Disposition b)
{
    constexpr auto rank = [](Disposition d) { return d == Disposition::carried ? 4 : d == Disposition::now ? 3 : d == Disposition::askParent ? 2 : d == Disposition::registered ? 1 : 0; };
    return rank(a) >= rank(b) ? a : b;
}

void addMarks(std::vector<Mark>& marks, const std::vector<Mark>& more)
{
    for (const Mark& mark : more)
        if (!std::ranges::contains(marks, mark)) marks.push_back(mark);
}

FindingRefusal noSuchStep(const FindingRecord& record, std::string_view step)
{
    return {0, std::format("a finding that is {} cannot be {}", sub0canvas::stateName(record.state), step)};
}

/// Why the entry just added to `record.history` is refused.
std::optional<FindingRefusal> refusalOf(const FindingType& type, const FindingRecord& record, const FindingEntry& entry)
{
    const bool ended = record.state == ItemState::verified || record.state == ItemState::dropped;
    if (entry.event != FindingEvent::raise && std::ranges::none_of(record.history, [](const ToldEntry& t) { return t.entry.event == FindingEvent::raise; })) return FindingRefusal{0, "nothing was raised yet"};
    const auto fromHolder = [&](std::string_view step) -> std::optional<FindingRefusal> {
        if (!record.holder) return FindingRefusal{0, std::format("nobody was asked, so nothing can be {}", step)};
        if (*record.holder != entry.by) return FindingRefusal{0, std::format("{} was asked, not {}", toString(*record.holder), toString(entry.by))};
        return std::nullopt;
    };
    if (!entry.overturns.empty()) {
        // Only upwards: two judges that find each other wrong would otherwise be asked for ever.
        const auto place = [&](const std::string& role) { return std::ranges::find(type.holders, role) - type.holders.begin(); };
        const auto wrong = std::ranges::find_if(record.history, [&](const ToldEntry& t) { return !t.refusal && t.entry.key == entry.overturns && isAnswer(t.entry.event); });
        if (!isJudge(entry.by.role)) return FindingRefusal{2, std::format("{} is no judge of another's answer", toString(entry.by))};
        if (wrong == record.history.end()) return FindingRefusal{2, std::format("'{}' is no answer to it", entry.overturns)};
        if (place(wrong->entry.by.role) >= place(entry.by.role)) return FindingRefusal{2, std::format("{} is not asked before {}", toString(wrong->entry.by), toString(entry.by))};
    }
    switch (entry.event) {
        case FindingEvent::raise: return std::nullopt;
        case FindingEvent::handOff:
            if (!entry.to) return FindingRefusal{0, "it names nobody to ask"};
            return whyNotAsk(type, record, *entry.to);
        case FindingEvent::check:
            if (auto refusal = fromHolder("checked")) return refusal;
            if (entry.evidence.empty()) return FindingRefusal{3, "a check cites the evidence it was made on"};
            return std::nullopt;
        case FindingEvent::giveBack:
            if (auto refusal = fromHolder("returned")) return refusal;
            if (entry.text.empty()) return FindingRefusal{0, "a return gives its reason"};
            return std::nullopt;
        case FindingEvent::rule:
            if (auto refusal = fromHolder("ruled")) return refusal;
            if (!mayRule(entry.by.role)) return FindingRefusal{3, std::format("{} answers for its own work and cannot rule on it", toString(entry.by))};
            if (!entry.marks.empty() && !isJudge(entry.by.role)) return FindingRefusal{3, std::format("{} is no judge of what takes the subject's place", toString(entry.by))};
            if (entry.text.empty()) return FindingRefusal{0, "a ruling gives its reason"};
            for (const std::string& text : entry.amends)
                if (!std::ranges::contains(type.mayAmend, text)) return FindingRefusal{0, std::format("a ruling on a '{}' finding may not change the {}", type.name, text)};
            return std::nullopt;
        case FindingEvent::amend:
            if (record.state != ItemState::done) return noSuchStep(record, "amended");
            for (std::size_t i = record.history.size() - 1; i-- > 0;) {
                const ToldEntry& told = record.history[i];
                if (!stands(told) || !decides(told.entry.event)) continue;
                if (told.entry.event == FindingEvent::amend) return FindingRefusal{1, "the ruling's edit is made: another change is new ground"};
                if (told.entry.by != entry.by) return FindingRefusal{0, std::format("{} ruled on it, not {}", toString(told.entry.by), toString(entry.by))};
                if (told.entry.amends.empty()) return FindingRefusal{0, "its ruling changes no text"};
                break;
            }
            return std::nullopt;
        case FindingEvent::close: {
            if (ended) return noSuchStep(record, "closed");
            if (!std::ranges::contains(type.closedBy, entry.closing))
                return FindingRefusal{3, entry.closing.empty() ? std::string{"it is closed by evidence, and none is given"} : std::format("'{}' does not close a '{}' finding", entry.closing, type.name)};
            const EvidenceWord& shown = *evidenceWord(entry.closing);
            if (shown.carried && !record.carriedBy) return FindingRefusal{3, std::format("'{}' closes a finding the plan was accepted with, and this is none", entry.closing)};
            if (entry.by.role != shown.shownBy) return FindingRefusal{3, std::format("'{}' is shown by the {}, not by {}", entry.closing, shown.shownBy, toString(entry.by))};
            if (entry.evidence.empty()) return FindingRefusal{3, std::format("'{}' names no record that shows it", entry.closing)};
            if (std::ranges::none_of(entry.grounds, [&](const auto& ground) { return std::ranges::contains(type.restsOn, ground.first.substr(0, ground.first.find('/'))); }))
                return FindingRefusal{3, std::format("'{}' does not say what it rests on", entry.closing)};
            if (shown.whole && entry.text.empty()) return FindingRefusal{3, std::format("'{}' does not say what decides it", entry.closing)};
            const bool raised = shown.whole ? entry.subject == toString(markOf(record.id)) : std::ranges::any_of(record.subjects, [&](const Mark& mark) { return mark.kind == shown.about && toString(mark) == entry.subject; });
            if (shown.ruledSubject ? !record.ruledSubjects.contains(entry.subject) : !raised)
                return FindingRefusal{3, std::format("the evidence is about '{}', which {}", entry.subject, shown.ruledSubject ? "no ruling put there" : "is not what was raised")};
            return std::nullopt;
        }
        case FindingEvent::withdraw:
            if (ended) return noSuchStep(record, "withdrawn");
            if ((entry.closing == kFixedByHarness || entry.closing == kNotTaken) && entry.by.role != "harness")
                return FindingRefusal{3, std::format("only the harness withdraws a finding as '{}'", entry.closing)};
            if (entry.by.role == "harness" && (!entry.closing.empty() || !mayTakeBack(type, record, entry.by))) {
                if (entry.closing != kFixedByHarness && entry.closing != kNotTaken) return FindingRefusal{3, "the harness withdraws only what it sets itself, and says so"};
                if (entry.text.empty() || entry.evidence.empty()) return FindingRefusal{3, "the harness cites the rule or the refusal that nobody can answer it against"};
                return std::nullopt;
            }
            if (mayTakeBack(type, record, entry.by)) return entry.text.empty() ? std::optional{FindingRefusal{3, "who raised it says why the return holds"}} : std::nullopt;
            if (!isJudge(entry.by.role) || !std::ranges::contains(type.holders, entry.by.role)) return FindingRefusal{3, std::format("{} is no judge of a '{}' finding", toString(entry.by), type.name)};
            if (entry.text.empty()) return FindingRefusal{3, "a judge says why there is no fault"};
            if (record.holder != entry.by) return heardAlready(type, record, entry.by, record.history.size() - 1);
            return std::nullopt;
        case FindingEvent::reopen: {
            const auto decided = lastDecision(record);
            if (record.state == ItemState::open || record.state == ItemState::held || !decided) return noSuchStep(record, "opened again");
            if (!groundsChanged(type, record, *decided)) return FindingRefusal{1, "nothing it rested on has changed"};
            return std::nullopt;
        }
        case FindingEvent::carry:
            if (!entry.to || entry.to->role != "author" || entry.to->node.empty()) return FindingRefusal{0, "it names no node whose author carries it"};
            if (std::ranges::none_of(type.closedBy, [](const std::string& name) { return evidenceWord(name)->carried; })) return FindingRefusal{3, std::format("nothing would close a '{}' finding that is carried", type.name)};
            if (!toBeActedOn(record.disposition)) return FindingRefusal{6, "it is only registered"};
            if (record.carriedBy) return FindingRefusal{1, std::format("{} carries it", toString(*record.carriedBy))};
            if (record.state != ItemState::open) return noSuchStep(record, "carried");
            if (record.holder) return FindingRefusal{1, std::format("{} has it and has not answered", toString(*record.holder))};
            if (std::ranges::none_of(record.history, [](const ToldEntry& t) { return !t.refusal && isAnswer(t.entry.event); })) return FindingRefusal{0, "nobody who could settle it was asked"};
            if (entry.evidence.empty()) return FindingRefusal{3, "it does not name the plan that was accepted"};
            return std::nullopt;
    }
    return std::nullopt;
}

void open(FindingRecord& record)
{
    record.state = ItemState::open;
    record.holder.reset();
    record.shownMet.clear();
}

/// Whether evidence was given for every subject that evidence of this kind is about.
bool allMet(const FindingRecord& record, const EvidenceWord& shown)
{
    if (shown.whole) return true;
    if (shown.ruledSubject) return std::ranges::all_of(record.ruledSubjects, [&](const std::string& subject) { return record.shownMet.contains(subject); });
    return std::ranges::all_of(record.subjects, [&](const Mark& mark) { return mark.kind != shown.about || record.shownMet.contains(toString(mark)); });
}

/// What an accepted entry, the last of `record.history`, does.
void apply(const FindingType& type, FindingRecord& record)
{
    ToldEntry& told = record.history.back();
    const FindingEntry& entry = told.entry;
    switch (entry.event) {
        case FindingEvent::raise: {
            told.attached = &record.first() != &entry;
            const Disposition said = entry.disposition == Disposition::carried ? Disposition::now : entry.disposition;   // only `carry` makes it so
            record.disposition = told.attached ? stronger(record.disposition, said) : said;
            addMarks(record.marks, entry.marks);
            std::set<MarkKind> known;   // the first raise that names a subject of a kind says what it is
            for (const Mark& mark : record.subjects) known.insert(mark.kind);
            for (const Mark& mark : entry.marks)
                if (!known.contains(mark.kind) && std::ranges::any_of(kEvidence, [&](const EvidenceWord& row) { return !row.whole && row.about == mark.kind; })) addMarks(record.subjects, {mark});
            if (entry.to) record.named = entry.to;
            const auto decided = lastDecision(record);
            if (record.state != ItemState::open && record.state != ItemState::held && decided && opensAgain(type, record, *decided, entry)) open(record);
            break;
        }
        case FindingEvent::handOff:
            record.holder = entry.to;
            if (record.named == entry.to) record.named.reset();
            record.state = entry.blocking && entry.to->role == "owner" ? ItemState::held : ItemState::open;
            break;
        case FindingEvent::check: open(record); break;
        case FindingEvent::giveBack:
            open(record);
            record.named = entry.to;
            if (record.carriedBy) {   // it cannot be settled in the work: back to who may change the plan
                record.carriedBy.reset();
                record.disposition = Disposition::now;
            }
            break;
        case FindingEvent::rule:
            open(record);
            record.state = ItemState::done;
            for (const Mark& mark : entry.marks) record.ruledSubjects.insert(toString(mark));
            if (groundsChanged(type, record, record.history.size() - 1)) open(record);   // it was made on what no longer stands
            break;
        case FindingEvent::amend: {
            if (entry.refused.empty()) break;
            const auto ruling = std::ranges::find_if(record.history.rbegin(), record.history.rend(), [](const ToldEntry& t) { return stands(t) && t.entry.event == FindingEvent::rule; });
            open(record);
            if (ruling == record.history.rend()) break;
            ruling->voided = true;
            for (const Mark& mark : ruling->entry.marks) record.ruledSubjects.erase(toString(mark));
            break;
        }
        case FindingEvent::close:
            record.shownMet.insert(entry.subject);
            if (!allMet(record, *evidenceWord(entry.closing))) break;
            open(record);
            record.state = ItemState::verified;
            break;
        case FindingEvent::withdraw:
            open(record);
            record.state = ItemState::dropped;
            break;
        case FindingEvent::reopen: open(record); break;
        case FindingEvent::carry:
            record.disposition = Disposition::carried;
            record.carriedBy = record.holder = entry.to;
            record.named.reset();
            break;
    }
}

}  // namespace

// ---- Types ------------------------------------------------------------------------------------------------------------------------------------------------

FindingWords findingWords() { return {namesOf(kSubjects), namesOf(kRaisers), namesOf(kGrounds), namesOf(kHolders), namesOf(kEvidence), namesOf(kAmends)}; }

bool isJudge(std::string_view role)
{
    const auto row = std::ranges::find(kHolders, role, &HolderWord::name);
    return row != std::end(kHolders) && row->judge;
}

bool mayRule(std::string_view role)
{
    const auto row = std::ranges::find(kHolders, role, &HolderWord::name);
    return row != std::end(kHolders) && row->rules;
}

bool isMeasured(std::string_view ground)
{
    const auto row = std::ranges::find(kGrounds, ground, &GroundWord::name);
    return row != std::end(kGrounds) && row->measured;
}

const EvidenceWord* evidenceWord(std::string_view name)
{
    const auto row = std::ranges::find(kEvidence, name, &EvidenceWord::name);
    return row == std::end(kEvidence) ? nullptr : &*row;
}

MarkKind subjectKind(const FindingType& type) { return std::ranges::find(kSubjects, type.subject, &SubjectWord::name)->kind; }

const FindingType* typeFor(const FindingTypes& types, std::string_view role, std::span<const Mark> marks)
{
    const FindingType *best = nullptr, *whole = nullptr;
    for (const auto& [name, type] : types) {
        if (!std::ranges::contains(type.raisedBy, role)) continue;
        const SubjectWord& subject = *std::ranges::find(kSubjects, type.subject, &SubjectWord::name);
        const bool given = std::ranges::any_of(marks, [&](const Mark& mark) { return mark.kind == subject.kind || mark.kind == subject.or_; });
        if (given && (!best || subject.kind < subjectKind(*best))) best = &type;
        if (subject.whole && !whole) whole = &type;
    }
    return best ? best : whole;
}

std::expected<FindingType, std::string> FindingType::fromJson(std::string_view text)
{
    FindingType type;
    type.version = 0;
    std::string schema, problem;
    std::set<std::string, std::less<>> seen;
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            const auto list = [](auto&& value) {
                std::vector<std::string> out;
                for (auto entry : value.get_array()) out.push_back(json::toString(entry.value()));
                return out;
            };
            for (auto field : obj) {
                const std::string key{json::keyOf(field)};
                if (!seen.insert(key).second && problem.empty()) problem = std::format("the key '{}' is given twice", key);
                auto value = field.value();
                if (key == "schema") schema = json::toString(value);
                else if (key == "name") type.name = json::toString(value);
                else if (key == "version") type.version = static_cast<int>(value.get_int64().value());
                else if (key == "subject") type.subject = json::toString(value);
                else if (key == "raisedBy") type.raisedBy = list(value);
                else if (key == "restsOn") type.restsOn = list(value);
                else if (key == "holders") type.holders = list(value);
                else if (key == "closedBy") type.closedBy = list(value);
                else if (key == "mayAmend") type.mayAmend = list(value);
                else if (key == "shownAs") type.shownAs = json::toString(value);
                else { if (problem.empty()) problem = std::format("it has no key '{}'", key); break; }
            }
        });
    } catch (const simdjson::simdjson_error& e) { return std::unexpected(std::format("not a readable finding type: {}", e.what())); }
    if (!problem.empty()) return std::unexpected(problem);
    if (schema != "finding-type-1") return std::unexpected(std::format("its schema is '{}', not finding-type-1", schema));
    if (type.name.empty()) return std::unexpected("'name' is missing");
    if (type.version < 1) return std::unexpected("'version' is missing or below 1");
    if (type.shownAs.empty()) return std::unexpected("'shownAs' is missing");
    const FindingWords words = findingWords();
    const std::vector<std::string> subject = type.subject.empty() ? std::vector<std::string>{} : std::vector{type.subject};
    struct Choice { const std::vector<std::string>* given; const std::vector<std::string>* known; std::string_view key; };
    for (const Choice& choice : {Choice{&subject, &words.subjects, "subject"}, Choice{&type.raisedBy, &words.raisers, "raisedBy"}, Choice{&type.restsOn, &words.grounds, "restsOn"},
                                            Choice{&type.holders, &words.holders, "holders"}, Choice{&type.closedBy, &words.evidence, "closedBy"},
                                            Choice{&type.mayAmend, &words.amends, "mayAmend"}})
        if (std::string bad = badChoice(*choice.given, *choice.known, choice.key); !bad.empty()) return std::unexpected(std::move(bad));
    if (std::ranges::none_of(type.closedBy, [&](const std::string& name) { const EvidenceWord& row = *evidenceWord(name); return !row.ruledSubject && !row.carried && (row.whole || row.about == subjectKind(type)); }))
        return std::unexpected(std::format("nothing in 'closedBy' is about a '{}'", type.subject));
    if (std::ranges::none_of(type.holders, isJudge)) return std::unexpected("'holders' has no judge");
    return type;
}

const FindingTypes& findingTypes()
{
    static const FindingTypes types = [] {
        FindingTypes out;
        constexpr std::string_view kDir = "findings/", kEnd = ".json";
        for (const EmbeddedFile& file : embeddedRegistryFiles()) {
            const std::string_view path = file.path;
            if (!path.starts_with(kDir) || !path.ends_with(kEnd)) continue;
            auto type = FindingType::fromJson(file.content);
            if (!type) throw std::runtime_error(std::format("registry/{}: {}", path, type.error()));
            const std::string_view called = path.substr(kDir.size(), path.size() - kDir.size() - kEnd.size());
            if (type->name != called) throw std::runtime_error(std::format("registry/{}: it is named '{}'", path, type->name));
            out.emplace(type->name, std::move(*type));
        }
        return out;
    }();
    return types;
}

// ---- Words ------------------------------------------------------------------------------------------------------------------------------------------------

std::string toString(const Mark& mark) { return std::format("{}:{}", kindName(mark.kind), mark.value); }

Mark markOf(std::string_view id) { return {MarkKind::finding, std::string{id}}; }

bool sameMark(const Mark& a, const Mark& b)
{
    if (a.kind != b.kind) return false;
    return a.value == b.value || (a.kind == MarkKind::span && (a.value.contains(b.value) || b.value.contains(a.value)));
}

std::string toString(const Actor& actor) { return actor.node.empty() ? actor.role : actor.role + ":" + actor.node; }

std::string_view toString(FindingEvent event)
{
    switch (event) {
        case FindingEvent::raise: return "raise";
        case FindingEvent::handOff: return "hand off";
        case FindingEvent::check: return "check";
        case FindingEvent::giveBack: return "return";
        case FindingEvent::rule: return "rule";
        case FindingEvent::amend: return "amend";
        case FindingEvent::close: return "close";
        case FindingEvent::withdraw: return "withdraw";
        case FindingEvent::reopen: return "reopen";
        case FindingEvent::carry: return "carry";
    }
    return "";
}

const FindingEntry& FindingRecord::first() const { return std::ranges::find(history, FindingEvent::raise, [](const ToldEntry& told) { return told.entry.event; })->entry; }

int FindingRecord::repeats() const { return static_cast<int>(std::ranges::count_if(history, &ToldEntry::attached)); }

std::vector<Actor> FindingRecord::asked() const
{
    std::vector<Actor> out;
    for (const ToldEntry& told : history)
        if ((told.entry.event == FindingEvent::handOff || told.entry.event == FindingEvent::carry) && !told.refusal && !std::ranges::contains(out, *told.entry.to)) out.push_back(*told.entry.to);
    return out;
}

// ---- The rules --------------------------------------------------------------------------------------------------------------------------------------------

std::optional<FindingRefusal> tell(const FindingType& type, FindingRecord& record, FindingEntry entry)
{
    const std::string key = entry.key;
    const auto told = [&] { return std::ranges::find(record.history, key, [](const ToldEntry& t) { return t.entry.key; }); };
    if (told() != record.history.end()) return told()->refusal;
    record.type = type.name;
    if (!record.history.empty() && before(entry, record.history.back().entry)) {
        std::vector<FindingEntry> entries{std::move(entry)};
        for (ToldEntry& earlier : record.history) entries.push_back(std::move(earlier.entry));
        record = foldFinding(type, record.id, std::move(entries));
        return told()->refusal;
    }
    record.history.push_back({std::move(entry)});
    auto refusal = refusalOf(type, record, record.history.back().entry);
    if (refusal) record.history.back().refusal = refusal;
    else apply(type, record);
    return refusal;
}

FindingRecord foldFinding(const FindingType& type, std::string id, std::vector<FindingEntry> entries)
{
    std::ranges::sort(entries, before);
    FindingRecord record;
    record.id = std::move(id);
    for (FindingEntry& entry : entries) tell(type, record, std::move(entry));
    return record;
}

bool groundsChanged(const FindingType& type, const FindingRecord& record, std::size_t answer, const Actor& except, GroundKind kind)
{
    struct Seen { std::size_t at; const Ground* ground; };
    std::map<std::string_view, std::vector<Seen>> seen;
    for (std::size_t i = 0; i < record.history.size(); ++i)
        for (const auto& [name, ground] : record.history[i].entry.grounds) {
            const std::string_view word = std::string_view{name}.substr(0, name.find('/'));
            if (!std::ranges::contains(type.restsOn, word) || (kind != GroundKind::any && isMeasured(word) != (kind == GroundKind::measurements))) continue;
            seen[name].push_back({i, &ground});
        }
    std::size_t asked = answer;   // what it had in hand is what stood when it was asked
    if (isAnswer(record.history[answer].entry.event))
        for (std::size_t i = answer; i-- > 0;) {
            const ToldEntry& told = record.history[i];
            if (told.refusal || (told.entry.event != FindingEvent::handOff && told.entry.event != FindingEvent::carry)) continue;
            if (told.entry.to == record.history[answer].entry.by) asked = i;
            break;
        }
    return std::ranges::any_of(seen, [&](const auto& ground) {
        const auto& all = ground.second;
        const Seen *own = nullptr, *then = nullptr;
        for (const Seen& s : all) {
            if (s.at <= asked) then = &s;
            if (s.at == answer) own = &s;
        }
        if (!own && !then) return false;   // learned later
        const std::string& rested = own ? own->ground->id : then->ground->id;
        const std::size_t since = then && then->ground->id == rested ? asked : answer;
        std::string_view now = rested;
        bool byAnother = false;
        for (const Seen& s : all) {
            if (s.at <= since || s.at == answer || s.ground->id == now) continue;
            byAnother = byAnother || except.role.empty() || s.ground->by != toString(except);
            now = s.ground->id;
        }
        return byAnother && now != rested;
    });
}

std::optional<FindingRefusal> whyNotAsk(const FindingType& type, const FindingRecord& record, const Actor& holder)
{
    if (record.carriedBy && holder != *record.carriedBy) return FindingRefusal{0, std::format("{} carries it, not {}", toString(*record.carriedBy), toString(holder))};
    if (!record.carriedBy && !std::ranges::contains(type.holders, holder.role)) return FindingRefusal{0, std::format("'{}' is no holder of a '{}' finding", holder.role, type.name)};
    if (!toBeActedOn(record.disposition)) return FindingRefusal{6, "it is only registered"};
    if (record.state == ItemState::done) return FindingRefusal{1, "it was ruled on, and nothing the ruling rested on has changed"};
    if (record.state != ItemState::open) return noSuchStep(record, "handed off");
    if (record.holder) return FindingRefusal{1, std::format("{} has it and has not answered", toString(*record.holder))};
    return heardAlready(type, record, holder, record.history.size());
}

std::optional<Actor> nextHolder(const FindingType& type, const FindingRecord& record, std::span<const Actor> roster)
{
    if (record.carriedBy) return mayAsk(type, record, *record.carriedBy) ? record.carriedBy : std::nullopt;
    if (record.named && mayAsk(type, record, *record.named)) return record.named;
    for (const std::string& role : type.holders)
        for (const Actor& actor : roster)
            if (actor.role == role && mayAsk(type, record, actor)) return actor;
    return std::nullopt;
}

bool isOpen(const FindingRecord& record) { return record.state != ItemState::verified && record.state != ItemState::dropped; }

bool isGap(const FindingType& type, const FindingRecord& record, std::span<const Actor> roster)
{
    return record.state == ItemState::open && toBeActedOn(record.disposition) && !record.holder && !nextHolder(type, record, roster);
}

// ---- The register -----------------------------------------------------------------------------------------------------------------------------------------

std::optional<std::size_t> FindingRegister::find(std::string_view type, std::span<const Mark> marks) const
{
    std::vector<Mark> strongest{marks.begin(), marks.end()};
    std::ranges::stable_sort(strongest, {}, &Mark::kind);
    for (const Mark& mark : strongest) {
        if (mark.kind == MarkKind::finding) {
            if (const auto raise = mark.value.starts_with('F') ? raises_.find(std::string_view{mark.value}.substr(1)) : raises_.end(); raise != raises_.end()) return raise->second;
            continue;
        }
        if (mark.kind == MarkKind::span) continue;
        for (std::size_t i = 0; i < records_.size(); ++i)
            if (records_[i].type == type && std::ranges::any_of(records_[i].marks, [&](const Mark& known) { return sameMark(mark, known); })) return i;
    }
    return std::nullopt;
}

/// The finding a raise that begins a new one may be the same as: one of its type that is known by words it quotes, else one said in like words.
std::string FindingRegister::alike(const FindingEntry& raise) const
{
    for (const FindingRecord& record : records_)
        for (const Mark& mark : raise.marks)
            if (record.type == raise.type && mark.kind == MarkKind::span && std::ranges::any_of(record.marks, [&](const Mark& known) { return sameMark(mark, known); })) return record.id;
    if (raise.text.empty()) return {};
    for (const FindingRecord& record : records_)
        for (const ToldEntry& told : record.history)
            if (told.entry.event == FindingEvent::raise && sameMatter(told.entry.text, raise.text)) return record.id;
    return {};
}

std::optional<FindingRefusal> FindingRegister::place(FindingEntry entry)
{
    if (entry.event != FindingEvent::raise) {
        const auto raise = raises_.find(entry.about);
        if (raise == raises_.end()) return FindingRefusal{0, "nothing was raised yet"};
        return sub0squad::tell(typeOf(raise->second), records_[raise->second], std::move(entry));
    }
    const auto known = find(entry.type, entry.marks);
    if (!known) {
        std::string possibly = alike(entry);
        FindingRecord& made = records_.emplace_back();
        made.possibly = std::move(possibly);
        made.id = "F" + entry.key;
        made.type = entry.type;
    }
    const std::size_t at = known.value_or(records_.size() - 1);
    // It speaks of another finding too: that one keeps its marks, or its own words would lead here from now on. Quoted words lead nowhere, and stay with both.
    std::erase_if(entry.marks, [&](const Mark& mark) {
        if (mark.kind == MarkKind::span) return false;
        for (std::size_t i = 0; i < records_.size(); ++i)
            if (i != at && records_[i].type == records_[at].type && std::ranges::any_of(records_[i].marks, [&](const Mark& theirs) { return sameMark(mark, theirs); })) return true;
        return false;
    });
    raises_[entry.key] = at;
    return sub0squad::tell(typeOf(at), records_[at], std::move(entry));
}

std::optional<FindingRefusal> FindingRegister::add(FindingEntry entry)
{
    if (entry.event == FindingEvent::raise && !types_->contains(entry.type)) return FindingRefusal{0, std::format("there is no type '{}'", entry.type)};
    const std::string key = entry.key;
    if (!std::ranges::contains(log_, key, &FindingEntry::key)) {
        const auto after = std::ranges::upper_bound(log_, entry, before);
        const bool late = after != log_.end();
        const FindingEntry given = *log_.insert(after, std::move(entry));
        if (!late) return place(given);
        records_.clear();
        raises_.clear();
        for (const FindingEntry& each : log_) (void)place(each);
    }
    for (const FindingRecord& record : records_)
        for (const ToldEntry& told : record.history) if (told.entry.key == key) return told.refusal;
    return FindingRefusal{0, "nothing was raised yet"};
}

std::size_t FindingRegister::raise(const FindingType& type, FindingEntry entry)
{
    entry.event = FindingEvent::raise;
    entry.type = type.name;
    const std::string key = entry.key;
    (void)add(std::move(entry));
    return raises_.at(key);
}

std::optional<FindingRefusal> FindingRegister::tell(std::size_t finding, FindingEntry entry)
{
    if (entry.event == FindingEvent::raise) {   // said of this finding, whatever else it speaks of
        entry.type = records_.at(finding).type;
        entry.marks.insert(entry.marks.begin(), {MarkKind::finding, records_.at(finding).id});
    } else entry.about = records_.at(finding).first().key;
    return add(std::move(entry));
}

const FindingType& FindingRegister::typeOf(std::size_t finding) const { return types_->at(records_.at(finding).type); }

std::vector<std::size_t> FindingRegister::openAt(std::string_view node) const
{
    std::vector<std::size_t> out;
    for (std::size_t i = 0; i < records_.size(); ++i) {
        const FindingRecord& record = records_[i];
        const bool here = (record.holder && record.holder->node == node) || (record.carriedBy && record.carriedBy->node == node)
                       || std::ranges::any_of(record.history, [&](const ToldEntry& told) { return told.entry.event == FindingEvent::raise && told.entry.by.node == node; });
        if (here && isOpen(record)) out.push_back(i);
    }
    return out;
}

std::string shown(const FindingType& type, const FindingRecord& record)
{
    std::vector<std::string> answers;
    for (const ToldEntry& told : record.history) {
        const FindingEntry& entry = told.entry;
        if (told.refusal || !(isAnswer(entry.event) || entry.event == FindingEvent::close || entry.event == FindingEvent::withdraw)) continue;
        std::string line = std::format("{}, {}: {}", toString(entry.by), toString(entry.event), entry.text.empty() ? entry.closing : entry.text);
        if (told.voided) line += " (the edit was refused: it does not stand)";
        answers.push_back(std::move(line));
    }
    const int times = record.repeats() + 1;
    return renderPrompt(type.shownAs, {{"id", record.id},
                                       {"raised", times == 1 ? std::string{"once"} : std::format("{} times", times)},
                                       {"text", record.history.empty() ? std::string{} : record.first().text},
                                       {"answers", std::move(answers)}});
}

}  // namespace sub0squad
