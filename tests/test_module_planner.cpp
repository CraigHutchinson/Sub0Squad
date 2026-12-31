// The planner's per-module path (`--per-module`): one pair of cards per module of a settled design, authored by a fake engine. What the harness owns (ids, files,
// dependencies, gates) is set by the harness, not judged in the model's reply; one card that cannot be made costs that card, not the others; and a refused card is
// shown to its author.
#include "check.hpp"
#include "../src/agent_impl.hpp"
#include "../src/plan_findings.hpp"
#include "../src/planner_impl.hpp"
#include "recorded.hpp"
#include "fake_engine.hpp"
#include "kit_run.hpp"
#include "sub0squad/finding_desk.hpp"
#include "sub0squad/harness_diagnostics.hpp"
#include "sub0squad/kit_snapshot.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/plan_checks.hpp"
#include "sub0squad/plan_replay.hpp"
#include "sub0squad/planner.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0squad/runner.hpp"

#include <simdjson.h>

#include <algorithm>
#include <fstream>
#include <map>
#include <print>
#include <set>
#include <utility>
#include <vector>
#include <sstream>
#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#endif
#include "sub0platform/process.hpp"

using namespace sub0squad;
namespace fs = std::filesystem;

namespace {

std::string slurp(const fs::path& p) { std::ifstream in(p, std::ios::binary); std::stringstream ss; ss << in.rdbuf(); return ss.str(); }
void put(const fs::path& p, const std::string& t) { fs::create_directories(p.parent_path()); std::ofstream(p, std::ios::binary) << t; }

const char* const kDesign = R"(## app
A counter shared by two modules.
Split: divide

## app.alpha
Provides: alpha(n)
Observable: alpha adds one
Check: it is exported
Split: write - one function

## app.beta
Provides: beta(n)
Observable: beta doubles
Needs: app.alpha
Check: it is exported
Split: write - one function
)";

/// A module's reply: two cards and the stub. `id` and `deps` are what the model wrote for them, which the harness does not take on trust.
std::string cards(const std::string& slug, const std::string& id, const std::string& deps, const std::string& contract)
{
    const auto item = [&](const std::string& itemId) {
        return "{\"id\":\"" + itemId + "\",\"title\":\"t\",\"goal\":\"g\",\"files\":[\"tests/wrong.test.mjs\"],\"deps\":" + deps +
               ",\"complexity\":1,\"card\":{\"context\":\"c\",\"contract\":\"" + contract +
               "\",\"acceptance\":[\"the value is observed\"],\"examples\":[\"f(1) is 2\",\"f(2) is 3\",\"f(0) is 1\"]},\"gate\":{\"tests\":[\"tests/x.test.mjs\"],\"minTests\":1}}";
    };
    return "{\"items\":[" + item("test-" + slug) + "," + item(id) + "]}\n=== FILE: src/" + slug + ".js ===\nexport function " + slug.substr(slug.rfind('-') + 1) +
           "(n) { throw new Error('not implemented'); }\n=== END FILE ===\n";
}

std::vector<std::string> args(const fs::path& d, const fake::Engine& e)
{
    CHECK(snapshotKits(builtinKits(), d).has_value());
    recorded::put(d / "design.md", kDesign);
    return {"--workflow-dir", d.string(), "--engine", e.profile(32768), "--request", "a counter", "--design", "--per-module", "--kit", "web/app@1", "--slots", "1", "--timeout", "30"};
}

/// `count` modules of two groups whose cards are long: `said` characters of contract each, the same on the test and the developer card.
std::string wideDesign(int count)
{
    std::string design = "## app\nMany parts.\nSplit: divide\n";
    for (int i = 0; i < count; ++i) {
        if (i == 0 || i == count / 2) design += std::string{"\n## app."} + (i ? "right" : "left") + "\nHalf of them.\nSplit: divide\n";
        const std::string name = std::string{i < count / 2 ? "left" : "right"} + ".part" + std::to_string(i);
        design += "\n## app." + name + "\nProvides: f(n)\nObservable: it answers\nCheck: it is exported\nSplit: write - one function\n";
    }
    return design;
}

std::string wideCards(const fake::Request& r, std::size_t said)
{
    const std::string all = r.all(), mark = "# Target Module: app.";
    const std::size_t at = all.find(mark) + mark.size();
    std::string module = "app." + all.substr(at, all.find('\n', at) - at);
    for (char& c : module) c = c == '.' ? '-' : c;
    std::string contract = "f(n) returns n. ";
    while (contract.size() < said) contract += "The part " + module + " keeps value " + std::to_string(contract.size()) + " in metres. ";
    return cards(module, "dev-" + module, "[]", contract);
}

/// The review requests of a plan of `count` such modules, authored and then judged by `judged`; the planner's exit code in `code`.
std::vector<fake::Request> reviewsOfWide(const fs::path& d, int count, std::size_t said, const std::function<fake::Reply(const fake::Request&)>& judged, int& code,
                                        const std::vector<std::string>& more = {})
{
    fake::Engine engine([&](const fake::Request& r, int) { return r.all().contains("# Target Module: ") ? fake::Reply{wideCards(r, said)} : judged(r); });
    engine.census = false;
    auto a = args(d, engine);
    recorded::put(d / "design.md", wideDesign(count));
    a.push_back("--plan-review");
    a.insert(a.end(), more.begin(), more.end());
    code = runLlmPlanner(a);
    std::vector<fake::Request> reviews;
    for (const auto& r : engine.requests())
        if (!r.all().contains("# Target Module: ")) reviews.push_back(r);
    return reviews;
}

bool about(const fake::Request& r, const char* module) { return r.all().find(std::string{"# Target Module: "} + module + "\n") != std::string::npos; }

/// A plan whose every review closes the fault before and brings another, `second`, in the card it was revised in.
fake::Reply tradingReview(const fake::Request& r, const std::string& second)
{
    const std::string all = r.all();
    if (about(r, "app.alpha"))
        return {cards("app-alpha", "dev-app-alpha", "[]", all.contains("F2 [") ? "alpha(n) returns n + 1 metres, never minus zero" : all.contains("F1 [") ? "alpha(n) returns n + 1 metres" : "alpha(n) returns n + 1")};
    if (about(r, "app.beta")) return {cards("app-beta", "dev-app-beta", "[]", "beta(n) returns n * 2")};
    if (!all.contains("n + 1 metres")) return {"FINDING | domain | dev-app-alpha | blocking | the unit is not stated\nVERDICT: revise\n"};
    if (all.contains("- F1 [")) return {"PRIOR | F1 | resolved | metres\nFINDING | domain | dev-app-alpha | blocking | " + second + "\nVERDICT: revise\n"};
    return {"PRIOR | F2 | open | as before\nVERDICT: revise\n"};
}

}  // namespace

int main()
{
    registerBuiltinRunners();
    const auto accept = [](const fake::Request&) { return fake::Reply{"VERDICT: accept\n"}; };
    {   // a plan too long as written that fits once what a test card shares with its developer card is said once: one request
        const fs::path d = makeTempDir("module-review-folded");
        int code = 1;
        const auto reviews = reviewsOfWide(d, 12, 3400, accept, code);
        CHECK_EQ(code, 0);
        CHECK_EQ(reviews.size(), std::size_t{1});
        CHECK(!reviews.empty() && reviews[0].all().contains("the same as `dev-app-left-part0`'s") && !reviews[0].all().contains("One Part Of Several"));
        CHECK(!reviews.empty() && reviews[0].all().contains("never ask for another name"));   // the ids and files are the design's
        removeTree(d);
    }
    {   // an author is told the budget its cards are held to, and one a little over it is taken as it is and recorded (75 paid retries of the Haiku runs)
        const fs::path d = makeTempDir("module-card-margin");
        std::atomic<int> authors{0};
        fake::Engine engine([&](const fake::Request& r, int) { ++authors; return fake::Reply{wideCards(r, 1600 * 4)}; });
        engine.census = false;
        auto a = args(d, engine);
        recorded::put(d / "design.md", wideDesign(8));
        CHECK_EQ(runLlmPlanner(a), 0);
        CHECK_EQ(authors.load(), 8);
        for (const auto& r : engine.requests()) CHECK(r.all().contains("\nCard budget: ") && !r.all().contains("over about 1500 tokens"));
        const auto groups = harnessReportGroups(d);
        CHECK(std::ranges::any_of(groups, [](const HarnessReportGroup& g) { return g.category == "over-limit" && g.subject.starts_with("dev-app-"); }));
        removeTree(d);
    }
    {   // one that does not fit even then is judged in parts: the wiring of every contract first, then the full cards by module group
        const fs::path d = makeTempDir("module-review-sliced");
        int code = 1;
        const auto reviews = reviewsOfWide(d, 40, 3800, accept, code);
        CHECK_EQ(code, 0);
        CHECK(reviews.size() >= 3);
        std::set<std::string> carded;
        for (const auto& r : reviews) {
            CHECK(r.all().contains("One Part Of Several") && r.all().size() < 90000);
            if (!r.all().contains("This part holds the full cards")) continue;
            for (int i = 0; i < 40; ++i) {
                const std::string id = std::string{"dev-app-"} + (i < 20 ? "left" : "right") + "-part" + std::to_string(i);
                if (r.all().contains("\"id\": \"" + id + "\"") || r.all().contains("\"id\":\"" + id + "\"")) carded.insert(id);
            }
        }
        CHECK(!reviews.empty() && reviews.front().all().contains("This is a WIRING part"));
        CHECK_EQ(carded.size(), std::size_t{40});
        removeTree(d);
    }
    {   // `context.ask=all`: a part may read the card another part holds, and is told how to say what nobody has recorded; as the setting stands, it may not
        const fs::path d = makeTempDir("module-review-slice-asks");
        const std::string read = "=== READ: @plan/dev-app-left-part0.md SYMBOL f ===\n=== READ: @plan/dev-app-left-part0.md LINES 1-8 ===\n=== READ: @design/units.md ===\n";
        std::atomic<int> asked{0}, answered{0};
        int code = 1;
        const auto judged = [&](const fake::Request& r) {
            CHECK(r.messages.front().second.contains("Reading More Of The Run") && r.messages.front().second.contains("dev-app-left-part0.md"));
            if (r.last().contains("Now give your review.")) {
                ++answered;
                CHECK(r.last().contains("=== @plan/dev-app-left-part0.md: read only, the plan's card for dev-app-left-part0 ===") && r.last().contains("## Contract"));
                CHECK(r.last().contains("@design/units.md: no such file in the project: nobody has recorded it") && r.last().contains("say so in a FINDING line of your review"));
                return fake::Reply{"VERDICT: accept\n"};
            }
            if (!r.all().contains("This part holds the full cards") || r.all().contains("\"id\": \"dev-app-left-part0\"") || r.all().contains("\"id\":\"dev-app-left-part0\"")) return fake::Reply{"VERDICT: accept\n"};
            ++asked;
            return fake::Reply{read};
        };
        (void)reviewsOfWide(d, 40, 3800, judged, code, {"--context", "ask=all"});
        CHECK_EQ(code, 0);
        CHECK(asked.load() > 0 && answered.load() == asked.load());
        removeTree(d);
        const fs::path e = makeTempDir("module-review-asks-not");
        std::size_t reads = 0;
        const auto plain = reviewsOfWide(e, 12, 3400, [&](const fake::Request&) { ++reads; return fake::Reply{read}; }, code);
        CHECK(code != 0 && reads == 2 && std::ranges::none_of(plain, [](const fake::Request& r) { return r.all().contains("Reading More Of The Run") || r.all().contains("read only, "); }));
        removeTree(e);
        for (const char* wrong : {"ask=some", "asks=all", "ask"}) {
            const fs::path f = makeTempDir("module-context-refused");
            (void)reviewsOfWide(f, 2, 20, [](const fake::Request&) { return fake::Reply{"VERDICT: accept\n"}; }, code, {"--context", wrong});
            CHECK_EQ(code, 64);
            removeTree(f);
        }
    }
    {   // ... and is not accepted while a part is unjudged: that part is asked twice, and the plan is held
        const fs::path d = makeTempDir("module-review-slice-unjudged");
        int code = 0;
        std::atomic<int> cut{0};
        const auto reviews = reviewsOfWide(d, 40, 3800, [&](const fake::Request& r) {
            if (!r.all().contains("This part holds the full cards")) return fake::Reply{"VERDICT: accept\n"};
            ++cut;
            return fake::Reply{.content = "VERDICT: accept\n", .finish = "length"};
        }, code);
        CHECK(code != 0 && !fs::exists(d / "plan.json"));
        CHECK_EQ(cut.load(), 2);
        removeTree(d);
    }
    // A reply cut off is no verdict, nor is one continued past its limit that accepts: its findings are notes, it is no judged round, and two running hold the
    // plan no round judged. The second is asked at low effort: a hosted model reasons whatever it is told.
    for (const auto& [finish, said] : {std::pair{"length", "FINDING | domain | dev-app-alpha | major | the unit is not stated\nVERDICT: revise\n"},
                                       std::pair{"continued", "FINDING | domain | dev-app-alpha | minor | the unit is not stated\nVERDICT: accept\n"},
                                       std::pair{"continued", "FINDING | domain | dev-app-alpha | major | the unit is not stated\n"}}) {
        const fs::path d = makeTempDir("module-review-cut");
        std::atomic<int> reviews{0};
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) return fake::Reply{cards("app-alpha", "dev-app-alpha", "[]", "alpha(n) returns n + 1")};
            if (about(r, "app.beta")) return fake::Reply{cards("app-beta", "dev-app-beta", "[]", "beta(n) returns n * 2")};
            ++reviews;
            CHECK(reviews == 1 ? r.thinking == 1 && r.effort.empty() : r.thinking == 0 && r.effort == "low");
            return fake::Reply{.content = said, .finish = finish};
        });
        auto a = args(d, engine);
        a.push_back("--plan-review");
        CHECK(runLlmPlanner(a) != 0);
        CHECK_EQ(reviews.load(), 2);
        CHECK(!fs::exists(d / "plan.json") && slurp(d / "plan-review.json").contains("the unit is not stated"));
        removeTree(d);
    }
    for (const bool cleared : {true, false}) {   // tennis-haiku-full-1: a review continued past its limit that asks for work is a judged round; it clears no plan
        const fs::path d = makeTempDir("module-review-continued");
        std::atomic<int> reviews{0};
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) return fake::Reply{cards("app-alpha", "dev-app-alpha", "[]", r.all().contains("the unit is not stated") ? "alpha(n) returns n + 1 metres" : "alpha(n) returns n + 1")};
            if (about(r, "app.beta")) return fake::Reply{cards("app-beta", "dev-app-beta", "[]", "beta(n) returns n * 2")};
            if (reviews++ > 0 && cleared) return fake::Reply{"VERDICT: accept\n"};
            return fake::Reply{.content = "FINDING | domain | dev-app-alpha | major | the unit is not stated\nVERDICT: revise\n", .finish = "continued"};
        });
        engine.census = false;
        auto a = args(d, engine);
        a.push_back("--plan-review");
        CHECK_EQ(runLlmPlanner(a) == 0, cleared);
        CHECK_EQ(reviews.load(), 2);   // the same finding again ends the rounds, and nothing whole has cleared the plan
        CHECK_EQ(slurp(d / "plan.json").contains("returns n + 1 metres"), cleared);
        removeTree(d);
    }
    {   // two reviews running that judged nothing, after one that did: the plan is revised to what they found, and reviewed again; once more, and it is held
        for (const bool recovers : {true, false}) {
            const fs::path d = makeTempDir("module-review-unjudged-revised");
            std::atomic<int> reviews{0}, told{0};
            fake::Engine engine([&](const fake::Request& r, int) {
                if (about(r, "app.alpha")) return fake::Reply{cards("app-alpha", "dev-app-alpha", "[]", r.all().contains("the unit is not stated") ? "alpha(n) returns n + 1 metres" : "alpha(n) returns n + 1")};
                if (about(r, "app.beta")) {
                    if (r.all().contains("zero is not covered")) ++told;
                    return fake::Reply{cards("app-beta", "dev-app-beta", "[]", "beta(n) returns n * 2")};
                }
                const int n = reviews++;
                if (n == 0) return fake::Reply{"FINDING | domain | dev-app-alpha | blocking | the unit is not stated\nVERDICT: revise\n"};
                if (n < 3 || !recovers) return fake::Reply{.content = "FINDING | domain | dev-app-beta | major | zero is not covered\n", .finish = "length"};
                return fake::Reply{"VERDICT: accept\n"};
            });
            engine.census = false;
            auto a = args(d, engine);
            a.push_back("--plan-review");
            CHECK_EQ(runLlmPlanner(a) == 0, recovers);
            CHECK_EQ(told.load(), 1);
            CHECK_EQ(reviews.load(), recovers ? 4 : 5);
            removeTree(d);
        }
    }
    {   // what the authors of a revision are shown of each other does not depend on whose reply came first, and a later one is shown an earlier one's revision
        std::vector<std::set<std::string>> asked;
        for (const bool firstSlow : {true, false}) {
            const fs::path d = makeTempDir("module-revision-order");
            std::atomic<int> reviews{0};
            fake::Engine engine([&](const fake::Request& r, int) {
                if (!r.all().contains("# Target Module: ")) return fake::Reply{reviews++ == 0 ? "FINDING | domain | dev-app-left | blocking | `dev-app-left-part0`, `dev-app-left-part1`, `dev-app-right-part2` and `dev-app-right-part3` name no unit\nVERDICT: revise\n" : "VERDICT: accept\n"};
                std::string reply = wideCards(r, 20);
                const bool revision = r.all().contains("name no unit"), first = r.all().contains("# Target Module: app.left.part0\n");
                if (revision)
                    for (std::size_t at = 0; (at = reply.find("f(n) returns n. ", at)) != std::string::npos; at += 24) reply.replace(at, 16, "f(n) returns n metres. ");
                return fake::Reply{.content = reply, .delayMs = revision && first == firstSlow ? 200 : 0};
            });
            engine.census = false;
            auto a = args(d, engine);
            a[std::ranges::find(a, "--slots") - a.begin() + 1] = "2";
            recorded::put(d / "design.md", wideDesign(4));
            a.push_back("--plan-review");
            CHECK_EQ(runLlmPlanner(a), 0);
            auto& revisions = asked.emplace_back();
            for (const auto& r : engine.requests())
                if (r.all().contains("# Contracts you must agree with")) revisions.insert(r.all());
            CHECK_EQ(revisions.size(), std::size_t{4});
            CHECK(std::ranges::any_of(revisions, [](const std::string& all) { return all.substr(all.find("# Contracts you must agree with")).contains("returns n metres"); }));
            removeTree(d);
        }
        CHECK(asked[0] == asked[1]);
    }
    {   // a plan held for want of a review is taken up where it was by the job run again: every reply is given again but the reviews that judged nothing, and
        // what they then find reaches the authors, whatever order the replies of a batch come in
        const fs::path d = makeTempDir("module-review-held-resumed");
        recorded::put(d / "design-brief.md", "Kit: web/app@1\n\nNumbers are whole numbers.\n");
        const auto paid = [&](const fake::Engine& e) {
            auto a = args(d, e);
            a[3] += ",offmachine=1,slots=2";
            a[std::ranges::find(a, "--slots") - a.begin() + 1] = "2";
            a.push_back("--plan-review");
            return a;
        };
        const auto authored = [](const fake::Request& r) {
            const bool first = about(r, "app.alpha");
            const std::string contract = std::string{first ? "alpha(n) returns n + 1" : "beta(n) returns n * 2"} + (r.all().contains("the unit is not stated") ? " metres" : "") +
                                         (r.all().contains("zero is not covered") ? ", zero too" : "");
            return fake::Reply{.content = cards(first ? "app-alpha" : "app-beta", first ? "dev-app-alpha" : "dev-app-beta", "[]", contract), .delayMs = first ? 150 : 0};
        };
        std::atomic<int> reviews{0};
        fake::Engine held([&](const fake::Request& r, int) {
            if (r.all().contains("# Target Module: ")) return authored(r);
            if (reviews++ == 0)
                return fake::Reply{"FINDING | domain | dev-app-alpha, dev-app-beta | blocking | the unit is not stated\nFINDING | brief-errata | brief | major | negative numbers are numbers too\nVERDICT: revise\n"};
            return fake::Reply{.content = "Tracing the calls", .finish = "length"};
        });
        held.census = false;
        CHECK_EQ(runLlmPlanner(paid(held)), 1);
        CHECK_EQ(reviews.load(), 3);
        reviews = 0;
        fake::Engine again([&](const fake::Request& r, int) {
            if (r.all().contains("# Target Module: ")) return authored(r);
            return fake::Reply{reviews++ == 0 ? "PRIOR | F1, F2 | resolved | metres\nFINDING | domain | dev-app-beta | blocking | zero is not covered\nVERDICT: revise\n" : "VERDICT: accept\n"};
        });
        again.census = false;
        CHECK_EQ(runLlmPlanner(paid(again)), 0);
        CHECK_EQ(again.requestCount(), std::size_t{3});   // the review that was wanting, the card it found fault with, and the review of that
        const std::string plan = slurp(d / "plan.json");
        CHECK(plan.contains("alpha(n) returns n + 1 metres") && plan.contains("zero too"));
        removeTree(d);
    }
    {   // what was open is put to the reviewer by an id it keeps, and its answer decides: closed though the card still holds the words quoted, or counted as
        // found though it is not written again (tennis-haiku-full-2)
        const fs::path d = makeTempDir("module-review-answers");
        std::vector<std::string> asked;
        std::atomic<bool> toldById{false};
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) {
                if (r.all().contains("- F1 [domain] ")) toldById = true;
                return fake::Reply{cards("app-alpha", "dev-app-alpha", "[]", r.all().contains("has no unit") ? "alpha(n) returns n + 1 metres" : "alpha(n) returns n + 1")};
            }
            if (about(r, "app.beta")) return fake::Reply{cards("app-beta", "dev-app-beta", "[]", "beta(n) returns n * 2")};
            asked.push_back(r.all());
            if (asked.size() == 1) return fake::Reply{"FINDING | domain | dev-app-alpha | blocking | \"alpha(n) returns n\" has no unit\nVERDICT: revise\n"};
            if (asked.size() == 2) return fake::Reply{"PRIOR | F1 | resolved | metres\nFINDING | domain | dev-app-beta | major | `beta(n)` of zero is not said\nVERDICT: revise\n"};
            return fake::Reply{"PRIOR | F2 | open | still not said\nVERDICT: accept\n"};
        });
        auto a = args(d, engine);
        a.push_back("--plan-review");
        CHECK_EQ(runLlmPlanner(a), 0);
        CHECK(toldById && asked.size() == 3);
        if (asked.size() == 3) {
            CHECK(asked[1].contains("- F1 [blocking|domain] dev-app-alpha: ") && !asked[2].contains("- F1 [") && asked[2].contains("- F2 [major|domain] dev-app-beta: "));
        }
        const std::string review = slurp(d / "plan-review.json");
        CHECK(review.contains("\"answers\":[{\"id\":\"F1\",\"state\":\"resolved\",\"why\":\"metres\"}]") && !review.contains("\"verdict\":\"accept\""));
        CHECK(slurp(d / "planner.json").contains("open major finding on dev-app-beta: F2 [domain]"));
        removeTree(d);
    }
    {   // D5b: when the final review after a clean round is cut off (verdict=none), the plan is held rather than accepting the unreviewed revision
        const fs::path d = makeTempDir("module-review-revision-kept");
        std::atomic<int> reviews{0};
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) return fake::Reply{cards("app-alpha", "dev-app-alpha", "[]", r.all().contains("the unit is not stated") ? "alpha(n) returns n + 1 metres" : "alpha(n) returns n + 1")};
            if (about(r, "app.beta")) return fake::Reply{cards("app-beta", "dev-app-beta", "[]", "beta(n) returns n * 2")};
            if (reviews++ == 0) return fake::Reply{"FINDING | domain | dev-app-alpha | major | the unit is not stated\nVERDICT: revise\n"};
            return fake::Reply{.content = "", .finish = "length"};
        });
        auto a = args(d, engine);
        a.push_back("--plan-review");
        CHECK(runLlmPlanner(a) != 0);
        CHECK(!fs::exists(d / "plan.json"));
        removeTree(d);
    }
    {   // two cards disagree and the finding names both: the one it is filed on changes, the other is not asked, so the two do not swap (tennis-haiku-full-2)
        const fs::path d = makeTempDir("module-findings-swap");
        std::atomic<int> reviews{0}, betaRevised{0}, alphaRevised{0};
        fake::Engine engine([&](const fake::Request& r, int) {
            const bool revising = r.all().contains("# Plan Review Findings");
            if (about(r, "app.alpha")) { alphaRevised += revising; return fake::Reply{cards("app-alpha", "dev-app-alpha", "[]", revising ? "alpha(n) returns `total`" : "alpha(n) returns `sum`")}; }
            if (about(r, "app.beta")) { betaRevised += revising; return fake::Reply{cards("app-beta", "dev-app-beta", "[]", revising ? "beta(n) reads `sum`" : "beta(n) reads `total`")}; }
            return fake::Reply{reviews++ == 0 ? "FINDING | interface | dev-app-alpha | blocking | `dev-app-alpha` returns `sum` and `dev-app-beta` reads `total`. Fix: return `total`\nVERDICT: revise\n"
                                              : "PRIOR | F1 | resolved | returns `total`\nVERDICT: accept\n"};
        });
        engine.census = false;
        auto a = args(d, engine);
        a.push_back("--plan-review");
        CHECK_EQ(runLlmPlanner(a), 0);
        CHECK(alphaRevised == 1 && betaRevised == 0 && reviews == 2);
        const std::string plan = slurp(d / "plan.json");
        CHECK(plan.contains("alpha(n) returns `total`") && plan.contains("beta(n) reads `total`"));
        {
            const auto desk = FindingDesk::open(d, "plan");
            CHECK(desk && desk->session().outcome == "accepted" && desk->all().size() == 1 && desk->all()[0].state == sub0canvas::ItemState::verified);
        }
        removeTree(d);
    }
    {   // a plan held for its findings is planned anew by the job run again, unless it is given more rounds: then it goes on from what was found
        const fs::path d = makeTempDir("module-findings-held");
        std::atomic<int> authored{0}, reviews{0};
        std::atomic<bool> mends{false};
        std::string shown;
        fake::Engine engine([&](const fake::Request& r, int) {
            if (r.all().contains("# Target Module: ")) {
                ++authored;
                if (about(r, "app.beta")) return fake::Reply{cards("app-beta", "dev-app-beta", "[]", "beta(n) returns n * 2")};
                return fake::Reply{cards("app-alpha", "dev-app-alpha", "[]", mends && r.all().contains("F1 [domain]") && r.all().contains("the result is in metres") ? "alpha(n) returns n + 1 metres" : "alpha(n) returns n + 1")};
            }
            if (!r.all().contains("VERDICT:")) return fake::Reply{mends ? "DECISION | the result is in metres\n" : "no decision"};
            ++reviews;
            if (mends) { shown = r.all(); return fake::Reply{"PRIOR | F1 | resolved | metres\nVERDICT: accept\n"}; }   // its author had left it as it was, on the same words: whoever rules is asked
            return fake::Reply{"FINDING | domain | dev-app-alpha | blocking | the unit is not stated\nVERDICT: revise\n"};
        });
        engine.census = false;
        auto a = args(d, engine);
        a.push_back("--plan-review");
        CHECK_EQ(runLlmPlanner(a), 1);
        CHECK_EQ(FindingDesk::open(d, "plan")->session().outcome, std::string{"held"});
        mends = true;
        authored = reviews = 0;
        const fs::path copy = d.parent_path() / (d.filename().string() + "-copy");   // a run goes on from a copy of its directory too: how two settings are compared from one review
        fs::rename(d, copy);
        a = args(copy, engine);
        a.insert(a.end(), {"--plan-review", "--resume-held", "2"});
        CHECK_EQ(runLlmPlanner(a), 0);
        CHECK(authored == 1 && reviews == 1 && shown.contains("# Settled Findings\n- F1 dev-app-alpha: the unit is not stated: ruled: the result is in metres"));
        CHECK(slurp(copy / "plan.json").contains("returns n + 1 metres"));
        CHECK_EQ(runLlmPlanner(a), 1);   // it was accepted: there is nothing held to give rounds to
        removeTree(copy);
    }
    {   // `findings.carry=localised`: once a round brings as many blocking findings as it closes, what one module can put right by itself is asked of it once more and
        // goes on with the plan, to its author and its tester; what another module has a part in holds the plan; and by default nothing is carried
        const auto planned = [&](const fs::path& d, const std::string& second, const std::vector<std::string>& more, int& reviews) {
            fake::Engine engine([&](const fake::Request& r, int) { return r.all().contains("VERDICT:") || r.all().contains("# Target Module: ") ? tradingReview(r, second) : fake::Reply{"no decision"}; });
            engine.census = false;
            auto a = args(d, engine);
            a.insert(a.end(), {"--plan-review", "--max-plan-reviews", "4"});
            a.insert(a.end(), more.begin(), more.end());
            const int code = runLlmPlanner(a);
            reviews = 0;
            for (const auto& r : engine.requests()) reviews += r.all().contains("VERDICT:") && !r.all().contains("# Target Module: ");
            return code;
        };
        const fs::path d = makeTempDir("module-findings-carried");
        int reviews = 0;
        CHECK_EQ(planned(d, "the sign of zero is not said. Fix: say it", {"--findings", "carry=localised"}, reviews), 0);
        CHECK_EQ(reviews, 2);
        const auto plan = Plan::fromJson(slurp(d / "plan.json"));
        CHECK(plan && plan->find("dev-app-alpha")->card.contract.contains("never minus zero"));   // its author was asked before it was carried
        const auto of = [&](const char* node) { return carriedBy(d, node).value_or(std::vector<FindingRecord>(9)).size(); };
        CHECK(of("dev-app-alpha") == 1 && of("dev-app-alpha.input") == 1 && of("dev-app-beta") == 0 && of("test-app-alpha") == 0);
        CHECK(slurp(d / "planner.json").contains("carried into the work"));
        {   // what a module may put right by itself: an import from a file it depends on already is its own to add, a change to that file or a file of any other is not
            const std::vector<planning::PlanReviewRound> rounds;
            const std::string brief;
            planning::PlanFindings findings{std::move(*FindingDesk::read(d, "plan")), d, rounds, brief};
            findings.now(*plan, {"app.alpha", "app.beta"});
            const auto own = [&](const char* item, const char* text) { return findings.localised({"interface", item, "blocking", text}); };
            CHECK(own("dev-app-beta", "it calls zero out, `dev-app-alpha` does not. Fix: use alpha(n), with `alpha` added to the import from './app-alpha.js'"));
            CHECK(!own("dev-app-beta", "Fix: src/app-alpha.js must return zero") && !own("dev-app-beta", "Fix: `dev-app-alpha` returns zero"));
            CHECK(!own("dev-app-alpha", "Fix: add `beta` to the import from './app-beta.js'"));   // it does not depend on that one: whoever orders the work has to
        }
        long tests = 0;
        const auto card = [&](const char* id) { return agent::buildCard(d, *plan, *plan->find(id), id, "baseline", tests, 100000); };
        if (plan) {
            CHECK(card("dev-app-alpha").contains("the sign of zero is not said") && card("dev-app-alpha").contains("build the behaviour as corrected here"));
            CHECK(card("test-app-alpha").contains("the sign of zero is not said") && card("test-app-alpha").contains("your tests check the behaviour as corrected here"));
            CHECK(!card("dev-app-beta").contains("the sign of zero") && !card("dev-app-alpha").contains("the unit is not stated"));
        }
        removeTree(d);

        {   // a major finding is carried beside the blocking one, and where nothing blocking is left too; by default it is only listed
            const auto majors = [&](const std::vector<std::string>& more, bool blocks) {
                const fs::path at = makeTempDir("module-findings-majors");
                std::atomic<int> judged{0};
                fake::Engine engine([&](const fake::Request& r, int) {
                    const std::string all = r.all();
                    const int turn = all.contains("# Target Module: ") ? 0 : ++judged;
                    if (about(r, "app.alpha")) return fake::Reply{cards("app-alpha", "dev-app-alpha", "[]", all.contains("no unit") ? "alpha(n) returns n + 1 metres" : "alpha(n) returns n + 1")};
                    if (about(r, "app.beta")) return fake::Reply{cards("app-beta", "dev-app-beta", "[]", all.contains("never starts") ? "beta(n) starts, then returns n * 2" : "beta(n) returns n * 2")};
                    if (turn > 1) return fake::Reply{std::string{"PRIOR | F1 | open | as before\nPRIOR | F2 | open | it "} + "never starts\nVERDICT: revise\n"};
                    return fake::Reply{std::string{"FINDING | domain | dev-app-alpha | "} + (blocks ? "blocking" : "major") + " | no unit is said\nFINDING | domain | dev-app-beta | major | the serve never starts\nVERDICT: revise\n"};
                });
                engine.census = false;
                auto a = args(at, engine);
                a.insert(a.end(), {"--plan-review", "--max-plan-reviews", "3"});
                a.insert(a.end(), more.begin(), more.end());
                const int code = runLlmPlanner(a);
                const std::size_t alphas = carriedBy(at, "dev-app-alpha")->size(), betas = carriedBy(at, "dev-app-beta")->size();
                removeTree(at);
                return std::vector<std::size_t>{static_cast<std::size_t>(code), alphas, betas};
            };
            CHECK((majors({"--findings", "carry=localised"}, true) == std::vector<std::size_t>{0, 1, 1}));
            CHECK((majors({"--findings", "carry=localised"}, false) == std::vector<std::size_t>{0, 1, 1}));
            CHECK((majors({}, false) == std::vector<std::size_t>{0, 0, 0}));
        }

        {   // a round found nothing blocking and the next finds that its plan had a fault all along (tennis-haiku-full-3, rounds 4 and 5): the later plan, whose faults
            // are the ones on record, goes on with it carried, not the earlier one
            const fs::path at = makeTempDir("module-findings-missed");
            fake::Engine engine([&](const fake::Request& r, int) {
                const std::string all = r.all();
                if (about(r, "app.alpha")) return fake::Reply{cards("app-alpha", "dev-app-alpha", "[]", all.contains("no unit") ? "alpha(n) returns n + 1 metres" : "alpha(n) returns n + 1")};
                if (about(r, "app.beta")) return fake::Reply{cards("app-beta", "dev-app-beta", "[]", "beta(n) returns n * 2")};
                if (!all.contains("metres")) return fake::Reply{"FINDING | domain | dev-app-alpha | major | no unit is said\nVERDICT: revise\n"};
                return fake::Reply{"PRIOR | F1 | resolved | metres\nFINDING | domain | dev-app-beta | blocking | \"beta(n) returns n * 2\" is wrong for zero\nVERDICT: revise\n"};
            });
            engine.census = false;
            auto a = args(at, engine);
            a.insert(a.end(), {"--plan-review", "--findings", "carry=localised"});
            CHECK_EQ(runLlmPlanner(a), 0);
            CHECK(slurp(at / "plan.json").contains("n + 1 metres") && carriedBy(at, "dev-app-beta")->size() == 1 && carriedBy(at, "dev-app-alpha")->empty());
            removeTree(at);
        }

        const fs::path other = makeTempDir("module-findings-not-carried");
        CHECK_EQ(planned(other, "zero differs. Fix: `dev-app-beta` must take minus zero", {"--findings", "carry=localised"}, reviews), 1);
        CHECK(reviews == 2 && carriedBy(other, "dev-app-alpha")->empty());
        removeTree(other);

        const fs::path plain = makeTempDir("module-findings-default");
        CHECK_EQ(planned(plain, "the sign of zero is not said. Fix: say it", {}, reviews), 1);
        CHECK(reviews == 2 && carriedBy(plain, "dev-app-alpha")->empty());
        CHECK_EQ(planned(plain, "x", {"--findings", "carry=all"}, reviews), 64);
        removeTree(plain);
    }
    {   // `findings.revise=edits`: a revision says which words change and every other word stays; an edit that quotes nothing of the card is refused by name, and the
        // cards stay as they were until it is given again
        const fs::path d = makeTempDir("module-findings-edits");
        std::vector<fake::Request> revisions;
        fake::Engine engine([&](const fake::Request& r, int) {
            if (r.all().contains("# Target Module: ")) {
                if (!r.all().contains("# Plan Review Findings"))
                    return fake::Reply{about(r, "app.alpha") ? cards("app-alpha", "dev-app-alpha", "[]", "alpha(n) returns \\\"n + 1\\\". It keeps no state.") : cards("app-beta", "dev-app-beta", "[]", "beta(n) returns n * 2")};
                revisions.push_back(r);
                if (revisions.size() == 1) return fake::Reply{"REPLACE | dev-app-alpha | returns n plus one | returns metres\nREPLACE | dev-app-alpha | f(1) is 2 | f(1) is 2 metres\n"};
                return fake::Reply{"REPLACE | dev-app-alpha | returns \\\"n + 1\\\" | returns \\\"n + 1\\\" metres\nREPLACE | src/app-alpha.js | not implemented | not written\n"};
            }
            return fake::Reply{r.all().contains("- F1 [") ? "PRIOR | F1 | resolved | metres\nVERDICT: accept\n" : "FINDING | domain | dev-app-alpha | blocking | the unit is not stated\nVERDICT: revise\n"};
        });
        engine.census = false;
        auto a = args(d, engine);
        a.insert(a.end(), {"--plan-review", "--findings", "revise=edits"});
        CHECK_EQ(runLlmPlanner(a), 0);
        CHECK_EQ(revisions.size(), std::size_t{2});
        CHECK(!revisions.empty() && revisions[0].last().contains("REPLACE | <item id, or the path of a stub>") && !revisions[0].last().contains("Amend them; keep what no finding touches"));
        CHECK(revisions.size() == 2 && revisions[1].last().contains("returns n plus one") && !revisions[1].last().contains("f(1) is 2 metres;"));
        const auto plan = Plan::fromJson(slurp(d / "plan.json"));
        CHECK(plan && plan->find("dev-app-alpha")->card.contract == "alpha(n) returns \"n + 1\" metres. It keeps no state.");
        CHECK((plan && plan->find("dev-app-alpha")->card.examples == std::vector<std::string>{"f(1) is 2", "f(2) is 3", "f(0) is 1"}));   // the refused reply left nothing behind
        CHECK(plan && std::ranges::any_of(plan->scaffold, [](const PlanFile& f) { return f.path == "src/app-alpha.js" && f.content.contains("not written"); }));
        removeTree(d);
    }
    {   // `findings.review=changed`: after a round with a blocking finding the reviewer reads what changed and what is around it, and the whole plan once more before
        // it is accepted; and `replay plan` goes on from a round of that run, in a copy, with another setting
        const fs::path d = makeTempDir("module-findings-changed");
        const auto script = [](const fake::Request& r) {
            const std::string all = r.all();
            if (all.contains("# Target Module: ")) {
                std::string made = wideCards(r, 20);
                if (all.contains("the unit is not stated")) made.replace(made.find("returns n."), 10, "returns m.");
                if (all.contains("the unit is not stated")) made.replace(made.rfind("returns n."), 10, "returns m.");
                return fake::Reply{made};
            }
            return fake::Reply{all.contains("- F1 [") ? "PRIOR | F1 | resolved | metres\nVERDICT: accept\n" : all.contains("returns m.") ? "VERDICT: accept\n"
                                                      : "FINDING | domain | dev-app-left-part1 | blocking | the unit is not stated\nVERDICT: revise\n"};
        };
        fake::Engine engine([&](const fake::Request& r, int) { return script(r); });
        engine.census = false;
        auto a = args(d, engine);
        recorded::put(d / "design.md", wideDesign(6));
        a.insert(a.end(), {"--plan-review", "--findings", "review=changed"});
        CHECK_EQ(runLlmPlanner(a), 0);
        std::vector<std::string> read;
        for (const auto& r : engine.requests())
            if (!r.all().contains("# Target Module: ")) read.push_back(r.all());
        CHECK_EQ(read.size(), std::size_t{3});
        if (read.size() == 3) {
            CHECK(!read[0].contains("This Review Is Of What Changed") && read[1].contains("This Review Is Of What Changed") && !read[2].contains("This Review Is Of What Changed"));
            CHECK(!read[1].contains("- dev-app-left-part1 | ") && read[1].contains("- dev-app-left-part0 | ") && !read[2].contains("- dev-app-left-part0 | ") && read[1].size() < read[2].size());
        }
        CHECK(slurp(d / "plan-review.json").contains("\"changed\":["));

        const std::string segment = slurp(d / "store" / "segments" / "findings-plan.ndjson"), was = slurp(d / "plan.json"), review = slurp(d / "plan-review.json");
        PlanReplayOptions o;
        o.dir = d;
        o.out = d.parent_path() / (d.filename().string() + "-arm");
        o.rounds = 2;
        CHECK_EQ(replayPlan(o), 0);
        const std::size_t before = 6 + 3;
        const auto all = engine.requests();
        CHECK_EQ(all.size(), before + 1 + 2);   // the run: six authors, a revision and three reviews; the arm: the revision again and one review of the whole plan
        CHECK(!all.back().all().contains("This Review Is Of What Changed") && all.back().all().contains("- F1 ["));
        CHECK(slurp(o.out / "plan.json").contains("returns m.") && !slurp(o.out / "plan-review.json").contains("\"changed\""));
        CHECK(slurp(d / "store" / "segments" / "findings-plan.ndjson") == segment && slurp(d / "plan.json") == was && slurp(d / "plan-review.json") == review);
        CHECK_EQ(replayPlan(o), 2);   // the arm is there already
        o.out = d.parent_path() / (d.filename().string() + "-none");
        o.after = 7;
        CHECK(replayPlan(o) == 2 && !fs::exists(o.out));
        removeTree(d.parent_path() / (d.filename().string() + "-arm"));
        removeTree(d);
    }
    {   // a minor finding goes to its card's author when the card is written again anyway, and the next review is asked about it; one on a card nothing else is
        // wrong with sends nobody back, and is left open on record (calc-haiku-full-25: six of them reached no author and no report)
        const fs::path d = makeTempDir("module-minor-alongside");
        fake::Engine engine([](const fake::Request& r, int) {
            const std::string all = r.all();
            if (about(r, "app.alpha")) return fake::Reply{cards("app-alpha", "dev-app-alpha", "[]", all.contains("- F1 [") || all.contains("F1 [domain]") ? "alpha(n) returns n + 1 metres" : "alpha(n) returns n + 1")};
            if (about(r, "app.beta")) return fake::Reply{cards("app-beta", "dev-app-beta", "[]", "beta(n) returns n * 2")};
            if (all.contains("- F1 [")) return fake::Reply{"PRIOR | F1 | resolved | metres\nPRIOR | F2 | resolved | `n + 1 metres`\nVERDICT: accept\n"};
            return fake::Reply{"FINDING | domain | dev-app-alpha | blocking | the unit is not stated\nFINDING | domain | dev-app-alpha | minor | the name of the unit is not spelt out\n"
                               "FINDING | domain | dev-app-beta | minor | twice could be said as a word\nVERDICT: revise\n"};
        });
        engine.census = false;
        auto a = args(d, engine);
        a.push_back("--plan-review");
        CHECK_EQ(runLlmPlanner(a), 0);
        const auto requests = engine.requests();
        CHECK_EQ(requests.size(), std::size_t{5});   // two authors, a review, one revision and its review
        if (requests.size() == 5) {
            CHECK(about(requests[3], "app.alpha") && requests[3].all().contains("[minor] ") && requests[3].all().contains("F2 [domain] the name of the unit is not spelt out"));
            CHECK(!requests[3].all().contains("twice could be said"));
            CHECK(requests[4].all().contains("- F2 [minor|domain] dev-app-alpha: ") && !requests[4].all().contains("- F3 ["));
        }
        const auto left = leftOpen(d);
        CHECK(left && left->size() == 1 && left->front().id == "F3" && left->front().first().text.contains("twice could be said"));
        removeTree(d);
    }
#ifndef _WIN32
    {   // a planning job killed after any entry of the desk and run again ends as one that was not: the same plan, and the same standing of every finding
        const auto script = [](const fake::Request& r) {
            const std::string all = r.all();
            const auto has = [&](std::string_view text) { return all.contains(text); };
            const bool revising = has("# Plan Review Findings");
            if (about(r, "app.alpha")) return fake::Reply{cards("app-alpha", "dev-app-alpha", "[]", revising || has("alpha(n) returns n + 1 metres") ? "alpha(n) returns n + 1 metres" : "alpha(n) returns n + 1")};
            if (about(r, "app.beta")) {
                if (has("shown in full")) return fake::Reply{"DISPUTE | F2 | the request names no format\n" + cards("app-beta", "dev-app-beta", "[]", "beta(n) returns n * 2")};
                return fake::Reply{cards("app-beta", "dev-app-beta", "[]", "beta(n) returns n * 2")};
            }
            if (about(r, "app.gamma")) return fake::Reply{cards("app-gamma", "dev-app-gamma", "[]", "gamma() returns 0")};
            if (!has("- F1 [")) {
                if (has("n + 1 metres")) return fake::Reply{"VERDICT: accept\n"};
                return fake::Reply{"FINDING | domain | dev-app-alpha | blocking | the unit is not stated\nFINDING | domain | dev-app-beta | major | the value is not shown in full\n"
                                   "FINDING | brief-errata | brief | major | negative numbers are numbers too\nREPLACE | whole numbers | numbers\n"
                                   "FINDING | coverage | dev-app-beta | blocking | unowned: nothing keeps the total; a `dev-app-gamma` card is needed\n"
                                   "FINDING | domain | dev-app-alpha | minor | the name of the unit is not spelt out\nVERDICT: revise\n"};
            }
            return fake::Reply{std::string{"PRIOR | F1 | "} + (has("n + 1 metres") ? "resolved | metres" : "open | no unit yet") +
                               "\nPRIOR | F2 | withdrawn | the request names no format\nPRIOR | F4 | resolved | `dev-app-gamma`\nPRIOR | F5 | resolved | `n + 1 metres`\nVERDICT: accept\n"};
        };
        struct Ending { int code = -1; std::string plan, brief; std::vector<std::string> findings; std::size_t entries = 0; };
        // Runs the planner in a child that stops at the `last`th entry (0: never), then once more here if it did.
        const auto run = [&](std::size_t last, const std::function<fake::Reply(const fake::Request&)>& script, const std::vector<std::string>& more, bool review = true) {
            const fs::path d = makeTempDir("module-findings-killed");
            fake::Engine engine([&](const fake::Request& r, int) { return script(r); });
            engine.census = false;
            auto a = args(d, engine);
            recorded::put(d / "design-brief.md", "Kit: web/app@1\n\nThey are whole numbers.\n");
            if (review) a.push_back("--plan-review");
            a.insert(a.end(), more.begin(), more.end());
            Ending out;
            if (last > 0) {
                std::fflush(nullptr);
                const pid_t child = fork();
                if (child == 0) {
                    std::size_t told = 0;
                    onFindingEntry([&](const std::string&) { if (++told == last) _exit(9); });
                    _exit(runLlmPlanner(a) == 0 ? 0 : 1);
                }
                int status = 0;
                CHECK(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 9);
            }
            onFindingEntry([&](const std::string&) { ++out.entries; });
            out.code = runLlmPlanner(a);
            onFindingEntry({});
            out.plan = slurp(d / "plan.json");
            out.brief = slurp(d / "design-brief.md");
            {
                const auto desk = FindingDesk::open(d, "plan");
                CHECK(desk.has_value());
                if (desk)
                    for (const FindingRecord& record : desk->all()) {
                        std::string line = record.id + " " + std::to_string(static_cast<int>(record.state));
                        for (const ToldEntry& told : record.history) line += "; " + desk->causeOf(told.entry) + " " + std::string{toString(told.entry.event)} + (told.refusal ? " refused" : "");
                        out.findings.push_back(std::move(line));
                    }
            }
            removeTree(d);
            return out;
        };
        const Ending whole = run(0, script, {});
        CHECK_EQ(whole.code, 0);
        CHECK(whole.findings.size() == 5 && whole.entries >= 16 && whole.plan.contains("dev-app-gamma") && whole.plan.contains("n + 1 metres") && whole.brief.contains("They are numbers."));
        for (std::size_t last = 1; last <= whole.entries; ++last) {
            const Ending resumed = run(last, script, {});
            CHECK_EQ(resumed.code, 0);
            CHECK_EQ(resumed.plan, whole.plan);
            CHECK_EQ(resumed.brief, whole.brief);
            CHECK_EQ(resumed.findings, whole.findings);
            for (std::size_t i = 0; i < resumed.findings.size() && resumed.findings != whole.findings; ++i)
                std::println("killed at entry {}: {}\n  against {}", last, resumed.findings[i], i < whole.findings.size() ? whole.findings[i] : "none");
            CHECK_EQ(resumed.entries, whole.entries - last);
        }
        // the same of a plan that is accepted with a finding carried
        const auto trading = [](const fake::Request& r) { return tradingReview(r, "the sign of zero is not said. Fix: say it"); };
        const std::vector<std::string> carries{"--findings", "carry=localised"};
        const Ending carried = run(0, trading, carries);
        CHECK(carried.code == 0 && carried.findings.size() == 2 && carried.findings[1].contains("/carry/F2"));
        for (std::size_t last = 1; last <= carried.entries; ++last) {
            const Ending resumed = run(last, trading, carries);
            CHECK_EQ(resumed.code, 0);
            CHECK_EQ(resumed.plan, carried.plan);
            CHECK_EQ(resumed.findings, carried.findings);
        }
        // ... and of one that polish leaves something to say of
        const auto polishing = [](const fake::Request& r) {
            const std::string all = r.all();
            if (about(r, "app.alpha")) return fake::Reply{cards("app-alpha", "dev-app-alpha", "[]", all.contains("[polish:") ? "alpha(n) returns n + 1, the result" : "alpha(n) returns n + 1")};
            if (about(r, "app.beta")) return fake::Reply{cards("app-beta", "dev-app-beta", "[]", "beta(n) returns n * 2")};
            if (!all.contains("# Accepted Plan")) return fake::Reply{"FINDING | domain | dev-app-beta | minor | twice could be said as a word\nVERDICT: accept\n"};
            if (all.contains("the result")) return fake::Reply{"FINDING | domain | dev-app-alpha | minor | one is a number\nFINDING | domain | dev-app-beta | minor | so is two\nVERDICT: revise\n"};
            return fake::Reply{"FINDING | testability | dev-app-alpha | major | name what comes back\nVERDICT: revise\n"};
        };
        const std::vector<std::string> polishes{"--plan-polish"};
        const Ending polished = run(0, polishing, polishes);
        CHECK(polished.code == 0 && polished.findings.size() == 3 && polished.plan.contains("the result"));
        for (std::size_t last = 1; last <= polished.entries; ++last) {
            const Ending resumed = run(last, polishing, polishes);
            CHECK_EQ(resumed.code, 0);
            CHECK_EQ(resumed.plan, polished.plan);
            CHECK_EQ(resumed.findings, polished.findings);
        }
        // `context.ask=all`: an author reads the design of another module, is told that what it looks for was never decided, says so, and the module's owner is
        // handed it; and all of it is the same wherever the job is stopped.
        const std::vector<std::string> asks{"--context", "ask=all"};
        const auto asking = [](const fake::Request& r) {
            const std::string all = r.all();
            const auto has = [&](std::string_view text) { return all.contains(text); };
            if (about(r, "app.alpha")) {
                if (has("`LIMIT` is 9")) return fake::Reply{cards("app-alpha", "dev-app-alpha", "[]", "alpha(n) returns n + 1, at most LIMIT")};
                if (!r.last().contains("Now write your cards.")) return fake::Reply{"I need these.\n=== READ: @design/app.beta.md ===\n=== READ: @design/limits.md ===\n"};
                const bool told = r.last().contains("beta doubles") && r.last().contains("nobody has recorded it") && r.last().contains("`MISSING | <module id> | <name, meaning and unit>`");
                return fake::Reply{cards("app-alpha", "dev-app-alpha", "[]", told ? "alpha(n) returns n + 1, at most LIMIT" : "alpha(n) was told nothing") + "MISSING | app.beta | LIMIT, the largest result, a number\n"};
            }
            if (about(r, "app.beta")) return fake::Reply{cards("app-beta", "dev-app-beta", "[]", has("`dev-app-alpha` needs from this module") && has("LIMIT, the largest result") ? "beta(n) returns n * 2; `LIMIT` is 9" : "beta(n) returns n * 2")};
            return fake::Reply{"VERDICT: accept\n"};
        };
        const Ending asked = run(0, asking, asks);
        CHECK(asked.code == 0 && asked.plan.contains("at most LIMIT") && asked.plan.contains("`LIMIT` is 9") && !asked.plan.contains("was told nothing"));
        CHECK(asked.findings.size() == 1 && asked.findings.front().contains("asked-value") && asked.findings.front().contains("/close/"));
        for (std::size_t last = 1; last <= asked.entries; ++last) {
            const Ending resumed = run(last, asking, asks);
            CHECK_EQ(resumed.code, 0);
            CHECK_EQ(resumed.plan, asked.plan);
            CHECK_EQ(resumed.findings, asked.findings);
        }
        // ... and of what the harness finds itself, before a review, in one and after it: a value asked for, a stub that holds logic, one that does not parse, and a
        // call an author says is none. Each is on record under one id, told once, and closed by the check that passed or by its author's word.
        const auto checking = [](const fake::Request& r) {
            const std::string all = r.all();
            const auto has = [&](std::string_view text) { return all.contains(text); };
            if (about(r, "app.alpha")) {
                std::string made = cards("app-alpha", "dev-app-alpha", "[]", has("STEP, the amount") || has("STEP = 1") ? "alpha(n) returns n + STEP; STEP = 1" : "alpha(n) returns n + 1");
                if (!has("[stub-with-logic]") && (has("a += 1") || !has("# Your Previous Cards"))) made.replace(made.find("throw new Error('not implemented');"), 35, "let a = n; a += 1; a -= 1; return a;");
                if (has("[stub-with-logic]")) made += "=== FILE: src/more.js ===\nexport function more( {\n=== END FILE ===\n";
                if (has("[stub-parse]")) made += "=== FILE: src/more.js ===\nexport function more() {}\n=== END FILE ===\n";
                return fake::Reply{made};
            }
            if (about(r, "app.beta"))
                return fake::Reply{(has("[unmet-call]") ? "DISPUTE | app.alpha.missing() | a word of the request\n" : "") + cards("app-beta", "dev-app-beta", "[]", "beta(n) returns n * 2 and calls app.alpha.missing()") +
                                   (has("# Your Previous Cards") ? "" : "MISSING | app.alpha | STEP, the amount added\n")};
            return fake::Reply{"VERDICT: accept\n"};
        };
        for (const bool review : {false, true}) {
            const Ending checked = run(0, checking, {}, review);
            CHECK_EQ(checked.code, 0);
            CHECK(checked.plan.contains("STEP = 1") && checked.plan.contains("more() {}") && !checked.plan.contains("a += 1"));
            const auto ends = [&](std::string_view cause) { return std::ranges::count_if(checked.findings, [&](const std::string& line) { return line.contains(cause); }); };
            CHECK_EQ(checked.findings.size(), std::size_t{4});
            CHECK_EQ(ends("/close/"), 3);
            CHECK_EQ(ends("/taken-back/"), 1);
            CHECK(std::ranges::none_of(checked.findings, [](const std::string& line) { return line.contains("refused"); }));
            for (const std::string& line : checked.findings) std::println("checked (review {}): {}", review, line);
            for (std::size_t last = 1; last <= checked.entries; ++last) {
                const Ending resumed = run(last, checking, {}, review);
                CHECK_EQ(resumed.code, 0);
                CHECK_EQ(resumed.plan, checked.plan);
                CHECK_EQ(resumed.findings, checked.findings);
                for (std::size_t i = 0; i < resumed.findings.size() && resumed.findings != checked.findings; ++i)
                    std::println("killed at entry {} (review {}): {}\n  against {}", last, review, resumed.findings[i], i < checked.findings.size() ? checked.findings[i] : "none");
            }
        }
    }
#endif
    const std::string alpha = cards("app-alpha", "dev-app-alpha", "[]", "alpha(n) returns n + 1");
    const std::string beta = cards("app-beta", "dev-app-beta", "[\"test-app-beta\",\"dev-app-alpha\"]", "beta(n) returns n * 2");
    {   // an id that is no id and dependencies that go round are the harness's to set: no card is refused for them
        const fs::path d = makeTempDir("module-cards-owned");
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) return fake::Reply{cards("app-alpha", "dev-the product that already exists", "[\"dev-app-beta\",\"test-app-alpha\"]", "alpha(n) returns n + 1")};
            return fake::Reply{beta};
        });
        CHECK_EQ(runLlmPlanner(args(d, engine)), 0);
        CHECK_EQ(engine.requestCount(), std::size_t{2});
        // a card's author is shown the supplied files' signatures, as the workers its card binds are (calc-haiku-11: createDom and startServer by name only)
        CHECK(engine.requests()[0].last().contains("openPage({ root = process.cwd()") && engine.requests()[0].last().contains("Makes the element and returns it"));
        const auto plan = Plan::fromJson(slurp(d / "plan.json"));
        CHECK(plan && plan->find("dev-app-alpha") && plan->find("dev-app-alpha")->deps == std::vector<std::string>{"test-app-alpha"});
        CHECK(plan && plan->find("dev-app-alpha")->files == std::vector<std::string>{"src/app-alpha.js"});
        removeTree(d);
    }
    {   // one contract a module: the developer card's is the test card's, whatever each was written with; and what an author says another module does not
        // state is asked of that module's author, who is shown it
        const fs::path d = makeTempDir("module-cards-asked");
        std::string once = beta + "MISSING | app.alpha | STEP, the amount added, in units\n";
        const auto item = once.find("beta(n) returns n * 2");   // the test card's own copy, written apart
        once.replace(item, 21, "beta(n) halves it");
        fake::Engine engine([&](const fake::Request& r, int) { return fake::Reply{about(r, "app.alpha") ? alpha : once}; });
        CHECK_EQ(runLlmPlanner(args(d, engine)), 0);
        const auto requests = engine.requests();
        CHECK_EQ(requests.size(), std::size_t{3});
        CHECK(requests.size() == 3 && about(requests[2], "app.alpha") && requests[2].last().contains("`dev-app-beta` needs from this module") &&
              requests[2].last().contains("STEP, the amount added, in units"));
        const auto plan = Plan::fromJson(slurp(d / "plan.json"));
        CHECK(plan && plan->find("dev-app-beta")->card.contract == "beta(n) returns n * 2");
        // the test card says whose contract it holds, so that "write this file only" in it is never read as the test author's (calc-haiku-full-16)
        CHECK(plan && plan->find("test-app-beta")->card.contract ==
                          "What follows is the contract of `dev-app-beta`, which writes `src/app-beta.js`, `index.html`. You write only `tests/app-beta.test.mjs`, the tests of that contract.\n\nbeta(n) returns n * 2");
        removeTree(d);
    }
    {   // ... and so is what a revision asks for, on a later round; one that no module has is on record, and nobody is asked
        const fs::path d = makeTempDir("module-cards-asked-late");
        std::atomic<int> alphaAsked{0}, reviews{0};
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) { ++alphaAsked; return fake::Reply{r.all().contains("STEP, the amount") ? cards("app-alpha", "dev-app-alpha", "[]", "alpha(n) returns n + STEP; STEP = 1") : alpha}; }
            if (about(r, "app.beta")) return fake::Reply{r.all().contains("F1 [domain]") ? cards("app-beta", "dev-app-beta", "[]", "beta(n) returns n * 2 metres") + "MISSING | app.alpha | STEP, the amount added\nMISSING | app.gamma | the colour\n" : beta};
            return fake::Reply{reviews++ == 0 ? "FINDING | domain | dev-app-beta | blocking | the unit is not stated\nVERDICT: revise\n" : "PRIOR | F1 | resolved | metres\nVERDICT: accept\n"};
        });
        auto a = args(d, engine);
        a.push_back("--plan-review");
        CHECK_EQ(runLlmPlanner(a), 0);
        CHECK_EQ(alphaAsked.load(), 2);
        CHECK(slurp(d / "plan.json").contains("STEP = 1"));
        {
            const auto desk = FindingDesk::open(d, "plan");
            CHECK(desk && desk->all().size() == 3);
            if (desk)
                for (const FindingRecord& record : desk->all()) CHECK(isOpen(record) == record.first().text.contains("the colour"));
        }
        removeTree(d);
    }
    {   // a module whose card cannot be made costs that module only: the other is kept for the next run, and the refused reply is shown back to its author
        const fs::path d = makeTempDir("module-cards-kept");
        fake::Engine engine([&](const fake::Request& r, int) { return about(r, "app.alpha") ? fake::Reply{"I cannot do that."} : fake::Reply{beta}; });
        CHECK(runLlmPlanner(args(d, engine)) != 0);
        const auto requests = engine.requests();
        std::size_t betaAsked = 0;
        bool shownItsReply = false;
        for (const auto& r : requests) {
            if (about(r, "app.beta")) ++betaAsked;
            else if (r.messages.size() == 4) shownItsReply = r.messages[2].first == "assistant" && r.messages[2].second == "I cannot do that.";
        }
        CHECK_EQ(betaAsked, std::size_t{1});   // authored although the module before it failed
        CHECK(shownItsReply);
        fake::Engine second([&](const fake::Request&, int) { return fake::Reply{alpha}; });
        CHECK_EQ(runLlmPlanner(args(d, second)), 0);
        CHECK_EQ(second.requestCount(), std::size_t{1});   // only the failed module is asked again
        removeTree(d);
    }
    {   // the checks every plan is held to are run here too, and what they name goes back to that module's author
        const fs::path d = makeTempDir("module-cards-checked");
        const std::string logic = alpha.substr(0, alpha.find("export function")) + "export function alpha(n) { let a = n; a += 1; a *= 1; return a; }\n=== END FILE ===\n";
        std::atomic<int> alphaAsked{0};
        fake::Engine engine([&](const fake::Request& r, int) {
            if (!about(r, "app.alpha")) return fake::Reply{beta};
            return fake::Reply{alphaAsked++ == 0 ? logic : alpha};
        });
        CHECK_EQ(runLlmPlanner(args(d, engine)), 0);
        CHECK_EQ(alphaAsked.load(), 2);
        CHECK(slurp(d / "plan.json").find("a *= 1") == std::string::npos);
        removeTree(d);
    }
    {   // once nothing blocking is left, the rest gets one round of revision and no more, however the major findings move about
        const fs::path d = makeTempDir("module-cards-converged");
        std::atomic<int> reviews{0};
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) return fake::Reply{alpha};
            if (about(r, "app.beta")) return fake::Reply{beta};
            const int n = reviews++;
            return fake::Reply{std::string{"FINDING | interface | dev-app-"} + (n % 2 ? "beta" : "alpha") + " | major | the unit of value " + std::to_string(n) + " is not stated\nVERDICT: revise\n"};
        });
        auto withReview = args(d, engine);
        withReview.push_back("--plan-review");
        CHECK_EQ(runLlmPlanner(withReview), 0);
        CHECK_EQ(reviews.load(), 2);
        removeTree(d);
    }
    for (const bool gate : {true, false}) {   // calc-haiku-full-19: a major finding that a gate cannot hold counts in the main rounds, and an open major is on the record
        const fs::path d = makeTempDir("module-cards-open-major");
        const std::string said = gate ? "its acceptance `tests/app-alpha.test.mjs passes` cannot hold when this item runs" : "the unit is not stated";
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) return fake::Reply{alpha};
            if (about(r, "app.beta")) return fake::Reply{beta};
            return fake::Reply{"FINDING | testability | dev-app-alpha | major | " + said + "\nVERDICT: revise\n"};
        });
        auto a = args(d, engine);
        a.push_back("--plan-review");
        CHECK_EQ(runLlmPlanner(a) == 0, !gate);
        const std::string record = slurp(d / "planner.json");
        CHECK(record.contains("open major finding on dev-app-alpha") && !record.contains("\"problems\":[]"));
        removeTree(d);
    }
    {   // polish rewrites accepted cards: what it wrote is reviewed, and a polished plan with a blocking finding is not taken
        const fs::path d = makeTempDir("module-cards-polished");
        const std::string worse = cards("app-alpha", "dev-app-alpha", "[]", "alpha(n) returns n plus one hundred");
        std::atomic<int> alphaAsked{0}, reviews{0}, polishes{0};
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) return fake::Reply{alphaAsked++ == 0 ? alpha : worse};
            if (about(r, "app.beta")) return fake::Reply{beta};
            if (r.all().find("# Accepted Plan") != std::string::npos)
                return fake::Reply{polishes++ == 0 ? "FINDING | testability | dev-app-alpha | major | name the result\nVERDICT: revise\n" : "VERDICT: accept\n"};
            return fake::Reply{reviews++ == 0 ? "VERDICT: accept\n" : "FINDING | domain | dev-app-alpha | blocking | one hundred is not one\nVERDICT: revise\n"};
        });
        auto a = args(d, engine);
        a.insert(a.end(), {"--plan-review", "--plan-polish"});
        CHECK_EQ(runLlmPlanner(a), 0);
        CHECK_EQ(reviews.load(), 3);   // its cards were revised and reviewed once more, and the finding stayed
        const std::string plan = slurp(d / "plan.json");
        CHECK(plan.find("returns n + 1") != std::string::npos && plan.find("one hundred") == std::string::npos);
        const auto left = leftOpen(d);   // what polish had put right is as it was: it is on record, and what was wrong with the polish is not
        CHECK(left && left->size() == 1 && left->front().first().text == "name the result" && slurp(d / "plan-review.json").contains("\"id\":\"" + left->front().id + "\""));
        removeTree(d);
    }
    {   // ... and one whose revision puts it right is kept, polish and all
        const fs::path d = makeTempDir("module-cards-polished-revised");
        const std::string worse = cards("app-alpha", "dev-app-alpha", "[]", "alpha(n) returns n plus one hundred");
        const std::string better = cards("app-alpha", "dev-app-alpha", "[]", "alpha(n) returns n + 1, the result");
        std::atomic<int> alphaAsked{0}, reviews{0}, polishes{0};
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) return fake::Reply{r.all().contains("one hundred is not one") ? better : alphaAsked++ == 0 ? alpha : worse};
            if (about(r, "app.beta")) return fake::Reply{beta};
            if (r.all().contains("# Accepted Plan"))
                return fake::Reply{polishes++ == 0 ? "FINDING | testability | dev-app-alpha | major | name the result\nVERDICT: revise\n" : "VERDICT: accept\n"};
            return fake::Reply{reviews++ == 1 ? "FINDING | domain | dev-app-alpha | blocking | one hundred is not one\nVERDICT: revise\n" : "VERDICT: accept\n"};
        });
        auto a = args(d, engine);
        a.insert(a.end(), {"--plan-review", "--plan-polish"});
        CHECK_EQ(runLlmPlanner(a), 0);
        CHECK_EQ(reviews.load(), 3);
        CHECK(slurp(d / "plan.json").contains("returns n + 1, the result"));
        removeTree(d);
    }
    // Polish goes on only while its major findings fall: none, or no fewer than the round before, ends it without another revision.
    for (const auto& [rounds, expected] : {std::pair<std::vector<std::string>, int>{{"minor"}, 1},
                                           {{"major", "major", "major"}, 2},
                                           {{"major major", "major", "minor"}, 3}}) {
        const fs::path d = makeTempDir("module-cards-polish-stops");
        std::atomic<int> polishes{0}, revisions{0};
        fake::Engine engine([&, &said = rounds](const fake::Request& r, int) {
            if (r.all().contains("# Accepted Plan")) {
                const int n = polishes++;
                std::istringstream severities(said[std::min<std::size_t>(static_cast<std::size_t>(n), said.size() - 1)]);
                std::string reply;
                for (std::string severity; severities >> severity;) reply += "FINDING | testability | dev-app-alpha | " + severity + " | name the result\n";
                return fake::Reply{reply + "VERDICT: revise\n"};
            }
            if (about(r, "app.alpha")) { if (r.all().contains("[polish:")) ++revisions; return fake::Reply{alpha}; }
            if (about(r, "app.beta")) return fake::Reply{beta};
            return fake::Reply{"VERDICT: accept\n"};
        });
        auto a = args(d, engine);
        a.insert(a.end(), {"--plan-review", "--plan-polish-rounds", "6", "--scope-level", "ambitious"});
        CHECK_EQ(runLlmPlanner(a), 0);
        CHECK_EQ(polishes.load(), expected);
        CHECK_EQ(revisions.load() > 0, expected > 1);
        const auto left = leftOpen(d);   // the last round's findings, which nobody was sent
        CHECK(left && left->size() == 1 && left->front().first().text == "name the result");
        removeTree(d);
    }
    // A blocking finding on words that an earlier plan, found clean, has too: that plan is not taken for it (calc-haiku-full-10: nothing called `start`, said in
    // the round after a clean one and again after polish, and dropped both times).
    const std::string called = cards("app-alpha", "dev-app-alpha", "[]", "alpha(n) returns n + 1 and is called once at load");
    const char* const uncalled = "FINDING | composition | dev-app-alpha | blocking | `alpha(n) returns n + 1` is exported but nothing calls it. Fix: `is called once at load`\nVERDICT: revise\n";
    {   // A held candidate is the best reviewed plan, with its own provenance even when a later revision introduced more blockers.
        const fs::path d = makeTempDir("module-cards-candidate-provenance");
        std::vector<std::string> reviewedKeys;
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) return fake::Reply{r.all().contains("# Plan Review Findings") ? called : alpha};
            if (about(r, "app.beta")) return fake::Reply{beta};
            reviewedKeys.push_back(latestKey(d, artefact::plan));
            if (reviewedKeys.size() == 1) return fake::Reply{uncalled};
            return fake::Reply{"FINDING | interface | dev-app-alpha | blocking | the caller is not named\n"
                               "FINDING | domain | dev-app-beta | blocking | the units are missing\nVERDICT: revise\n"};
        });
        auto a = args(d, engine);
        a.insert(a.end(), {"--plan-review", "--max-plan-reviews", "2"});
        CHECK(runLlmPlanner(a) != 0);
        CHECK(!fs::exists(d / "plan.json"));

        const RunArtefacts record = RunArtefacts::load(d);
        const auto plans = record.history(artefact::plan, {});
        const auto candidate = record.latest(artefact::planCandidate, {});
        CHECK(plans.size() == 2 && candidate.has_value());
        if (plans.size() == 2 && candidate) {
            CHECK((reviewedKeys == std::vector<std::string>{plans[0].key, plans[1].key}));
            CHECK(!plans[0].text.contains("is called once at load") && plans[1].text.contains("is called once at load"));
            CHECK_EQ(candidate->text, plans[0].text);
            CHECK_EQ(slurp(d / "plan.candidate.json"), plans[0].text);
            const auto* item = record.store().item(candidate->key);
            CHECK(item);
            if (item) {
                std::set<std::string> source;
                for (const auto& link : item->links)
                    if (link.kind == "derived-from") source.insert(link.key);
                CHECK(source == std::set<std::string>{plans[0].key});
            }
        }
        const std::string review = record.text(artefact::planReview, {});
        simdjson::dom::parser parser;
        simdjson::dom::array rounds;
        if (parser.parse(review)["rounds"].get(rounds) == simdjson::SUCCESS) {
            std::vector<std::string> keys;
            for (const auto round : rounds) {
                std::string_view key;
                CHECK_EQ(round["planKey"].get(key), simdjson::SUCCESS);
                keys.emplace_back(key);
            }
            CHECK_EQ(keys.size(), std::size_t{2});
            CHECK_EQ(keys, reviewedKeys);
        } else CHECK(false);
        removeTree(d);
    }
    {
        const fs::path d = makeTempDir("module-cards-missed-before");
        std::atomic<int> reviews{0};
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) return fake::Reply{r.all().contains("nothing calls it") ? called : alpha};
            if (about(r, "app.beta")) return fake::Reply{beta};
            const int n = reviews++;
            return fake::Reply{n == 0 ? "FINDING | interface | dev-app-beta | major | the unit is not stated\nVERDICT: revise\n" : n == 1 ? uncalled : "PRIOR | F1, F2 | resolved | `dev-app-alpha`\nVERDICT: accept\n"};
        });
        auto a = args(d, engine);
        a.push_back("--plan-review");
        CHECK_EQ(runLlmPlanner(a), 0);
        CHECK_EQ(reviews.load(), 3);
        CHECK(slurp(d / "plan.json").contains("is called once at load"));
        removeTree(d);
    }
    for (const bool mended : {true, false}) {   // after polish: its cards are revised and reviewed again; when that does not mend it, the plan is held
        const fs::path d = makeTempDir("module-cards-polished-missed-before");
        std::atomic<int> reviews{0}, polishes{0};
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) return fake::Reply{mended && r.all().contains("nothing calls it") ? called : alpha};
            if (about(r, "app.beta")) return fake::Reply{beta};
            if (r.all().contains("# Accepted Plan"))
                return fake::Reply{polishes++ == 0 ? "FINDING | testability | dev-app-beta | major | name the result\nVERDICT: revise\n" : "VERDICT: accept\n"};
            const int n = reviews++;
            return fake::Reply{n == 0 || (mended && n == 2) ? "VERDICT: accept\n" : uncalled};
        });
        auto a = args(d, engine);
        a.insert(a.end(), {"--plan-review", "--plan-polish"});
        CHECK_EQ(runLlmPlanner(a) == 0, mended);
        CHECK_EQ(reviews.load(), 3);
        if (mended) CHECK(slurp(d / "plan.json").contains("is called once at load"));
        removeTree(d);
    }
    {   // ... and one that is kept leaves its corrections in the brief and the design, as every round does (calc-haiku-qt-3: they were recorded and never made)
        const fs::path d = makeTempDir("module-cards-polished-edits");
        const std::string brief = "Kit: web/app@1\n\n## Obligations\n- R1: alpha adds two\n- R2: beta makes it 2 times as much\n";
        std::atomic<int> reviews{0}, polishes{0};
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) return fake::Reply{alpha};
            if (about(r, "app.beta")) return fake::Reply{beta};
            if (r.all().contains("# Accepted Plan"))
                return fake::Reply{polishes++ == 0 ? "FINDING | testability | dev-app-alpha | major | name the result\nVERDICT: revise\n" : "VERDICT: accept\n"};
            return fake::Reply{reviews++ == 0 ? "VERDICT: accept\n"
                                              : "FINDING | brief-errata | brief | minor | alpha adds one\nREPLACE | alpha adds two | alpha adds one\nREPLACE | beta doubles | beta makes it 2 times as much\n"
                                                "VERDICT: accept\n"};
        });
        auto a = args(d, engine);
        recorded::put(d / "design-brief.md", brief);
        a.insert(a.end(), {"--plan-review", "--plan-polish"});
        CHECK_EQ(runLlmPlanner(a), 0);
        CHECK_EQ(reviews.load(), 2);
        CHECK(slurp(d / "design-brief.md").contains("- R1: alpha adds one\n") && slurp(d / "design.md").contains("Observable: beta makes it 2 times as much\n"));
        CHECK(slurp(d / "plan-review.json").contains("the Design Brief now says: alpha adds one") && slurp(d / "plan-review.json").contains("the module design now says: beta makes it"));
        removeTree(d);
    }
    {   // an edit of the design is what the authors of the next round are told: the module's observable, not the words it replaced
        const fs::path d = makeTempDir("module-cards-design-edit");
        std::atomic<int> reviews{0};
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) return fake::Reply{alpha};
            if (about(r, "app.beta")) return fake::Reply{beta};
            return fake::Reply{reviews++ == 0 ? "FINDING | brief-errata | brief | major | `app.beta` says another rule than the brief\nREPLACE | beta doubles | beta makes it 2 times as much\nVERDICT: revise\n"
                                              : "VERDICT: accept\n"};
        });
        auto a = args(d, engine);
        recorded::put(d / "design-brief.md", "Kit: web/app@1\n\n## Obligations\n- R1: beta makes it 2 times as much\n");
        a.push_back("--plan-review");
        CHECK_EQ(runLlmPlanner(a), 0);
        std::vector<std::string> told;
        for (const auto& r : engine.requests()) if (about(r, "app.beta")) told.push_back(r.last());
        CHECK(told.size() == 2 && told[0].contains("Observable: beta doubles") && told[1].contains("Observable: beta makes it 2 times as much") && !told[1].contains("Observable: beta doubles"));
        CHECK(!slurp(d / "design-brief.md").contains("## Overrides"));   // the brief was right: nothing is noted above it
        removeTree(d);
    }
    {   // a review that asks for a module no card has gets one, authored like the others
        const fs::path d = makeTempDir("module-cards-added");
        std::atomic<int> reviews{0};
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) return fake::Reply{alpha};
            if (about(r, "app.beta")) return fake::Reply{beta};
            if (about(r, "app.gamma")) return fake::Reply{cards("app-gamma", "dev-app-gamma", "[]", "gamma() returns 0")};
            return fake::Reply{reviews++ == 0 ? "FINDING | coverage | dev-app-beta | blocking | unowned: nothing shows the total; a `dev-app-gamma` card is needed\nVERDICT: revise\n"
                                              : "VERDICT: accept\n"};
        });
        auto a = args(d, engine);
        a.push_back("--plan-review");
        CHECK_EQ(runLlmPlanner(a), 0);
        const auto plan = Plan::fromJson(slurp(d / "plan.json"));
        CHECK(plan && plan->find("dev-app-gamma") && plan->find("test-app-gamma"));
        removeTree(d);
    }
    {   // ... and one whose cards cannot be made is left out: it costs itself, not the plan already authored
        const fs::path d = makeTempDir("module-cards-added-failed");
        std::atomic<int> reviews{0};
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) return fake::Reply{alpha};
            if (about(r, "app.beta")) return fake::Reply{beta};
            if (about(r, "app.gamma")) return fake::Reply{"I cannot do that."};
            return fake::Reply{reviews++ == 0 ? "FINDING | coverage | dev-app-beta | blocking | unowned: nothing shows the total; a `dev-app-gamma` card is needed\nVERDICT: revise\n"
                                              : "VERDICT: accept\n"};
        });
        auto a = args(d, engine);
        a.push_back("--plan-review");
        CHECK_EQ(runLlmPlanner(a), 0);
        const auto plan = Plan::fromJson(slurp(d / "plan.json"));
        CHECK(plan && plan->find("dev-app-beta") && !plan->find("dev-app-gamma"));
        removeTree(d);
    }
    {   // the entry is the module that wires the others, wherever the design lists it; and a module with nothing to export needs no export
        const fs::path d = makeTempDir("module-cards-entry");
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) return fake::Reply{alpha};
            return fake::Reply{beta};
        });
        auto a = args(d, engine);
        recorded::put(d / "design.md", "## app\nA counter.\nSplit: divide\n\n## app.beta\nProvides: beta(n)\nNeeds: app.alpha\nCheck: x\nSplit: write\n\n## app.alpha\nProvides: alpha(n)\nCheck: x\nSplit: write\n");
        CHECK_EQ(runLlmPlanner(a), 0);
        const auto plan = Plan::fromJson(slurp(d / "plan.json"));
        CHECK(plan && plan->find("dev-app-beta") && std::ranges::find(plan->find("dev-app-beta")->files, std::string{"index.html"}) != plan->find("dev-app-beta")->files.end());
        CHECK(plan && std::ranges::find(plan->find("dev-app-alpha")->files, std::string{"index.html"}) == plan->find("dev-app-alpha")->files.end());
        CHECK(!declaresFunctions("lays out the page and its styles") && declaresFunctions("exports start(canvas)"));
        removeTree(d);
    }
    {   // the design gives the page to a module that wires nothing: it is the entry, the only writer of index.html, and waits for the modules it loads; the
        // module that wires the others is not given the page as well (calc-haiku-6: both edited index.html and the plan was refused twice)
        const fs::path d = makeTempDir("module-cards-page-owner");
        const std::string page =
            "{\"items\":[{\"id\":\"test-app-page\",\"title\":\"t\",\"goal\":\"g\",\"files\":[\"tests/app-page.test.mjs\"],\"deps\":[],\"complexity\":1,\"card\":{\"context\":\"c\","
            "\"contract\":\"index.html has #a and #result\",\"acceptance\":[\"the page shows #a\"],\"examples\":[\"#a is empty\",\"#result is blank\",\"one script\"]},"
            "\"gate\":{\"tests\":[\"tests/app-page.test.mjs\"]}},{\"id\":\"dev-app-page\",\"title\":\"t\",\"goal\":\"g\",\"files\":[\"index.html\",\"css/style.css\"],"
            "\"deps\":[\"test-app-page\",\"dev-app-alpha\",\"dev-app-beta\"],\"complexity\":1,\"card\":{\"context\":\"c\",\"contract\":\"index.html has #a and #result and loads "
            "src/app-beta.js\",\"acceptance\":[\"the page shows #a\"],\"examples\":[\"#a is empty\",\"#result is blank\",\"one script\"]},\"gate\":{\"tests\":[\"tests/app-page.test.mjs\"]}}]}\n"
            "=== FILE: index.html ===\n<!doctype html><meta charset=\"utf-8\"><link rel=\"stylesheet\" href=\"css/style.css\"><body><input id=\"a\"><p id=\"result\"></p>"
            "<script type=\"module\" src=\"src/app-beta.js\"></script></body>\n=== END FILE ===\n=== FILE: css/style.css ===\np { margin: 0; }\n=== END FILE ===\n";
        std::string asked, askedBefore;
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) { askedBefore = r.all(); return fake::Reply{alpha}; }
            if (about(r, "app.page")) { asked = r.all(); return fake::Reply{page}; }
            return fake::Reply{beta};
        });
        auto a = args(d, engine);
        recorded::put(d / "design.md", "## app\nA counter page.\nSplit: divide\n\n## app.alpha\nProvides: alpha(n)\nCheck: x\nSplit: write\n\n## app.page\nProvides: index.html with #a and #result\n"
                             "Covers: R1\nCheck: x\nSplit: write\n\n## app.beta\nProvides: beta(n)\nNeeds: app.alpha\nCheck: x\nSplit: write\n");
        recorded::put(d / "design-brief.md", "Kit: web/app@1\n\n## Obligations\n- R2: beta doubles\n- R1: the page is styled with CSS\n");
        CHECK_EQ(runLlmPlanner(a), 0);
        const auto plan = Plan::fromJson(slurp(d / "plan.json"));
        CHECK(plan && plan->find("dev-app-page") && std::ranges::count(plan->find("dev-app-page")->files, "index.html") == 1);
        CHECK(plan && plan->find("dev-app-beta") && plan->find("dev-app-beta")->files == std::vector<std::string>{"src/app-beta.js"});
        CHECK((plan && plan->find("dev-app-page") && plan->find("dev-app-page")->deps == std::vector<std::string>{"test-app-page", "dev-app-alpha", "dev-app-beta"}));
        CHECK(asked.contains("app.page (`dev-app-page`, file: `index.html`)") && !asked.contains("Source file: src/app-page.js\n"));   // one file stated, the one it writes
        CHECK(asked.contains("- tests/helpers/browser.mjs: ") && asked.contains("openPage"));   // told what is supplied, read from the files (calc-haiku-8)
        // calc-haiku-full-19: the page is written after the modules it waits for, so their authors and test cards are told to load their own document, and the
        // page's are told that the assembled page is theirs to check
        const std::string later = "The page `index.html` is written after this module, by `dev-app-page`", checks = "what they must do on the assembled page is checked here";
        CHECK(askedBefore.contains(later) && !askedBefore.contains(checks) && asked.contains(checks) && !asked.contains(later));
        const auto told = [&](const char* id, const std::string& what) { return plan && plan->find(id) && std::ranges::any_of(plan->find(id)->card.notes, [&](const std::string& n) { return n.contains(what); }); };
        CHECK(told("test-app-alpha", later) && told("test-app-beta", later) && told("test-app-page", checks) && !told("test-app-page", later) && !told("dev-app-alpha", later));
        // the brief's obligations the design gave the page are on its cards' request, and only those (calc-haiku-8: styling reached no card's acceptance)
        CHECK(asked.contains("# Obligations it meets\n- R1: the page is styled with CSS\n") && !asked.contains("# Obligations it meets\n- R2"));
        removeTree(d);
    }
    {   // the design gives the page a function only tests would call: a card that writes a script for it and keeps the page from loading it is refused, with the way out
        // (calc-haiku-full-9), when first written and when a review asks for it
        const fs::path d = makeTempDir("module-cards-page-helper");
        const auto page = [](const std::string& files, const std::string& contract, const std::string& stub) {
            const std::string card = "\"complexity\":1,\"card\":{\"context\":\"c\",\"contract\":\"" + contract + "\",\"acceptance\":[\"the page shows #a\"],\"examples\":[\"#a is empty\",\"#result is blank\",\"one script\"]},"
                                     "\"gate\":{\"tests\":[\"tests/app-page.test.mjs\"]}}";
            return "{\"items\":[{\"id\":\"test-app-page\",\"title\":\"t\",\"goal\":\"g\",\"files\":[\"tests/app-page.test.mjs\"],\"deps\":[]," + card +
                   ",{\"id\":\"dev-app-page\",\"title\":\"t\",\"goal\":\"g\",\"files\":[" + files + "],\"deps\":[]," + card + "]}\n" + stub;
        };
        const std::string helper = page("\"index.html\",\"src/app-page.js\"", "index.html has #a and its only script is src='./src/app-beta.js'. src/app-page.js: pageIds() returns the ids, for tests only",
                                        "=== FILE: src/app-page.js ===\nexport function pageIds() { return {}; }\n=== END FILE ===\n");
        const std::string plain = page("\"index.html\"", "index.html has #a and its only script is src='./src/app-beta.js'", "");
        std::vector<std::string> asked;
        std::atomic<int> reviews{0};
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) return fake::Reply{alpha};
            if (about(r, "app.beta")) return fake::Reply{beta};
            if (!about(r, "app.page")) return fake::Reply{reviews++ == 0 ? "FINDING | interface | dev-app-page | blocking | give the tests `pageIds`\nVERDICT: revise\n" : "VERDICT: accept\n"};
            asked.push_back(r.last());
            return fake::Reply{asked.size() % 2 == 1 ? helper : plain};
        });
        auto a = args(d, engine);
        recorded::put(d / "design.md", "## app\nA counter page.\nSplit: divide\n\n## app.alpha\nProvides: alpha(n)\nCheck: x\nSplit: write\n\n## app.page\nProvides: index.html with #a and no logic; pageIds()\n"
                                       "Check: x\nSplit: write\n\n## app.beta\nProvides: beta(n)\nNeeds: app.alpha\nCheck: x\nSplit: write\n");
        a.push_back("--plan-review");
        CHECK_EQ(runLlmPlanner(a), 0);
        CHECK_EQ(asked.size(), std::size_t{4});
        for (const std::size_t refusal : {std::size_t{1}, std::size_t{3}})
            CHECK(refusal < asked.size() && asked[refusal].contains("the page does not load") && asked[refusal].contains("=== REMOVE FILE: src/app-page.js ==="));
        const auto plan = Plan::fromJson(slurp(d / "plan.json"));
        CHECK(plan && plan->find("dev-app-page") && plan->find("dev-app-page")->files == std::vector<std::string>{"index.html"});
        CHECK(plan && std::ranges::none_of(plan->scaffold, [](const PlanFile& f) { return f.path == "src/app-page.js"; }));
        removeTree(d);
    }
    {   // the same for a program with windows: the module that wires the others writes src/main.cpp too, which starts it, and the names of the kit's helpers and
        // of its toolkit need no header of the project's
        const auto window = [](const std::string& name, const std::string& needs, const std::string& contract) {
            const std::string test = "tests/" + name + ".test.cpp", file = "src/" + name + ".cpp";
            const std::string card = "\"complexity\":1,\"card\":{\"context\":\"c\",\"contract\":\"" + contract + "\",\"acceptance\":[\"" + test + " passes: the label shows 1 after a click\"],"
                                     "\"examples\":[\"a is 1\",\"b is 2\",\"c is 3\"]},\"gate\":{\"tests\":[\"" + test + "\"]}}";
            return "{\"items\":[{\"id\":\"test-" + name + "\",\"title\":\"t\",\"goal\":\"g\",\"files\":[\"" + test + "\"],\"deps\":[]," + card + ",{\"id\":\"dev-" + name +
                   "\",\"title\":\"t\",\"goal\":\"g\",\"files\":[\"" + file + "\"],\"deps\":[" + needs + "]," + card + "]}\n";
        };
        const fs::path d = makeTempDir("module-cards-window");
        std::string asked;
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.tally"))
                return fake::Reply{window("app-tally", "\"test-app-tally\"", "tally::next(int n), declared in include/app-tally.hpp and defined in src/app-tally.cpp, returns n + 1") +
                                   "=== FILE: include/app-tally.hpp ===\n#pragma once\nnamespace tally {\n/// n + 1.\nint next(int n);\n}\n=== END FILE ===\n"
                                   "=== FILE: src/app-tally.cpp ===\n#include \"app-tally.hpp\"\nint tally::next(int) { return 0; }\n=== END FILE ===\n"};
            asked = r.all();
            return fake::Reply{window("app-window", "\"test-app-window\",\"dev-app-tally\"", "class TallyWindow, declared in include/app-window.hpp and defined in src/app-window.cpp: a click on add "
                                                                                          "(window::click) and the key Qt::Key_Plus show tally::next of the count in the label count, by QString::number") +
                               "=== FILE: include/app-window.hpp ===\n#pragma once\n#include <QWidget>\n/// Counts.\nclass TallyWindow : public QWidget\n{\n    Q_OBJECT\npublic:\n    TallyWindow();\n};\n"
                               "=== END FILE ===\n=== FILE: src/app-window.cpp ===\n#include \"app-window.hpp\"\nTallyWindow::TallyWindow() {}\n=== END FILE ===\n"};
        });
        auto a = args(d, engine);
        *std::ranges::find(a, "web/app@1") = "cpp/qt-app@1";
        recorded::put(d / "design.md", "## app\nA tally window.\nSplit: divide\n\n## app.window\nProvides: class TallyWindow\nNeeds: app.tally\nCheck: x\nSplit: write\n\n## app.tally\nProvides: next(n)\nCheck: x\nSplit: write\n");
        CHECK_EQ(runLlmPlanner(a), 0);
        const auto plan = Plan::fromJson(slurp(d / "plan.json"));
        CHECK((plan && plan->find("dev-app-window") && plan->find("dev-app-window")->files == std::vector<std::string>{"src/app-window.cpp", "src/main.cpp"}));
        CHECK(plan && plan->find("dev-app-tally") && plan->find("dev-app-tally")->files == std::vector<std::string>{"src/app-tally.cpp"});
        CHECK(plan && std::ranges::contains(plan->scaffold, std::string{"src/main.cpp"}, &PlanFile::path));
        CHECK(asked.contains("Source file: src/app-window.cpp, which you stub, and src/main.cpp") && asked.contains("- tests/helpers/window.hpp: ") && !asked.contains("index.html, which"));
        removeTree(d);
    }
    {   // every prompt of the path, for the census (cmake/CheckCensus.cmake): an existing product, a brief, refused and hollow cards, revisions from review
        // findings, a recurring disagreement settled once, the existing file nobody edits, unmet calls, and a polish round
        const fs::path d = makeTempDir("module-cards-census");
        put(d / "base/src/app-alpha.js", "export function alpha(n) { return n; }\n");
        put(d / "base/src/app-gamma.js", "export function gamma() { return 0; }\n");
        put(d / "base/index.html", "<!doctype html><meta charset=\"utf-8\"><body></body>\n");
        recorded::put(d / "design-brief.md", "Kit: web/app@1\n\nNumbers are whole numbers.\n");
        std::string hollow = beta;
        for (auto at = hollow.find("the value is observed"); at != std::string::npos; at = hollow.find("the value is observed"))
            hollow.replace(at, 21, "all tests pass");
        const std::string calling = cards("app-beta", "dev-app-beta", "[]", "beta(n) returns n * 2 and calls app.alpha.missing()");
        std::atomic<int> alphaAsked{0}, betaAsked{0}, reviews{0}, polishes{0};
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) return fake::Reply{alphaAsked++ == 0 ? "no cards" : alpha};
            if (about(r, "app.beta")) return fake::Reply{betaAsked++ == 0 ? hollow : calling};
            if (about(r, "app.gamma")) return fake::Reply{cards("app-gamma", "dev-app-gamma", "[]", "gamma() returns 0")};
            const std::string system = r.messages.front().second;
            if (system.contains("left the findings below without an answer")) return fake::Reply{"PRIOR | F2 | resolved | `dev-app-gamma` edits it\nPRIOR | F3 | resolved | `numbers`\n"};
            if (system.find("DECISION |") != std::string::npos) return fake::Reply{"DECISION | `value` is a whole number and `count` starts at 0\n"};
            if (system.find("VERDICT:") == std::string::npos || r.all().find("# Accepted Plan") != std::string::npos)
                return fake::Reply{polishes++ == 0 ? "FINDING | testability | dev-app-alpha | major | the example names no result\nVERDICT: revise\n" : "VERDICT: accept\n"};
            const int n = reviews++;
            if (n == 0)
                return fake::Reply{"FINDING | interface | dev-app-beta | blocking | `value` and `count` differ between `dev-app-alpha` and `dev-app-beta`\n"
                                   "FINDING | coverage | dev-app-alpha | blocking | the gamma module must change and no item edits src/app-gamma.js\n"
                                   "FINDING | brief-errata | brief | major | negative numbers are numbers too\n"
                                   "FINDING | testability | test-app-beta | minor | name the case\nVERDICT: revise\n"};
            if (n == 1)
                return fake::Reply{"PRIOR | F1 | open | `value` and `count` differ still\nFINDING | domain | dev-app-beta | blocking | units\nVERDICT: revise\n"};
            if (n == 2) return fake::Reply{"PRIOR | F1 | open | `value` and `count` differ still\nPRIOR | F5 | resolved | `dev-app-beta`\nVERDICT: revise\n"};   // its author left it as it was: it is ruled on
            return fake::Reply{"VERDICT: accept\n"};
        });
        auto a = args(d, engine);
        a.insert(a.end(), {"--plan-review", "--plan-polish"});
        CHECK_EQ(runLlmPlanner(a), 0);
        CHECK_EQ(reviews.load(), 5);
        removeTree(d);
    }
    {   // A hosted engine that answers 504 is asked by the engine client alone, three times in all: the plan review does not multiply that.
        const fs::path d = makeTempDir("module-cards-gateway-timeout");
        std::atomic<int> lost{0};
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) return fake::Reply{alpha};
            if (about(r, "app.beta")) return fake::Reply{beta};
            ++lost;
            return fake::Reply{.content = "upstream timed out", .status = 504};
        });
        auto a = args(d, engine);
        a[3] += ",offmachine=1";
        a.push_back("--plan-review");
        CHECK(runLlmPlanner(a) != 0);
        CHECK_EQ(lost.load(), 3);
        removeTree(d);
    }
    {   // a review the provider refuses is not asked again: the plan is held as not reviewed (lylat-haiku-full-1)
        const fs::path d = makeTempDir("module-cards-review-refused");
        std::atomic<int> reviews{0};
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) return fake::Reply{alpha};
            if (about(r, "app.beta")) return fake::Reply{beta};
            ++reviews;
            fake::Reply refused{"{\"error\": \"engine_unavailable: API Error: the model can't help with this. https://www.anthropic.com/legal/aup\"}"};
            refused.status = 502;
            return refused;
        });
        auto a = args(d, engine);
        a.push_back("--plan-review");
        CHECK(runLlmPlanner(a) != 0);
        CHECK_EQ(reviews.load(), 1);
        removeTree(d);
    }
#ifndef _WIN32
    {   // a refused card call ends the job: it is counted with what it cost, and the modules the stop skips are neither asked nor blamed (emberwake-haiku-full-2)
        const fs::path d = makeTempDir("module-cards-refused-call");
        fake::Engine engine([&](const fake::Request&, int) {
            fake::Reply refused{"provider_refused: refused under its usage policy"};
            refused.usage = R"({"prompt_tokens":90,"completion_tokens":0,"cost_usd":0.25})";
            refused.status = 422;
            return refused;
        });
        const auto a = args(d, engine);
        std::FILE *events = std::tmpfile(), *said = std::tmpfile();
        sub0platform::setEnvironment("SUB0SQUAD_EVENT_FD", std::to_string(fileno(events)));
        sub0platform::setEnvironment("SUB0SQUAD_RUN_DIR", d.string());
        std::fflush(stderr);
        const int kept = dup(2);
        dup2(fileno(said), 2);
        const int code = runLlmPlanner(a);
        std::fflush(stderr);
        dup2(kept, 2);
        close(kept);
        sub0platform::unsetEnvironment("SUB0SQUAD_EVENT_FD");
        sub0platform::unsetEnvironment("SUB0SQUAD_RUN_DIR");
        const auto read = [](std::FILE* f) {
            std::string out;
            std::rewind(f);
            for (int c; (c = std::fgetc(f)) != EOF;) out += static_cast<char>(c);
            std::fclose(f);
            return out;
        };
        const std::string metrics = read(events), errors = read(said);
        CHECK_EQ(code, 2);
        CHECK_EQ(engine.requests().size(), std::size_t{1});
        CHECK(errors.contains("per-module 'app.alpha' failed") && !errors.contains("'app.beta' failed"));
        CHECK(!metrics.contains("planning app.beta"));
        CHECK(metrics.contains("\"calls.refused\",\"value\":1") && metrics.contains("\"cost.usd\",\"value\":0.25"));
        CHECK(slurp(d / "result.json").contains("\"stoppedCall\":\"planner app.alpha\""));
        removeTree(d);
    }
#endif
    {   // a revision is shown its whole items and stubs, and a card field it leaves out stays as it was; an empty list clears one
        const fs::path d = makeTempDir("module-cards-amended");
        const auto noted = [&](std::string reply) {
            for (auto at = reply.find("\"examples\""); at != std::string::npos; at = reply.find("\"examples\"", at + 40)) reply.insert(at, "\"notes\":[\"mind the sign\"],");
            return reply;
        };
        const std::string stub = beta.substr(beta.find("=== FILE:"));
        const std::string amended = "{\"items\":[{\"id\":\"test-app-beta\",\"files\":[\"tests/app-beta.test.mjs\"],\"card\":{\"notes\":[]}},"
                                    "{\"id\":\"dev-app-beta\",\"files\":[\"src/app-beta.js\"],\"card\":{\"contract\":\"beta(n) returns n * 2, a number\"}}]}\n" + stub;
        std::string asked;
        int reviews = 0;
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) return fake::Reply{alpha};
            if (about(r, "app.beta")) {
                if (!r.all().contains("# Plan Review Findings")) return fake::Reply{noted(beta)};
                asked = r.all();
                return fake::Reply{amended};
            }
            return fake::Reply{reviews++ == 0 ? "FINDING | interface | dev-app-beta | blocking | say what beta returns\nVERDICT: revise\n" : "VERDICT: accept\n"};
        });
        auto a = args(d, engine);
        a.push_back("--plan-review");
        CHECK_EQ(runLlmPlanner(a), 0);
        CHECK(asked.contains("\"notes\":[\"mind the sign\"]") && asked.contains("\"examples\":[\"f(1) is 2\"") && asked.contains(stub));
        const auto plan = Plan::fromJson(slurp(d / "plan.json"));
        const WorkItem *tester = plan ? plan->find("test-app-beta") : nullptr, *developer = plan ? plan->find("dev-app-beta") : nullptr;
        CHECK(tester && developer);
        if (tester && developer) {
            CHECK(tester->card.notes.size() == 1 && tester->card.notes[0].contains("is checked here") && tester->card.contract.contains("contract of `dev-app-beta`") && tester->card.contract.ends_with("beta(n) returns n * 2, a number") && tester->card.examples.size() == 3);   // the developer card's, as amended
            CHECK(developer->card.notes == std::vector<std::string>{"mind the sign"} && developer->card.contract == "beta(n) returns n * 2, a number");
            CHECK(developer->card.context == "c" && developer->card.examples.size() == 3 && developer->card.acceptance.front() == "the value is observed");
        }
        removeTree(d);
    }
    {   // a review finding the harness refuses is overruled: the module's revision was refused twice for one reason, so the next round does not send it
        // again or hold the plan on it, and a refusal repeated across rounds is asked once (calc-haiku-full-1: "classic scripts, no export" against
        // the stub check; five rounds re-asked every module twice and the plan was held)
        const fs::path d = makeTempDir("module-cards-overruled");
        std::string classic = beta;
        classic.replace(classic.find("export function"), 15, "function");
        std::atomic<int> betaAsked{0}, reviews{0};
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) return fake::Reply{alpha};
            if (about(r, "app.beta")) return fake::Reply{betaAsked++ == 0 ? beta : classic};
            ++reviews;
            return fake::Reply{"FINDING | interface | dev-app-beta | blocking | write src/app-beta.js as a classic script with no export\nVERDICT: revise\n"};
        });
        auto a = args(d, engine);
        a.push_back("--plan-review");
        CHECK_EQ(runLlmPlanner(a), 0);
        CHECK_EQ(betaAsked.load(), 3);   // written once, revised twice and refused twice for one reason
        CHECK_EQ(reviews.load(), 2);     // the second round's same finding is overruled: nothing needs work, the plan is accepted
        CHECK(slurp(d / "plan-review.json").contains("overruled: the harness refused the revision it asks for: stub FILE block for src/app-beta.js has no export"));
        const auto plan = Plan::fromJson(slurp(d / "plan.json"));
        CHECK(plan && plan->find("dev-app-beta"));
        removeTree(d);
        // an author may dispute a finding instead: its cards stand, and the next review is shown the reason
        const fs::path e = makeTempDir("module-cards-dispute");
        int rounds = 0;
        std::string second;
        fake::Engine disputing([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) return fake::Reply{alpha};
            if (about(r, "app.beta")) return fake::Reply{r.all().contains("# Plan Review Findings") ? "DISPUTE | a classic script | the Kit brief fixes ES modules\n" + beta : beta};
            if (++rounds == 1) return fake::Reply{"FINDING | interface | dev-app-beta | blocking | write src/app-beta.js as a classic script\nVERDICT: revise\n"};
            second = r.all();
            return fake::Reply{"VERDICT: accept\n"};
        });
        auto b = args(e, disputing);
        b.push_back("--plan-review");
        CHECK_EQ(runLlmPlanner(b), 0);
        CHECK(second.contains("# Findings Their Authors Dispute\n- F1 dev-app-beta: the Kit brief fixes ES modules"));
        removeTree(e);
    }
    {   // a round after the review that breaks the plan does not cost it: the last plan that can be run is taken; one that never could be is refused
        // (calc-haiku-qt-2: accepted with a header lost, and every item failed on it)
        const std::string head = alpha.substr(0, alpha.find("export function"));
        const std::string unnamed = cards("app-alpha", "dev-app-alpha", "[]", "it returns n + 1");   // the product has alpha(n), which this contract no longer keeps
        const std::string broken = head + "export function alpha( {\n=== END FILE ===\n";
        const fs::path d = makeTempDir("module-cards-fallback");
        put(d / "base/src/app-alpha.js", "export function alpha(n) { return n; }\n");
        std::atomic<int> alphaAsked{0};
        std::string called;
        const std::string calling = cards("app-beta", "dev-app-beta", "[]", "beta(n) returns n * 2 and calls app.alpha.missing()");
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) return fake::Reply{alphaAsked++ == 0 ? unnamed : unnamed + "=== FILE: src/more.js ===\nexport function more( {\n=== END FILE ===\n"};
            if (r.all().contains("# Plan Review Findings")) called += r.all();
            return fake::Reply{called.empty() ? calling : "DISPUTE | app.alpha.missing() | it is a word of the request\n" + calling};
        });
        CHECK_EQ(runLlmPlanner(args(d, engine)), 0);
        CHECK(slurp(d / "plan.json").contains("Kept unchanged, whatever is said above: alpha(n)") && !slurp(d / "plan.json").contains("more( {"));
        CHECK_EQ(alphaAsked.load(), 3);                                  // for the signature, and then for the stub it broke in answering
        const auto first = called.find("[unmet-call] ");                  // with a fault that has to be put right, the unmet call goes along: once, as it is disputed
        CHECK(first != std::string::npos && called.find("# Plan Review Findings", first) == std::string::npos);
        removeTree(d);
        const fs::path e = makeTempDir("module-cards-unsound");
        fake::Engine always([&](const fake::Request& r, int) { return fake::Reply{about(r, "app.alpha") ? broken : beta}; });
        CHECK_EQ(runLlmPlanner(args(e, always)), 1);
        CHECK(!fs::exists(e / "plan.json") && slurp(e / "plan.candidate.json").contains("alpha( {"));
        removeTree(e);
        const fs::path f = makeTempDir("module-cards-unmet");
        fake::Engine sound([&](const fake::Request& r, int) { return fake::Reply{about(r, "app.alpha") ? alpha : calling}; });
        CHECK_EQ(runLlmPlanner(args(f, sound)), 0);
        CHECK_EQ(sound.requestCount(), std::size_t{2});                  // an unmet call alone rewrites nothing
        removeTree(f);
    }
    {   // a revision that leaves out a file or a stub leaves it as it was; one goes only when it is taken away in so many words; and what the stubs include is there
        const auto window = [](const std::string& more, const std::string& blocks) {
            const std::string card = "\"complexity\":1,\"card\":{\"context\":\"c\",\"contract\":\"tally::next(int n) returns n + 1" + more + "\",\"acceptance\":[\"next(1) is 2\"],"
                                     "\"examples\":[\"a is 1\",\"b is 2\",\"c is 3\"]},\"gate\":{\"tests\":[\"tests/app-tally.test.cpp\"]}}";
            return "{\"items\":[{\"id\":\"test-app-tally\",\"title\":\"t\",\"goal\":\"g\",\"files\":[\"tests/app-tally.test.cpp\"],\"deps\":[]," + card +
                   ",{\"id\":\"dev-app-tally\",\"title\":\"t\",\"goal\":\"g\",\"files\":[\"src/app-tally.cpp\"" + (more.empty() ? ",\"src/words.cpp\",\"src/old.cpp\"" : "") +
                   "],\"deps\":[]," + card + "]}\n" + blocks;
        };
        const auto block = [](const std::string& path, const std::string& text) { return "=== FILE: " + path + " ===\n" + text + "=== END FILE ===\n"; };
        const std::string header = block("include/app-tally.hpp", "#pragma once\nnamespace tally {\n/// n + 1.\nint next(int n);\n}\n");
        const std::string source = block("src/app-tally.cpp", "#include \"app-tally.hpp\"\nint tally::next(int) { return 0; }\n");
        const std::string words = block("src/words.cpp", "int words() { return 0; }\n"), old = block("src/old.cpp", "int old() { return 0; }\n");
        const fs::path d = makeTempDir("module-cards-merged");
        std::vector<std::string> asked;
        std::atomic<int> reviews{0};
        fake::Engine engine([&](const fake::Request& r, int) {
            if (!about(r, "app.tally")) return fake::Reply{reviews++ == 0 ? "FINDING | domain | dev-app-tally | blocking | say what overflows\nVERDICT: revise\n" : "VERDICT: accept\n"};
            asked.push_back(r.all());
            if (asked.size() == 1) return fake::Reply{window("", source + words + old)};              // its header is missing
            if (asked.size() == 2) return fake::Reply{window("", header + source + words)};           // a source file has no stub
            if (asked.size() == 3) return fake::Reply{window("", header + source + words + old)};
            return fake::Reply{window(", and wraps", "=== REMOVE FILE: src/old.cpp ===\n" + source)};   // nothing said of the header or src/words.cpp
        });
        auto a = args(d, engine);
        *std::ranges::find(a, "web/app@1") = "cpp/app@1";
        recorded::put(d / "design.md", "## app\nA tally.\nSplit: divide\n\n## app.tally\nProvides: next(n)\nCheck: x\nSplit: write\n");
        a.push_back("--plan-review");
        CHECK_EQ(runLlmPlanner(a), 0);
        CHECK_EQ(asked.size(), std::size_t{4});
        if (asked.size() == 4) {
            CHECK(asked[1].contains("missing FILE block for the header app-tally.hpp, which src/app-tally.cpp includes"));
            CHECK(asked[2].contains("missing FILE block for src/old.cpp"));
        }
        const auto plan = Plan::fromJson(slurp(d / "plan.json"));
        CHECK(plan && plan->find("dev-app-tally") && plan->find("dev-app-tally")->card.contract.contains("and wraps"));
        CHECK((plan && plan->find("dev-app-tally") && plan->find("dev-app-tally")->files == std::vector<std::string>{"src/app-tally.cpp", "src/words.cpp"}));
        const auto has = [&](const char* path) { return plan && std::ranges::contains(plan->scaffold, std::string{path}, &PlanFile::path); };
        CHECK(has("include/app-tally.hpp") && has("src/words.cpp") && !has("src/old.cpp"));
        removeTree(d);
    }
    {   // a divided module with code of its own has its cards: it writes the page, waits for its parts, and is told they are not its to write. One the design
        // calls only its parts, which the review asks for, comes with what the design says of it, and takes the page from the part that had it (calc-haiku-full-8)
        const std::string parts = "## app.page.keys\nProvides: keys(n)\nCheck: x\nSplit: write\n\n## app.page.view\nProvides: view(n)\nNeeds: app.page.keys\nCheck: x\nSplit: write\n";
        const auto design = [&](const char* provides) { return "## app\nA page.\nSplit: divide\n\n## app.page\n" + std::string{provides} + "Observable: it mounts\nCheck: x\nSplit: divide\n\n" + parts; };
        std::string asked;
        std::atomic<int> reviews{0};
        const auto answer = [&](const fake::Request& r, int) {
            for (const char* name : {"keys", "view"})
                if (about(r, (std::string{"app.page."} + name).c_str())) return fake::Reply{cards(std::string{"app-page-"} + name, "dev", "[]", std::string{name} + "(n) returns n")};
            if (about(r, "app.page")) { asked = r.all(); return fake::Reply{cards("app-page", "dev", "[]", "mount(root) puts the parts in the page")}; }
            return fake::Reply{reviews++ == 0 ? "FINDING | coverage | dev-app-page-view | blocking | unowned: a `dev-app-page` card must mount the parts\nVERDICT: revise\n" : "VERDICT: accept\n"};
        };
        const auto check = [&](const fs::path& d) {
            const auto plan = Plan::fromJson(slurp(d / "plan.json"));
            const WorkItem *page = plan ? plan->find("dev-app-page") : nullptr, *view = plan ? plan->find("dev-app-page-view") : nullptr;
            CHECK(page && view);
            if (!page || !view) return;
            CHECK(page->deps == (std::vector<std::string>{"test-app-page", "dev-app-page-keys", "dev-app-page-view"}) && std::ranges::count(page->files, "index.html") == 1);
            CHECK(view->deps == (std::vector<std::string>{"test-app-page-view", "dev-app-page-keys"}) && view->files == std::vector<std::string>{"src/app-page-view.js"});
            CHECK(asked.contains("Observable: it mounts") && asked.contains("written and tested before it: app.page.keys, app.page.view"));
        };
        const fs::path d = makeTempDir("module-cards-composite");
        fake::Engine built(answer);
        auto a = args(d, built);
        recorded::put(d / "design.md", design("Provides: mount(root)\n"));
        CHECK_EQ(runLlmPlanner(a), 0);
        CHECK_EQ(built.requestCount(), std::size_t{3});
        check(d);
        removeTree(d);
        asked.clear();
        const fs::path e = makeTempDir("module-cards-asked-composite");
        fake::Engine wanted(answer);
        auto b = args(e, wanted);
        recorded::put(e / "design.md", design(""));
        b.push_back("--plan-review");
        CHECK_EQ(runLlmPlanner(b), 0);
        check(e);
        removeTree(e);
    }
    {   // Round 6: a design of one module that calls nothing gives it the page; a review that asks for a module to own the page moves it there (calc-11 held for this)
        const fs::path d = makeTempDir("module-cards-page");
        std::atomic<int> reviews{0};
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) return fake::Reply{alpha};
            if (about(r, "app.ui")) return fake::Reply{cards("app-ui", "dev-app-ui", "[]", "ui() wires the page")};
            if (reviews++ == 0)
                return fake::Reply{"FINDING | coverage | dev-app-alpha | blocking | unowned: add card `dev-app-ui` as the single owner of `index.html`\nVERDICT: revise\n"};
            return fake::Reply{"VERDICT: accept\n"};
        });
        auto a = args(d, engine);
        recorded::put(d / "design.md", "## app\nA counter page.\nSplit: divide\n\n## app.alpha\nProvides: alpha(n)\nObservable: alpha adds one\nCheck: it is exported\nSplit: write - one function\n");
        a.push_back("--plan-review");
        CHECK_EQ(runLlmPlanner(a), 0);
        const auto plan = Plan::fromJson(slurp(d / "plan.json"));
        CHECK(plan && plan->find("dev-app-ui") && std::ranges::count(plan->find("dev-app-ui")->files, "index.html") == 1);
        CHECK(plan && plan->find("dev-app-alpha") && plan->find("dev-app-alpha")->files == std::vector<std::string>{"src/app-alpha.js"});
        removeTree(d);
    }
    {   // Round 7: a review that asks for a module the page imports does not ask for a new owner of the page: the page stays with the module that wires it
        const fs::path d = makeTempDir("module-cards-page-kept");
        std::atomic<int> reviews{0};
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) return fake::Reply{alpha};
            if (about(r, "app.beta")) return fake::Reply{beta};
            if (reviews++ == 0)
                return fake::Reply{"FINDING | coverage | dev-app-alpha | blocking | unowned: add card `dev-app-beta` for the sums, imported by the module that owns index.html\nVERDICT: revise\n"};
            return fake::Reply{"VERDICT: accept\n"};
        });
        auto a = args(d, engine);
        recorded::put(d / "design.md", "## app\nA counter page.\nSplit: divide\n\n## app.alpha\nProvides: alpha(n)\nObservable: alpha adds one\nCheck: it is exported\nSplit: write - one function\n");
        a.push_back("--plan-review");
        CHECK_EQ(runLlmPlanner(a), 0);
        const auto plan = Plan::fromJson(slurp(d / "plan.json"));
        CHECK(plan && plan->find("dev-app-alpha") && std::ranges::count(plan->find("dev-app-alpha")->files, "index.html") == 1);
        CHECK(plan && plan->find("dev-app-beta") && std::ranges::count(plan->find("dev-app-beta")->files, "index.html") == 0);
        removeTree(d);
    }
    {   // A finding on the brief, whatever its category, amends it before anyone reads it again: the next review and every author are shown one rule. The
        // brief's revisions say what changed and which review changed it, and a revised module is no longer told what the design said it provides.
        const fs::path d = makeTempDir("module-cards-brief");
        recorded::put(d / "design-brief.md", "Kit: web/app@1\n\nA result has exactly one of two shapes.\n");
        std::vector<std::string> reviewed, authored;
        fake::Engine engine([&](const fake::Request& r, int) {
            const bool ofAlpha = about(r, "app.alpha");
            if (ofAlpha || about(r, "app.beta")) {
                if (r.all().contains("# Plan Review Findings")) authored.push_back(r.all());
                return fake::Reply{ofAlpha ? alpha : beta};
            }
            reviewed.push_back(r.all());
            if (reviewed.size() == 1)
                return fake::Reply{"FINDING | domain | brief | blocking | an error is a third shape\nREPLACE | exactly one of two shapes | exactly one of three shapes\nVERDICT: revise\n"};
            if (reviewed.size() == 2) return fake::Reply{"FINDING | domain | dev-app-beta | major | units\nVERDICT: revise\n"};
            return fake::Reply{"VERDICT: accept\n"};
        });
        auto a = args(d, engine);
        a.push_back("--plan-review");
        CHECK_EQ(runLlmPlanner(a), 0);
        CHECK_EQ(reviewed.size(), std::size_t{3});
        CHECK_EQ(authored.size(), std::size_t{3});   // both modules for the brief, one for its own card
        for (const std::string& request : authored) {
            CHECK(request.contains("exactly one of three shapes.") && !request.contains("one of two shapes") && !request.contains("\nProvides: "));
            CHECK(request.contains("# Your Previous Cards"));
        }
        if (reviewed.size() > 1) CHECK(reviewed[1].contains("exactly one of three shapes.") && !reviewed[1].contains("one of two shapes"));
        const RunArtefacts record = RunArtefacts::load(d);
        const auto briefs = record.history(artefact::designBrief, {});
        CHECK(briefs.size() == 2 && briefs[0].text.contains("two shapes") && briefs[1].text.contains("three shapes") && briefs[1].writer.contains("plan-reviewer"));
        CHECK(record.history(artefact::planReview, {}).front().text.contains("\"outcome\":\"the Design Brief now says: exactly one of three shapes\""));
        removeTree(d);
    }
    {   // every finding of a review is an item of the run's `findings` layer, with who was asked and what came of it, from the moment it is said; one nobody closed is
        // open to the end
        const fs::path d = makeTempDir("module-cards-findings");
        recorded::put(d / "design-brief.md", "Kit: web/app@1\n\nA result has exactly one of two shapes.\n");
        using States = std::map<std::string, sub0canvas::ItemState>;
        const auto states = [&] {
            States out;
            if (const auto desk = FindingDesk::open(d, "plan"))
                for (const FindingRecord& record : desk->all()) out[record.id] = record.state;
            return out;
        };
        const std::vector<std::string> replies{
            "FINDING | domain | dev-app-alpha | blocking | the units are missing\nFINDING | domain | brief | blocking | an error is a third shape\n"
            "REPLACE | exactly one of two shapes | exactly one of three shapes\nVERDICT: revise\n",
            "PRIOR | F1 | resolved | metres\nFINDING | interface | dev-app-beta | major | nothing says who calls it\nVERDICT: revise\n",
            "FINDING | testability | dev-app-beta | minor | name the result\nVERDICT: accept\n"};
        std::vector<States> before;   // what stood as each round began
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) return fake::Reply{r.all().contains("units are missing") ? cards("app-alpha", "dev-app-alpha", "[]", "alpha(n) returns n + 1 metres") : alpha};
            if (about(r, "app.beta")) return fake::Reply{beta};
            before.push_back(states());
            return fake::Reply{before.size() <= replies.size() ? replies[before.size() - 1] : "VERDICT: accept\n"};
        });
        auto a = args(d, engine);
        a.push_back("--plan-review");
        CHECK_EQ(runLlmPlanner(a), 0);
        CHECK_EQ(before.size(), std::size_t{3});
        using enum sub0canvas::ItemState;
        if (before.size() == 3) {
            CHECK(before[0].empty());
            CHECK((before[1] == States{{"F1", open}, {"F2", done}}));       // its card was written again; the brief says otherwise
            CHECK((before[2] == States{{"F1", verified}, {"F2", done}, {"F3", open}}));
        }
        CHECK((states() == States{{"F1", verified}, {"F2", done}, {"F3", open}, {"F4", open}}));
        const LoadedRunStore loaded = loadRunStore(d / "store");
        sub0canvas::Query q;
        q.layers.insert(kFindingsLayer);
        const auto items = loaded.store.items(q);
        CHECK(std::ranges::any_of(items, [](const auto* it) { return it->item.kind == "hand off" && it->item.title.contains("contract-owner:app.alpha"); }));
        CHECK(std::ranges::any_of(items, [](const auto* it) { return it->item.kind == "raise" && it->item.detail == "name the result"; }));
        removeTree(d);
    }
    {   // Round 6: a planning job stopped by the cap after its review changed the brief, run again, asks only for what it had not been answered
        const fs::path d = makeTempDir("module-cards-resumed");
        recorded::put(d / "design-brief.md", "Kit: web/app@1\n\nNumbers are whole numbers.\n");
        const auto paid = [&](const fake::Engine& e) {
            auto a = args(d, e);
            a[3] += ",offmachine=1";
            a.push_back("--plan-review");
            return a;
        };
        std::atomic<int> reviews{0};
        fake::Engine capped([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) return fake::Reply{alpha};
            if (about(r, "app.beta")) return fake::Reply{beta};
            if (reviews++ == 0)
                return fake::Reply{"FINDING | domain | dev-app-beta | blocking | units\nFINDING | brief-errata | brief | major | negative numbers are numbers too\nVERDICT: revise\n"};
            return fake::Reply{.content = "spend cap, call limit or bucket used up", .status = 402};
        });
        CHECK_EQ(runLlmPlanner(paid(capped)), 2);   // stopped, not refused: the job judged nothing
        fake::Engine raised([](const fake::Request&, int) { return fake::Reply{"VERDICT: accept\n"}; });
        CHECK_EQ(runLlmPlanner(paid(raised)), 0);
        CHECK_EQ(raised.requestCount(), std::size_t{1});   // the review the cap stopped
        removeTree(d);
    }
    {   // Cards cut off at the reply's limit are asked for again as that, never taken as mended from what arrived; one joined from several turns is whole enough.
        const fs::path d = makeTempDir("module-cards-cut");
        std::atomic<int> alphaAsked{0};
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.beta")) return fake::Reply{.content = beta, .finish = "continued"};
            return alphaAsked++ == 0 ? fake::Reply{.content = alpha, .finish = "length"} : fake::Reply{alpha};
        });
        engine.census = false;
        CHECK_EQ(runLlmPlanner(args(d, engine)), 0);
        CHECK(engine.requestCount() == 3 && std::ranges::any_of(engine.requests(), [](const fake::Request& r) { return r.last().contains("was cut off at its limit of"); }));
        removeTree(d);
    }
    {   // Round 6: a call lost in one job and answered in the next leaves nothing lost: that job, failing later for what was said, asks afresh when run again
        const fs::path d = makeTempDir("module-cards-survived");
        const auto paid = [&](const fake::Engine& e) {
            auto a = args(d, e);
            a[3] += ",offmachine=1";
            a.push_back("--plan-review");
            return a;
        };
        std::atomic<int> alphaAsked{0};
        fake::Engine flaky([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) return alphaAsked++ == 0 ? fake::Reply{.content = "a passing fault", .status = 400} : fake::Reply{alpha};
            if (about(r, "app.beta")) return fake::Reply{beta};
            return fake::Reply{"no verdict here"};
        });
        CHECK_EQ(runLlmPlanner(paid(flaky)), 1);   // the same request is not sent a second time from here
        CHECK_EQ(alphaAsked.load(), 1);
        CHECK_EQ(runLlmPlanner(paid(flaky)), 1);
        const LoadedRunStore loaded = loadRunStore(d / "store");   // a review that judged nothing is a refusal like any other
        CHECK_EQ(std::ranges::count_if(loaded.store.items({}), [](const auto* it) { return it->item.key.ends_with("/review-without-verdict"); }), 2);
        fake::Engine sound([](const fake::Request&, int) { return fake::Reply{"VERDICT: accept\n"}; });
        CHECK_EQ(runLlmPlanner(paid(sound)), 0);
        CHECK_EQ(sound.requestCount(), std::size_t{1});
        removeTree(d);
    }
    {   // C3, H3, and B2: duplicate item count error names the duplicate, obligations rule is omitted when no obligations apply, and entry module sees upstream contracts on initial pass.
        const fs::path d = makeTempDir("module-cards-c3-h3-b2");
        const std::string dupAlpha =
            "{\"items\":["
            "{\"id\":\"test-app-alpha\",\"title\":\"Tests\",\"goal\":\"g\",\"files\":[\"tests/app-alpha.test.mjs\"],\"complexity\":1,\"card\":{\"context\":\"c\",\"acceptance\":[\"tests/app-alpha.test.mjs passes\"],\"include\":[\"src/app-alpha.js\"],\"notes\":[]}},"
            "{\"id\":\"dev-app-alpha\",\"title\":\"Dev\",\"goal\":\"g\",\"files\":[\"src/app-alpha.js\"],\"complexity\":1,\"card\":{\"context\":\"c\",\"contract\":\"alpha(n) returns n + 1\",\"acceptance\":[\"tests/app-alpha.test.mjs passes\"],\"include\":[\"tests/app-alpha.test.mjs\"],\"notes\":[],\"examples\":[\"alpha(1) === 2\",\"alpha(0) === 1\",\"alpha(-1) === 0\"]}},"
            "{\"id\":\"dev-app-alpha\",\"title\":\"DevDup\",\"goal\":\"g\",\"files\":[\"src/app-alpha.js\"],\"complexity\":1,\"card\":{\"context\":\"c\",\"contract\":\"alpha(n) returns n + 1\",\"acceptance\":[\"tests/app-alpha.test.mjs passes\"],\"include\":[\"tests/app-alpha.test.mjs\"],\"notes\":[],\"examples\":[\"alpha(1) === 2\",\"alpha(0) === 1\",\"alpha(-1) === 0\"]}}"
            "]}\n=== FILE: src/app-alpha.js ===\nexport function alpha(n) { return 0; }\n=== END FILE ===\n";
        std::atomic<int> alphaCalls{0};
        std::string retryPrompt, alphaSys, betaPrompt;
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) {
                if (alphaCalls == 0) alphaSys = r.all();
                if (alphaCalls == 1) retryPrompt = r.last();
                return fake::Reply{alphaCalls++ == 0 ? dupAlpha : alpha};
            }
            betaPrompt = r.all();
            return fake::Reply{beta};
        });
        engine.census = false;
        CHECK_EQ(runLlmPlanner(args(d, engine)), 0);
        CHECK(retryPrompt.contains("duplicate 'dev-app-alpha'"));
        CHECK(!alphaSys.contains("# Obligations it meets"));
        CHECK(betaPrompt.contains("# Upstream Module Contracts") && betaPrompt.contains("## dev-app-alpha") && betaPrompt.contains("alpha(n) returns n + 1"));
        removeTree(d);
    }
    {   // A3: PRIOR ... resolved whose deciding words do not stand in the plan leaves the finding open (holding the plan); quoting the revised card closes it.
        const std::string revisedAlpha = cards("app-alpha", "dev-app-alpha", "[]", "alpha(n) returns n + 1 metres");
        const auto runA3 = [&](const char* tag, const std::string& r2Reply, int expectedExit) {
            const fs::path d = makeTempDir(tag);
            int reviews = 0;
            fake::Engine engine([&](const fake::Request& r, int) {
                if (about(r, "app.alpha")) return fake::Reply{reviews == 0 ? alpha : revisedAlpha};
                if (about(r, "app.beta")) return fake::Reply{beta};
                return fake::Reply{reviews++ == 0 ? "FINDING | domain | dev-app-alpha | blocking | the unit is not stated\nVERDICT: revise\n" : r2Reply};
            });
            engine.census = false;
            auto a = args(d, engine);
            a.insert(a.end(), {"--plan-review", "--max-plan-reviews", "4"});
            CHECK_EQ(runLlmPlanner(a), expectedExit);
            const std::string rev = readArtefact(d, artefact::planReview, {});
            removeTree(d);
            return rev;
        };
        CHECK(runA3("module-cards-a3-open", "PRIOR | F1 | resolved | completely invented non-existent text\nVERDICT: accept\n", 1).contains("resolution not shown in the plan"));
        CHECK(!runA3("module-cards-a3-closed", "PRIOR | F1 | resolved | \"n + 1 metres\"\nVERDICT: accept\n", 0).contains("resolution not shown in the plan"));
    }
    {   // D5a: a blocking finding without a verbatim quote on an item unmodified since the clean round counts as standing, so it does not roll back to plan@r1
        const fs::path d = makeTempDir("module-review-d5a-unmodified");
        std::atomic<int> reviews{0};
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha")) return fake::Reply{cards("app-alpha", "dev-app-alpha", "[]", r.all().contains("the unit is not stated") ? "alpha(n) returns n + 1 metres" : "alpha(n) returns n + 1")};
            if (about(r, "app.beta")) return fake::Reply{beta};
            if (reviews++ == 0) return fake::Reply{"FINDING | domain | dev-app-alpha | major | the unit is not stated\nVERDICT: revise\n"};
            return fake::Reply{"PRIOR | F1 | resolved | \"n + 1 metres\"\nFINDING | domain | dev-app-beta | blocking | negative inputs are unhandled\nVERDICT: revise\n"};
        });
        engine.census = false;
        auto a = args(d, engine);
        a.insert(a.end(), {"--plan-review", "--max-plan-reviews", "2"});
        CHECK(runLlmPlanner(a) != 0);
        CHECK(!fs::exists(d / "plan.json"));
        removeTree(d);
    }
    {   // D5b: provider outage (quota_exhausted / HTTP 402) during review or revision after a 0-blocking round never accepts the plan
        for (const bool outageInRevise : {false, true}) {
            const fs::path d = makeTempDir(outageInRevise ? "module-review-d5b-revise-outage" : "module-review-d5b-review-outage");
            std::atomic<int> reviews{0};
            fake::Engine engine([&](const fake::Request& r, int) {
                if (about(r, "app.alpha")) {
                    if (outageInRevise && r.all().contains("the unit is not stated")) return fake::Reply{.content = "spend cap, call limit or bucket used up", .status = 402};
                    return fake::Reply{cards("app-alpha", "dev-app-alpha", "[]", r.all().contains("the unit is not stated") ? "alpha(n) returns n + 1 metres" : "alpha(n) returns n + 1")};
                }
                if (about(r, "app.beta")) return fake::Reply{beta};
                if (reviews++ == 0) return fake::Reply{"FINDING | domain | dev-app-alpha | major | the unit is not stated\nVERDICT: revise\n"};
                return fake::Reply{.content = "spend cap, call limit or bucket used up", .status = 402};
            });
            engine.census = false;
            auto a = args(d, engine);
            a[3] += ",offmachine=1";
            a.push_back("--plan-review");
            CHECK_EQ(runLlmPlanner(a), 2);
            CHECK(!fs::exists(d / "plan.json"));
            const auto desk = FindingDesk::read(d, "plan");
            CHECK(desk && desk->session().outcome != "accepted");
            removeTree(d);
        }
    }
    {   // Stale escalated severity on putBack() rollback: a finding raised major in r1 and escalated to blocking in rolled-back r2 is restored to major
        const fs::path d = makeTempDir("module-review-putback-severity");
        std::atomic<int> reviews{0};
        fake::Engine engine([&](const fake::Request& r, int) {
            if (about(r, "app.alpha"))
                return fake::Reply{cards("app-alpha", "dev-app-alpha", "[]", r.all().contains("the unit is not stated") ? "alpha(n) returns n + 1 broken" : "alpha(n) returns n + 1")};
            if (about(r, "app.beta")) return fake::Reply{beta};
            if (reviews++ == 0) return fake::Reply{"FINDING | domain | dev-app-alpha | major | the unit is not stated\nVERDICT: revise\n"};
            return fake::Reply{"FINDING | domain | dev-app-alpha | blocking | F1: `n + 1 broken` breaks the unit contract\nVERDICT: revise\n"};
        });
        engine.census = false;
        auto a = args(d, engine);
        a.insert(a.end(), {"--plan-review", "--max-plan-reviews", "2"});
        CHECK_EQ(runLlmPlanner(a), 0);
        const std::string plan = slurp(d / "plan.json");
        CHECK(plan.contains("returns n + 1") && !plan.contains("broken"));
        const std::string record = slurp(d / "planner.json");
        CHECK(record.contains("open major finding on dev-app-alpha: F1") && !record.contains("open blocking finding on dev-app-alpha"));
        const auto savedRounds = planning::readPlanReview(readArtefact(d, artefact::planReview, {}));
        const auto savedPlan = Plan::fromJson(plan);
        auto desk = FindingDesk::read(d, "plan");
        CHECK(savedRounds && savedPlan && desk);
        if (savedRounds && savedPlan && desk) {
            const std::string brief;
            planning::PlanFindings pf{std::move(*desk), d, *savedRounds, brief};
            pf.now(*savedPlan, {"app.alpha", "app.beta"});
            const auto open = pf.open();
            CHECK(open.size() == 1 && open[0].id == "F1" && open[0].severity == "major" && pf.stopping().empty());
        }
        removeTree(d);
    }
    {   // Experiment C: 25-module graph with a 24-degree integrator hub (`app-main`) does not explode 1-hop expansion into whole-plan review
        Plan reviewed;
        reviewed.kit = "web/app@1";
        WorkItem mainTest, mainDev;
        mainTest.id = "test-app-main"; mainTest.files = {"tests/app-main.test.mjs"}; mainTest.gate.tests = mainTest.files;
        mainDev.id = "dev-app-main"; mainDev.files = {"src/app-main.js"}; mainDev.gate.tests = mainTest.files;
        mainDev.deps = {"test-app-main"};
        mainDev.card.contract = "boot() wires all modules";
        for (int i = 0; i < 24; ++i) {
            const std::string slug = "app-m" + std::to_string(i);
            WorkItem t, dv;
            t.id = "test-" + slug; t.files = {"tests/" + slug + ".test.mjs"}; t.gate.tests = t.files;
            dv.id = "dev-" + slug; dv.files = {"src/" + slug + ".js"}; dv.gate.tests = t.files;
            dv.deps = {t.id};
            if (i == 1) dv.deps.push_back("dev-app-m2");
            dv.card.contract = "fn" + std::to_string(i) + "()";
            mainDev.deps.push_back(dv.id);
            reviewed.items.push_back(std::move(t));
            reviewed.items.push_back(std::move(dv));
        }
        reviewed.items.push_back(std::move(mainTest));
        reviewed.items.push_back(std::move(mainDev));
        Plan now = reviewed;
        for (WorkItem& it : now.items) {
            if (it.id == "dev-app-main") it.card.contract = "boot() wires all modules cleanly";
            if (it.id == "dev-app-m0") it.card.contract = "fn0() updated";
            if (it.id == "dev-app-m1") it.card.contract = "fn1() updated";
        }
        const std::set<std::string> subset = planning::modulesToReview(reviewed, now, {});
        CHECK(!subset.empty() && subset.size() < 25);
        CHECK(subset == (std::set<std::string>{"app-main", "app-m0", "app-m1", "app-m2"}));

        // scopeOf ignores minor findings so they do not widen a changed-only slice; last round (left <= 1) still reads whole plan
        const fs::path d = makeTempDir("module-expc-scope-minor");
        fake::Engine engine([](const fake::Request& r, int) {
            const std::string all = r.all();
            if (all.contains("# Target Module: ")) {
                std::string made = wideCards(r, 20);
                if (all.contains("the unit is not stated")) {
                    made.replace(made.find("returns n."), 10, "returns m.");
                    made.replace(made.rfind("returns n."), 10, "returns m.");
                }
                return fake::Reply{made};
            }
            if (all.contains("- F1 [")) return fake::Reply{"PRIOR | F1 | resolved | returns m.\nVERDICT: accept\n"};
            if (all.contains("returns m.")) return fake::Reply{"VERDICT: accept\n"};
            return fake::Reply{"FINDING | domain | dev-app-left-part1 | blocking | the unit is not stated\n"
                               "FINDING | domain | dev-app-right-part4 | minor | polish the wording\nVERDICT: revise\n"};
        });
        engine.census = false;
        auto a = args(d, engine);
        recorded::put(d / "design.md", wideDesign(6));
        a.insert(a.end(), {"--plan-review", "--max-plan-reviews", "3", "--findings", "review=changed"});
        CHECK_EQ(runLlmPlanner(a), 0);
        std::vector<std::string> revs;
        for (const auto& r : engine.requests())
            if (!r.all().contains("# Target Module: ")) revs.push_back(r.all());
        CHECK_EQ(revs.size(), std::size_t{3});
        if (revs.size() == 3) {
            CHECK(revs[1].contains("This Review Is Of What Changed"));
            CHECK(!revs[1].contains("\"id\": \"dev-app-right-part4\"") && !revs[1].contains("- F2 ["));
            CHECK(!revs[2].contains("This Review Is Of What Changed"));
        }
        removeTree(d);
    }
    {   // Cross-part PRIOR routing: a review part is never asked PRIOR about a finding whose target card is not shown in that part
        Plan plan;
        plan.kit = "web/app@1";
        for (const char* slug : {"app-a", "app-b", "app-c", "app-d"}) {
            WorkItem t, dv;
            t.id = std::string{"test-"} + slug; t.files = {std::string{"tests/"} + slug + ".test.mjs"}; t.gate.tests = t.files;
            t.card.contract = std::string{"contract for "} + slug;
            dv.id = std::string{"dev-"} + slug; dv.files = {std::string{"src/"} + slug + ".js"}; dv.gate.tests = t.files; dv.deps = {t.id};
            dv.card.contract = std::string{"contract for "} + slug;
            dv.card.examples = {std::string{slug} + "(1) = 1"};
            plan.items.push_back(std::move(t));
            plan.items.push_back(std::move(dv));
        }
        const std::vector<PlanFinding> prior{
            {.category = "domain", .item = "dev-app-a", .severity = "blocking", .text = "unit missing", .id = "F1"},
            {.category = "testability", .item = "test-app-b", .severity = "blocking", .text = "missing edge case", .id = "F2"},
            {.category = "example", .item = "dev-app-c", .severity = "major", .text = "bad example", .id = "F3"},
            {.category = "domain", .item = "dev-app-d", .severity = "blocking", .text = "missing guard", .id = "F4"},
            {.category = "brief-errata", .item = "brief", .severity = "major", .text = "brief typo", .id = "F5"},
        };
        const auto fakeWriter = [](const Plan& part, const std::string&, const std::vector<PlanFinding>* open, const std::string& closing) {
            planning::ReviewText out;
            for (const WorkItem& it : part.items) out.user += "ITEM:" + it.id + "\n";
            if (open)
                for (const PlanFinding& f : *open) out.user += "PRIOR:" + f.id + ":" + f.item + "\n";
            out.user += closing;
            // Force slicing whenever a cards part holds > 2 items (1 module = 2 items), while wiring (4 bare dev items) fits one part.
            const bool isBare = !part.items.empty() && std::ranges::all_of(part.items, [](const WorkItem& it) { return it.card.examples.empty() && !it.id.starts_with("test-"); });
            out.tokens = part.items.size() * 100;
            out.over = (!isBare && part.items.size() > 2) ? 100 : 0;
            return out;
        };
        // Changed-only single part for app-a: only F1 (app-a) and F5 (brief) are asked; F2/F3/F4 are omitted.
        const auto changed = planning::reviewParts(plan, {}, &prior, true, fakeWriter, {"app-a"}, false);
        CHECK(changed && changed->size() == 1);
        if (changed && changed->size() == 1) {
            const std::string& u = (*changed)[0].text.user;
            CHECK(u.contains("PRIOR:F1:") && u.contains("PRIOR:F5:"));
            CHECK(!u.contains("PRIOR:F2:") && !u.contains("PRIOR:F3:") && !u.contains("PRIOR:F4:"));
        }
        // Full sliced review: every part only receives PRIOR findings whose target card is actually shown in that part (brief in part 1).
        const auto sliced = planning::reviewParts(plan, {}, &prior, true, fakeWriter, {}, false);
        CHECK(sliced && sliced->size() == 5);   // 1 wiring + 4 single-module cards parts
        if (sliced) {
            std::set<std::string> askedIds;
            for (const planning::ReviewPart& part : *sliced) {
                for (const PlanFinding& f : prior) {
                    if (!part.text.user.contains("PRIOR:" + f.id + ":")) continue;
                    askedIds.insert(f.id);
                    if (f.item != "brief") CHECK(part.text.user.contains("ITEM:" + f.item + "\n"));
                }
            }
            CHECK(askedIds == (std::set<std::string>{"F1", "F2", "F3", "F4", "F5"}));
        }
    }
    {   // Experiment B eligibility hardening: saysGateCannotPass phrases, test-* contradicting dev-*, duplicate deduplication, and same-module conflict refusal
        const fs::path d = makeTempDir("module-expb-hardening");
        Plan plan;
        plan.kit = "web/app@1";
        WorkItem ta, da, tb, db;
        ta.id = "test-app-alpha"; ta.files = {"tests/app-alpha.test.mjs"}; ta.gate.tests = ta.files;
        da.id = "dev-app-alpha"; da.files = {"src/app-alpha.js"}; da.gate.tests = ta.files; da.deps = {ta.id};
        da.card.contract = "alpha(n) returns n + 1";
        tb.id = "test-app-beta"; tb.files = {"tests/app-beta.test.mjs"}; tb.gate.tests = tb.files;
        db.id = "dev-app-beta"; db.files = {"src/app-beta.js"}; db.gate.tests = tb.files; db.deps = {tb.id, da.id};
        db.card.contract = "beta(n) returns n * 2";
        plan.items = {ta, da, tb, db};
        const std::vector<std::string> mods{"app.alpha", "app.beta"};

        // 1. localised() rejects throws / fails the test / cannot both be met / test-* conflicting with dev-*
        {
            auto desk = FindingDesk::open(d, "plan");
            CHECK(desk && desk->begin({{"test", "1"}}).has_value());
            std::vector<planning::PlanReviewRound> rounds;
            const std::string brief;
            planning::PlanFindings pf{std::move(*desk), d, rounds, brief};
            pf.now(plan, mods);
            CHECK(!pf.localised({"domain", "dev-app-alpha", "blocking", "alpha(null) throws TypeError. Fix: guard null"}));
            CHECK(!pf.localised({"domain", "dev-app-alpha", "blocking", "edge case fails the test. Fix: return 0"}));
            CHECK(!pf.localised({"domain", "dev-app-alpha", "blocking", "the two rules cannot both be met. Fix: pick one"}));
            CHECK(!pf.localised({"interface", "test-app-alpha", "blocking", "test-app-alpha expects 5 while dev-app-alpha returns 2. Fix: align test-app-alpha"}));
            CHECK(!pf.localised({"interface", "test-app-alpha", "blocking", "missing check. Fix: change dev-app-alpha to return 5"}));
            CHECK(pf.localised({"testability", "test-app-alpha", "blocking", "missing empty test. Fix: add a test for empty input"}));
        }

        // 2. Duplicate carried findings on the same module are deduplicated to 1 carried entry
        {
            const fs::path dupDir = makeTempDir("module-expb-dedup");
            {
                auto desk = FindingDesk::open(dupDir, "plan");
                CHECK(desk && desk->begin({{"test", "dup"}}).has_value());
                std::vector<planning::PlanReviewRound> rounds;
                const std::string brief;
                planning::PlanFindings pf{std::move(*desk), dupDir, rounds, brief};
                pf.now(plan, mods);
                PlanReply r1{.verdict = "revise", .findings = {
                    {.category = "domain", .item = "dev-app-alpha", .severity = "blocking", .text = "unit of `alpha` is missing. Fix: state metres"},
                    {.category = "domain", .item = "dev-app-alpha", .severity = "blocking", .text = "the unit of `alpha` is missing. Fix: state metres"},
                }};
                pf.take(r1, 1, "call/r1", {});
                rounds.push_back({.round = 1, .verdict = "revise", .findings = r1.findings});
                const auto asking = pf.handOffs(1, true);
                Plan modified = plan;
                modified.items[1].card.contract = "alpha(n) returns n + 1 (draft)";
                pf.now(modified, mods);
                for (const auto& work : asking.work) pf.answered(1, work, {{.module = 0, .written = true}}, plan, "plan@r2");
                CHECK_EQ(pf.stopping().size(), std::size_t{2});
                CHECK(pf.carry(1, pf.stopping(), "plan@r2"));
            }
            const auto carried = carriedBy(dupDir, "dev-app-alpha");
            CHECK(carried && carried->size() == 1);
            removeTree(dupDir);
        }

        // 3. Conflicting findings on the same module are refused by both carry() and carryMajors()
        {
            const fs::path confDir = makeTempDir("module-expb-conflict");
            {
                auto desk = FindingDesk::open(confDir, "plan");
                CHECK(desk && desk->begin({{"test", "conflict"}}).has_value());
                std::vector<planning::PlanReviewRound> rounds;
                const std::string brief;
                planning::PlanFindings pf{std::move(*desk), confDir, rounds, brief};
                pf.now(plan, mods);
                PlanReply r1{.verdict = "revise", .findings = {
                    {.category = "domain", .item = "dev-app-alpha", .severity = "blocking", .text = "`alpha(n)` negative case unclear. Fix: return 0 for negative n"},
                    {.category = "domain", .item = "dev-app-alpha", .severity = "blocking", .text = "`alpha(n)` negative case unclear. Fix: return null for negative n"},
                    {.category = "domain", .item = "dev-app-beta", .severity = "major", .text = "`beta(n)` unit missing. Fix: state metres"},
                }};
                pf.take(r1, 1, "call/r1", {});
                rounds.push_back({.round = 1, .verdict = "revise", .findings = r1.findings});
                const auto asking = pf.handOffs(1, false);
                Plan modified = plan;
                modified.items[1].card.contract = "alpha(n) returns n + 1 (draft)";
                modified.items[3].card.contract = "beta(n) returns n * 2 (draft)";
                pf.now(modified, mods);
                for (const auto& work : asking.work) pf.answered(1, work, {{.module = 0, .written = true}, {.module = 1, .written = true}}, plan, "plan@r2");
                CHECK(!pf.conflictFree(pf.stopping()));
                CHECK(!pf.carry(1, pf.stopping(), "plan@r2"));
                CHECK(carriedBy(confDir, "dev-app-alpha")->empty());
                // carryMajors carries the clean beta major, and refuses alpha (which has conflicting + uncarried blocking findings)
                pf.carryMajors(1, "plan@r2");
                CHECK(carriedBy(confDir, "dev-app-alpha")->empty());
                CHECK(carriedBy(confDir, "dev-app-beta")->size() == 1);
            }
            removeTree(confDir);
        }
        removeTree(d);
    }
    {   // Early churned-triggered blockerFocus is decoupled from carry=localised: under default carry=none, round-2 churn
        // with 1 blocking finding on app.alpha and 1 major finding on app.beta rewrites ONLY app.alpha (not app.beta).
        const fs::path d = makeTempDir("module-review-churn-blocker-focus");
        std::atomic<int> alphaCalls{0}, betaCalls{0}, reviews{0};
        fake::Engine engine([&](const fake::Request& r, int) {
            const std::string all = r.all();
            if (about(r, "app.alpha")) {
                ++alphaCalls;
                if (all.contains("negative input handling is missing"))
                    return fake::Reply{cards("app-alpha", "dev-app-alpha", "[]", "alpha(n) returns n + 1 metres and handles negative n")};
                if (all.contains("the unit of alpha is missing"))
                    return fake::Reply{cards("app-alpha", "dev-app-alpha", "[]", "alpha(n) returns n + 1 metres")};
                return fake::Reply{alpha};
            }
            if (about(r, "app.beta")) {
                ++betaCalls;
                return fake::Reply{beta};
            }
            const int n = reviews++;
            if (n == 0)
                return fake::Reply{"FINDING | domain | dev-app-alpha | blocking | the unit of alpha is missing\nVERDICT: revise\n"};
            if (n == 1)
                return fake::Reply{"PRIOR | F1 | resolved | \"n + 1 metres\"\n"
                                   "FINDING | domain | dev-app-alpha | blocking | negative input handling is missing\n"
                                   "FINDING | domain | dev-app-beta | major | clarify return label\n"
                                   "VERDICT: revise\n"};
            return fake::Reply{"PRIOR | F2 | resolved | \"handles negative n\"\nVERDICT: accept\n"};
        });
        engine.census = false;
        auto a = args(d, engine);
        a.insert(a.end(), {"--plan-review", "--max-plan-reviews", "3"});
        CHECK_EQ(runLlmPlanner(a), 0);
        CHECK_EQ(alphaCalls.load(), 3);   // initial + r1 + r2 (blocking only)
        CHECK_EQ(betaCalls.load(), 1);    // initial only: blockerFocus at r2 skipped major finding on app.beta
        {
            const auto desk = FindingDesk::read(d, "plan");
            CHECK(desk.has_value());
            if (desk) {
                const FindingRecord* f3 = desk->find("F3");
                CHECK(f3 != nullptr && isOpen(*f3) && !f3->holder.has_value());
                if (f3) {
                    CHECK(std::ranges::none_of(f3->history, [](const ToldEntry& t) { return !t.refusal && t.entry.event == FindingEvent::handOff; }));
                }
            }
        }
        removeTree(d);
    }
    return finish();
}
