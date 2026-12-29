#include "sub0squad/findings.hpp"

#include "json_util.hpp"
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

struct SubjectWord { std::string_view name; };
constexpr SubjectWord kSubjects[] = {
    {"test-id"},        // a test, by what it does
    {"statement-id"},   // a statement of the node's contract, or the work as a whole
    {"quoted-span"},    // the words of a card or the brief
};

struct GroundWord { std::string_view name; };
constexpr GroundWord kGrounds[] = {
    {"card-line"},         // the line of a card or the brief that asks for it; the whole card where no line is quoted
    {"kit-facts"},         // the kit the work is made with
    {"observed-values"},   // what the gate expected and saw
    {"work"},              // the output that was judged
};

struct HolderWord { std::string_view name; bool judge = false; };
constexpr HolderWord kHolders[] = {
    {"author"},                 // who writes the work it was found in
    {"referee", true},          // the judge of a test on trial
    {"tests-author"},           // who writes the test
    {"contract-owner"},         // whoever may change the text at fault, never "the planner for the asker's card"
    {"arbitrator", true},       // the judge of a dispute between author and reviewer
    {"owner", true},            // the person who asked for the work
};

struct EvidenceWord { std::string_view name; bool ruledSubject = false; };
constexpr EvidenceWord kEvidence[] = {
    {"test-passed"},                 // the same test passed
    {"ruled-test-replaced", true},   // the test a ruling put in its place passed
    {"statement-met"},               // a later review found the statement met
    {"card-line-changed"},           // the words it quotes no longer stand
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
        case MarkKind::span: return "span";
        case MarkKind::fingerprint: return "fingerprint";
    }
    return "";
}

// ---- Reading a history ------------------------------------------------------------------------------------------------------------------------------------

bool isAnswer(FindingEvent event) { return event == FindingEvent::check || event == FindingEvent::giveBack || event == FindingEvent::rule; }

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

/// The last answer `holder` gave that nobody has overturned.
std::optional<std::size_t> lastAnswer(const FindingRecord& record, const Actor& holder)
{
    for (std::size_t i = record.history.size(); i-- > 0;) {
        const ToldEntry& told = record.history[i];
        if (!stands(told) || !isAnswer(told.entry.event) || told.entry.by != holder) continue;
        const bool overturned = std::any_of(record.history.begin() + static_cast<std::ptrdiff_t>(i) + 1, record.history.end(),
                                            [&](const ToldEntry& later) { return stands(later) && later.entry.overturns == told.entry.key; });
        return overturned ? std::nullopt : std::optional{i};
    }
    return std::nullopt;
}

bool toBeActedOn(Disposition disposition) { return disposition == Disposition::now || disposition == Disposition::askParent; }

/// The stronger of two dispositions: one that must be acted on is not made less by a later raise that would only register it.
Disposition stronger(Disposition a, Disposition b)
{
    constexpr auto rank = [](Disposition d) { return d == Disposition::now ? 3 : d == Disposition::askParent ? 2 : d == Disposition::registered ? 1 : 0; };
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
    if (entry.event != FindingEvent::raise && record.history.size() == 1) return FindingRefusal{0, "nothing was raised yet"};
    const auto fromHolder = [&](std::string_view step) -> std::optional<FindingRefusal> {
        if (!record.holder) return FindingRefusal{0, std::format("nobody was asked, so nothing can be {}", step)};
        if (*record.holder != entry.by) return FindingRefusal{0, std::format("{} was asked, not {}", toString(*record.holder), toString(entry.by))};
        return std::nullopt;
    };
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
            if (entry.text.empty()) return FindingRefusal{0, "a ruling gives its reason"};
            for (const std::string& text : entry.amends)
                if (!std::ranges::contains(type.mayAmend, text)) return FindingRefusal{0, std::format("a ruling on a '{}' finding may not change the {}", type.name, text)};
            return std::nullopt;
        case FindingEvent::amend:
            if (record.state != ItemState::done) return noSuchStep(record, "amended");
            return std::nullopt;
        case FindingEvent::close: {
            if (ended) return noSuchStep(record, "closed");
            if (!std::ranges::contains(type.closedBy, entry.closing))
                return FindingRefusal{3, entry.closing.empty() ? std::string{"it is closed by evidence, and none is given"} : std::format("'{}' does not close a '{}' finding", entry.closing, type.name)};
            if (entry.evidence.empty()) return FindingRefusal{3, std::format("'{}' names no record that shows it", entry.closing)};
            const bool raised = std::ranges::any_of(record.marks, [&](const Mark& mark) { return toString(mark) == entry.subject; });
            if (needsRuledSubject(entry.closing) ? !record.ruledSubjects.contains(entry.subject) : !raised)
                return FindingRefusal{3, std::format("the evidence is about '{}', which {}", entry.subject, needsRuledSubject(entry.closing) ? "no ruling put there" : "is not what was raised")};
            return std::nullopt;
        }
        case FindingEvent::withdraw:
            if (record.state == ItemState::verified || record.state == ItemState::dropped) return noSuchStep(record, "withdrawn");
            if (entry.supersededBy.empty() && !(isJudge(entry.by.role) && !entry.text.empty()))
                return FindingRefusal{3, "no judge overturned it and no newer finding takes its place"};
            return std::nullopt;
        case FindingEvent::reopen: {
            const auto decided = lastDecision(record);
            if (record.state == ItemState::open || record.state == ItemState::held || !decided) return noSuchStep(record, "opened again");
            if (!groundsChanged(type, record, *decided)) return FindingRefusal{1, "nothing it rested on has changed"};
            return std::nullopt;
        }
    }
    return std::nullopt;
}

void open(FindingRecord& record)
{
    record.state = ItemState::open;
    record.holder.reset();
}

/// What an accepted entry, the last of `record.history`, does.
void apply(const FindingType& type, FindingRecord& record)
{
    ToldEntry& told = record.history.back();
    const FindingEntry& entry = told.entry;
    switch (entry.event) {
        case FindingEvent::raise: {
            told.attached = record.history.size() > 1;
            record.disposition = told.attached ? stronger(record.disposition, entry.disposition) : entry.disposition;
            addMarks(record.marks, entry.marks);
            if (entry.to) record.named = entry.to;
            const auto decided = lastDecision(record);
            if (record.state != ItemState::open && record.state != ItemState::held && decided && groundsChanged(type, record, *decided)) open(record);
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
            break;
        case FindingEvent::rule:
            open(record);
            record.state = ItemState::done;
            for (const Mark& mark : entry.marks) record.ruledSubjects.insert(toString(mark));
            break;
        case FindingEvent::amend: {
            if (entry.refused.empty()) break;
            const auto ruling = std::ranges::find_if(record.history.rbegin(), record.history.rend(), [](const ToldEntry& t) { return stands(t) && t.entry.event == FindingEvent::rule; });
            open(record);
            if (ruling == record.history.rend()) break;
            ruling->voided = true;
            record.holder = ruling->entry.by;
            for (const Mark& mark : ruling->entry.marks) record.ruledSubjects.erase(toString(mark));
            break;
        }
        case FindingEvent::close:
        case FindingEvent::withdraw:
            open(record);
            record.state = entry.event == FindingEvent::close ? ItemState::verified : ItemState::dropped;
            break;
        case FindingEvent::reopen: open(record); break;
    }
}

}  // namespace

// ---- Types ------------------------------------------------------------------------------------------------------------------------------------------------

FindingWords findingWords() { return {namesOf(kSubjects), namesOf(kGrounds), namesOf(kHolders), namesOf(kEvidence), namesOf(kAmends)}; }

bool isJudge(std::string_view role)
{
    const auto row = std::ranges::find(kHolders, role, &HolderWord::name);
    return row != std::end(kHolders) && row->judge;
}

bool needsRuledSubject(std::string_view evidence)
{
    const auto row = std::ranges::find(kEvidence, evidence, &EvidenceWord::name);
    return row != std::end(kEvidence) && row->ruledSubject;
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
    for (const Choice& choice : {Choice{&subject, &words.subjects, "subject"}, Choice{&type.restsOn, &words.grounds, "restsOn"},
                                            Choice{&type.holders, &words.holders, "holders"}, Choice{&type.closedBy, &words.evidence, "closedBy"},
                                            Choice{&type.mayAmend, &words.amends, "mayAmend"}})
        if (std::string bad = badChoice(*choice.given, *choice.known, choice.key); !bad.empty()) return std::unexpected(std::move(bad));
    return type;
}

const std::map<std::string, FindingType, std::less<>>& findingTypes()
{
    static const std::map<std::string, FindingType, std::less<>> types = [] {
        std::map<std::string, FindingType, std::less<>> out;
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
    }
    return "";
}

int FindingRecord::repeats() const { return static_cast<int>(std::ranges::count_if(history, &ToldEntry::attached)); }

std::vector<Actor> FindingRecord::asked() const
{
    std::vector<Actor> out;
    for (const ToldEntry& told : history)
        if (told.entry.event == FindingEvent::handOff && !told.refusal && !std::ranges::contains(out, *told.entry.to)) out.push_back(*told.entry.to);
    return out;
}

// ---- The rules --------------------------------------------------------------------------------------------------------------------------------------------

std::optional<FindingRefusal> tell(const FindingType& type, FindingRecord& record, FindingEntry entry)
{
    record.type = type.name;
    record.history.push_back({std::move(entry)});
    auto refusal = refusalOf(type, record, record.history.back().entry);
    if (refusal) record.history.back().refusal = refusal;
    else apply(type, record);
    return refusal;
}

FindingRecord foldFinding(const FindingType& type, std::string id, std::vector<FindingEntry> entries)
{
    std::ranges::sort(entries, {}, [](const FindingEntry& e) { return std::tie(e.at, e.key); });
    const auto again = std::ranges::unique(entries, {}, &FindingEntry::key);
    entries.erase(again.begin(), again.end());
    FindingRecord record;
    record.id = std::move(id);
    for (FindingEntry& entry : entries) tell(type, record, std::move(entry));
    return record;
}

bool groundsChanged(const FindingType& type, const FindingRecord& record, std::size_t answer, const Actor& except)
{
    std::map<std::string, std::string, std::less<>> then, now;
    std::set<std::string, std::less<>> others;   // changed since by another hand
    for (std::size_t i = 0; i < record.history.size(); ++i)
        for (const auto& [name, ground] : record.history[i].entry.grounds) {
            const auto [held, first] = now.try_emplace(name, ground.id);
            if (i <= answer) then[name] = ground.id;
            else if (!first && held->second != ground.id && (except.role.empty() || ground.by != toString(except))) others.insert(name);
            held->second = ground.id;
        }
    return std::ranges::any_of(then, [&](const auto& rested) {
        const auto& [name, id] = rested;
        return others.contains(name) && now.at(name) != id && std::ranges::contains(type.restsOn, name.substr(0, name.find('/')));
    });
}

std::optional<FindingRefusal> whyNotAsk(const FindingType& type, const FindingRecord& record, const Actor& holder)
{
    if (!std::ranges::contains(type.holders, holder.role)) return FindingRefusal{0, std::format("'{}' is no holder of a '{}' finding", holder.role, type.name)};
    if (!toBeActedOn(record.disposition)) return FindingRefusal{6, "it is only registered"};
    if (record.state == ItemState::done) return FindingRefusal{1, "it was ruled on, and nothing the ruling rested on has changed"};
    if (record.state != ItemState::open) return noSuchStep(record, "handed off");
    if (record.holder) return FindingRefusal{1, std::format("{} has it and has not answered", toString(*record.holder))};
    if (const auto answer = lastAnswer(record, holder); answer && !groundsChanged(type, record, *answer, holder)) {
        const bool returned = record.history[*answer].entry.event == FindingEvent::giveBack;
        return FindingRefusal{returned ? 2 : 1, std::format("{} {} it, and nothing that rested on has changed", toString(holder), returned ? "returned" : "answered")};
    }
    return std::nullopt;
}

std::optional<Actor> nextHolder(const FindingType& type, const FindingRecord& record, std::span<const Actor> roster)
{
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

std::optional<std::size_t> FindingRegister::find(std::span<const Mark> marks) const
{
    std::vector<Mark> strongest{marks.begin(), marks.end()};
    std::ranges::stable_sort(strongest, {}, &Mark::kind);
    for (const Mark& mark : strongest)
        for (std::size_t i = 0; i < records_.size(); ++i)
            if (mark.kind == MarkKind::finding ? records_[i].id == mark.value
                                               : std::ranges::any_of(records_[i].marks, [&](const Mark& known) { return sameMark(mark, known); }))
                return i;
    return std::nullopt;
}

std::size_t FindingRegister::raise(const FindingType& type, FindingEntry entry)
{
    entry.event = FindingEvent::raise;
    const auto known = find(entry.marks);
    if (!known) {
        FindingRecord& made = records_.emplace_back();
        made.id = std::format("F{}", records_.size());
        made.type = type.name;
    }
    const std::size_t at = known.value_or(records_.size() - 1);
    tell(at, std::move(entry));
    return at;
}

std::optional<FindingRefusal> FindingRegister::tell(std::size_t finding, FindingEntry entry) { return sub0squad::tell(typeOf(finding), records_.at(finding), std::move(entry)); }

const FindingType& FindingRegister::typeOf(std::size_t finding) const { return findingTypes().at(records_.at(finding).type); }

std::vector<std::size_t> FindingRegister::openAt(std::string_view node) const
{
    std::vector<std::size_t> out;
    for (std::size_t i = 0; i < records_.size(); ++i) {
        const FindingRecord& record = records_[i];
        const bool here = (record.holder && record.holder->node == node)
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
                                       {"text", record.history.empty() ? std::string{} : record.history.front().entry.text},
                                       {"answers", std::move(answers)}});
}

}  // namespace sub0squad
