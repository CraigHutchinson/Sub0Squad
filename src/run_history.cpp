#include "sub0squad/run_history.hpp"

#include "file_util.hpp"
#include "json_util.hpp"
#include "text_util.hpp"
#include "sub0canvas/content_id.hpp"
#include "sub0squad/machine_paths.hpp"
#include "sub0squad/design.hpp"
#include "sub0squad/enhance.hpp"
#include "sub0squad/journal.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/referee.hpp"
#include "sub0squad/review.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/run_folder.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0squad/stance.hpp"
#include "sub0squad/verdict.hpp"
#include "sub0squad/workflow.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <deque>
#include <format>
#include <map>
#include <optional>
#include <set>

namespace sub0squad {

namespace fs = std::filesystem;

namespace {

constexpr std::string_view kFormat = R"({"schema":"run-history-1"})";

// ---- The format: one table of the fields for writing and reading ------------------------------------------------------------------------------------------

template <class T> struct TextField { std::string_view name; std::string T::*at; };
template <class T> struct NumberField { std::string_view name; int T::*at; };

constexpr TextField<HistoryTest> kTestTexts[] = {{"file", &HistoryTest::file}, {"title", &HistoryTest::title}, {"id", &HistoryTest::id},
                                                 {"expected", &HistoryTest::expected}, {"actual", &HistoryTest::actual}, {"message", &HistoryTest::message}};
constexpr NumberField<HistoryTest> kTestNumbers[] = {{"number", &HistoryTest::number}, {"from", &HistoryTest::from}, {"to", &HistoryTest::to}};
constexpr TextField<HistoryEvent> kTexts[] = {{"kind", &HistoryEvent::kind}, {"node", &HistoryEvent::node}, {"name", &HistoryEvent::name}, {"by", &HistoryEvent::by},
                                              {"id", &HistoryEvent::id}, {"key", &HistoryEvent::key}, {"anchor", &HistoryEvent::anchor}, {"trace", &HistoryEvent::trace},
                                              {"severity", &HistoryEvent::severity}, {"text", &HistoryEvent::text}};
constexpr NumberField<HistoryEvent> kNumbers[] = {{"pass", &HistoryEvent::pass}};
struct ListField { std::string_view name; std::vector<std::string> HistoryEvent::*at; };
constexpr ListField kLists[] = {{"files", &HistoryEvent::files}, {"lines", &HistoryEvent::lines}, {"owners", &HistoryEvent::owners}};
struct TestsField { std::string_view name; std::vector<HistoryTest> HistoryEvent::*at; };
constexpr TestsField kTests[] = {{"tests", &HistoryEvent::tests}, {"passed", &HistoryEvent::passed}};

template <class T, std::size_t N, std::size_t M>
void writeFlat(json::Writer& w, const T& from, const TextField<T> (&texts)[N], const NumberField<T> (&numbers)[M])
{
    for (const auto& f : texts) if (!(from.*f.at).empty()) w.kv(f.name, from.*f.at);
    for (const auto& f : numbers) if (from.*f.at != 0) w.kv(f.name, from.*f.at);
}

/// Whether `key` is one of the fields, which is then read.
template <class T, class V, std::size_t N, std::size_t M>
bool readFlat(std::string_view key, V&& value, T& into, const TextField<T> (&texts)[N], const NumberField<T> (&numbers)[M])
{
    for (const auto& f : texts) if (f.name == key) { into.*f.at = json::toString(value); return true; }
    for (const auto& f : numbers) if (f.name == key) { into.*f.at = static_cast<int>(value.get_int64().value()); return true; }
    return false;
}

std::expected<HistoryEvent, std::string> eventFromJson(std::string_view line)
{
    HistoryEvent event;
    std::string unknown;
    try {
        json::withObject(line, [&](simdjson::ondemand::object& obj) {
            for (auto field : obj) {
                const std::string key{json::keyOf(field)};
                auto value = field.value();
                if (readFlat(key, value, event, kTexts, kNumbers)) continue;
                const auto list = std::ranges::find(kLists, key, &ListField::name);
                const auto tests = std::ranges::find(kTests, key, &TestsField::name);
                if (list != std::end(kLists)) {
                    for (auto entry : value.get_array()) (event.*list->at).push_back(json::toString(entry.value()));
                } else if (tests != std::end(kTests)) {
                    for (auto entry : value.get_array()) {
                        HistoryTest& test = (event.*tests->at).emplace_back();
                        simdjson::ondemand::object given = entry.get_object().value();
                        for (auto part : given) {
                            const std::string name{json::keyOf(part)};
                            if (!readFlat(name, part.value(), test, kTestTexts, kTestNumbers)) { unknown = name; return; }
                        }
                    }
                } else { unknown = key; return; }
            }
        });
    } catch (const simdjson::simdjson_error& e) { return std::unexpected(std::string{e.what()}); }
    if (!unknown.empty()) return std::unexpected("an event has no field '" + unknown + "'");
    return event;
}

// ---- Reading a run ----------------------------------------------------------------------------------------------------------------------------------------

std::string isoTime(double seconds)
{
    const std::chrono::sys_seconds at{std::chrono::seconds{static_cast<long long>(std::floor(seconds))}};
    return std::format("{:%FT%T}Z", at);
}

std::vector<std::string> cardLines(const WorkItem& item)
{
    std::vector<std::string> out;
    const auto add = [&](const std::string& text) { for (std::string& line : text::linesOf(text)) if (!text::trimmed(line).empty()) out.push_back(std::move(line)); };
    add(item.goal);
    add(item.card.context);
    add(item.card.contract);
    for (const auto* list : {&item.card.acceptance, &item.card.notes, &item.card.examples})
        for (const std::string& text : *list) add(text);
    return out;
}

/// `FAIL 19 - title..` of a gate's text: the number its report gives the test.
int numberOf(const std::string& gateText, const std::string& title)
{
    for (const std::string& line : text::linesOf(gateText)) {
        if (!line.starts_with("FAIL ")) continue;
        const auto dash = line.find(" - ");
        if (dash != std::string::npos && std::string_view{line}.substr(dash + 3).starts_with(title)) return std::atoi(line.c_str() + 5);
    }
    return 0;
}

/// What a wait of the page helper that ran out was for, and what the page held instead, as its message says them (`not true within .. === 'x' | .. #id holds "y"`):
/// the same two values an assertion on that text would have given.
void readWait(HistoryTest& test)
{
    if (!test.expected.empty() || !test.actual.empty() || !test.message.starts_with("not true within ")) return;
    const std::string_view message = test.message;
    const auto quotedAfter = [&](std::string_view lead, char quote) -> std::string_view {
        const auto at = message.find(lead);
        if (at == std::string_view::npos || message.find(lead, at + 1) != std::string_view::npos) return {};   // several: which one failed is not said
        const std::string_view rest = message.substr(at + lead.size());
        return rest.substr(0, rest.find(quote));
    };
    const std::string_view expected = quotedAfter("=== '", '\''), actual = quotedAfter(" holds \"", '"');
    if (expected.empty() || actual.empty()) return;
    test.expected = expected;
    test.actual = actual;
}

class Reader
{
public:
    Reader(fs::path sandbox, const WorkflowRecord& workflow) : sandbox_(std::move(sandbox)), workflow_(workflow), record_(RunArtefacts::load(sandbox_)) {}

    std::expected<std::vector<HistoryEvent>, std::string> read(const std::vector<JournalRecord>& journal)
    {
        if (auto texts = readTexts(); !texts) return std::unexpected(texts.error());
        planReview();
        for (const JournalRecord& rec : journal) step(rec);
        for (const std::string& line : text::linesOf(files::slurp(sandbox_ / "visual-findings.txt")))
            if (!text::trimmed(line).empty()) add({.kind = "said", .by = "visual-reviewer", .text = text::trimmed(line)});
        trim();
        return std::move(events_);
    }

private:
    /// A card, or a design text, from the time it was recorded.
    struct TextRevision { std::string time, key; HistoryEvent event; };

    HistoryEvent& add(HistoryEvent event) { event.text = withoutMachinePaths(std::move(event.text), sandbox_); return events_.emplace_back(std::move(event)); }

    std::string timeOf(const std::string& key) const
    {
        const auto* item = record_.store().state().find(key);
        return item ? item->created.time : std::string{};
    }

    std::expected<void, std::string> readTexts()
    {
        std::vector<TextRevision> all;
        std::map<std::string, std::string> stood;
        const auto put = [&](const std::string& key, const std::string& node, std::vector<std::string> files, std::vector<std::string> lines) {
            std::string joined;
            for (const std::string& line : lines) joined += line + "\n";
            std::string id = sub0canvas::contentId(joined);
            if (std::exchange(stood[node], id) == id) return;
            all.push_back({timeOf(key), key, {.kind = "card", .node = node, .id = id, .key = key, .files = std::move(files), .lines = std::move(lines)}});
        };
        for (const ArtefactRevision& held : record_.history(artefact::plan, {})) {
            const auto plan = Plan::read(held.text);
            if (!plan) return std::unexpected(held.key + " cannot be read: " + plan.error());
            for (const WorkItem& item : plan->items) {
                put(held.key, item.id, item.files, cardLines(item));
                if (workOf(item) == Work::tests) testers_.insert(item.id);
            }
            latest_ = *plan;
        }
        for (const auto& [kind, name] : {std::pair{artefact::designBrief, "brief"}, std::pair{artefact::design, "design"}})
            for (const ArtefactRevision& held : record_.history(kind, {})) {
                std::vector<std::string> lines = text::linesOf(held.text);
                std::erase_if(lines, [](const std::string& line) { return text::trimmed(line).empty(); });
                put(held.key, name, {}, std::move(lines));
            }
        std::ranges::stable_sort(all, {}, &TextRevision::time);
        texts_.assign(std::make_move_iterator(all.begin()), std::make_move_iterator(all.end()));
        for (const ArtefactRevision& held : record_.history(artefact::enhancement, {}))
            if (Enhancement round = Enhancement::fromJson(held.text); !round.pending.empty()) guidance_.push_back({held.key, std::move(round.pending)});
        return {};
    }

    /// The texts recorded up to `time`.
    void textsUntil(const std::string& time)
    {
        for (; !texts_.empty() && texts_.front().time <= time; texts_.pop_front()) add(std::move(texts_.front().event));
    }

    void planReview()
    {
        const std::string text = record_.text(artefact::planReview, {});
        if (text.empty()) return;
        const std::string key = latestKey(sandbox_, artefact::planReview);
        try {
            json::withObject(text, [&](simdjson::ondemand::object& obj) {
                for (auto field : obj) {
                    if (json::keyOf(field) != "rounds") continue;
                    for (auto entry : field.value().get_array()) round(entry.get_object().value(), key);
                }
            });
        } catch (const simdjson::simdjson_error&) {}   // a round cut off by the end of the run: what was read before it stands
    }

    void round(simdjson::ondemand::object given, const std::string& key)
    {
        int number = 0;
        std::string plan;
        std::vector<HistoryEvent> said, answers;
        for (auto field : given) {
            const std::string name{json::keyOf(field)};
            if (name == "round") number = static_cast<int>(field.value().get_int64().value());
            else if (name == "planKey") plan = json::toString(field.value());
            else if (name == "answers")
                for (auto entry : field.value().get_array()) {
                    HistoryEvent& event = answers.emplace_back(HistoryEvent{.kind = "prior", .by = "plan-reviewer", .key = key});
                    for (auto part : entry.get_object()) {
                        const std::string what{json::keyOf(part)};
                        if (what == "id") event.id = json::toString(part.value());
                        else if (what == "state") event.name = json::toString(part.value());
                        else if (what == "why") event.text = json::toString(part.value());
                    }
                }
            else if (name == "findings")
                for (auto entry : field.value().get_array()) {
                    HistoryEvent& event = said.emplace_back(HistoryEvent{.kind = "said", .by = "plan-reviewer", .key = key});
                    for (auto part : entry.get_object()) {
                        const std::string what{json::keyOf(part)};
                        if (what == "id") event.id = json::toString(part.value());
                        else if (what == "item") event.node = json::toString(part.value());
                        else if (what == "category") event.name = json::toString(part.value());
                        else if (what == "severity") event.severity = json::toString(part.value());
                        else if (what == "text") event.text = json::toString(part.value());
                    }
                }
        }
        textsUntil(timeOf(plan));
        add({.kind = "reviewed", .key = plan, .pass = number});
        for (auto* events : {&said, &answers})
            for (HistoryEvent& event : *events) { event.pass = number; add(std::move(event)); }
    }

    /// Every pass of `node` up to `pass` that was not told yet: what the gate saw of it, what its judge ruled, then what its workers and reviewers said.
    void passesUntil(const std::string& node, int pass)
    {
        for (int& told = told_[node]; told < pass;) { ++told; onePass(node, told); }
    }

    /// The first judgement of every pass that was judged by `time` and has not been told: a gate can send tests back before its own pass is decided.
    void judgedUntil(const std::string& time)
    {
        for (const WorkItem& item : latest_.items) {
            const ArtefactPlace here{item.id, told_[item.id] + 1};
            const auto held = record_.latest(artefact::verdict, here);
            if (held && timeOf(record_.history(artefact::verdict, here).front().key) <= time) judgedFirst(here);
        }
    }
    void judgedFirst(const ArtefactPlace& here)
    {
        if (!early_.emplace(here.node, here.pass).second) return;
        for (const ArtefactRevision& verdict : record_.history(artefact::verdict, here)) {
            if (verdict.withdrawn) continue;
            const auto referee = record_.latest(artefact::referee, here);
            const auto judgement = referee ? judgementFromJson(referee->text) : std::unexpected(std::string{});
            const std::vector<ArtefactRevision> reports = record_.history(artefact::gateText, here);
            const auto report = std::ranges::find(reports, false, &ArtefactRevision::withdrawn);
            return gate(here, verdict, report == reports.end() ? std::string{} : report->text, judgement ? judgement->rulings : std::vector<TestRuling>{});
        }
    }

    /// Who may change what `text`, said at `node`, is about: whom the live rules would send a finding to, else who writes the files it names, else who writes
    /// what it names on the page. Read from the plan and the accepted work as the run left them.
    std::vector<std::string> ownersOf(const std::string& node, const std::string& text, const Finding* finding = nullptr)
    {
        const WorkItem* item = latest_.find(node);
        if (!item) return {};
        std::vector<std::string> out;
        const auto put = [&](const std::string& owner) { if (!owner.empty() && !std::ranges::contains(out, owner)) out.push_back(owner); };
        if (finding) if (const auto owner = findingOwner(latest_, *item, *finding)) put(*owner);
        for (const std::string& file : filesNamed(&latest_, text)) put(fileOwner(latest_, *item, file).value_or(node));
        if (!out.empty()) return out;
        if (!accepted_) {
            accepted_.emplace();
            for (const WorkItem& each : latest_.items) (*accepted_)[each.id] = acceptedTexts(sandbox_, each.id);
        }
        if (const std::string owner = fixOwner(latest_, *accepted_, node, text); owner != node) put(owner);
        return out;
    }

    void onePass(const std::string& node, int pass)
    {
        const ArtefactPlace here{node, pass};
        // A pass is judged again after a ruling or once its failing tests are set aside: each judgement is an event, and what was said of the pass came before.
        std::vector<ArtefactRevision> verdicts = record_.history(artefact::verdict, here), reports = record_.history(artefact::gateText, here);
        for (auto* held : {&verdicts, &reports}) std::erase_if(*held, &ArtefactRevision::withdrawn);
        const auto referee = record_.latest(artefact::referee, here);
        const auto judgement = referee ? judgementFromJson(referee->text) : std::unexpected(std::string{});
        judgedFirst(here);
        if (const auto held = record_.latest(artefact::concerns, here))
            for (const Concern& c : recordedConcerns(held->text))
                add({.kind = "said", .node = node, .name = c.kind, .by = testers_.contains(node) ? "tests-author" : "author", .key = held->key, .text = c.text, .pass = pass,
                     .owners = ownersOf(node, c.text)});
        if (judgement) {
            if (judgement->rulings.empty()) add({.kind = "ruled", .node = node, .by = "referee", .key = referee->key, .pass = pass});
            for (const TestRuling& r : judgement->rulings)
                add({.kind = "ruled", .node = node, .name = r.ruling, .by = "referee", .id = r.amendedId, .key = referee->key, .text = r.why, .pass = pass,
                     .tests = {{.file = r.file, .title = r.name, .id = r.id}}});
        }
        if (const auto held = record_.latest(artefact::contract, here))
            if (const auto change = contractChangeFromJson(held->text))
                add({.kind = "contract", .node = node, .name = change->decision, .by = "planner", .key = held->key, .text = change->answer, .pass = pass, .owners = ownersOf(node, change->answer)});
        for (std::size_t i = 1; i < verdicts.size(); ++i) gate(here, verdicts[i], i < reports.size() ? reports[i].text : std::string{}, {});
        for (const ArtefactKind& kind : {artefact::review, artefact::secondReview})
            if (const auto held = record_.latest(kind, here))
                if (const auto review = reviewFromJson(held->text)) {
                    for (const StatementCheck& s : review->statements)
                        if (s.met && std::ranges::none_of(review->findings, [&](const Finding& f) { return f.trace == s.id; }))
                            add({.kind = "met", .node = node, .name = s.evidence.starts_with("test:") ? "test" : "", .by = "reviewer", .id = s.id, .key = held->key, .pass = pass});
                    for (const Finding& f : review->findings)
                        add({.kind = "said", .node = node, .name = std::string{toString(f.question)}, .by = "reviewer", .key = held->key, .anchor = f.anchor, .trace = f.trace,
                             .severity = std::string{toString(f.proposed)}, .text = f.text, .pass = pass, .owners = ownersOf(node, f.text, &f)});
                }
    }

    /// One judgement of a pass. The workspace holds the tests as the last ruling left them: a test ruled on is named by what it did before, from `rulings`.
    void gate(const ArtefactPlace& here, const ArtefactRevision& held, const std::string& report, const std::vector<TestRuling>& rulings)
    {
        const auto verdict = verdictFromJson(held.text);
        if (!verdict) return;
        const fs::path ws = WorkflowLayout{sandbox_}.passDir(here.node, here.pass) / "ws";
        HistoryEvent event{.kind = "gate", .node = here.node, .name = verdict->outcome == Outcome::pass ? "pass" : "fail", .key = held.key, .pass = here.pass};
        for (const FailedTest& failed : failedTestsIn(held.text)) {
            HistoryTest test{.file = failed.file, .title = failed.name, .expected = failed.expected, .actual = failed.actual, .message = withoutMachinePaths(failed.message, sandbox_)};
            test.number = numberOf(report, failed.name);
            readWait(test);
            test.from = test.to = failed.line;
            if (const auto block = testNamed(files::slurp(ws / failed.file), failed.name)) {
                test.id = block->id;
                test.from = static_cast<int>(block->from);
                test.to = static_cast<int>(block->to);
            }
            for (const TestRuling& r : rulings) if (r.file == failed.file && r.name == failed.name) test.id = r.id;
            event.tests.push_back(std::move(test));
        }
        if (const WorkItem* item = latest_.find(here.node))
            for (const std::string& file : item->gate.tests) {
                const std::string source = files::slurp(ws / file);
                for (const std::string& title : verdict->passing)
                    if (const auto block = testNamed(source, title)) event.passed.push_back({.file = file, .title = title, .id = block->id});
            }
        add(std::move(event));
    }

    void step(const JournalRecord& rec)
    {
        const bool decision = rec.type == "workflowDecision", raised = rec.type == "workflowRequestRaised", answered = rec.type == "workflowRequestAnswered";
        // The journal's own reader says what a record holds: what this one added to the workflow is its last.
        const std::size_t decisions = seen_.decisions.size(), requests = seen_.requests.size();
        store_.apply(rec);
        if (!decision && !raised && !answered) return;
        const WorkflowRecord* now = store_.find(workflow_.id);
        if (!now) return;
        seen_ = *now;
        textsUntil(isoTime(rec.ts));
        if (decision && seen_.decisions.size() > decisions) {
            const DecisionRecord& d = seen_.decisions.back();
            const std::string why = reasonsOf(d.json);
            passesUntil(d.item, d.attempt);
            if (d.action == "disputed") judgedUntil(isoTime(rec.ts));
            if (redoneForEnhancement(why)) guided();
            else guidedNow_ = false;
            add({.kind = "decided", .node = d.item, .name = d.action, .key = std::format("journal/{}", rec.seq), .text = why, .pass = d.attempt});
        } else if (raised && seen_.requests.size() > requests) {
            const RequestRecord& r = seen_.requests.back();
            if (r.attempt > 0) passesUntil(r.from, r.attempt);
            add({.kind = "requested", .node = r.from, .name = r.kind, .id = r.id, .key = std::format("journal/{}", rec.seq), .pass = r.attempt});
        } else if (answered) {
            for (const RequestRecord& r : seen_.requests)
                if (r.status == "answered" && replied_.insert(r.id).second)
                    add({.kind = "replied", .node = r.from, .by = r.answeredBy, .id = r.id, .key = std::format("journal/{}", rec.seq), .text = r.answer, .pass = r.attempt, .owners = ownersOf(r.from, r.answer)});
        }
    }

    /// The guidance of the enhancement round that begins with this decision; the decisions that follow it at once belong to the same round.
    void guided()
    {
        if (std::exchange(guidedNow_, true) || guidance_.empty()) return;
        for (auto& [node, text] : guidance_.front().second) add({.kind = "guided", .node = node, .key = guidance_.front().first, .text = text});
        guidance_.pop_front();
    }

    static std::string reasonsOf(const std::string& decisionJson)
    {
        std::string out;
        try {
            json::withObject(decisionJson, [&](simdjson::ondemand::object& obj) {
                for (auto field : obj) {
                    if (json::keyOf(field) != "reasons") continue;
                    for (auto reason : field.value().get_array()) out += (out.empty() ? "" : " / ") + json::toString(reason.value());
                }
            });
        } catch (const simdjson::simdjson_error&) {}
        return out;
    }

    /// Leaves out what no finding is read from: a line of a card that no statement quotes and no failing test asks for, a passing test that never failed.
    void trim()
    {
        std::set<std::string> words, failed;
        for (const HistoryEvent& event : events_) {
            if (event.kind == "said")
                for (std::string& quote : quotedIn(event.text)) if (severalWords(quote)) words.insert(std::move(quote));
            for (const HistoryTest& test : event.tests) {
                if (std::string value = plainWords(test.expected); severalWords(value)) words.insert(std::move(value));
                failed.insert(test.file + " " + test.title);
                if (!test.id.empty()) failed.insert(test.id);
            }
            if (event.kind == "ruled" && !event.id.empty()) failed.insert(event.id);
        }
        for (HistoryEvent& event : events_) {
            std::erase_if(event.lines, [&](const std::string& line) {
                const std::string plain = plainWords(line);
                return std::ranges::none_of(words, [&](const std::string& quote) { return plain.contains(quote); });
            });
            std::erase_if(event.passed, [&](const HistoryTest& test) { return !failed.contains(test.file + " " + test.title) && !failed.contains(test.id); });
        }
    }

    fs::path sandbox_;
    const WorkflowRecord& workflow_;
    RunArtefacts record_;
    WorkflowStore store_;
    WorkflowRecord seen_;
    Plan latest_;
    std::optional<AcceptedWork> accepted_;   ///< read when it is first asked for
    std::set<std::string> testers_, replied_;
    std::deque<TextRevision> texts_;
    std::deque<std::pair<std::string, std::map<std::string, std::string>>> guidance_;
    bool guidedNow_ = false;
    std::map<std::string, int> told_;
    std::set<std::pair<std::string, int>> early_;   ///< the passes whose first judgement was told
    std::vector<HistoryEvent> events_;
};

}  // namespace

std::expected<std::vector<HistoryEvent>, std::string> readHistory(const RuntimePaths& home, const std::string& target)
{
    const auto folder = runFolder(home, target);
    if (!folder) return std::unexpected(folder.error());
    const auto journal = Journal::replay(home.journalDir());
    if (!journal) return std::unexpected("the journal cannot be read: " + journal.error());
    WorkflowStore workflows;
    for (const JournalRecord& rec : journal->records) workflows.apply(rec);
    std::error_code ec;
    for (const WorkflowRecord& workflow : workflows.workflows())
        if (workflow.id == target || fs::weakly_canonical(workflow.spec.sandboxDir, ec) == *folder) return Reader{*folder, workflow}.read(journal->records);
    return std::unexpected("the journal in " + home.journalDir().string() + " records no workflow that was run in " + folder->string() + " (set SUB0SQUAD_HOME to the home it was run from)");
}

std::string toNdjson(const std::vector<HistoryEvent>& events)
{
    std::string out{kFormat};
    out += '\n';
    for (const HistoryEvent& event : events) {
        json::Writer w;
        w.beginObject();
        writeFlat(w, event, kTexts, kNumbers);
        for (const ListField& list : kLists) {
            if ((event.*list.at).empty()) continue;
            w.key(list.name).beginArray();
            for (const std::string& entry : event.*list.at) w.str(entry);
            w.endArray();
        }
        for (const TestsField& tests : kTests) {
            if ((event.*tests.at).empty()) continue;
            w.key(tests.name).beginArray();
            for (const HistoryTest& test : event.*tests.at) { w.beginObject(); writeFlat(w, test, kTestTexts, kTestNumbers); w.endObject(); }
            w.endArray();
        }
        w.endObject();
        out += w.take() + '\n';
    }
    return out;
}

std::expected<std::vector<HistoryEvent>, std::string> historyFromNdjson(std::string_view text)
{
    std::vector<HistoryEvent> out;
    const std::vector<std::string> lines = text::linesOf(std::string{text});
    if (lines.empty() || lines.front() != kFormat) return std::unexpected("it does not begin with " + std::string{kFormat});
    for (std::size_t i = 1; i < lines.size(); ++i) {
        if (lines[i].empty()) continue;
        auto event = eventFromJson(lines[i]);
        if (!event) return std::unexpected(std::format("line {}: {}", i + 1, event.error()));
        out.push_back(std::move(*event));
    }
    return out;
}

std::string plainWords(std::string_view text)
{
    std::string out;
    for (const char c : text) {
        if (std::isspace(static_cast<unsigned char>(c))) { if (!out.empty() && out.back() != ' ') out += ' '; }
        else out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    if (out.ends_with(' ')) out.pop_back();
    return out;
}

std::vector<std::string> quotedIn(std::string_view text)
{
    struct Quote { std::string_view open, close; bool apart; };   // `apart`: an apostrophe inside a word opens and closes nothing
    static constexpr Quote kQuotes[] = {{"`", "`", false}, {"\"", "\"", false}, {"\u201C", "\u201D", false}, {"'", "'", true}};
    const auto word = [&](std::size_t at) { return at < text.size() && (std::isalnum(static_cast<unsigned char>(text[at])) || text[at] == '_'); };
    std::vector<std::string> out;
    for (std::size_t i = 0; i < text.size();) {
        std::size_t next = i + 1;
        for (const Quote& quote : kQuotes) {
            if (!text.substr(i).starts_with(quote.open) || (quote.apart && i > 0 && word(i - 1))) continue;
            const std::size_t from = i + quote.open.size();
            std::size_t end = text.find(quote.close, from);
            while (quote.apart && end != std::string_view::npos && word(end + 1)) end = text.find(quote.close, end + 1);
            if (end == std::string_view::npos || end == from || text.substr(from, end - from).contains('\n')) break;
            out.push_back(plainWords(text.substr(from, end - from)));
            next = end + quote.close.size();
            break;
        }
        i = next;
    }
    return out;
}

bool severalWords(std::string_view words) { return words.contains(' '); }

}  // namespace sub0squad
