// `replay findings` over recorded runs (docs/architecture/findings.md, section 6, phase 1). tests/data/findings holds, for calc-haiku-full-17 to 22 and, held out, 16 and 23:
//   run-N.ndjson     what happened, trimmed (`replay findings <workflow> --extract`);
//   run-N.hand.txt   the matters one person grouped the statements into: a line each, the statements in the order they were made;
//   run-N.log        what the replay says of it, line for line (SUB0SQUAD_WRITE_GOLDENS=1 writes them again: read the difference).
// Beside them: the history's own format, and a small run written by the run's own writers and read back.
#include "check.hpp"
#include "recorded.hpp"
#include "sub0squad/finding_replay.hpp"
#include "sub0squad/journal.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/stance.hpp"
#include "sub0squad/verdict.hpp"
#include "sub0squad/workflow.hpp"

#include <algorithm>
#include <map>
#include <sstream>

using namespace sub0squad;
namespace fs = std::filesystem;

namespace {

const fs::path kData = fs::path{SUB0SQUAD_TEST_DATA} / "findings";

/// How the replay's grouping compares with the hand's: repeats put under the right matter, under a wrong one, and repeats the hand counted.
struct Agreement
{
    int hand = 0, right = 0, wrong = 0;
    bool operator==(const Agreement&) const = default;
};

Agreement compare(const FindingReplay& replay, const std::string& hand)
{
    Agreement out;
    std::map<std::size_t, int> matter;   // statement, from 0, to the line of the hand grouping it is on
    std::istringstream lines{hand};
    int line = 0;
    for (std::string group; std::getline(lines, group); ++line) {
        std::istringstream members{group};
        int count = 0;
        for (std::string id; members >> id; ++count) {
            const std::size_t at = std::stoul(id.substr(1)) - 1;
            CHECK(at < replay.statements.size() && !matter.contains(at));
            matter[at] = line;
        }
        CHECK(count > 1);
        out.hand += count - 1;
    }
    std::map<std::size_t, std::map<int, int>> members;   // finding to the hand's matters in it; -1 - n for a statement in none
    for (std::size_t n = 0; n < replay.statements.size(); ++n) {
        const int own = matter.contains(n) ? matter.at(n) : -1 - static_cast<int>(n);
        auto& before = members[replay.statements[n].finding];
        if (!before.empty()) ++(std::ranges::max_element(before, {}, [](const auto& m) { return m.second; })->first == own ? out.right : out.wrong);
        ++before[own];
    }
    return out;
}

FindingReplay replayed(int run)
{
    const std::string name = "run-" + std::to_string(run);
    const std::string recorded = sub0platform::readFileText(kData / (name + ".ndjson"));
    const auto history = historyFromNdjson(recorded);
    CHECK(history.has_value());
    if (!history) { std::fprintf(stderr, "%s: %s\n", name.c_str(), history.error().c_str()); return {}; }
    CHECK(toNdjson(*history) == recorded);
    FindingReplay replay = replayFindings(*history);
    const std::string now = toText(replay);
    const fs::path golden = kData / (name + ".log");
    if (std::getenv("SUB0SQUAD_WRITE_GOLDENS")) CHECK(sub0platform::writeFile(golden, now).has_value());
    const std::string then = sub0platform::readFileText(golden);
    if (now != then) {
        std::istringstream a{then}, b{now};
        std::string was, is;
        int line = 1;
        while (std::getline(a, was) && std::getline(b, is) && was == is) ++line;
        std::fprintf(stderr, "%s differs from line %d:\n  recorded: %s\n  now:      %s\n", golden.filename().string().c_str(), line, was.c_str(), is.c_str());
        CHECK(false);
    }
    return replay;
}

/// Counts against the hand grouping. A repeat put under a wrong matter hides a fault; a missed one costs a question. The rules were made on runs 17 to 22;
/// runs 16 and 23 were grouped and measured after they were settled, so theirs is what to expect of another run. Two statements of run 23 are put under a wrong
/// matter: each quotes the same acceptance line as another and finds a different fault in it.
void recordedRuns()
{
    struct Expected { int run; Agreement agreement; };
    for (const Expected& expected : {Expected{17, {22, 12, 0}}, Expected{18, {17, 10, 0}}, Expected{19, {2, 1, 0}}, Expected{20, {26, 18, 0}}, Expected{21, {11, 2, 0}},
                                     Expected{22, {31, 18, 0}}, Expected{16, {12, 6, 0}}, Expected{23, {12, 4, 2}}}) {
        const std::string hand = sub0platform::readFileText(kData / ("run-" + std::to_string(expected.run) + ".hand.txt"));
        const Agreement now = compare(replayed(expected.run), hand);
        if (now != expected.agreement)
            std::fprintf(stderr, "run %d: %d of %d repeats found, %d wrong (expected %d, %d wrong)\n", expected.run, now.right, now.hand, now.wrong, expected.agreement.right, expected.agreement.wrong);
        CHECK(now == expected.agreement);
    }
}

/// The two runs that sent one test back again and again: the core refuses the second time and names whose card asks for it.
void secondHandOffIsRefused()
{
    struct Case { int run; Actor tester, owner; };
    for (const Case& c : {Case{17, {"tests-author", "test-app-main"}, {"contract-owner", "dev-app-fields"}},
                          Case{20, {"tests-author", "test-app-shell"}, {"contract-owner", "test-app-shell"}}}) {
        const FindingReplay replay = replayed(c.run);
        std::vector<const ReplayedHandOff*> sent;
        for (const ReplayedHandOff& h : replay.handOffs) if (h.to == c.tester && h.how == "tests sent back") sent.push_back(&h);
        CHECK(sent.size() >= 2);
        if (sent.size() < 2) continue;
        CHECK(!sent[0]->refusal);
        CHECK(sent[1]->finding == sent[0]->finding);
        CHECK(sent[1]->refusal && sent[1]->refusal->invariant == 2);
        CHECK(sent[1]->instead == c.owner);
    }
}

void format()
{
    const std::string head = "{\"schema\":\"run-history-1\"}\n";
    CHECK(historyFromNdjson(head)->empty());
    CHECK(!historyFromNdjson("").has_value());
    CHECK(!historyFromNdjson("{\"schema\":\"run-history-2\"}\n").has_value());
    CHECK(historyFromNdjson(head + "{\"kind\":\"said\",\"mood\":\"x\"}\n").error_or("").contains("line 2: an event has no field 'mood'"));
    CHECK(historyFromNdjson(head + "{\"kind\":\"gate\",\"tests\":[{\"colour\":\"x\"}]}\n").error_or("").contains("colour"));
    CHECK(!historyFromNdjson(head + "{\"kind\":").has_value());

    using Words = std::vector<std::string>;
    CHECK(quotedIn("the `First  Line` and \"two words\", it's \u201Ccurled\u201D 'so' and 'don't'") == (Words{"first line", "two words", "curled", "so", "don't"}));
    CHECK(quotedIn("no \"end\nhere\"").empty());
    CHECK_EQ(plainWords("  A\n b\tC "), std::string{"a b c"});
}

/// A type that is only a file: what its role says is typed, raised again, and closed by the evidence it names, and nothing here knows it.
void aTypeIsData()
{
    const auto visual = FindingType::fromJson(R"({"schema":"finding-type-1","name":"visual","version":1,"subject":"statement-id","raisedBy":["visual-reviewer"],
        "restsOn":["card-line","work"],"holders":["author","owner"],"closedBy":["statement-met"],"mayAmend":["card"],"shownAs":"finding/review"})");
    CHECK(visual.has_value());
    if (!visual) return;
    const auto history = historyFromNdjson(R"({"schema":"run-history-1"}
{"kind":"card","node":"page","id":"c1","files":["index.html"],"lines":["the result is centred"]}
{"kind":"said","node":"page","by":"visual-reviewer","name":"wrong","trace":"a1","severity":"now","text":"the result is off centre","key":"v1","pass":1}
{"kind":"said","node":"page","by":"visual-reviewer","name":"wrong","trace":"a1","severity":"now","text":"still not in the middle","key":"v2","pass":2}
{"kind":"met","node":"page","by":"reviewer","id":"a1","key":"r3","pass":3}
)");
    CHECK(history.has_value());
    if (!history) return;
    CHECK_EQ(replayFindings(*history).untyped, 2);
    FindingTypes types = findingTypes();
    types.emplace("visual", *visual);
    const FindingReplay replay = replayFindings(*history, types);
    CHECK_EQ(replay.untyped, 0);
    CHECK_EQ(replay.repeats(), 1);
    CHECK_EQ(replay.findings.all().size(), 1u);
    if (replay.findings.all().size() != 1) return;
    CHECK_EQ(replay.findings.all().front().type, std::string{"visual"});
    CHECK(replay.findings.all().front().state == sub0canvas::ItemState::verified);
}

/// A run as its own writers leave it: a test that fails twice as the card asks for it, sent back once, answered by its author.
void readsARun()
{
    const fs::path base = makeTempDir("finding-replay"), run = base / "elsewhere";
    const RuntimePaths home{base / "state", base / "run"};
    CHECK_EQ(home.ensureDirectories(), std::string{});
    CHECK(sub0platform::writeFile(run / std::string{kFormatFile}, std::string{kLayoutFormat} + "\n").has_value());

    Plan plan;
    plan.task = "a page";
    plan.kit = "web/app@1";
    plan.project = "page";
    WorkItem tests, page;
    tests.id = "test-page";
    tests.title = tests.goal = "tests";
    tests.files = {"tests/page.test.mjs"};
    page.id = "dev-page";
    page.title = page.goal = "page";
    page.files = {"src/page.js"};
    page.deps = {"test-page"};
    tests.gate.tests = page.gate.tests = {"tests/page.test.mjs"};
    page.card.acceptance = {"a long value shows too large to show in the hint"};
    page.card.notes = {"a line nobody quotes"};
    plan.items = {tests, page};
    recorded::put(run / "plan.json", plan.toJson());

    const auto pass = [&](int number, const std::string& source) {
        const fs::path dir = WorkflowLayout{run}.passDir("dev-page", number);
        CHECK(sub0platform::writeFile(dir / "ws/tests/page.test.mjs", source).has_value());
        Verdict verdict;
        verdict.tests = 2;
        verdict.failed = 1;
        verdict.passing = {"it opens"};
        verdict.findings = {{.file = "tests/page.test.mjs", .line = 2, .test = "a long value", .message = "not equal", .expected = "too large to show", .actual = "not a number", .hint = {}}};
        recorded::put(dir / "verdict.json", toJson(verdict));
        recorded::put(dir / "gate.txt", "GATE FAIL: 1 of 2 tests failed\nFAIL 2 - a long value: not equal\n");
    };
    pass(1, "test('it opens', () => {});\ntest('a long value', () => { assert.equal(hint(), 'too large to show'); });\n");
    CHECK(recordConcerns(run, "dev-page", 1, "dev-page", 1, {{"wrong", "test 2 cannot pass: the field gives no text"}}));
    CHECK(recordConcerns(run, "test-page", 2, "test-page", 1, {{"wrong", "the failing test is what the card asks for: `shows too large to show`"}}));
    pass(2, "test('it opens', () => {});\ntest('a long value', () => { const h = hint(); assert.equal(h, 'too large to show'); });\n");

    WorkflowSpec spec;
    spec.task = "custom";
    spec.sandboxDir = run.string();
    auto journal = Journal::open(home.journalDir());
    CHECK(journal.has_value());
    if (!journal) return;
    const std::string id = "w-000001";
    const auto decided = [&](const std::string& node, int number, const std::string& action, const std::string& tier) {
        CHECK(journal->append("workflowDecision", wfbody::decision(id, node, number, action, tier, R"({"reasons":["because"]})")).has_value());
    };
    CHECK(journal->append("workflowSubmitted", wfbody::submitted(id, spec)).has_value());
    CHECK(journal->append("workflowPlanned", wfbody::planned(id, plan)).has_value());
    decided("test-page", 1, "disputed", "");   // by the gate, before the pass it judged is decided
    decided("test-page", 2, "accept", "mechanical");
    decided("dev-page", 2, "reviseTests", "local");
    decided("test-page", 2, "disputed", "");

    CHECK(!readHistory(home, "w-000009").has_value());
    const auto history = readHistory(home, id);
    CHECK(history.has_value());
    if (!history) { std::fprintf(stderr, "%s\n", history.error().c_str()); return; }
    CHECK(*readHistory(home, run.string()) == *history);   // the run's directory names it too
    CHECK(*historyFromNdjson(toNdjson(*history)) == *history);
    CHECK(!toNdjson(*history).contains(base.string()));
    CHECK(!toNdjson(*history).contains("a line nobody quotes"));
    const auto gate = std::ranges::find(*history, "gate", &HistoryEvent::kind);
    CHECK(gate != history->end() && gate->tests.size() == 1 && gate->tests.front().number == 2 && !gate->tests.front().id.empty() && gate->passed.empty());

    const FindingReplay replay = replayFindings(*history);
    CHECK_EQ(replay.findings.all().size(), 1u);
    CHECK_EQ(replay.statements.size(), 2u);
    CHECK_EQ(replay.repeats(), 1);
    CHECK_EQ(replay.handOffs.size(), 2u);
    if (replay.handOffs.size() == 2) {
        CHECK(!replay.handOffs[0].refusal);
        CHECK(replay.handOffs[0].returned);
        CHECK(replay.handOffs[1].refusal && replay.handOffs[1].refusal->invariant == 2);
        CHECK(replay.handOffs[1].instead && replay.handOffs[1].instead->role == "contract-owner");
    }
}

}  // namespace

int main()
{
    recordedRuns();
    secondHandOffIsRefused();
    format();
    aTypeIsData();
    readsARun();
    return finish();
}
