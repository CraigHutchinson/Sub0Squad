// The one view of the project (canvas-view-adoption.md steps 1 to 3) and the composer that fits a turn, without a model: a band priced in tokens that keeps
// a small project whole and folds a large one from the focus outwards, reads remembered across a role's passes, one answer to every READ, and sections that
// give way in order and say what they were whole.
#include "check.hpp"
#include "sub0squad/composer.hpp"
#include "../src/view.hpp"
#include "../src/agent_impl.hpp"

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
    return finish();
}
