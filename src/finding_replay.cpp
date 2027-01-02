#include "sub0squad/finding_replay.hpp"

#include "sub0canvas/content_id.hpp"
#include "sub0squad/enhance.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/referee.hpp"
#include "sub0squad/supplied.hpp"
#include "text_util.hpp"

#include <algorithm>
#include <cctype>
#include <format>
#include <map>
#include <regex>
#include <set>
#include <utility>

namespace sub0squad {

namespace {

bool wordChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

/// Whether `text` holds `word` with nothing of a longer word on either side.
bool holdsWord(std::string_view text, std::string_view word)
{
    for (std::size_t at = text.find(word); !word.empty() && at != std::string_view::npos; at = text.find(word, at + 1))
        if ((at == 0 || !wordChar(text[at - 1])) && (at + word.size() == text.size() || !wordChar(text[at + word.size()]))) return true;
    return false;
}

std::string baseName(std::string_view path) { return std::string{path.substr(path.find_last_of('/') + 1)}; }

/// The numbers in `text` from `at` to the end of its sentence.
std::vector<int> numbersAfter(std::string_view text, std::size_t at)
{
    std::vector<int> out;
    for (std::size_t i = at; i < text.size() && text[i] != ';' && !text.substr(i).starts_with(". ");) {
        if (!std::isdigit(static_cast<unsigned char>(text[i]))) { ++i; continue; }
        int number = 0;
        for (; i < text.size() && std::isdigit(static_cast<unsigned char>(text[i])); ++i) number = number * 10 + (text[i] - '0');
        out.push_back(number);
    }
    return out;
}

/// The names of files in `text` (as `plainWords`): words with an extension of letters.
std::set<std::string> filesNamedIn(std::string_view text)
{
    std::set<std::string> out;
    const auto part = [](char c) { return wordChar(c) || c == '/' || c == '.' || c == '-'; };
    for (std::size_t i = 0; i < text.size();) {
        if (!part(text[i])) { ++i; continue; }
        std::size_t end = i;
        while (end < text.size() && part(text[end])) ++end;
        std::string_view name = text.substr(i, end - i);
        while (name.ends_with('.')) name.remove_suffix(1);
        const auto dot = name.find_last_of('.');
        if (dot != std::string_view::npos && dot > 0 && dot + 1 < name.size() && std::ranges::all_of(name.substr(dot + 1), [](char c) { return std::isalpha(static_cast<unsigned char>(c)); }))
            out.insert(baseName(name));
        i = end;
    }
    return out;
}

/// The history as it is told, event by event: what stands, and what is waiting for an answer.
class Replayer
{
public:
    Replayer(const FindingTypes& types, const FindingTelling& telling) : types_(types), telling_(telling) { out_.findings = FindingRegister{types}; }

    FindingReplay run(const std::vector<HistoryEvent>& history)
    {
        for (const HistoryEvent& event : history) {
            step_ = event.key.empty() ? event.kind : event.key;
            tellEvent(event);
        }
        for (const std::string& node : askedUnseen_) out_.tests[node].mayAsk = false;
        for (const auto& [node, tests] : failing_) if (const auto may = testsMayBeAsked(tests)) out_.tests[node].mayAsk = *may;
        for (std::size_t i = 0; i < out_.findings.all().size(); ++i)
            if (isGap(out_.findings.typeOf(i), out_.findings.all()[i], roster(i))) out_.gaps.push_back(i);
        return std::move(out_);
    }

private:
    struct Adapter { std::string_view kind; void (Replayer::*tell)(const HistoryEvent&); };
    void tellEvent(const HistoryEvent& event);

    struct Card { std::string id; std::vector<std::string> files, lines; };
    /// The hand-offs that wait for one holder's answer.
    struct Asked { Actor to; std::set<std::size_t> findings; std::vector<HistoryTest> tests; };

    // ---- What stands --------------------------------------------------------------------------------------------------------------------------------------

    static std::string whereOf(const HistoryEvent& event) { return event.node.empty() ? std::format("p{}", event.pass) : std::format("{}/p{}", event.node, event.pass); }
    static std::string valuesOf(const HistoryTest& test) { return plainWords(test.expected) + " | " + plainWords(test.actual); }
    /// Values that say something by themselves, in whichever test they are met.
    static bool tellingValues(const HistoryTest& test)
    {
        const std::string expected = plainWords(test.expected), actual = plainWords(test.actual);
        return severalWords(expected) && severalWords(actual) && expected != actual;
    }
    static std::vector<Mark> marksOf(const HistoryTest& test)
    {
        std::vector<Mark> out;
        if (!test.id.empty()) out.push_back({MarkKind::testId, test.id});
        out.push_back({MarkKind::test, test.file + " " + plainWords(test.title)});
        if (tellingValues(test)) out.push_back({MarkKind::values, valuesOf(test)});
        // Asking for what nobody can do is the fault itself, in whichever test: the harness's own words say of what.
        if (test.message.starts_with(kMisuseMarker)) out.push_back({MarkKind::values, plainWords(test.message)});
        return out;
    }
    std::string writerOf(std::string_view file) const
    {
        for (const auto& [node, card] : cards_) if (std::ranges::contains(card.files, file)) return node;
        return {};
    }

    /// The tests a statement made at `event` can speak of without naming them: those failing at its pass; of an author of tests, those it was sent, else
    /// those of its files that have failed.
    std::vector<HistoryTest> atHand(const HistoryEvent& event) const
    {
        if (const auto failing = failing_.find(event.node); failing != failing_.end() && !failing->second.empty()) return failing->second;
        if (event.by != "tests-author") return {};
        for (const Asked& asked : asked_) if (asked.to.node == event.node && !asked.tests.empty()) return asked.tests;
        std::vector<HistoryTest> out = failedOnce_;
        std::erase_if(out, [&](const HistoryTest& test) { return writerOf(test.file) != event.node; });
        return out;
    }

    // ---- What a statement is about -------------------------------------------------------------------------------------------------------------------------

    std::vector<HistoryTest> testsMeant(const HistoryEvent& event) const
    {
        const std::string text = plainWords(event.text);
        const std::vector<std::string> quotes = quotedIn(event.text);
        const auto quoted = [&](const std::string& value) { return severalWords(value) && std::ranges::any_of(quotes, [&](const std::string& q) { return q.contains(value); }); };
        std::vector<HistoryTest> out;
        for (const HistoryTest& test : failedOnce_)
            if (const std::string title = plainWords(test.title); (severalWords(title) && text.contains(title))
                || (tellingValues(test) && quoted(plainWords(test.expected)) && quoted(plainWords(test.actual)))) out.push_back(test);
        if (event.by == "plan-reviewer") return out;
        const std::vector<HistoryTest> near = atHand(event);
        for (const HistoryTest& test : near) {
            const std::string file = plainWords(baseName(test.file));
            bool named = quoted(plainWords(test.expected));
            for (std::size_t at = text.find(file); at != std::string::npos && !named; at = text.find(file, at + 1))
                named = std::ranges::any_of(numbersAfter(text, at + file.size()), [&](int line) { return line >= test.from && line <= test.to && line > 0; });
            for (const std::string_view word : {"test ", "check "})
                named = named || (test.number > 0 && holdsWord(text, std::string{word} + std::to_string(test.number)));
            if (named) out.push_back(test);
        }
        if (out.empty() && near.size() == 1 && (saysTheFailure(text) || namesWhatNobodyWrites(text, near.front()))) out.push_back(near.front());
        return out;
    }

    /// It speaks of the failing test, and there is one.
    static bool saysTheFailure(std::string_view text)
    {
        for (const std::string_view words : {"failing test", "failing check", "failing assertion", "the test fails", "the check fails"})
            if (text.contains(words)) return true;
        return false;
    }
    /// It names a file no item writes, which the one failing test is about.
    bool namesWhatNobodyWrites(std::string_view text, const HistoryTest& test) const
    {
        const std::string title = plainWords(test.title);
        return std::ranges::any_of(filesNamedIn(text), [&](const std::string& file) {
            const bool written = std::ranges::any_of(cards_, [&](const auto& card) { return std::ranges::any_of(card.second.files, [&](const std::string& f) { return plainWords(baseName(f)) == file; }); });
            return !written && holdsWord(title, file.substr(0, file.find_last_of('.')));
        });
    }

    /// The words of a card or the brief that `text` quotes, where they say which place is meant: not words a card itself quotes (a value that many matters
    /// share), nor words that stand in one card more than once.
    std::vector<Mark> spansIn(const std::string& text) const
    {
        std::vector<Mark> out;
        for (const std::string& quote : quotedIn(text)) {
            if (!severalWords(quote)) continue;
            bool held = false, shared = false;
            for (const auto& [node, card] : cards_) {
                int times = 0;
                for (const std::string& line : card.lines) {
                    for (std::size_t at = line.find(quote); at != std::string::npos; at = line.find(quote, at + quote.size())) ++times;
                    shared = shared || std::ranges::contains(quotedIn(line), quote);
                }
                held = held || times > 0;
                shared = shared || times > 1;
            }
            if (held && !shared) out.push_back({MarkKind::span, quote});
        }
        return out;
    }

    /// `Fw12`: a finding of the run's desk by the id a worker was shown (`findings.showIds`). Nothing where the history is told to no desk: its ids are others.
    std::vector<Mark> shownIn(const std::string& text) const
    {
        std::vector<Mark> out;
        static const std::regex shown{R"(\bFw\d+\b)"};
        for (std::sregex_iterator it(text.begin(), text.end(), shown), end; it != end; ++it)
            if (std::ranges::contains(out_.findings.all(), it->str(), &FindingRecord::id)) out.push_back(markOf(it->str()));
        return out;
    }

    /// `prior F2`, `F2 remains`, `F2 again`: a finding of the round before, as its reviewer was shown them.
    std::vector<Mark> priorIn(std::string_view text) const
    {
        const std::string plain = plainWords(text);
        for (std::size_t at = 0; at < plain.size(); ++at) {
            if (plain[at] != 'f' || (at > 0 && wordChar(plain[at - 1]))) continue;
            std::size_t end = at + 1, number = 0;
            for (; end < plain.size() && std::isdigit(static_cast<unsigned char>(plain[end])); ++end) number = number * 10 + static_cast<std::size_t>(plain[end] - '0');
            const std::string_view before = std::string_view{plain}.substr(0, at), after = std::string_view{plain}.substr(end);
            if (end == at + 1 || !(before.ends_with("prior ") || after.starts_with(" remains") || after.starts_with(" again"))) continue;
            if (number >= 1 && number <= lastRound_.size()) return {{MarkKind::finding, out_.findings.all()[lastRound_[number - 1]].id}};
        }
        return {};
    }

    // ---- What an answer rests on ----------------------------------------------------------------------------------------------------------------------------

    /// The words a card asks for a matter in: the spans it is known by, and what its test expects.
    static std::vector<std::string> wordsOf(const std::vector<Mark>& marks)
    {
        std::vector<std::string> out;
        for (const Mark& mark : marks) {
            if (mark.kind == MarkKind::span) out.push_back(mark.value);
            if (mark.kind == MarkKind::values) out.push_back(mark.value.substr(0, mark.value.find(" | ")));
        }
        return out;
    }
    /// The nodes whose card asks for the matter.
    std::vector<std::string> askedForBy(const std::vector<Mark>& marks) const
    {
        const std::vector<std::string> words = wordsOf(marks);
        std::vector<std::string> out;
        for (const auto& [node, card] : cards_)
            if (std::ranges::any_of(card.lines, [&](const std::string& line) { return std::ranges::any_of(words, [&](const std::string& w) { return line.contains(w); }); })) out.push_back(node);
        return out;
    }

    /// The grounds as they are now, one for each card that asks for the matter in each of its words, the whole card of `node` where none does; `test` as it
    /// was observed just now.
    Grounds groundsOf(const std::vector<Mark>& marks, const std::string& node, const HistoryTest* test = nullptr)
    {
        Grounds out;
        for (const std::string& words : wordsOf(marks))
            for (const auto& [owner, card] : cards_) {
                std::string lines;
                for (const std::string& line : card.lines) if (line.contains(words)) lines += line + "\n";
                const std::string name = std::format("card-line/{}/{}", owner, words);
                if (lines.empty() && !askedFor_.contains(name)) continue;
                askedFor_.insert(name);   // once it asked, that it no longer does is a change
                out[name] = {sub0canvas::contentId(lines), toString(Actor{"contract-owner", owner})};
            }
        if (out.empty()) {
            if (const auto card = cards_.find(node); card != cards_.end()) out["card-line/" + node] = {card->second.id, toString(Actor{"contract-owner", node})};
            else if (!cards_.empty()) {   // filed on no card: it is about the plan as a whole
                std::string all;
                for (const auto& [owner, held] : cards_) all += held.id + "\n";
                out["card-line"] = {sub0canvas::contentId(all), {}};
            }
        }
        if (test) {
            // A test written again measures something else: the change is its author's doing, not something learned of the work.
            const std::string name = test->file + " " + test->title;
            const auto before = testIds_.find(name);
            const bool rewritten = before != testIds_.end() && before->second != test->id;
            out["observed-values/" + name] = {sub0canvas::contentId(test->expected.empty() && test->actual.empty() ? plainWords(test->message) : valuesOf(*test)),
                                              rewritten ? toString(Actor{"tests-author", writerOf(test->file)}) : std::string{}};
        }
        if (const auto again = restarts_.find(node); again != restarts_.end()) out["kit-facts"] = {again->second, {}};
        else out["kit-facts"] = {"as the run began", {}};
        if (const auto work = work_.find(node); work != work_.end()) out["work/" + node] = {work->second, toString(Actor{"author", node})};
        return out;
    }
    Grounds groundsNow(std::size_t finding)
    {
        const FindingRecord& record = out_.findings.all()[finding];
        return groundsOf(record.marks, nodeOf(record));
    }

    static std::string nodeOf(const FindingRecord& record)
    {
        // Whose gate it fails comes before who spoke of it first.
        for (const ToldEntry& told : record.history) if (told.entry.event == FindingEvent::raise && told.entry.by.role == "gate") return told.entry.by.node;
        return record.first().by.node;
    }

    /// Who fills each role for a finding. The contract's owner is whoever may change the text at fault: who writes the file its statements name, then whose
    /// card asks for it, then the node it was found on.
    std::vector<Actor> roster(std::size_t finding) const
    {
        const FindingRecord& record = out_.findings.all()[finding];
        const std::string node = nodeOf(record);
        std::vector<Actor> out{{"author", node}, {"referee", ""}, {"arbitrator", ""}, {"owner", ""}};
        for (const Mark& mark : record.marks)
            if (mark.kind == MarkKind::test)
                if (const std::string writer = writerOf(mark.value.substr(0, mark.value.find(' '))); !writer.empty()) out.push_back({"tests-author", writer});
        // Whose card asks for it comes before whose does not; the more of those who spoke of it point to an item, the likelier the fault is there.
        std::map<Actor, std::pair<bool, int>> likely;
        const auto actorOf = [&](const std::string& owner) { return Actor{isTester(owner) ? "tests-author" : "contract-owner", owner}; };
        for (const std::string& owner : askedForBy(record.marks))
            if (!cards_.at(owner).files.empty()) likely[{"contract-owner", owner}].first = true;   // the brief is nobody's card
        if (const auto named = owners_.find(finding); named != owners_.end())
            for (const auto& [owner, times] : named->second) likely[actorOf(owner)].second += times;
        std::vector<std::pair<Actor, std::pair<bool, int>>> ranked{likely.begin(), likely.end()};
        std::ranges::stable_sort(ranked, std::ranges::greater{}, [](const auto& entry) { return entry.second; });
        for (const auto& [actor, rank] : ranked) out.push_back(actor);
        out.push_back({"contract-owner", node});
        return out;
    }
    std::optional<Actor> contractOwner(std::size_t finding, const std::string& notOf = {}) const
    {
        for (const Actor& actor : roster(finding)) if (actor.role == "contract-owner" && actor.node != notOf) return actor;
        return std::nullopt;
    }

    // ---- Telling the core -----------------------------------------------------------------------------------------------------------------------------------

    FindingEntry entry(FindingEvent event, Actor by, std::string text, std::vector<std::string> evidence = {})
    {
        FindingEntry out;
        out.event = event;
        out.at = ++entries_;
        out.key = std::to_string(entries_);
        out.by = std::move(by);
        out.text = std::move(text);
        out.evidence = std::move(evidence);
        return out;
    }

    /// The entry as it is on record. A step is named by the event it comes from and what it says, so one told again is known whatever was told since.
    FindingEntry recorded(const std::string& about, const std::string& what, FindingEntry said, const Handing* handing = nullptr)
    {
        if (!telling_.record) return said;
        std::string cause = std::format("{}/{}/{}", step_, toString(said.event), what);
        if (const int times = ++causes_[cause]; times > 1) cause += std::format("#{}", times);
        return telling_.record(cause, about, std::move(said), handing);
    }
    std::optional<FindingRefusal> tell(std::size_t finding, FindingEntry said, const Handing* handing = nullptr)
    {
        const std::string id = out_.findings.all()[finding].id;
        const std::string what = std::format("{}{}{}{}", id, said.to ? " to " + toString(*said.to) : "", said.closing.empty() ? "" : " " + said.closing, said.subject.empty() ? "" : " " + said.subject);
        return out_.findings.tell(finding, recorded(id, what, std::move(said), handing));
    }

    std::size_t raise(const FindingType& type, FindingEntry said)
    {
        said.type = type.name;
        said = recorded({}, said.marks.empty() ? said.text : toString(said.marks.front()), std::move(said));
        const std::size_t finding = out_.findings.raise(type, std::move(said));
        for (ReplayedHandOff& handOff : out_.handOffs)   // it came back
            if (handOff.finding == finding && !waiting(handOff)) handOff.returned = true;
        return finding;
    }
    bool waiting(const ReplayedHandOff& handOff) const
    {
        return std::ranges::any_of(asked_, [&](const Asked& asked) { return asked.to == handOff.to && asked.findings.contains(handOff.finding); });
    }

    FindingEntry handedTo(std::size_t finding, const Actor& to, std::string_view text)
    {
        FindingEntry given = entry(FindingEvent::handOff, {"harness", ""}, std::string{text});
        given.to = to;
        given.grounds = groundsNow(finding);
        return given;
    }
    /// Whether `to` may be asked about the finding as things are now.
    bool mayTake(std::size_t finding, const Actor& to)
    {
        FindingRecord as = out_.findings.all()[finding];
        FindingEntry given = handedTo(finding, to, "may it be asked");
        --entries_;
        given.at = ~std::uint64_t{0};
        return !sub0squad::tell(out_.findings.typeOf(finding), as, std::move(given));
    }

    /// Whether it was taken, of one finding at least. `handing`: what is said with it, once, in the entry of the first that is taken; the entry of each names `where` it
    /// comes from.
    bool handOff(const std::set<std::size_t>& findings, const Actor& to, const How& how, const std::string& where, std::vector<HistoryTest> tests = {}, const Handing* handing = nullptr)
    {
        if (findings.empty()) return false;
        bool taken = false;
        if (how.told) out_.given[to.node] = 0;
        for (const std::size_t finding : findings) {
            FindingEntry given = handedTo(finding, to, how.name);
            if (how.told) given.evidence = {where};
            const Handing* said = handing && mayTake(finding, to) ? std::exchange(handing, nullptr) : nullptr;
            ReplayedHandOff told{.finding = finding, .to = to, .how = std::string{how.name}, .where = where, .refusal = {}, .instead = {}};
            told.again = std::ranges::any_of(out_.handOffs, [&](const ReplayedHandOff& before) { return before.finding == finding && before.to == to; });
            told.refusal = tell(finding, std::move(given), said);
            if (told.refusal) told.instead = nextHolder(out_.findings.typeOf(finding), out_.findings.all()[finding], roster(finding));
            taken = taken || !told.refusal;
            out_.handOffs.push_back(std::move(told));
        }
        asked_.push_back({to, findings, std::move(tests)});
        return taken;
    }

    /// Work sent back to `to` for the failing tests of another node. What cannot be handed to it as a finding (nothing failed that has a name, or it had its say
    /// on all of them) and is still to be said is asked of it as a direction.
    void sendBack(const std::set<std::size_t>& findings, const Actor& to, const How& how, const std::string& from, int pass, const std::string& note, const std::string& where,
                  std::vector<HistoryTest> tests)
    {
        Handing handing{.how = how, .to = to, .from = from, .pass = pass, .by = {}, .note = note, .findings = {}};
        const auto about = [&] {   // the register may move what it holds at every raise
            handing.findings.clear();
            for (std::size_t finding = 0; finding < out_.findings.all().size(); ++finding) {
                const FindingRecord& record = out_.findings.all()[finding];
                const auto named = owners_.find(finding);
                if (findings.contains(finding) || (isOpen(record) && record.first().by == Actor{"author", from} && named != owners_.end() && named->second.contains(to.node)))
                    handing.findings.push_back(&record);
            }
        };
        about();
        lastPassed_.erase(to.node);
        if (findings.empty()) askedUnseen_.insert(from);
        if (handOff(findings, to, how, where, std::move(tests), &handing) || (note.empty() && !findings.empty())) return;
        const std::size_t direction = directed(to.node, "harness", note.empty() ? std::format("what '{}' says of the work", from) : note);
        about();
        handOff({direction}, to, how, where, {}, &handing);
    }

    /// Somebody who may say so asks something of `node` that names no fault: raised by `role`, `by` how whoever asks is called, and its author has it from here.
    void direct(const std::string& node, const std::string& role, const std::string& by, const std::string& text, const std::string& where)
    {
        const Actor to{isTester(node) ? "tests-author" : "author", node};
        const Handing handing{.how = kAsked, .to = to, .from = {}, .by = by, .note = text};
        handOff({directed(node, role, text)}, to, kAsked, where, {}, &handing);
    }
    std::size_t directed(const std::string& node, const std::string& role, const std::string& text)
    {
        FindingEntry given = entry(FindingEvent::raise, {role, node}, text, {step_});
        given.marks = {{MarkKind::direction, step_ + " " + node}};
        given.grounds = groundsOf({}, node);
        const FindingType& type = *typeFor(types_, role, given.marks);   // `direction` is raised by whoever comes here
        return raise(type, std::move(given));
    }

    /// Whether the author of one of `tests` may be asked about it; nullopt when nobody in the plan is known to write any.
    std::optional<bool> testsMayBeAsked(const std::vector<HistoryTest>& tests)
    {
        std::optional<bool> out;
        for (const std::size_t finding : findingsOf(tests))
            for (const Actor& actor : roster(finding))
                if (actor.role == "tests-author") out = out.value_or(false) || mayTake(finding, actor);
        return out;
    }

    /// The tests a finding was known by when `asked` was asked about it, and that it answered for: kept by the node they fail at.
    void keepTests(std::size_t finding, std::set<std::string> TestsStanding::*into)
    {
        const FindingRecord& record = out_.findings.all()[finding];
        for (const Mark& mark : record.marks) if (mark.kind == MarkKind::testId) (out_.tests[nodeOf(record)].*into).insert(mark.value);
    }

    /// The answer of a holder to all it was asked: `answer` makes the entry for one finding. A holder the core had refused to ask has nothing to say to it.
    template <class F>
    void answered(const Actor& holder, F&& answer)
    {
        std::set<std::size_t> findings;
        for (const Asked& asked : asked_) if (asked.to == holder) findings.insert(asked.findings.begin(), asked.findings.end());
        std::erase_if(asked_, [&](const Asked& asked) { return asked.to == holder; });
        for (const std::size_t finding : findings) {
            if (out_.findings.all()[finding].holder != holder) continue;
            FindingEntry given = answer(finding);
            if (given.grounds.empty()) given.grounds = groundsNow(finding);
            // What it writes for others and leaves as it was is its word on them; its own gate's failures are its work to do.
            if (!tell(finding, std::move(given)) && holder.role == "tests-author" && holder.node != nodeOf(out_.findings.all()[finding])) keepTests(finding, &TestsStanding::returned);
        }
    }

    /// The card of `node` was changed: where a ruling said so, what it rests on is the card as it is now. By the card's owner, or a judge's word on a card that
    /// asks for the matter.
    void amended(const std::string& node, const std::string& key)
    {
        for (std::size_t finding = 0; finding < out_.findings.all().size(); ++finding) {
            const FindingRecord& record = out_.findings.all()[finding];
            if (record.state != sub0canvas::ItemState::done) continue;
            const auto last = std::ranges::find_if(record.history.rbegin(), record.history.rend(),
                                                   [](const ToldEntry& t) { return !t.refusal && (t.entry.event == FindingEvent::rule || t.entry.event == FindingEvent::amend); });
            if (last == record.history.rend() || last->entry.event != FindingEvent::rule || !std::ranges::contains(last->entry.amends, "card")) continue;
            const Actor ruler = last->entry.by;
            if (ruler.node.empty() ? nodeOf(record) != node && !std::ranges::contains(askedForBy(record.marks), node) : ruler.node != node) continue;
            FindingEntry given = entry(FindingEvent::amend, ruler, "the card was changed", {key});
            given.grounds = groundsNow(finding);
            tell(finding, std::move(given));
        }
    }

    /// Tells `evidence` about the first of a finding's subjects `about` accepts, to every open finding whose type is closed by it.
    template <class F>
    void shown(std::string_view evidence, const HistoryEvent& event, std::string_view text, F&& about, const Grounds& observed = {})
    {
        const EvidenceWord& word = *evidenceWord(evidence);
        for (std::size_t finding = 0; finding < out_.findings.all().size(); ++finding) {
            const FindingRecord& record = out_.findings.all()[finding];
            if (!isOpen(record) || !std::ranges::contains(out_.findings.typeOf(finding).closedBy, evidence)) continue;
            const std::optional<std::string> subject = about(record);
            if (!subject) continue;
            FindingEntry closed = entry(FindingEvent::close, {std::string{word.shownBy}, event.node}, std::string{text}, {event.key});
            closed.closing = evidence;
            closed.subject = *subject;
            closed.grounds = groundsNow(finding);
            for (const auto& [name, ground] : observed) closed.grounds[name] = ground;
            tell(finding, std::move(closed));
        }
    }
    /// The first subject of `kind` that `holds` accepts.
    template <class F>
    static std::optional<std::string> subjectOf(const FindingRecord& record, MarkKind kind, F&& holds)
    {
        for (const Mark& mark : record.subjects) if (mark.kind == kind && holds(mark.value)) return toString(mark);
        return std::nullopt;
    }

    /// The matters somebody of `role` raised at a pass that are to be acted on.
    std::set<std::size_t> raisedAt(const HistoryEvent& event, std::string_view role) const
    {
        std::set<std::size_t> out;
        const std::string where = whereOf(event);
        for (std::size_t i = 0; i < out_.statements.size(); ++i)
            if (out_.statements[i].by == role && out_.statements[i].where == where && actedOn_[i]) out.insert(out_.statements[i].finding);
        return out;
    }
    std::optional<std::size_t> findingOf(const HistoryTest& test) const
    {
        const std::vector<Mark> marks = marksOf(test);
        const FindingType* type = typeFor(types_, "gate", marks);
        return type ? out_.findings.find(type->name, marks) : std::nullopt;
    }
    std::set<std::size_t> findingsOf(const std::vector<HistoryTest>& tests) const
    {
        std::set<std::size_t> out;
        for (const HistoryTest& test : tests) if (const auto finding = findingOf(test)) out.insert(*finding);
        return out;
    }

    // ---- The adapters --------------------------------------------------------------------------------------------------------------------------------------

    void card(const HistoryEvent& event)
    {
        Card now{event.id, event.files, {}};
        for (const std::string& line : event.lines) now.lines.push_back(plainWords(line));
        cards_[event.node] = std::move(now);
        changedCards_.insert(event.node);
        amended(event.node, event.key);
    }

    /// A round begins: the cards were written again for what the round before asked.
    void reviewed(const HistoryEvent& event)
    {
        answerPlanRevisions(event.key);
        lastRound_ = std::exchange(thisRound_, {});
        round_ = event.pass;
        changedCards_.clear();
    }
    void answerPlanRevisions(const std::string& plan)
    {
        for (const auto& [node, findings] : std::exchange(planWork_, {})) {
            const Actor holder{"contract-owner", node};
            handOff(findings, holder, kPlanRevised, std::format("r{}", round_));
            const bool changed = changedCards_.contains(node);
            answered(holder, [&](std::size_t) {
                if (!changed) return entry(FindingEvent::giveBack, holder, "the card was left as it was");
                return entry(FindingEvent::check, holder, "the card was written again", {plan});
            });
        }
    }

    void said(const HistoryEvent& event)
    {
        if (std::ranges::none_of(types_, [&](const auto& type) { return std::ranges::contains(type.second.raisedBy, event.by); })) { ++out_.untyped; return; }
        const bool plan = event.by == "plan-reviewer";
        // By the id the reviewer was shown; a run from before findings had one says it in its words, if at all.
        const auto shownAs = planIds_.find(event.id);
        std::vector<Mark> marks = !plan ? std::vector<Mark>{} : event.id.empty() ? priorIn(event.text)
                                : shownAs != planIds_.end() ? std::vector<Mark>{markOf(out_.findings.all()[shownAs->second].id)} : std::vector<Mark>{};
        if (!plan) for (Mark& mark : shownIn(event.text)) marks.push_back(std::move(mark));
        const std::vector<HistoryTest> tests = testsMeant(event);
        for (const HistoryTest& test : tests) for (Mark& mark : marksOf(test)) marks.push_back(std::move(mark));
        if (event.trace.starts_with('a')) marks.push_back({MarkKind::statement, event.node + " " + event.trace + " " + event.name});
        for (Mark& mark : spansIn(event.text)) marks.push_back(std::move(mark));
        marks.push_back({MarkKind::fingerprint, fingerprintOf(event.text, event.anchor)});

        const FindingType* type = typeFor(types_, event.by, marks);
        if (!type) { ++out_.untyped; return; }
        FindingEntry given = entry(FindingEvent::raise, {event.by, event.node}, event.text, {event.key});
        given.disposition = event.severity == "decline" ? Disposition::declined
                          : event.severity == "minor" || event.severity == "register" || event.name == "better-idea" ? Disposition::registered : Disposition::now;
        const bool overruled = event.severity == "overruled";   // the harness had refused the revision it asks for
        const bool acted = given.disposition == Disposition::now && !overruled;
        given.grounds = groundsOf(marks, event.node);
        given.marks = std::move(marks);
        ReplayedStatement statement{.by = event.by, .where = plan ? std::format("r{}", event.pass) : whereOf(event), .text = event.text};
        const std::string key = given.key;
        statement.finding = raise(*type, std::move(given));
        if (const FindingRecord& record = out_.findings.all()[statement.finding]; record.first().key == key) statement.possibly = record.possibly;
        if (plan && !event.id.empty()) planIds_.emplace(event.id, statement.finding);
        if (overruled) {
            FindingEntry fixed = entry(FindingEvent::withdraw, {"harness", ""}, "the harness refused the revision it asks for", {event.key});
            fixed.closing = kFixedByHarness;
            tell(statement.finding, std::move(fixed));
        }
        for (const std::string& owner : event.owners) ++owners_[statement.finding][owner];
        statement.repeat = std::ranges::contains(out_.statements, statement.finding, &ReplayedStatement::finding);
        if (plan) {
            thisRound_.push_back(statement.finding);
            if (acted) planWork_[event.node].insert(statement.finding);
        }
        out_.statements.push_back(std::move(statement));
        actedOn_.push_back(acted);
    }

    /// What the plan reviewer answers of a finding it was shown. `open`, or one that another part of the same review says is there, is among the round's
    /// findings already. A withdrawal nobody's return led to is its reading of the plan too: it no longer holds the finding.
    void prior(const HistoryEvent& event)
    {
        const auto known = planIds_.find(event.id);
        if (event.name == "open" || known == planIds_.end() || std::ranges::contains(thisRound_, known->second)) return;
        const std::size_t finding = known->second;
        const FindingRecord record = out_.findings.all()[finding];
        if (event.name == "withdrawn") {
            FindingEntry back = entry(FindingEvent::withdraw, record.first().by, event.text, {event.key});
            back.grounds = groundsNow(finding);
            if (!tell(finding, std::move(back))) return;
        }
        FindingEntry closed = entry(FindingEvent::close, {"plan-reviewer", ""}, event.text, {event.key});
        closed.closing = "raiser-resolved";
        closed.subject = toString(markOf(record.id));
        closed.grounds = groundsNow(finding);
        tell(finding, std::move(closed));
    }

    void gate(const HistoryEvent& event)
    {
        work_[event.node] = event.key;
        passOf_[event.node] = event.pass;
        const Actor author{"author", event.node};
        answered(author, [&](std::size_t) { return entry(FindingEvent::check, author, "the work was done again", {event.key}); });
        testsJudgedAgain(event.node);
        for (const HistoryTest& test : event.passed) passed(event, test);
        if (event.name == "pass") {
            lastPassed_[event.node] = event;
            const auto begun = out_.given.find(event.node);
            const bool inHand = begun != out_.given.end() && begun->second > 0 && begun->second <= event.pass;
            if (inHand) shown("asked-work-passed", event, "it passed with this in hand", [&](const FindingRecord& record) {
                return record.first().by.node == event.node ? subjectOf(record, MarkKind::direction, [](const std::string&) { return true; }) : std::nullopt;
            });
            shown("refusal-cleared", event, "the gate passed without the refusal", [&](const FindingRecord& record) {
                return record.first().by.node == event.node ? subjectOf(record, MarkKind::refusal, [](const std::string&) { return true; }) : std::nullopt;
            });
        }
        failing_[event.node] = event.tests;
        for (const HistoryTest& test : event.tests) {
            const std::string saw = test.expected.empty() && test.actual.empty() ? test.message : std::format("expected {}, got {}", test.expected, test.actual);
            FindingEntry given = entry(FindingEvent::raise, {"gate", event.node}, test.title.empty() ? std::format("{} fails: {}", test.file, saw) : std::format("\"{}\" fails: {}", test.title, saw), {event.key});
            given.marks = marksOf(test);
            given.grounds = groundsOf(given.marks, event.node, &test);
            if (const FindingType* type = typeFor(types_, "gate", given.marks)) raise(*type, std::move(given));
            testIds_[test.file + " " + test.title] = test.id;
            if (!std::ranges::contains(failedOnce_, marksOf(test), &Replayer::marksOf)) failedOnce_.push_back(test);
        }
    }

    /// A test that failed before passes now: evidence for its finding when it is the test that was raised, or the one a ruling put there. One its author wrote
    /// anew under the same name is told too, and refused: nobody has said that the first was wrong.
    void passed(const HistoryEvent& event, const HistoryTest& test)
    {
        const Mark now{MarkKind::testId, test.id}, title{MarkKind::test, test.file + " " + plainWords(test.title)};
        const Grounds observed{{"observed-values/" + test.file + " " + test.title, {sub0canvas::contentId("passed"), {}}}};
        const auto here = [&](const FindingRecord& record) { return nodeOf(record) == event.node; };
        shown("ruled-test-replaced", event, "it passed", [&](const FindingRecord& record) {
            return here(record) && record.ruledSubjects.contains(toString(now)) ? std::optional{toString(now)} : std::nullopt;
        }, observed);
        shown("test-passed", event, "it passed", [&](const FindingRecord& record) {
            const bool same = std::ranges::contains(record.marks, now) || std::ranges::contains(record.marks, title);
            return here(record) && same && !record.ruledSubjects.contains(toString(now)) ? std::optional{toString(now)} : std::nullopt;
        }, observed);
    }

    /// A review found a statement met. That the work lacks evidence is met by a test, not by the reviewer's reading.
    void met(const HistoryEvent& event)
    {
        shown("statement-met", event, "a later review found it met", [&](const FindingRecord& record) {
            return subjectOf(record, MarkKind::statement, [&](const std::string& statement) {
                return statement.starts_with(event.node + " " + event.id + " ") && (event.name == "test" || !statement.ends_with(" evidence"));
            });
        });
    }

    void ruled(const HistoryEvent& event)
    {
        const Actor judge{"referee", ""};
        const std::vector<HistoryTest>& tests = event.tests.empty() ? failing_[event.node] : event.tests;
        handOff(findingsOf(tests), judge, kJudged, whereOf(event));
        answered(judge, [&](std::size_t) {
            if (event.name.empty()) return entry(FindingEvent::giveBack, judge, "it ruled on none of them");
            if (event.name == kUndecided) return entry(FindingEvent::giveBack, judge, "it showed no line of the draft at fault: " + event.text, {event.key});
            FindingEntry given = entry(event.name == "product" ? FindingEvent::check : FindingEvent::rule, judge, event.name + ": " + event.text, {event.key});
            if (event.name == "product") return given;
            given.amends = event.name == "test" ? std::vector<std::string>{"test"} : std::vector<std::string>{"test", "card"};
            if (!event.id.empty()) given.marks = {{MarkKind::testId, event.id}};
            return given;
        });
    }

    /// The contract's owner answers for `node`'s card.
    void contractAnswer(const std::string& node, bool changed, const std::string& text, const std::string& key, const std::vector<std::string>& owners)
    {
        const Actor holder{"contract-owner", node};
        answered(holder, [&](std::size_t finding) {
            if (changed) {
                FindingEntry given = entry(FindingEvent::rule, holder, text, {key});
                given.amends = {"card"};
                return given;
            }
            FindingEntry given = entry(FindingEvent::giveBack, holder, text, {key});
            for (const std::string& owner : owners) {
                ++owners_[finding][owner];
                if (owner != node && !given.to && !isTester(owner)) given.to = Actor{"contract-owner", owner};
            }
            if (!given.to) given.to = contractOwner(finding, node);
            return given;
        });
    }
    void contract(const HistoryEvent& event) { contractAnswer(event.node, event.name == "revised", event.text, event.key, event.owners); }

    void guided(const HistoryEvent& event)
    {
        guidance_[event.node] = event.text;
        direct(event.node, "harness", std::string{kEnhancementRequest}, event.text, "enhancement");
    }

    /// The tests were set aside: skipped, and known gaps. The owner has them, and nobody in the run is asked again.
    void aside(const HistoryEvent& event)
    {
        for (const HistoryTest& test : event.tests) {
            const auto finding = findingOf(test);
            if (!finding) continue;
            FindingEntry given = handedTo(*finding, {"owner", ""}, std::format("{}: {}", kSetAside.name, test.message));
            given.evidence = {event.key};
            const auto refusal = tell(*finding, std::move(given));
            out_.handOffs.push_back({.finding = *finding, .to = {"owner", ""}, .how = std::string{kSetAside.name}, .where = whereOf(event), .refusal = refusal, .instead = {}});
            out_.tests[event.node].aside.insert(test.id);
        }
    }

    /// The nodes begin again: what was found in what they had made is of no work the run goes on with. What the kit says may have been put right meanwhile, which is
    /// ground for asking anew.
    void restarted(const HistoryEvent& event)
    {
        for (std::size_t finding = 0; finding < out_.findings.all().size(); ++finding) {
            const FindingRecord& record = out_.findings.all()[finding];
            if (!isOpen(record) || !std::ranges::contains(event.to, nodeOf(record))) continue;
            FindingEntry gone = entry(FindingEvent::withdraw, {"harness", ""}, "the node begins again from nothing", {event.key});
            gone.closing = kNotTaken;
            tell(finding, std::move(gone));
        }
        for (const std::string& node : event.to) {
            restarts_[node] = event.key;
            ++out_.restartEpochs[node];
            const std::string prefix = node + " ";
            std::erase_if(refusalKit_, [&](const auto& kv) { return kv.first.starts_with(prefix); });
            failing_.erase(node);
            out_.tests.erase(node);
            out_.refusals.erase(node);
        }
    }

    /// A static gate rule put on trial for a node: raised by `gate`, handed off to `owner` by `harness`, answered by `owner` (`uphold` / `retry` / `stop`).
    void refusal(const HistoryEvent& event)
    {
        if (event.node.empty() || event.name.empty()) return;
        const auto epochIt = out_.restartEpochs.find(event.node);
        const int epoch = epochIt == out_.restartEpochs.end() ? 0 : epochIt->second;
        const std::string epochTag = std::format("refusal:epoch={}", epoch);
        const Mark mark{MarkKind::refusal, epoch > 0 ? std::format("{} e{} {}", event.node, epoch, event.name) : (event.node + " " + event.name)};
        const FindingType* type = typeFor(types_, "gate", std::span<const Mark>{&mark, 1});
        if (!type) return;
        const auto refusalGrounds = [&](const std::string& workKey) {
            Grounds out;
            const auto kitIt = refusalKit_.find(mark.value);
            const auto restartIt = restarts_.find(event.node);
            out["kit-facts"] = {kitIt != refusalKit_.end() ? kitIt->second : restartIt != restarts_.end() ? restartIt->second : std::string{"as the run began"}, {}};
            out["work/" + event.node] = {workKey, {}};
            return out;
        };
        if (event.by == "gate") {
            work_[event.node] = event.key;
            FindingEntry given = entry(FindingEvent::raise, {"gate", event.node},
                                       event.text.empty() ? std::format("rule {} put on trial at pass {}", event.name, event.pass) : event.text, {event.key, epochTag});
            given.marks = {mark};
            given.grounds = refusalGrounds(event.key);
            (void)raise(*type, std::move(given));
            return;
        }
        auto finding = out_.findings.find(type->name, std::span<const Mark>{&mark, 1});
        if (!finding) {
            FindingEntry seed = entry(FindingEvent::raise, {"gate", event.node}, std::format("rule {} put on trial at pass {}", event.name, event.pass), {event.key, epochTag});
            seed.marks = {mark};
            seed.grounds = refusalGrounds(work_.contains(event.node) ? work_[event.node] : event.key);
            finding = raise(*type, std::move(seed));
        }
        const std::string workKey = work_.contains(event.node) ? work_[event.node] : event.key;
        if (event.by == "harness") {
            FindingEntry given = entry(FindingEvent::handOff, {"harness", ""}, std::format("rule-trial/{}/p{}", event.name, event.pass),
                                       {event.key, "refusal:req=" + event.id, "refusal:rule=" + event.name, std::format("refusal:pass={}", event.pass), epochTag});
            given.to = Actor{"owner", ""};
            given.blocking = true;
            given.grounds = refusalGrounds(workKey);
            if (!tell(*finding, std::move(given))) {
                auto& st = out_.refusals[event.node];
                ++st.asked[{event.name, event.pass}];
                st.open.insert({event.name, event.pass});
            }
            return;
        }
        if (event.by == "owner") {
            const std::string& res = event.anchor;
            if (res != "uphold" && res != "retry" && res != "stop") return;
            const FindingEvent ev = res == "uphold" ? FindingEvent::rule : res == "retry" ? FindingEvent::check : FindingEvent::giveBack;
            FindingEntry given = entry(ev, {"owner", ""}, event.text.empty() ? res : event.text,
                                       {event.key, "refusal:req=" + event.id, "refusal:rule=" + event.name, std::format("refusal:pass={}", event.pass), "refusal:res=" + res, epochTag});
            given.grounds = refusalGrounds(workKey);
            if (!tell(*finding, std::move(given))) {
                auto& st = out_.refusals[event.node];
                st.open.erase({event.name, event.pass});
                st.resolution[{event.name, event.pass}] = res;
                if (res == "uphold") st.upheld.insert(event.name);
                else if (res == "retry") refusalKit_[mark.value] = event.key;
            }
        }
    }

    /// A worker ended without a draft for the gate: whatever it was asked, that is its answer.
    void stopped(const HistoryEvent& event)
    {
        const Actor author{isTester(event.node) ? "tests-author" : "author", event.node};
        answered(author, [&](std::size_t) { return entry(FindingEvent::giveBack, author, std::format("its pass {} came to nothing: {}", event.pass, event.text), {event.key}); });
    }

    void began(const HistoryEvent& event)
    {
        if (const auto told = out_.given.find(event.node); told != out_.given.end() && told->second == 0) told->second = event.pass;
    }

    /// The gate of `node` judges the tests written for it again: whoever they were sent to has handed them over since.
    void testsJudgedAgain(const std::string& node)
    {
        std::vector<HistoryEvent> back;
        for (const Asked& asked : asked_) {
            const auto passed = lastPassed_.find(asked.to.node);
            if (asked.to.role == "tests-author" && passed != lastPassed_.end() && std::ranges::any_of(asked.findings, [&](std::size_t f) { return nodeOf(out_.findings.all()[f]) == node; })
                && std::ranges::none_of(back, [&](const HistoryEvent& e) { return e.node == asked.to.node; })) back.push_back(passed->second);
        }
        for (const HistoryEvent& event : back) testsHandedBack(event);
    }

    void requested(const HistoryEvent& event)
    {
        // A question is a hand-off to the planner of the asker's card; a proposal only says that a concern was raised.
        requests_[event.id] = raisedAt(event, isTester(event.node) ? "tests-author" : "author");
        if (event.name == "question") handOff(requests_[event.id], {"contract-owner", event.node}, kQuestion, whereOf(event));
    }
    bool isTester(const std::string& node) const
    {
        const auto card = cards_.find(node);
        return card != cards_.end() && !card->second.files.empty() && std::ranges::all_of(card->second.files, isTestPath);
    }

    void replied(const HistoryEvent& event)
    {
        ++out_.answered;
        struct Asker { std::string_view by, role, name; };
        static constexpr Asker kAskers[] = {{"overseer", "harness", "Guidance from the overseer"}, {"planner", "harness", "The planner's answer to a request"}};
        const auto asker = std::ranges::find(kAskers, event.by, &Asker::by);
        const std::string_view owner = event.name == "requirement" || event.name == "clarification" ? "A requirement from the owner" : "Guidance from the owner";
        for (const std::string& node : event.to) direct(node, asker == std::end(kAskers) ? "owner" : std::string{asker->role}, std::string{asker == std::end(kAskers) ? owner : asker->name}, event.text, whereOf(event));
        if (event.by == "planner") return contractAnswer(event.node, !event.text.starts_with("declined"), event.text, event.key, event.owners);
        if (event.by != "harness") return;
        ++out_.silenced;
        for (const std::size_t finding : requests_[event.id]) tell(finding, entry(FindingEvent::close, {"harness", ""}, event.text));
    }

    void decided(const HistoryEvent& event)
    {
        const Actor author{isTester(event.node) ? "tests-author" : "author", event.node};
        const std::string where = whereOf(event);
        if (event.name == "accept" && author.role == "tests-author") testsHandedBack(event);
        if (event.name == "restored") answered(author, [&](std::size_t) { return entry(FindingEvent::giveBack, author, "no change to it could be made to work: what had passed stands", {event.key}); });
        if (event.name == "retry" || event.name == "strategy") handOff(findingsOf(failing_[event.node]), author, kTriedAgain, where);
        else if (event.name == "revise") handOff(raisedAt(event, "reviewer"), author, kTaken, where);
        else if (event.name == "rearchitect") handOff(findingsOf(failing_[event.node]), {"contract-owner", event.node}, kCardRewritten, where);
        else if (event.name == "reviseTests") disputedBy_ = event;
        else if (event.name == "disputed") {
            if (const auto guidance = guidance_.find(event.node); guidance != guidance_.end()) return enhancement(event, author, guidance->second);
            if (!event.from.empty() && author.role == "author") {   // the parts work alone and not together
                const std::vector<HistoryTest> theirs = failing_[event.from];
                return sendBack(findingsOf(theirs), author, kIntegrationFailed, event.from, passOf_[event.from], event.note, std::format("{}/p{}", event.from, passOf_[event.from]), theirs);
            }
            // Sent back by whoever decided it, or by the gate itself, which decides nothing of its own pass first.
            HistoryEvent asker = disputedBy_ ? *disputedBy_ : event;
            if (!event.from.empty()) { asker.node = event.from; asker.pass = passOf_[event.from]; }
            std::vector<HistoryTest> theirs;
            for (const auto& [node, tests] : failing_) if ((!disputedBy_ && event.from.empty()) || node == asker.node) theirs.insert(theirs.end(), tests.begin(), tests.end());
            disputedBy_.reset();
            std::erase_if(theirs, [&](const HistoryTest& test) { return writerOf(test.file) != event.node; });
            const std::set<std::size_t> findings = findingsOf(theirs);
            const std::string from = findings.empty() ? asker.node : nodeOf(out_.findings.all()[*findings.begin()]);
            sendBack(findings, {"tests-author", event.node}, kTestsSentBack, from, asker.pass, event.note, whereOf(asker), std::move(theirs));
            failing_.erase(event.node);
        }
    }

    /// A round of the enhancement stage hands a node what it takes up: from then on it is to be acted on.
    void enhancement(const HistoryEvent& event, const Actor& author, const std::string& guidance)
    {
        const std::string text = plainWords(guidance);
        std::set<std::size_t> taken;
        for (const ReplayedStatement& statement : out_.statements)
            if (text.contains(plainWords(statement.text))) taken.insert(statement.finding);
        HistoryEvent bullet = event;
        bullet.by = "enhancer";
        for (const std::string& line : text::linesOf(guidance)) {   // what no typed statement said: a critique of the page, known by the values it quotes
            bullet.text = line;
            for (const HistoryTest& test : testsMeant(bullet)) if (const auto finding = findingOf(test)) taken.insert(*finding);
        }
        for (const std::size_t finding : taken) {
            FindingEntry given = entry(FindingEvent::raise, {"enhancer", event.node}, "an enhancement round takes it up");
            given.grounds = groundsNow(finding);
            tell(finding, std::move(given));
        }
        handOff(taken, author, kEnhancement, whereOf(event));
        guidance_.erase(event.node);
    }

    /// The tests were written again: what their author says of a finding is its answer, and a return when it says that the card asks for them.
    void testsHandedBack(const HistoryEvent& event)
    {
        const Actor holder{"tests-author", event.node};
        const std::string where = whereOf(event);
        answered(holder, [&](std::size_t finding) {
            for (std::size_t i = 0; i < out_.statements.size(); ++i) {
                const ReplayedStatement& said = out_.statements[i];
                if (said.finding != finding || said.by != "tests-author" || said.where != where) continue;
                FindingEntry given = entry(FindingEvent::giveBack, holder, said.text, {event.key});
                given.to = contractOwner(finding);
                return given;
            }
            return entry(FindingEvent::check, holder, "the tests were written again", {event.key});
        });
    }

    FindingReplay out_;
    const FindingTypes& types_;
    std::uint64_t entries_ = 0;
    std::map<std::size_t, std::map<std::string, int>> owners_;   ///< how often those who spoke of a finding pointed to a node
    std::map<std::string, Card> cards_;
    std::map<std::string, std::vector<HistoryTest>> failing_;   ///< what the last gate of each node failed on
    std::vector<HistoryTest> failedOnce_;             ///< every test that has failed so far
    std::map<std::string, std::string> testIds_;      ///< a test, by file and title, and what it did when it last failed
    std::map<std::string, std::string> work_;
    std::vector<Asked> asked_;
    std::vector<bool> actedOn_;                       ///< beside `out_.statements`: it asked for work
    std::map<std::string, std::set<std::size_t>> requests_, planWork_;
    std::vector<std::size_t> lastRound_, thisRound_;
    std::map<std::string, std::size_t> planIds_;      ///< the plan review's own ids (`F3`), and the finding each names
    std::set<std::string> changedCards_, askedFor_;
    std::set<std::string> askedUnseen_;               ///< the nodes whose tests were sent back though no gate had judged them
    std::map<std::string, std::string> guidance_;
    std::optional<HistoryEvent> disputedBy_;
    int round_ = 0;
    const FindingTelling& telling_;
    std::string step_;                                ///< the event that is told: its record
    std::map<std::string, int> causes_;
    std::map<std::string, HistoryEvent> lastPassed_;  ///< the last gate each node passed, since it was last asked about tests of others
    std::map<std::string, int> passOf_;               ///< the pass of each node that was judged last
    std::map<std::string, std::string> restarts_;     ///< the last time each node began again
    std::map<std::string, std::string> refusalKit_;   ///< last owner `retry` repair key per `<node> <rule>`
};

void Replayer::tellEvent(const HistoryEvent& event)
{
    static constexpr Adapter kAdapters[] = {
        {"card", &Replayer::card},           {"reviewed", &Replayer::reviewed},   {"said", &Replayer::said},       {"gate", &Replayer::gate},
        {"ruled", &Replayer::ruled},         {"contract", &Replayer::contract},   {"guided", &Replayer::guided},   {"requested", &Replayer::requested},
        {"replied", &Replayer::replied},     {"decided", &Replayer::decided},     {"met", &Replayer::met},
        {"prior", &Replayer::prior},         {"began", &Replayer::began},
        {"stopped", &Replayer::stopped},     {"aside", &Replayer::aside},         {"restarted", &Replayer::restarted},
        {"refusal", &Replayer::refusal},
    };
    const auto adapter = std::ranges::find(kAdapters, event.kind, &Adapter::kind);
    if (adapter != std::end(kAdapters)) (this->*adapter->tell)(event);
}

/// The first line of `text`.
std::string firstLine(const std::string& text) { return text.substr(0, text.find('\n')); }

}  // namespace

int FindingReplay::matters() const
{
    std::set<std::size_t> out;
    for (const ReplayedStatement& statement : statements) out.insert(statement.finding);
    return static_cast<int>(out.size());
}

FindingReplay replayFindings(const std::vector<HistoryEvent>& history, const FindingTypes& types, const FindingTelling& telling) { return Replayer{types, telling}.run(history); }

bool ReplayedHandOff::delegated() const { return std::ranges::any_of(kHow, [&](const How& known) { return known.name == how && known.delegated; }); }

std::string toText(const FindingReplay& replay)
{
    const std::vector<FindingRecord>& all = replay.findings.all();
    std::set<std::size_t> spoken;
    for (const ReplayedStatement& statement : replay.statements) spoken.insert(statement.finding);
    int delegated = 0, cameBack = 0, again = 0, own = 0, refusedOwn = 0;
    const auto waits = std::ranges::count_if(all, [](const FindingRecord& r) { return r.state == sub0canvas::ItemState::open && r.disposition == Disposition::now; });
    for (const ReplayedHandOff& h : replay.handOffs) {
        if (!h.delegated()) { ++own; refusedOwn += h.refusal && h.refusal->invariant != 0; continue; }
        ++delegated;
        cameBack += h.returned;
        again += h.returned && h.again;
    }
    std::string out = std::format("{} statements by models: {} matters, {} repeats", replay.statements.size(), replay.matters(), replay.repeats());
    if (replay.untyped > 0) out += std::format("; {} more of kinds no type covers yet", replay.untyped);
    std::size_t gates = 0;
    for (std::size_t i = 0; i < all.size(); ++i) gates += !spoken.contains(i) && all[i].first().by.role == "gate";
    out += std::format("\n{} more matters only a gate raised", gates);
    out += std::format("\n{} hand-offs: {} came back, {} of them from a holder that had it before", delegated, cameBack, again);
    out += std::format("\n{} turns within a loop (work tried again, findings taken, cards revised): {} with nothing changed since the last answer", own, refusedOwn);
    out += std::format("\n{} requests answered: {} closed by the harness with no evidence", replay.answered, replay.silenced);
    out += std::format("\n{} matters that ask for work are open at the end, {} of them with nobody left to ask", waits, replay.gaps.size());
    std::map<std::string, int> closed;
    for (const FindingRecord& record : all) if (record.state == sub0canvas::ItemState::verified) ++closed[record.type];
    std::string kinds;
    for (const auto& [type, times] : closed) kinds += std::format("{}{} {}", kinds.empty() ? ": " : ", ", type, times);
    out += std::format("\n{} were closed on evidence{}; {} are ruled on and wait for it\n", std::ranges::count(all, sub0canvas::ItemState::verified, &FindingRecord::state), kinds,
                       std::ranges::count(all, sub0canvas::ItemState::done, &FindingRecord::state));

    out += "\nThe first hand-off each invariant refuses, by finding:\n";
    std::set<std::pair<std::size_t, int>> told;
    for (const ReplayedHandOff& h : replay.handOffs) {
        if (!h.refusal || h.refusal->invariant == 0 || !told.emplace(h.finding, h.refusal->invariant).second) continue;
        out += std::format("  {} invariant {}, {}: {} to {} refused: {}; next: {}\n", all[h.finding].id, h.refusal->invariant, h.where, h.how, toString(h.to), h.refusal->why,
                           h.instead ? toString(*h.instead) : "nobody, it is a gap");
    }
    if (told.empty()) out += "  none\n";

    out += "\nMatters raised again or handed on:\n";
    for (std::size_t i = 0; i < all.size(); ++i) {
        const FindingRecord& record = all[i];
        const auto models = std::ranges::count(replay.statements, i, &ReplayedStatement::finding);
        const bool handed = std::ranges::any_of(replay.handOffs, [&](const ReplayedHandOff& h) { return h.finding == i && h.delegated(); });
        if (models < 2 && !handed) continue;
        const bool gap = std::ranges::contains(replay.gaps, i);
        out += std::format("  {} {} [{}{}] {}\n", record.id, record.type, sub0canvas::stateName(record.state), gap ? ", gap" : "", firstLine(record.first().text));
        for (std::size_t n = 0; n < replay.statements.size(); ++n)
            if (replay.statements[n].finding == i) out += std::format("    said s{} {} {}\n", n + 1, replay.statements[n].where, replay.statements[n].by);
        for (const ReplayedHandOff& h : replay.handOffs)
            if (h.finding == i && h.delegated())
                out += std::format("    asked {} {} ({}){}{}\n", h.where, toString(h.to), h.how, h.returned ? ", came back" : "", h.refusal ? std::format("; refused: {}", h.refusal->why) : "");
    }
    out += "\nPossibly the same (alike in words, not joined):\n";
    bool any = false;
    for (const ReplayedStatement& statement : replay.statements)
        if (!statement.possibly.empty()) { any = true; out += std::format("  {} ({}): possibly {}\n", all[statement.finding].id, statement.where, statement.possibly); }
    if (!any) out += "  none\n";
    return out;
}

}  // namespace sub0squad
