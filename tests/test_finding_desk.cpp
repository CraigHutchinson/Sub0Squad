// The live desk (finding_desk.hpp), and the two readers it is fed by: how a role answers a finding (finding_reply.hpp) and who is asked (finding_route.hpp).
#include "check.hpp"
#include "recorded.hpp"
#include "sub0squad/finding_desk.hpp"
#include "sub0squad/finding_reply.hpp"
#include "sub0squad/finding_route.hpp"

#include <filesystem>
#include <string>
#include <vector>

using namespace sub0squad;
namespace fs = std::filesystem;

namespace {

const Actor kReviewer{"plan-reviewer", {}}, kAlpha{"contract-owner", "app.alpha"};

FindingEntry raised(const std::string& text, const std::string& card)
{
    FindingEntry e;
    e.by = kReviewer;
    e.text = text;
    e.evidence = {"call/plan-reviewer/r1"};
    e.grounds = {{"card-line/dev-app-alpha", {card, toString(kAlpha)}}};
    e.marks = {{MarkKind::fingerprint, text}};
    return e;
}

}  // namespace

int main()
{
    {   // what is told is there when the desk is opened again, under the same ids; a step already told changes nothing; ids go on over sessions
        const fs::path d = makeTempDir("finding-desk");
        std::vector<std::string> onDisk;
        {
            auto desk = FindingDesk::open(d, "plan");
            CHECK(desk && desk->session().number == 0 && !desk->session().isOpen());
            CHECK(desk->begin({{"path", "modules"}}).has_value());
            onFindingEntry([&](const std::string& key) { onDisk.push_back(key); });
            CHECK_EQ(desk->raise("r1/raise/a", raised("no unit", "c1")).value_or(""), std::string{"F1"});
            CHECK_EQ(desk->raise("r1/raise/b", raised("no name", "c1")).value_or(""), std::string{"F2"});
            CHECK_EQ(desk->raise("r1/raise/a", raised("no unit", "c1")).value_or(""), std::string{"F1"});   // a step told again
            FindingEntry ask;
            ask.event = FindingEvent::handOff;
            ask.by = {"harness", {}};
            ask.to = kAlpha;
            CHECK(!desk->tell("F1", "r1/ask/F1", ask) && !desk->tell("F1", "r1/ask/F1", ask));
            CHECK(desk->tell("F9", "r1/ask/F9", ask).has_value());   // no such finding
            onFindingEntry({});
            CHECK_EQ(onDisk.size(), std::size_t{3});
        }
        {
            auto desk = FindingDesk::open(d, "plan");
            CHECK(desk && desk->session().isOpen() && desk->session().facts.at("path") == "modules" && desk->all().size() == 2);
            const FindingRecord* first = desk->find("F1");
            CHECK(first && first->holder == kAlpha && first->history.size() == 2 && desk->told("r1/ask/F1") && !desk->told("r1/ask/F2"));
            CHECK(first && desk->causeOf(first->first()) == "r1/raise/a" && first->first().grounds.at("card-line/dev-app-alpha").by == toString(kAlpha) && first->first().text == "no unit");
            FindingEntry again = raised("said in other words", "c2");
            again.marks.push_back(markOf("F2"));
            CHECK_EQ(desk->raise("r2/raise/c", again).value_or(""), std::string{"F2"});   // by its id it is the same one
            CHECK(desk->conclude("held").has_value() && !desk->session().isOpen());
            CHECK(desk->begin({}).has_value() && desk->all().empty());
            CHECK_EQ(desk->raise("r1/raise/a", raised("no unit", "c1")).value_or(""), std::string{"F3"});
        }
        removeTree(d);
    }
    {   // a dispute is by the finding's id, with a reason, and may say whose the matter is
        const auto said = disputesIn("- DISPUTE | F3 | the request fixes it | dev-app-beta\nDISPUTE | F1, F2 | both are there\nDISPUTE | a classic script | the kit has modules\nDISPUTE | F4\n{\"items\":[]}");
        CHECK_EQ(said.size(), std::size_t{4});
        CHECK(said.size() == 4 && said[0].id == "F3" && said[0].why == "the request fixes it" && said[0].whose == "dev-app-beta" && said[1].id == "F1" && said[2].id == "F2" &&
              said[3].id.empty() && said[3].about == "a classic script" && said[3].whose.empty());
        std::string text = "**F12**: a sum below zero";
        CHECK(takeFindingId(text) == "F12" && text == "a sum below zero" && takeFindingId(text).empty());
    }
    {   // one holder: the item it is filed on; the others it names are told beside it
        const std::vector<std::string> modules{"app.alpha", "app.beta", "app.ui.hud", "app.ui.menu"};
        const auto to = [&](const char* category, const char* item, const char* text) { return routeOf({category, item, "blocking", text}, modules); };
        PlanRoute r = to("interface", "dev-app-beta", "`dev-app-alpha` returns `sum`, this reads `total`");
        CHECK(r.holders == std::vector<std::size_t>{1} && r.beside == std::vector<std::size_t>{0} && !r.together);
        r = to("interface", "plan", "`dev-app-beta` and `dev-app-alpha` differ");
        CHECK(r.holders == std::vector<std::size_t>{1} && r.beside == std::vector<std::size_t>{0});   // the first it names
        r = to("domain", "dev-app-ui", "no colour is given");
        CHECK((r.together && r.holders == std::vector<std::size_t>{2, 3}));
        r = to("brief-errata", "brief", "numbers may be negative");
        CHECK(r.together && r.holders.size() == 4);
        r = to("brief-errata", "brief", "`dev-app-alpha` says otherwise");
        CHECK(r.together && r.holders == std::vector<std::size_t>{0});
        CHECK(to("coverage", "plan", "nothing saves the score").holders.empty());
    }
    return finish();
}
