// The one view of the project (canvas-view-adoption.md steps 1 to 3) and the composer that fits a turn, without a model: a band priced in tokens that keeps
// a small project whole and folds a large one from the focus outwards, reads remembered across a role's passes, one answer to every READ, and sections that
// give way in order and say what they were whole.
#include "check.hpp"
#include "recorded.hpp"
#include "sub0squad/brief_amend.hpp"
#include "fake_engine.hpp"
#include "sub0squad/composer.hpp"
#include "sub0squad/referee.hpp"
#include "sub0squad/review.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0platform/file.hpp"
#include "../src/view.hpp"
#include "../src/agent_impl.hpp"
#include "../src/planner_impl.hpp"

#include <filesystem>

using namespace sub0squad;
namespace fs = std::filesystem;

static std::string function(const std::string& name, int lines)
{
    std::string out = "def " + name + "(x):\n";
    for (int i = 0; i < lines; ++i) out += "    x = x + " + std::to_string(i) + "   # step " + std::to_string(i) + " of " + name + "\n";
    return out + "    return x\n\n\n";
}

int main()
{
    const agent::TokenScale scale{4.0, false};
    const std::size_t roomy = 100000;
    agent::ViewInput small;
    small.project = {{"lib/helper.py", function("helper", 6)}};
    small.attempt = {{"app.py", function("main", 6)}};
    small.own = {"app.py"};
    small.nearest = {"lib/helper.py"};
    {   // Small work gets what it needs at once: the files being worked on and their neighbours come back whole, with no read.
        const auto view = agent::renderView(small, {}, {roomy, roomy, scale});
        CHECK(view.own.at("app.py").find("x = x + 5") != std::string::npos);
        CHECK(view.context.find("step 5 of helper") != std::string::npos);
        CHECK(!view.folded && view.over == 0);
        CHECK(view.own.at("app.py") == agent::renderView(small, {}, {roomy, roomy, scale}).own.at("app.py"));   // the same inputs give the same bytes
    }
    agent::ViewInput large = small;
    large.attempt = {{"app.py", function("first", 60) + function("second", 60) + function("third", 60)}};
    for (int i = 0; i < 30; ++i) large.project["other/m" + std::to_string(i) + ".py"] = function("f" + std::to_string(i), 40);
    {   // Large work starts focused: the maximum holds (header rows included), the failure's lines are open, and far files are not.
        const auto view = agent::renderView(large, {"app.py:100", {}}, {600, 1500, scale});
        CHECK(view.over == 0 && view.tokens <= 1500);
        CHECK(view.folded);
        CHECK(view.own.at("app.py").find("step 35 of second") != std::string::npos);
        CHECK(view.own.at("app.py").find("step 35 of third") == std::string::npos);
        CHECK(view.context.find("step 30 of f29") == std::string::npos);
    }
    {   // What was read before opens again, on a later pass, for the same role; a read whose code is gone is dropped and reported.
        const fs::path dir = fs::temp_directory_path() / "s0q-view-kept";
        fs::remove_all(dir);
        const std::string& text = large.attempt.at("app.py");
        const std::string target = agent::keptTarget("app.py", text, {"app.py", 140, 150, {}});
        CHECK_EQ(target, std::string{"third"});
        {
            agent::KeptViews first(dir, "developer", "dev-a");
            first.keep("app.py", target);
        }
        agent::KeptViews next(dir, "developer", "dev-a");
        CHECK_EQ(next.held().size(), static_cast<std::size_t>(1));
        CHECK(agent::KeptViews(dir, "tester", "dev-a").held().empty());   // a different role never inherits it
        const auto view = agent::renderView(large, {"", next.held()}, {600, 2500, scale});
        CHECK(view.own.at("app.py").find("step 35 of third") != std::string::npos);
        std::string moved = text;
        moved.replace(moved.find("def third("), 10, "def final(");
        const auto gone = next.dropOrphans({{"app.py", moved}});
        CHECK_EQ(gone.size(), static_cast<std::size_t>(1));
        CHECK(agent::KeptViews(dir, "developer", "dev-a").held().empty());
        fs::remove_all(dir);
    }
    {   // One READ for every worker: the reader's own file as it stands, any other read only, an unknown path answered with what there is.
        const std::map<std::string, agent::ProjectFile> project{{"lib/helper.py", {small.project.at("lib/helper.py"), "accepted from a"}}};
        const std::map<std::string, std::string> own{{"app.py", small.attempt.at("app.py")}};
        const auto mine = agent::resolveRead({"./app.py", 1, 2, {}}, own, project, 20000);
        CHECK(mine.found && mine.from == 1 && mine.to == 2 && mine.text.find("read only") == std::string::npos);
        CHECK(agent::resolveRead({"lib/helper.py", 1, 2, {}}, own, project, 20000).text.find("read only, accepted from a") != std::string::npos);
        const auto none = agent::resolveRead({"nope.py", 0, 0, {}}, own, project, 20000);
        CHECK(!none.found && none.text.find("app.py, lib/helper.py") != std::string::npos);
        // A gate names a file by the tail of its path: a READ by that name answers with it, unless it could mean two files.
        const auto tail = agent::resolveRead({"helper.py", 1, 2, {}}, own, project, 20000);
        CHECK(tail.found && tail.text.find("lib/helper.py: read only") != std::string::npos);
        auto twice = project;
        twice["other/helper.py"] = {"x = 1\n", "accepted from b"};
        CHECK(!agent::resolveRead({"helper.py", 1, 2, {}}, own, twice, 20000).found);
    }
    {   // Whatever grades an item is on its card: a gate test the card does not include is shown with the files it does, on every executor that reads cards.
        const fs::path dir = fs::temp_directory_path() / "s0q-view-card";
        fs::remove_all(dir);
        Plan plan;
        plan.given = {{"tests/a.test.mjs", "test('adds', () => {});\n"}};
        WorkItem item;
        item.id = "dev-a";
        item.files = {"src/a.js"};
        item.gate.tests = {"tests/a.test.mjs"};
        plan.items = {item};
        long shown = 0;
        const std::string card = agent::buildCard(dir, plan, item, item.id, "baseline", shown, 100000);
        CHECK(card.find("=== FILE: tests/a.test.mjs ===\ntest('adds'") != std::string::npos);
    }
    {   // The composer: the least important gives way first and only as far as needed; what was whole and what was sent are both recorded.
        const TokenCount count = [](std::string_view t) { return t.size(); };
        const auto halve = [](std::string whole) { return [whole](std::size_t room) { return whole.substr(0, room); }; };
        const auto composed = compose({{"card", std::string(40, 'c'), 9, 0, {}},
                                       {"view", std::string(40, 'v'), 2, 10, halve(std::string(40, 'v'))},
                                       {"plan", std::string(40, 'p'), 1, 30, halve(std::string(40, 'p'))}},
                                      100, count);
        CHECK_EQ(composed.texts[2].size(), static_cast<std::size_t>(30));   // the plan first, to its floor
        CHECK_EQ(composed.texts[1].size(), static_cast<std::size_t>(30));   // then the view, by the rest
        CHECK(composed.over == 0 && composed.tokens == 100);
        CHECK(composed.record[2].full == 40 && composed.record[2].sent == 30);
        const auto full = compose({{"card", std::string(200, 'c'), 9, 0, {}}}, 100, count);
        CHECK_EQ(full.over, static_cast<std::size_t>(100));   // nothing is cut to make it fit
        CHECK(composeLine(3, composed.record, "a.py:1", 100, 0).starts_with("{\"turn\":3,\"focus\":\"a.py:1\",\"budget\":100,\"over\":0,\"sections\":[{\"id\":\"card\""));
    }
    {   // A finding is marked under the line it is anchored to, wherever that line now is; one whose line is gone has no mark.
        const std::string reviewed = "def a():\n    return 1\n\n\ndef b():\n    return 2\n";
        Review review;
        review.findings.push_back({"F1", "wrong sum", "app.py:6", "a1", "", Question::wrong});
        review.findings.push_back({"F2", "gone", "app.py:2", "a1", "", Question::gap});
        const std::string now = "# a note added since\n# and another\ndef b():\n    return 2\n";
        const auto marks = agent::findingMarks(review, {{"app.py", reviewed}}, {{"app.py", now}});
        CHECK(marks.size() == 1 && marks.front().line == 4);
        agent::ViewInput input;
        input.attempt = {{"app.py", now}};
        input.own = {"app.py"};
        const auto view = agent::renderView(input, {"", {}, marks}, {0, roomy, scale});
        const std::string& rows = view.own.at("app.py");
        CHECK(rows.find("return 2\n      ^ review finding here: wrong") != std::string::npos);
        CHECK(view.echoes.at("app.py").size() >= 1);   // copied back in a reply, the mark is removed
    }
    {   // Decisions are mounted only when there are some; a refused read says why and how to ask; a reviewer is not shown earlier findings.
        const fs::path dir = fs::temp_directory_path() / "s0q-view-policy";
        fs::remove_all(dir);
        Plan plan;
        for (const char* id : {"dev-a", "dev-b"}) { plan.items.emplace_back(); plan.items.back().id = id; plan.items.back().files = {std::string{id} + ".py"}; }
        CHECK(!agent::projectFiles({}, plan, dir, "dev-a").contains("@decisions/plan.md"));
        recorded::put(dir / "design-brief.md", decideInBrief("# Brief\nshape\n", {"names are lower case"}));
        CHECK(accept(dir, "dev-b", {{"dev-b.py", "def secret(x):\n    return x * 41\n"}}, "dev-b").has_value());
        recorded::put(dir / "nodes/dev-a/pass-1/gaps.json", setAsideJson({{.file = "tests/t.py", .name = "exact timing", .id = "i", .why = "w"}}));
        recorded::put(dir / "nodes/dev-a/pass-1/gate.txt", "GATE FAIL\n");
        Review earlier;
        earlier.node = "dev-a";
        earlier.reviewer = "reviewer:x";
        earlier.artefact = "x";
        earlier.verdict = "revise";
        earlier.findings.push_back({"F1", "the sum is wrong", "dev-a.py:1", "a1", "", Question::wrong});
        recorded::put(dir / "nodes/dev-a/pass-1/review.json", toJson(earlier));
        const auto project = agent::projectFiles({}, plan, dir, "dev-a");
        CHECK(project.at("@decisions/plan.md").text.find("names are lower case") != std::string::npos && project.at("@decisions/plan.md").text.find("shape") == std::string::npos);
        CHECK(project.at("@decisions/dev-a.md").text.find("`exact timing` of tests/t.py is set aside") != std::string::npos);
        const auto refused = agent::resolveRead({"dev-b.py", 1, 2, {}}, {}, project, 20000);
        CHECK(refused.text.find("refused: 'dev-b' is not part of your build") != std::string::npos && refused.text.find("CONCERN") != std::string::npos);
        CHECK(refused.text.find("41") == std::string::npos);
        CHECK(project.at("@findings/dev-a.md").text.find("the sum is wrong") != std::string::npos);
        Review settled = settledReview(earlier, "dev-a", 1, {{"F2", "the sum is not rounded", "dev-a.py:1", "a1", "", Question::gap}});
        recorded::put(dir / "nodes/dev-a/pass-1/review-settled.json", toJson(settled));   // what the decision took is what the next pass reads, wherever it reads it
        const auto told = agent::projectFiles({}, plan, dir, "dev-a");
        CHECK(told.at("@findings/dev-a.md").text.contains("the sum is not rounded") && !told.at("@findings/dev-a.md").text.contains("the sum is wrong"));
        CHECK(agent::reviewFindingsFor(dir, "dev-a", 2).contains("the sum is not rounded") && !agent::reviewFindingsFor(dir, "dev-a", 2).contains("the sum is wrong"));
        const auto judging = agent::projectFiles({}, plan, dir, "dev-a", "reviewer");
        CHECK(judging.at("@findings/dev-a.md").text.find("not shown: a review judges the work afresh") != std::string::npos);
        CHECK(agent::resolveRead({"@findings/dev-a.md", 1, 2, {}}, {}, judging, 20000).text.find("refused:") != std::string::npos);
        fs::remove_all(dir);
    }
    {   // A measured ratio is kept in the workflow's record of the engine's profile: later jobs read it instead of measuring again.
        const fs::path dir = fs::temp_directory_path() / "s0q-view-cpt";
        fs::remove_all(dir);
        fake::Engine engine(std::vector<fake::Reply>{});
        engine.tokenizes = 5;
        const auto profile = EngineProfile::parse(engine.profile());
        CHECK(profile.has_value());
        if (profile) {
            const auto first = agent::tokenScale(*profile, std::string(4000, 'a'), dir);
            CHECK(!first.estimated && first.charsPerToken > 4.0 && first.charsPerToken < 6.0);
            engine.tokenizes = 0;   // nothing to measure with now
            const auto later = agent::tokenScale(*profile, std::string(4000, 'a'), dir);
            CHECK(!later.estimated && later.charsPerToken == first.charsPerToken);
        }
        fs::remove_all(dir);
    }
    {   // What a document says that an earlier section holds byte for byte is sent once, under its heading, and recorded; code and a part of a line never are.
        const TokenCount count = [](std::string_view t) { return t.size(); };
        const std::string rule = "Every length is in metres, and none is negative.";
        const Section brief{.id = "brief", .text = "# Brief\n## Units\n" + rule + "\n\n## Page\nOne page.\n", .priority = 9, .document = true};
        const std::string design = "\n# Design\n## Shared units\n" + rule + "\n\n## Own\nThe ball is round, and this is said here only.\n";
        const auto once = compose({brief, {.id = "design", .text = design, .priority = 9, .document = true}}, 10000, count);
        CHECK_EQ(once.texts[0], brief.text);
        CHECK_EQ(once.texts[1], std::string{"\n# Design\n## Shared units\n(as said above)\n\n## Own\nThe ball is round, and this is said here only.\n"});
        CHECK(once.record[1].saidBefore == std::vector<std::string>{"## Shared units"} && once.record[1].full == design.size() && once.record[1].sent == once.texts[1].size());
        CHECK(composeLine(1, once.record, "", 10000, 0).contains("\"saidBefore\":[\"## Shared units\"]") && !composeLine(1, {once.record[0]}, "", 10000, 0).contains("saidBefore"));
        const auto code = compose({brief, {.id = "code", .text = design, .priority = 9}}, 10000, count);
        CHECK_EQ(code.texts[1], design);
        const std::string part = "## Other\nis in metres, and none is negative.\n";
        const auto partly = compose({brief, {.id = "design", .text = part, .priority = 9, .document = true}}, 10000, count);
        CHECK_EQ(partly.texts[1], part);
    }
    {   // The plan review is composed: whole while it fits, else the existing source gives way to one view of the project, the changed module and its siblings.
        Plan plan;
        plan.kit = "py/app@1";
        plan.base = {{"big.py", function("grow", 300) + function("keep", 300)}, {"sibling.py", function("lend", 300)}};
        plan.items.emplace_back();
        plan.items.back().id = "dev-big";
        plan.items.back().files = {"big.py"};
        const std::string none;
        const planning::ReviewRequest ask{.request = "grow it", .plan = plan, .designDoc = none, .designBrief = none};
        const auto sent = [&](std::size_t budget) {
            const auto composed = compose(planning::planReviewSections(ask, scale), budget, [&](std::string_view t) { return scale.tokens(t); });
            std::string out;
            for (const auto& text : composed.texts) out += text;
            return out;
        };
        const std::string whole = sent(1000000), folded = sent(4000);
        CHECK(whole.find(planning::changedSources(plan)) != std::string::npos);   // as it was sent before there was anything to fit
        CHECK(folded.size() < whole.size() / 3);
        CHECK(folded.find("their siblings, folded") != std::string::npos && folded.find("sibling.py") != std::string::npos);
        CHECK(folded.find("def grow(x):") != std::string::npos && folded.find("step 299 of grow") == std::string::npos);
        // A stub is named where the plan names it, and says its text is left out: never an empty list beside the files (calc-haiku-12).
        plan.scaffold = {{"src/x.js", "export function hidden() {}\n"}};
        const std::string judged = sent(1000000);
        CHECK(!judged.contains("\"scaffold\": []") && !judged.contains("\"scaffold\":[]") && judged.contains("src/x.js") && judged.contains("its text is not shown here") && !judged.contains("hidden()"));
        // The review judges calls the cards make on the supplied files: it is shown what they provide, read from their code, never their names alone
        // (calc-haiku-6: "I was not shown the helper or server contents").
        Plan web;
        web.kit = "web/app@1";
        const std::string existing = planning::existingSection(web);
        CHECK(existing.contains("Files already supplied") && existing.contains("openPage(") && existing.contains("startServer("));
    }
    {   // An engine whose price steps up with the prompt: a turn is held under the step, and a review is cut into parts of near one size that pass it nowhere.
        auto priced = *EngineProfile::parse("p=http://127.0.0.1:1/v1,ctx=200000,cpt=2.5");
        const std::size_t window = turnBudget(priced, 50000);
        CHECK_EQ(window, turnBudget(200000, 50000));
        priced.priceStepTokens = 100000;
        CHECK_EQ(turnBudget(priced, 50000), static_cast<std::size_t>(100000 - 100000 / 32));
        CHECK_EQ(turnBudget(priced, 150000), turnBudget(200000, 150000));   // the window is the smaller
        const auto planOf = [](int modules, std::size_t said) {
            Plan plan;
            plan.kit = "web/app@1";
            for (int i = 0; i < modules; ++i) {
                WorkItem item;
                item.id = "dev-app-m" + std::to_string(i);
                item.files = {"src/app-m" + std::to_string(i) + ".js"};
                item.card.contract = "m" + std::to_string(i) + "()";
                item.card.notes = {std::string(said, 'n')};
                plan.items.push_back(std::move(item));
            }
            return plan;
        };
        const std::string design, brief(60000, 'b'), system = "judge it";
        const auto partsOf = [&](const Plan& plan, const EngineProfile& engine, const std::string& shared) {
            return planning::reviewParts(plan, design, nullptr, true, [&](const Plan& part, const std::string& text, const std::vector<PlanFinding>* prior, const std::string& closing) {
                return planning::planReviewRequest({.request = "a game", .plan = part, .whole = &plan, .designDoc = text, .designBrief = shared, .priorOpen = prior}, engine, system, {}, 1, closing);
            });
        };
        const Plan plan = planOf(17, 14000);   // about 97,000 tokens of cards beside 24,000 of brief: more than the step, less than the window
        EngineProfile unpriced = priced;
        unpriced.priceStepTokens = 0;
        const auto whole = partsOf(plan, unpriced, brief), parts = partsOf(plan, priced, brief);
        CHECK(whole && whole->size() == 1 && whole->front().name.empty() && !whole->front().text.record.contains("overStep"));
        CHECK(parts && parts->size() == 3);   // the wiring, and the cards in two
        std::size_t shown = 0, least = 1000000, most = 0;
        for (const auto& part : parts ? *parts : std::vector<planning::ReviewPart>{}) {
            CHECK(part.text.over == 0 && part.text.overStep == 0 && part.text.tokens < 100000);
            if (!part.name.starts_with("cards")) continue;
            least = std::min(least, part.text.tokens);
            most = std::max(most, part.text.tokens);
            for (const WorkItem& item : plan.items) shown += part.text.user.contains("\"id\": \"" + item.id + "\"") || part.text.user.contains("\"id\":\"" + item.id + "\"");
        }
        CHECK_EQ(shown, plan.items.size());
        CHECK(least * 10 > most * 8);   // packed as full as they go, the last would hold what is left over
        // One module past the step on its own is read all the same, by itself, and the record says what it is over.
        Plan heavy = planOf(12, 14000);
        heavy.items[3].card.notes = {std::string(230000, 'n')};
        const auto mixed = partsOf(heavy, priced, brief);
        CHECK(mixed && std::ranges::count_if(*mixed, [](const auto& part) { return part.text.overStep > 0; }) == 1);
        CHECK(mixed && mixed->back().text.overStep > 0 && mixed->back().text.record.contains("\"overStep\":") && mixed->back().text.over == 0);
        // `findings.parts=small`: twice as many parts of full cards, each card still in one; the wiring is cut as before, and a plan that fits one request is read whole.
        const auto written = [&](const Plan& of) {
            return planning::ReviewWriter{[&, at = &of](const Plan& part, const std::string& text, const std::vector<PlanFinding>* prior, const std::string& closing) {
                return planning::planReviewRequest({.request = "a game", .plan = part, .whole = at, .designDoc = text, .designBrief = brief, .priorOpen = prior}, priced, system, {}, 1, closing);
            }};
        };
        const auto full = planning::reviewParts(plan, design, nullptr, true, written(plan)), fine = planning::reviewParts(plan, design, nullptr, true, written(plan), {}, true);
        const auto cardParts = [](const auto& parts) { return parts ? std::ranges::count_if(*parts, [](const auto& part) { return part.name.starts_with("cards"); }) : 0; };
        CHECK(full && fine && cardParts(full) > 0 && cardParts(fine) == 2 * cardParts(full) && fine->size() - full->size() == static_cast<std::size_t>(cardParts(full)));
        for (const WorkItem& item : plan.items)
            CHECK(fine && std::ranges::count_if(*fine, [&](const auto& part) { return part.name.starts_with("cards") && part.text.user.contains("\"id\": \"" + item.id + "\""); }) == 1);
        const Plan little = planOf(2, 100);
        const auto once = planning::reviewParts(little, design, nullptr, true, written(little), {}, true);
        CHECK(once && once->size() == 1 && once->front().name.empty());
        // A prior finding is asked of one part, one that shows what it is about: a wiring part holds no acceptance line and no test card (tennis-haiku-full-3).
        Plan told = plan;
        for (int i = 0; i < 17; ++i) {
            WorkItem test;
            test.id = "test-app-m" + std::to_string(i);
            test.files = {"tests/app-m" + std::to_string(i) + ".test.mjs"};
            test.card.contract = "m" + std::to_string(i) + "()";
            test.card.acceptance = {"m" + std::to_string(i) + " is seen to move"};
            told.items.push_back(std::move(test));
        }
        const std::vector<PlanFinding> open{{"interface", "dev-app-m1", "blocking", "`dev-app-m1` and `dev-app-m16` differ", {}, {}, "F1"}, {"tests", "test-app-m2", "major", "nothing checks a stop", {}, {}, "F2"},
                                            {"tests", "dev-app-m16", "major", "`dev-app-m1` is asked for \"m16 is seen to move\"", {}, {}, "F3"}, {"domain", "dev-app-m16", "major", "no unit is said", {}, {}, "F4"},
                                            {"coverage", "plan", "blocking", "nothing keeps the score", {}, {}, "F5"}};
        const auto putTo = planning::reviewParts(told, design, &open, true, [&](const Plan& part, const std::string& text, const std::vector<PlanFinding>* prior, const std::string& closing) {
            return planning::planReviewRequest({.request = "a game", .plan = part, .whole = &told, .designDoc = text, .designBrief = brief, .priorOpen = prior}, priced, system, {}, 1, closing);
        });
        CHECK(putTo && putTo->size() > 2);
        for (const PlanFinding& f : open) {
            std::vector<const planning::ReviewPart*> asked;
            for (std::size_t i = 0; putTo && i < putTo->size(); ++i)
                if (const auto& part = (*putTo)[i]; part.text.user.contains("- " + f.id + " [")) asked.push_back(&part);
            CHECK_EQ(asked.size(), std::size_t{1});
            const bool wiring = f.id == "F1" || f.id == "F5";
            CHECK(asked.size() == 1 && asked[0]->name.starts_with(wiring ? "wiring" : "cards") && (wiring || asked[0]->text.user.contains("\"id\": \"" + f.item + "\"")));
        }
        // What every part repeats is past the step already: parts would save nothing, so the plan is read whole.
        const auto shared = partsOf(planOf(12, 4000), priced, std::string(260000, 'b'));
        CHECK(shared && shared->size() == 1 && shared->front().name.empty() && shared->front().text.overStep > 0);
    }
    {   // The author of the tests left a question open (calc-haiku-full-4): the developer those tests grade is told, as a question.
        const fs::path d = makeTempDir("tester-concern");
        Plan p;
        p.kit = "web/app@1";
        WorkItem t; t.id = "test-x"; t.files = {"tests/x.test.mjs"};
        WorkItem dev; dev.id = "dev-x"; dev.goal = "g"; dev.files = {"src/x.js"}; dev.deps = {"test-x"}; dev.card.contract = "c";
        p.items = {t, dev};
        recorded::put(d / "nodes" / "test-x" / "pass-1" / "concerns.md", "## CONCERN: wrong  (test-x, turn 1)\n\nan old question\n\n");
        recorded::put(d / "nodes" / "test-x" / "pass-2" / "concerns.md", "## CONCERN: underspecified  (test-x, turn 1)\n\nis a bad hash 'empty' or 'malformed'?\n\n");
        long tests = 0;
        CHECK(!agent::buildCard(d, p, dev, "dev-x", "baseline", tests, 100000).contains("raised about the contract"));   // nothing accepted yet
        recorded::put(d / "nodes" / "test-x" / "accepted.json", "{\"item\":\"test-x\",\"attempt\":2}");
        const std::string card = agent::buildCard(d, p, dev, "dev-x", "baseline", tests, 100000);
        CHECK(card.contains("author of your tests ('test-x') raised about the contract") && card.contains("- underspecified: is a bad hash") && !card.contains("an old question"));
        CHECK(!agent::buildCard(d, p, t, "test-x", "baseline", tests, 100000).contains("raised about the contract"));
    }
    return finish();
}
