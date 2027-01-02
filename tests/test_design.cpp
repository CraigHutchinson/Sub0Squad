// A module design (docs/sessions/design-first.md, D1): parsed from design.md, projected to its leaf modules in dependency order.
#include "check.hpp"
#include "fake_engine.hpp"
#include "sub0platform/process.hpp"
#include "sub0squad/brief_amend.hpp"
#include "sub0squad/design.hpp"
#include "sub0squad/kit.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/supplied.hpp"
#include <sub0canvas/blocks.hpp>
#include <sub0canvas/markers.hpp>
#include "sub0squad/plan_checks.hpp"

#include <fstream>
#include <vector>
#include <sstream>

using namespace sub0squad;

namespace {

bool contains(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }

std::string module(const std::string& id, const std::string& extra = {}) { return "## " + id + "\n" + extra + "Check: unit tests\n\n"; }

std::string errorOf(const std::string& markdown)
{
    const auto p = projectDesign(markdown);
    return p ? std::string{"(projected)"} : p.error();
}

}  // namespace

// A ruling or a proof that a rule cannot hold rewords it wherever it stands: the brief, the design, every card (calc-haiku-full-17: ruled impossible, amended nowhere).
static void ruled()
{
    const std::string brief = "## Obligations\n- R1: the page shows a hint\n- P7: typing 1e400 shows `too large to show`\nFlow: 1e400 gives `too large to show` and keeps the prompt\nFlow: 1e gives `not a number`\n";
    const DesignTexts held{.brief = brief, .design = "## app.page\nObservable: 1e400 shows `too large to show`\n"};
    const Ruling made = amendByRuling(held, {"typing 1e400 shows `too large to show` | typing 1e400 shows `not a number`", "1e400 shows `too large to show` | 1e400 shows `not a number`"}, "");
    CHECK(made.refused.empty() && made.made.size() == 2u);
    CHECK(contains(made.texts.brief, "P7: typing 1e400 shows `not a number`") && contains(made.texts.design, "Observable: 1e400 shows `not a number`"));
    CHECK(amendByRuling(held, {"too large to show | not a number"}).refused.size() == 1u);   // the brief holds it twice: a longer quote is asked for
    CHECK(amendByRuling(held, {"the page shows a hint | the page shows nothing"}).refused.size() == 1u);   // the request's own
    CHECK(amendByRuling(held, {"no such words | other words"}).refused.size() == 1u);
    CHECK(amendByRuling(held, {"only on the card | said otherwise"}, "it is only on the card").refused.empty());
    Plan plan;
    plan.items.emplace_back();
    plan.items.back().card.contract = "1e400 is `too large to show`; `too large to show` is a hint";
    plan.items.back().card.acceptance = {"1e400 reads `too large to show`"};
    amendCards(plan, {"`too large to show` | `not a number`"});
    CHECK_EQ(plan.items.back().card.contract, std::string{"1e400 is `not a number`; `not a number` is a hint"});
    CHECK_EQ(plan.items.back().card.acceptance.front(), std::string{"1e400 reads `not a number`"});
}

// The brief alone, as the findings on it leave it.
static std::string amendBrief(std::string_view brief, std::vector<PlanFinding>& findings) { return amendTexts({.brief = std::string{brief}, .design = {}}, findings).brief; }

// A finding on the brief changes what the brief says, so that no reader is told a rule and its correction; what cannot be edited in stands above it.
static void amended()
{
    const std::string brief = "Kit: web/app@1\n\n## Obligations\n- R1: a result has exactly one\n  of two shapes\n- R2: ten rows\n";
    const auto finding = [](const char* item, const char* severity, std::vector<std::string> replaces) {
        return std::vector<PlanFinding>{{"domain", item, severity, "amend the brief so a third is allowed", std::move(replaces)}};
    };
    auto found = finding("brief", "major", {" exactly one of two shapes | exactly one of three shapes"});   // whatever the category; the brief wraps the quote
    const std::string next = amendBrief(brief, found);
    CHECK_EQ(next, std::string{"Kit: web/app@1\n\n## Obligations\n- R1: a result has exactly one of three shapes\n- R2: ten rows\n"});
    CHECK(contains(found[0].outcome, "now says: exactly one of three shapes") && contains(found[0].told(), "[domain] amend the brief"));
    found[0].outcome.clear();
    CHECK_EQ(amendBrief(next, found), next);   // the same finding again changes nothing and notes nothing
    CHECK(contains(found[0].outcome, "already says"));
    auto wider = finding("`Design Brief`", "major", {"\"ten rows\" | \"ten rows or none\""});
    const std::string once = amendBrief(brief, wider);
    CHECK(contains(once, "R2: ten rows or none\n"));
    CHECK_EQ(amendBrief(once, wider), once);   // the new words hold the old ones

    // What the harness reads by its place is never lost, and a quote must name one place: the words then stand above the brief, which is left as it was.
    for (const char* edit : {"R2: ten rows | twenty rows", "Kit: web/app@1 | Kit: py/app@1", "## Obligations | ## Wishes", "twelve rows | twenty rows", "s | t", "- | *"}) {
        auto refused = finding("brief", "blocking", {edit});
        const std::string noted = amendBrief(brief, refused);
        CHECK(noted.starts_with("## Overrides (") && noted.ends_with("\n## Brief\n" + brief) && contains(refused[0].outcome, "noted above"));
        CHECK(obligationsOf(noted).size() == 2 && obligationsOf(noted)[1].text == "ten rows");
    }
    auto minor = finding("brief", "minor", {});
    CHECK_EQ(amendBrief(brief, minor), brief);
    auto overruled = finding("brief", "overruled", {"ten rows | no rows"});
    CHECK_EQ(amendBrief(brief, overruled), brief);
    auto card = finding("dev-a", "blocking", {"words of a card | other words"});   // an edit of a card is not the brief's to note
    CHECK_EQ(amendBrief(brief, card), brief);
    auto unquoted = finding("brief", "major", {});
    const std::string above = amendBrief(brief, unquoted);
    CHECK(contains(above, "- amend the brief so a third is allowed\n"));
    CHECK_EQ(amendBrief(above, unquoted), above);
    auto table = finding("brief", "major", {"| a | b | | | a | c |"});   // a quote may hold bars
    CHECK_EQ(amendBrief("| a | b |\n", table), std::string{"| a | c |\n"});
    CHECK_EQ(amendBrief("| a | c |\n", table), std::string{"| a | c |\n"});   // the same edit is already made
    auto mixedSpacing = finding("brief", "major", {"old | text|new"});
    CHECK_EQ(amendBrief("old | text\n", mixedSpacing), std::string{"new\n"});   // the old quote identifies an unpadded separator
    auto unrelatedNew = finding("brief", "major", {"A|B | C"});
    CHECK_EQ(amendBrief("A|B\nB | C\n", unrelatedNew), std::string{"C\nB | C\n"});   // an unrelated held new quote cannot displace the old one
    auto replay = finding("brief", "major", {"A|B | keep A|B"});
    CHECK_EQ(amendBrief("A\nB | keep A|B\n", replay), std::string{"A\nB | keep A|B\n"});   // an already-made edit never mutates a separate prefix

    // Lylat Qwen's plan reviewer quoted the stale Provides signature. Its union bars belong to the signatures, not to the edit.
    auto lock = finding("brief", "major", {"getLockOnTarget() -> {id, progress}|null; | getLockOnTarget() -> {id, progress, targetPosition}|null;"});
    const std::string lockBrief = "getLockOnTarget() returns {id, progress, targetPosition} for the HUD.\n";
    const std::string lockDesign = "## app\nGame\n## app.weapons\nProvides: getLockOnTarget() -> {id, progress}|null;\n";
    const DesignTexts lockAmended = amendTexts({lockBrief, lockDesign}, lock);
    CHECK(contains(lockAmended.design, "Provides: getLockOnTarget() -> {id, progress, targetPosition}|null;\n"));   // the signature is corrected where it is stated
    CHECK(lockAmended.brief == lockBrief);                                                                          // and not noted a second time above the brief
    CHECK(!contains(lock[0].outcome, "null; | getLockOnTarget()"));

    // A review may add to what a module offers; it may not rename or remove an offered name, or offer one a second module already does.
    const std::string offers = "## app\nGame\n## app.a\nProvides: step(s);\n## app.b\nProvides: draw(s);\n";
    const auto amendedBy = [&](std::string edit) { return amendDesign(offers, "", {std::move(edit)}); };
    CHECK(contains(amendedBy("Provides: step(s); | Provides: step(s); steer(s);").design, "Provides: step(s); steer(s);\n"));
    CHECK_EQ(amendedBy("Provides: step(s); | Provides: tick(s);").design, offers);
    CHECK_EQ(amendedBy("Provides: step(s); | Provides: step(s); draw(s);").design, offers);

    auto ambiguous = finding("brief", "major", {"absent | unknown | something"});
    CHECK_EQ(amendBrief(brief, ambiguous), brief);
    CHECK(contains(ambiguous[0].outcome, "ambiguous"));
    auto incomplete = finding("brief", "major", {"oldType|null |"});
    CHECK_EQ(amendBrief(brief, incomplete), brief);
    CHECK(contains(incomplete[0].outcome, "lacks one of its sides"));

    // A later decision on the same names supersedes the earlier one; a note the brief comes to say itself goes.
    CHECK(decisionsOf(brief).empty());
    const std::string decided = decideInBrief(brief, {" `speed` and `drag` are in metres in `dev-a`", " `rows` start at 0"});
    const std::string again = decideInBrief(decided, {"`speed` and `drag` are in feet"});
    CHECK(contains(decisionsOf(again), "in feet") && !contains(again, "metres") && contains(decisionsOf(again), "`rows` start at 0") && !contains(decisionsOf(again), "Kit"));
    CHECK(again.ends_with("\n## Brief\n" + brief));
    auto note = finding("brief", "major", {"no such words | `lives` and `score` start at 3"});
    const std::string both = amendBrief(again, note);
    CHECK(contains(both, "\n## Overrides (") && !decisionsOf(both).empty() && !contains(decisionsOf(both), "lives"));
    auto edited = finding("brief", "major", {"ten rows | ten rows; `lives` and `score` start at 5"});
    const std::string last = amendBrief(both, edited);
    CHECK(!contains(last, "## Overrides") && contains(last, "start at 5") && !contains(last, "start at 3"));
    auto decision = finding("brief", "major", {"are in feet | are in yards"});
    CHECK(contains(decisionsOf(amendBrief(last, decision)), "are in yards"));

    const PlanReply said = readPlanReply("FINDING | domain | brief | major | wrong\nREPLACE | a | b\n- REPLACE | c | d | e\nREPLACE | no new words |\nREPLACE the rest\nVERDICT: revise\n");
    CHECK(said.findings.size() == 1 && said.findings[0].replaces == (std::vector<std::string>{" a | b", " c | d | e"}) && said.dropped.size() == 1);
    CHECK(readPlanReply("FINDING | domain | brief | major | wrong\nREPLACE | a | half of what was m").findings[0].replaces.empty());   // cut off
    CHECK(readPlanReply("REPLACE | a | b\nVERDICT: accept\n").dropped.size() == 1);
    // An edit written above its finding is the brief's all the same, and no reader of the brief is sent to a line of the review (calc-haiku-full-6).
    PlanReply above1 = readPlanReply("FINDING | interface | test-a | major | name it\nREPLACE | ten rows | twelve rows\nFINDING | brief-errata | brief | major | the count is wrong. Fix: see the REPLACE line above.\nVERDICT: revise\n");
    CHECK(above1.findings.size() == 2 && above1.findings[0].replaces.empty() && above1.findings[1].replaces.size() == 1);
    CHECK(contains(amendBrief(brief, above1.findings), "R2: twelve rows\n"));
    std::vector<PlanFinding> pointer{{"domain", "brief", "major", "the count is wrong. Fix: see the REPLACE line above."}};
    CHECK(contains(amendBrief(brief, pointer), "- the count is wrong.\n") && !contains(amendBrief(brief, pointer), "REPLACE"));
    const PlanReply both1 = readPlanReply("FINDING | domain | brief | major | one\nREPLACE | a | b\nFINDING | domain | brief | major | two\nVERDICT: revise\n");
    CHECK(both1.findings[0].replaces.size() == 1 && both1.findings[1].replaces.empty());
}

// The module design is amended by the brief: one place, no fact of a module and no request changed, and no value the brief does not state (calc-haiku-qt-3).
static void designAmended()
{
    const std::string brief = "## Obligations\n- R1: a field that is no number shows `enter two numbers`\n- R2: at most 12 rows\n";
    const std::string design = "## app\na page with 3 rows\nCheck: it works\n\n## app.run\nProvides: run(a, b)\nObservable: with `abc` in a field, it shows `invalid input`\nObservable: it keeps 3 rows\n"
                               "Check: tests of the shown text\nSplit: write\nA wrong field shows `invalid input`, a right one the sum.\n";
    const DesignAmendment done = amendDesign(design, brief, {" in a field, it shows `invalid input` | in a field, it shows `enter two numbers`", "keeps 3 rows | keeps 12 rows"});
    CHECK(done.made.size() == 2 && done.refused.empty());
    CHECK(contains(done.design, "Observable: with `abc` in a field, it shows `enter two numbers`\nObservable: it keeps 12 rows\n") && contains(done.design, "A wrong field shows `invalid input`"));
    for (const auto& [edit, why] : std::vector<std::pair<std::string, std::string>>{{"`invalid input` | `enter two numbers`", "more than once"},
                                                                                     {"shows `no such text` | shows `enter two numbers`", "not in the design"},
                                                                                     {"it keeps 3 rows | it keeps 7 rows", "does not state `7`"},
                                                                                     {"abc` in a field | abc` in a field with \"some words\"", "does not state `some words`"},
                                                                                     {"run(a, b) | walk(a, b)", "heading or facts"},
                                                                                     {"a page with 3 rows | a page with 12 rows", "the request"},
                                                                                     {"Observable: it keeps 3 rows | it keeps 3 rows", "heading or facts"},
                                                                                     {"no bar", "it is not"}}) {
        const DesignAmendment refused = amendDesign(design, brief, {edit});
        CHECK(refused.design == design && refused.made.empty() && refused.refused.size() == 1 && contains(refused.refused[0], why));
    }
    // A signature may be corrected, in every place that states it; what a module offers may grow, never lose or rename a name (lylat-qwen-max-polish-1: the review's corrections).
    const std::string offers = "## app.a\nProvides: get() -> {id, at}|null; set(v)\n## app.b\nIt calls get() -> {id, at}|null each frame.\n";
    const DesignAmendment corrected = amendDesign(offers, brief, {"get() -> {id, at}|null | get() -> {id, at, to}|null"});
    CHECK(corrected.made.size() == 1 && corrected.design == "## app.a\nProvides: get() -> {id, at, to}|null; set(v)\n## app.b\nIt calls get() -> {id, at, to}|null each frame.\n");
    for (const char* other : {"; set(v) | ", "set(v) | put(v)"}) CHECK(amendDesign(offers, brief, {other}).design == offers);
    // A finding's edit is made in whichever document it quotes, in both where both say it; one made in the design is not noted above the brief, which was right.
    std::vector<PlanFinding> found{{"brief-errata", "brief", "major", "the design's message is not the brief's", {"it shows `invalid input` | it shows `enter two numbers`"}}};
    const DesignTexts left = amendTexts({brief, design}, found);
    CHECK(left.brief == brief && contains(left.design, "it shows `enter two numbers`") && contains(found[0].outcome, "the module design now says"));
    std::vector<PlanFinding> both{{"brief-errata", "brief", "major", "one word for it", {"a field | an input"}}};
    const DesignTexts twice = amendTexts({"- R1: a field is read\n", "## app\nx\n## app.run\nObservable: a field is read\n"}, both);
    CHECK(contains(twice.brief, "R1: an input is read") && contains(twice.design, "Observable: an input is read"));
    std::string reply = "REPLACE | a | b\n- REPLACE is a word\nREPLACE | c | d\n\nNONE\n";
    CHECK(takeEdits(reply) == (std::vector<std::string>{" a | b", " c | d"}) && reply == "- REPLACE is a word\n\nNONE\n");
}

// A polish round adds only what has not been said; a distinct point about the same thing is kept.
static void repeated()
{
    const std::string said = "## Design Polish\n- **Theme picker placement is unspecified**: the theme select sits below the card with a label\n";
    CHECK(unsaidPoints(said, "- **Theme picker placement is unspecified**: the theme select sits below the card with a visible label\n").empty());
    const std::string flash = "- **The inline head script is unowned**: set the class before first paint so the page does not flash\n  from storage\n";
    CHECK_EQ(unsaidPoints(said, flash), flash);
    CHECK_EQ(unsaidPoints("", flash + flash), flash);
    CHECK_EQ(unsaidPoints(said, "prose only"), std::string{"prose only"});
    {   // What a revision loses: a heading, a name or a number.
        const std::string brief = "# Brief\n## Input\n- `onKey` listens on window; 60 fps, 1.5 s delay.\n";
        CHECK(lostFrom(brief, "# Brief\n## Input\n- `onKey` listens on window at 60 fps and waits 1.5 s. Escape pauses.\n## Audio\n- beep\n").empty());
        CHECK_EQ(lostFrom(brief, "# Brief\n## Input\n- the key handler listens on window; 60 fps, 1.5 s delay.\n"), (std::vector<std::string>{"`onKey`"}));
        CHECK_EQ(lostFrom("- `{score, mode, paused}`\n", "- `{score, mode:'mission'|'demo', paused}`\n").size(), std::size_t{0});   // reworded, with every identifier
        CHECK_EQ(changedPercent("one two three four", "one two three four"), 0);
        CHECK_EQ(changedPercent("one two three four", "one three two four five"), 25);
        CHECK_EQ(changedPercent("one two three four", "one two"), 50);
    }
}

// A polish edits the brief: each edit is made or refused by itself, and the rest of the brief is not written again.
static void polished()
{
    const std::string brief = "# Brief\nKit: web/app@1\n## Shapes\n- R1: HUD: `{score, paused}`; 60 fps.\n\n## Input\n- `onKey` pauses.\n\n```\n## Input\n```\n## Audio\nA beep.\n";
    const BriefAmendment made = polishBrief(brief, {" `onKey` pauses. | `onKey` pauses on Escape."}, {" ## Shapes | the HUD stands top left", " audio | It lasts 0.2 s."});
    CHECK(made.refused.empty());
    CHECK_EQ(made.brief, std::string{"# Brief\nKit: web/app@1\n## Shapes\n- R1: HUD: `{score, paused}`; 60 fps.\n- the HUD stands top left\n\n## Input\n- `onKey` pauses on Escape.\n\n"
                                     "```\n## Input\n```\n## Audio\nA beep.\nIt lasts 0.2 s.\n"});
    for (const auto& [edit, why] : std::vector<std::pair<std::string, std::string>>{{" `onKey` pauses | the key pauses", "it would lose `onKey`"},
                                                                                     {" at 90 fps | at 60 fps", "its quote is not in the brief"},
                                                                                     {" ## Audio | ## Sound", "heading"}}) {
        const BriefAmendment refused = polishBrief(brief, {edit}, {});
        CHECK(refused.brief == brief && refused.refused.size() == 1 && contains(refused.refused[0], why));
    }
    for (const auto& [line, why] : std::vector<std::pair<std::string, std::string>>{{" Colours | red", "no such heading"}, {" Audio | A beep.", "says it already"}, {" Audio | ## More", "heading"}, {" Audio", "it is not"}}) {
        const BriefAmendment refused = polishBrief(brief, {}, {line});
        CHECK(refused.brief == brief && refused.refused.size() == 1 && contains(refused.refused[0], why));
    }
    std::string reply = "BRIEF | a | b\nREPLACE | c | d\nADD | e | f\nNONE\n";
    CHECK(takeEdits(reply, "BRIEF") == std::vector<std::string>{" a | b"} && takeEdits(reply, "ADD") == std::vector<std::string>{" e | f"} && takeEdits(reply) == std::vector<std::string>{" c | d"});

    // The parts of its request a designer writes back after the brief are not the brief's (tennis-haiku-full-2); its own sections stay wherever they stand.
    const std::string whole = "# Brief\n## Shapes\n- a HUD.\n## Audio\n- a beep.\n", echoed = "# Kit brief (web/3d@1)\nThe harness's, and fixed.\n";
    CHECK_EQ(briefAlone(whole + "\n" + echoed + "\n# Module Design (design.md)\n## app\nAll.\n\n## app.hud\nProvides: hud()\n"), whole.substr(0, whole.size() - 1));
    CHECK_EQ(briefAlone(echoed + "## Shapes\n- a\n# Module Design (design.md)\n## app.hud\nx\n## Audio\n- b\n# Notes\n- c\n"), std::string{"## Shapes\n- a\n## Audio\n- b\n# Notes\n- c"});
    CHECK_EQ(briefAlone("# Brief\nThe `# Module Design` is separate.\n"), std::string{"# Brief\nThe `# Module Design` is separate."});
}

// An id written too deep is made a child where its short name is free; the page's owner is put right in the design once the entry is chosen.
static void mended()
{
    const std::string reply = "## app.input.desktop\nNeeds: app.input.touch.\n## app.input.touch\nx\n## app.ai.pilot\nx\n## app.pilot\nx\n## app.hud\nx\n## app.hud.bar\nNeeds: app.input.desktop\n## app.x.test\nx\n";
    CHECK_EQ(flattenedIds(reply, "app", {"app"}),
             std::string{"## app.desktop\nNeeds: app.touch.\n## app.touch\nx\n## app.ai.pilot\nx\n## app.pilot\nx\n## app.hud\nx\n## app.hud.bar\nNeeds: app.desktop\n## app.x.test\nx\n"});
    CHECK_EQ(flattenedIds("## app.input.desktop\n", "app", {"app", "app.desktop"}), std::string{"## app.input.desktop\n"});

    std::string document = "## app.page\nOwns the page: index.html and its styles.\nProvides: mountPage(doc)\n## app.main\nThe entry. index.html loads it.\nProvides: boot()\n";
    std::vector<DesignModule> modules(2);
    modules[0].id = "app.page";
    modules[0].prose = "Owns the page: index.html and its styles.";
    modules[1].id = "app.main";
    modules[1].prose = "The entry. index.html loads it.";
    CHECK(notePageOwner(document, modules, 1, "index.html"));
    CHECK(contains(document, "## app.page\nPage owner: index.html is written by app.main, not by app.page.") && contains(modules[0].prose, "Page owner: "));
    CHECK(!contains(modules[1].prose, "Page owner: "));
    const std::string noted = document;
    CHECK(!notePageOwner(document, modules, 1, "index.html"));
    CHECK_EQ(document, noted);
    CHECK(notePageOwner(document, modules, 0, "index.html"));   // the page moves: the earlier note goes
    CHECK(!contains(document, "Page owner: ") && !contains(modules[0].prose, "Page owner: "));
}

static void uncalled()
{
    const std::set<std::string> existing{"app.loop", "app.state"};
    CHECK_EQ(uncalledNewModules({{"app.combat-bolts", {}}, {"app.combat-loop", {"app.combat-bolts"}}}, existing), (std::vector<std::string>{"app.combat-bolts", "app.combat-loop"}));
    CHECK(uncalledNewModules({{"app.bolts", {}}, {"app.combat", {"app.bolts"}}, {"app.loop", {"app.combat"}}}, existing).empty());
    CHECK(uncalledNewModules({{"app.bolts", {}}}, {}).empty());
}

static void designerContextAsk(const std::string& exe)
{
    const KitManifest* webKit = builtinKits().find("web/app@1");
    CHECK(webKit != nullptr);
    if (!webKit) return;
    const auto supplied = suppliedFiles(*webKit);
    CHECK(!supplied.empty());
    if (supplied.empty()) return;
    const std::string kitFile = supplied.front().path;
    const std::string division = "## app.calc\nProvides: calc(x)\nObservable: returns x\nCheck: unit tests\nSplit: write - small\n";

    // Under context.ask=all, the designer is told how to ask, issues a READ for @kit/<file>, receives the kit file, and completes cleanly.
    const std::filesystem::path dAll = makeTempDir("design-ctx-all");
    {
        fake::Engine engine({{"=== READ: @kit/" + kitFile + " ===\n"}, {division}});
        engine.census = false;
        const auto ran = sub0platform::runCaptured({.argv = {exe, "llm-designer", "--workflow-dir", dAll.string(), "--engine", engine.profile(32768),
                                                             "--request", "a calculator web page", "--timeout", "30", "--context", "ask=all"}});
        CHECK(ran && ran->status.exited() && ran->status.code == 0);
        const auto reqs = engine.requests();
        CHECK_EQ(reqs.size(), std::size_t{2});
        if (reqs.size() == 2) {
            CHECK(!reqs[0].messages.empty() && contains(reqs[0].messages.front().second, "=== READ:") && contains(reqs[0].messages.front().second, "@kit/"));
            CHECK(contains(reqs[1].last(), "=== @kit/" + kitFile + ": read only, supplied by web/app@1 ===") && contains(reqs[1].last(), "Now give the module division."));
        }
        CHECK(contains(readArtefact(dAll, artefact::design, {}), "## app.calc"));
    }
    removeTree(dAll);

    // Under context.ask=current (and when --context is omitted), prompts stay byte-identical and carry no READ instructions.
    const std::filesystem::path dCur = makeTempDir("design-ctx-cur");
    const std::filesystem::path dDef = makeTempDir("design-ctx-def");
    std::vector<std::pair<std::string, std::string>> curMsgs, defMsgs;
    {
        fake::Engine engine({{division}});
        engine.census = false;
        const auto ran = sub0platform::runCaptured({.argv = {exe, "llm-designer", "--workflow-dir", dCur.string(), "--engine", engine.profile(32768),
                                                             "--request", "a calculator web page", "--timeout", "30", "--context", "ask=current"}});
        CHECK(ran && ran->status.exited() && ran->status.code == 0);
        const auto reqs = engine.requests();
        CHECK_EQ(reqs.size(), std::size_t{1});
        if (reqs.size() == 1) {
            curMsgs = reqs[0].messages;
            CHECK(!curMsgs.empty() && !contains(curMsgs.front().second, "=== READ:"));
        }
    }
    {
        fake::Engine engine({{division}});
        engine.census = false;
        const auto ran = sub0platform::runCaptured({.argv = {exe, "llm-designer", "--workflow-dir", dDef.string(), "--engine", engine.profile(32768),
                                                             "--request", "a calculator web page", "--timeout", "30"}});
        CHECK(ran && ran->status.exited() && ran->status.code == 0);
        const auto reqs = engine.requests();
        CHECK_EQ(reqs.size(), std::size_t{1});
        if (reqs.size() == 1) defMsgs = reqs[0].messages;
    }
    CHECK(curMsgs == defMsgs);
    removeTree(dCur);
    removeTree(dDef);
}

int main(int argc, char** argv)
{
    {   // the brief is read with the harness's file names, not its author's (calc-haiku-9, calc-haiku-10: every card report named the contradiction)
        using namespace sub0squad;
        DesignProjection design;
        design.modules.resize(3);
        design.modules[0].id = "app.arith"; design.modules[1].id = "app.page"; design.modules[2].id = "app.view.page";
        const std::string said = "Files: `index.html`, `src/arith.js`; test/arith.test.js imports './src/arith.js'. arith.js is pure. `src/page.js`, src/arith.json, my/arith.js";
        CHECK_EQ(withModuleFiles(said, design, "", ".test.mjs"),
                 std::string("Files: `index.html`, `src/app-arith.js`; tests/app-arith.test.mjs imports './src/app-arith.js'. src/app-arith.js is pure. `src/page.js`, src/arith.json, my/arith.js"));
        const std::string ours = withModuleFiles(said, design, "", ".test.mjs");
        CHECK_EQ(withModuleFiles(ours, design, "", ".test.mjs"), ours);
        CHECK_EQ(withModuleFiles("arith.js", design, "", ".test.mjs", {"src/arith.js"}), std::string("arith.js"));   // the kit's own file
        // A path from the file that holds it stays one (calc-haiku-14: './arithmetic.js', imported by a module in src/, became './src/app-arithmetic.js').
        CHECK_EQ(withModuleFiles("src/view.js imports './arith.js', '../src/arith.js' and '../arith.js'.", design, "", ".test.mjs"),
                 std::string("src/view.js imports './app-arith.js', '../src/app-arith.js' and '../app-arith.js'."));
        // A divided module that is only its parts has the harness's name too: the review may ask for it (calc-haiku-full-8: src/page.js beside src/app-page.js).
        DesignProjection whole = design;
        whole.divided.resize(2);
        whole.divided[0].id = "app.view"; whole.divided[1].id = "app.keys.arith";
        CHECK_EQ(withModuleFiles("src/view.js, src/arith.js", whole, "", ".test.mjs"), std::string("src/app-view.js, src/app-arith.js"));   // a built module's word stays its own
        CHECK_EQ(withModuleFiles("src/arith.cpp and tests/arith_test.cpp", design, "src/{module}.cpp", "_test.cpp"), std::string("src/app-arith.cpp and tests/app-arith_test.cpp"));
    }
    uncalled();
    polished();
    mended();
    designAmended();
    repeated();
    ruled();
    amended();
    {   // racer-tree-projects-leaves
        std::ifstream in(SUB0SQUAD_TEST_DATA "/design/browser-os.design.md", std::ios::binary);
        std::stringstream text;
        text << in.rdbuf();
        const auto p = projectDesign(text.str());
        CHECK(p.has_value());
        if (!p) { std::fprintf(stderr, "%s\n", p.error().c_str()); return 1; }
        CHECK_EQ(p->modules.size(), static_cast<std::size_t>(19));
        CHECK(p->deficiencies.empty());
        const auto at = [&](const std::string& id) {
            for (std::size_t i = 0; i < p->modules.size(); ++i)
                if (p->modules[i].id == id) return static_cast<int>(i);
            return -1;
        };
        const int world = at("os.games.racer.world"), vehicle = at("os.games.racer.vehicle"), loop = at("os.games.racer.loop"), page = at("os.page");
        CHECK(world >= 0 && vehicle > world && loop > vehicle);
        CHECK_EQ(page, 17);   // it needs every other part, a divided module standing for itself and its parts
        CHECK(at("os.games.racer") > loop && at("os") == 18);   // divided, with names of its own: built after its parts
        if (vehicle >= 0) {
            const DesignModule& m = p->modules[static_cast<std::size_t>(vehicle)];
            CHECK(contains(m.provides, "createCar(spec)"));
            CHECK_EQ(m.observable.size(), static_cast<std::size_t>(2));
            CHECK_EQ(m.size, 1800);
            CHECK(contains(m.prose, "plain object"));
        }
    }
    {   // default design has no hard depth or child-count caps; explicit non-zero levers still record deficiencies when pinned
        const std::string deepText = module("a") + module("a.b") + module("a.b.c") + module("a.b.c.d") + module("a.b.c.d.e") + module("a.b.c.d.e.f");
        const auto unlimited = projectDesign(deepText);
        CHECK(unlimited.has_value());
        if (unlimited) {
            CHECK_EQ(unlimited->modules.size(), static_cast<std::size_t>(1));
            CHECK_EQ(unlimited->modules.front().id, std::string{"a.b.c.d.e.f"});
            CHECK(unlimited->deficiencies.empty());
        }
        std::string wideText = module("a");
        for (int i = 0; i < 10; ++i) wideText += module("a.m" + std::to_string(i));
        const auto wide = projectDesign(wideText);
        CHECK(wide && wide->modules.size() == 10 && wide->deficiencies.empty());

        DesignLimits pinnedDepth;
        pinnedDepth.maxDepth = 4;
        const auto p = projectDesign(deepText, pinnedDepth);
        CHECK(p.has_value());
        if (p) {
            CHECK_EQ(p->modules.size(), static_cast<std::size_t>(1));
            CHECK_EQ(p->modules.front().id, std::string{"a.b.c.d.e"});
            CHECK(!p->deficiencies.empty() && contains(p->deficiencies.front(), "a.b.c.d.e") && contains(p->deficiencies.front(), "design.maxDepth"));
        }
        DesignLimits narrow;
        narrow.maxChildren = 1;
        const auto q = projectDesign(module("a") + module("a.b") + module("a.c"), narrow);
        CHECK(q && q->modules.size() == 1 && !q->deficiencies.empty() && contains(q->deficiencies.front(), "design.maxChildren"));
        const auto big = projectDesign(module("a", "Size: 9000\n"));
        CHECK(big && !big->deficiencies.empty() && contains(big->deficiencies.front(), "design.divideAt"));
    }
    {   // a divided module that provides what none of its parts does is built, after them and needing them; one that is only its parts is not
        // (calc-haiku-qt-2, calc-haiku-full-8: the window and the page had no owner, so nothing put the parts together)
        const auto p = projectDesign(module("app") + module("app.page", "Provides: mountCalculator(root)\nNeeds: app.sums\nCovers: R1\nObservable: it mounts\n") +
                                     module("app.page.keys", "Provides: press(key)\n") + module("app.page.view", "Provides: show(value)\nNeeds: app.page.keys\n") +
                                     module("app.sums", "Provides: add(a, b), sub(a, b) returning { value, error() }\nCovers: R2\nNeeds: app.clock\n") +
                                     module("app.sums.add", "Provides: add(a, b)\n") + module("app.sums.sub", "Provides: sub(a, b)\n") + module("app.clock", "Provides: now()\n"));
        CHECK(p.has_value());
        if (p) {
            std::vector<std::string> order;
            for (const auto& m : p->modules) order.push_back(m.id);
            CHECK(order == (std::vector<std::string>{"app.page.keys", "app.page.view", "app.clock", "app.sums.add", "app.sums.sub", "app.page"}));
            const DesignModule& page = p->modules.back();
            CHECK(page.needs == (std::vector<std::string>{"app.sums", "app.page.keys", "app.page.view"}) && page.covers == "R1" && page.observable.size() == 1);
            CHECK(p->modules.front().covers.empty());      // the page answers for R1 itself
            CHECK_EQ(p->modules[3].covers, std::string{"R2"});   // the sums are only their parts, which do
            CHECK(p->divided.size() == 2 && p->divided[0].id == "app" && p->divided[1].id == "app.sums");
            CHECK(p->divided[1].needs == (std::vector<std::string>{"app.clock", "app.sums.add", "app.sums.sub"}));
            Plan plan;
            const auto missing = checkPlanCoversDesign(plan, *p);
            CHECK(missing.size() == 6 && contains(missing.back(), "dev-app-page"));
        }
        const auto window = projectDesign(module("app") + module("app.panel", "Provides: class MainWindow : public QWidget\n") + module("app.panel.keys", "Provides: press(key)\n"));
        CHECK(window && window->modules.size() == 2 && window->modules.back().id == "app.panel");
        // A part that needs the module it is a part of says nothing by it.
        const auto part = projectDesign(module("app") + module("app.page", "Provides: index.html\n") + module("app.page.keys", "Provides: press(key)\nNeeds: app.page\n"));
        CHECK(part && part->modules.size() == 2 && part->modules.front().id == "app.page.keys" && part->modules.front().needs.empty());
        CHECK(namesSourceFile("layout.hpp") && namesSourceFile("src/math.js") && !namesSourceFile("panel.result") && !namesSourceFile("js"));
    }
    {   // what is refused, naming the module
        CHECK(contains(errorOf("## a\nProvides: x\n"), "a: a leaf has no Check"));
        CHECK(contains(errorOf("no modules here\n"), "no module"));
        CHECK(contains(errorOf(module("a") + module("a")), "a: twice"));
        CHECK(contains(errorOf(module("a") + module("a.b.c")), "a.b.c: no module 'a.b'"));
        CHECK(contains(errorOf(module("a") + module("a.b", "Needs: a.z\n")), "a.z"));
        const std::string cycle = errorOf(module("a") + module("a.b", "Needs: a.c\n") + module("a.c", "Needs: a.b\n"));
        CHECK(contains(cycle, "cycle") && contains(cycle, "a.b") && contains(cycle, "a.c"));
    }
    {   // a plan made from a design has a tester and a developer item for every leaf
        const auto p = projectDesign(module("a") + module("a.b") + module("a.c"));
        CHECK(p.has_value());
        if (p) {
            Plan plan;
            const auto item = [&](const char* id) {
                WorkItem w;
                w.id = id;
                plan.items.push_back(w);
            };
            item("test-a-b");
            item("dev-a-b");
            item("test-a-c");
            const auto problems = checkPlanCoversDesign(plan, *p);
            CHECK_EQ(problems.size(), static_cast<std::size_t>(1));
            CHECK(!problems.empty() && contains(problems.front(), "a.c") && contains(problems.front(), "dev-a-c"));
            item("dev-a-c");
            CHECK(checkPlanCoversDesign(plan, *p).empty());
        }
    }
    if (argc >= 2) designerContextAsk(argv[1]);
    return finish();
}
