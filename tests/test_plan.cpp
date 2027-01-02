// The plan and its divisions: validation, plan-4 (derived work, cards, gates), tolerant reading, amendment by a division, the completion of a division.
#include "sub0squad/prompts.hpp"
#include "sub0squad/plan_checks.hpp"
#include "sub0squad/referee.hpp"
#include "sub0squad/fixtures.hpp"
#include "workflow_sim.hpp"
#include "sub0squad/runner.hpp"
#include <sstream>
#include <filesystem>
#include <fstream>
#include "sub0squad/briefing.hpp"
#include "sub0squad/canvas.hpp"
#include "sub0squad/division.hpp"
#include "sub0squad/edits.hpp"
#include "sub0squad/outline.hpp"
#include "sub0squad/overseer.hpp"
#include "sub0squad/qa.hpp"
#include "sub0squad/recall.hpp"
#include "sub0squad/triage.hpp"
#include "sub0squad/mends.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/workflow.hpp"

int main()
{
    {   // a stylesheet a developer's contract names and nobody writes is given to that developer; one that is owned or only tested is left alone
        Plan plan;
        plan.kit = "web/app@1";
        WorkItem page, styles;
        page.id = "dev-page"; page.files = {"src/page.js", "index.html"}; page.card.contract = "index.html links style.css and theme.css";
        styles.id = "dev-theme"; styles.files = {"src/theme.js", "theme.css"}; styles.card.contract = "theme.css";
        plan.items = {page, styles};
        (void)mendPlan(plan);
        CHECK_EQ(plan.items[0].files, (std::vector<std::string>{"src/page.js", "index.html", "style.css"}));
        CHECK_EQ(plan.items[1].files.size(), std::size_t{2});
    }
    {   // fitting text: unchanged if it fits, then tidied, then whole lines leave from the middle and are counted; nothing ends part-way
        CHECK_EQ(fitText("a\nb\n", 10), std::string{"a\nb\n"});
        CHECK_EQ(fitText("one   \n\n\n\ntwo  \n", 12), std::string{"one\n\ntwo\n"});
        std::string many;
        for (int i = 0; i < 40; ++i) many += "line " + std::to_string(i) + "\n";
        const std::string fitted = fitText(many, 80);
        CHECK(fitted.starts_with("line 0\n") && fitted.ends_with("line 39\n") && fitted.find("lines left out") != std::string::npos);
        CHECK(fitted.size() < 140 && fitted.find("line 2\n") != std::string::npos);
        CHECK_EQ(fitText("alpha beta gamma delta", 12), std::string{"alpha beta [... the rest of a long line left out]"});
    }
    {   // the scope lever: relevant unless said, and each level widens at least as far as the one before
        CHECK_EQ(scopeLevel("").name, std::string{"relevant"});
        CHECK_EQ(scopeLevel("nonsense").name, std::string{"relevant"});
        CHECK(!knownScope("full") && knownScope("asked"));
        const ScopeLevel a = scopeLevel("asked"), r = scopeLevel("relevant"), m = scopeLevel("ambitious");
        CHECK(a.ideationRounds == 0 && a.ideationRounds < r.ideationRounds && r.ideationRounds < m.ideationRounds);
        CHECK(a.enhanceRounds < r.enhanceRounds && r.designPolishRounds < m.designPolishRounds);
        CHECK(a.wording != r.wording && r.wording != m.wording && !m.wording.empty());
    }
    {   // a file the project type ships is dropped from the scaffold rather than refusing the whole plan
        Plan plan;
        plan.kit = "web/app@1";
        plan.scaffold = {{"package.json", "{}"}, {"src/a.js", "export function a() {}\n"}};
        (void)mendPlan(plan);
        CHECK(plan.scaffold.size() == 1 && plan.scaffold[0].path == "src/a.js");
    }
    {   // calc-haiku-full-6, round 1: the one finding that named the fault the run then spent 27 passes on was taken for a tester asking to wait for its code
        const auto read = readPlanReply("FINDING | interface | test-app-main | major | Its acceptance requires openPage({ path: 'index.html' }) browser checks, but index.html is "
                                        "written by dev-app-page, which depends on dev-app-main. Adding dev-app-page to test-app-main's deps would create a cycle, so dev-app-main's "
                                        "gate cannot pass. Fix: move the two browser checks into test-app-page.\nVERDICT: revise\n");
        CHECK(read.verdict == "revise" && read.findings.size() == 1 && read.findings[0].needsWork() && read.findings[0].saysGateCannotPass());
        const PlanFinding passesOn{"domain", "dev-a", "major", "the card never passes `x` on"};
        CHECK(!passesOn.saysGateCannotPass());
        // calc-haiku-full-19, round 3: the same fault said as "cannot hold", and not counted
        const PlanFinding held{"testability", "dev-app-controls", "major", "Its acceptance \"tests/app-controls.test.mjs passes in full\" cannot hold when this item runs, because "
                                                                            "index.html is written by dev-app-view, which comes after it."};
        CHECK(held.saysGateCannotPass() && held.stops());
        CHECK(!(PlanFinding{"domain", "dev-a", "major", "the list cannot hold 20 entries, and no test or acceptance line says so"}).stops());
        CHECK(!(PlanFinding{"domain", "dev-a", "minor", "the acceptance line cannot hold."}).stops());
        // and the card it was about: the check goes to the page's own tests, everything else stays
        Plan plan;
        plan.kit = "web/app@1";
        const auto item = [](const char* id, const char* file, std::vector<std::string> deps) { WorkItem i; i.id = id; i.files = {file}; i.deps = std::move(deps); return i; };
        plan.items = {item("test-app-main", "tests/app-main.test.mjs", {}), item("dev-app-main", "src/app-main.js", {"test-app-main"}),
                      item("test-app-page", "tests/app-page.test.mjs", {}), item("dev-app-page", "index.html", {"test-app-page", "dev-app-main"})};
        plan.items[1].gate.tests = {"tests/app-main.test.mjs"};
        plan.items[3].gate.tests = {"tests/app-page.test.mjs"};
        plan.items[0].card.contract = "wire(root) binds the keys. Browser checks use openPage({ path: 'index.html' }) and read page.errors. Never call openPage() twice.";
        plan.items[0].card.acceptance = {"tests/app-main.test.mjs: browser check via openPage({ path: 'index.html' }): page.errors is empty", "wire() returns the root",
                                         "openPage({ html }) shows the module in a page of its own"};
        plan.items[2].card.acceptance = {"the page has a title"};
        const auto mends = mendPlan(plan);
        CHECK(std::ranges::any_of(mends, [](const std::string& m) { return m.contains("moved to 'test-app-page'"); }));
        CHECK_EQ(plan.items[0].card.acceptance.size(), std::size_t{2});
        CHECK_EQ(plan.items[0].card.contract, std::string{"wire(root) binds the keys. Never call openPage() twice."});
        CHECK(plan.items[2].card.acceptance.size() == 2 && plan.items[2].card.acceptance[1].starts_with("tests/app-page.test.mjs: browser check"));
        CHECK(plan.items[2].card.notes.size() == 1);
        const std::string settled = plan.toJson();
        (void)mendPlan(plan);
        CHECK_EQ(plan.toJson(), settled);   // mended once
        plan.items[3].deps = {"test-app-page"};   // a page that does not need the module: the module waits for it, and keeps its check
        plan.items[0].card.acceptance = {"openPage() shows the keys"};
        (void)mendPlan(plan);
        CHECK(plan.items[0].card.acceptance.size() == 1 && plan.dependencyClosure("dev-app-main").contains("dev-app-page"));
    }
    {   // what a developer's card asks of its tests' file is asked of the item that writes it (calc-haiku-qt-3: reviewers held a developer to what a test checks)
        Plan plan;
        plan.kit = "web/app@1";
        WorkItem test, dev;
        test.id = "test-app-a"; test.files = {"tests/app-a.test.mjs"}; test.card.acceptance = {"it fails against the stub"};
        dev.id = "dev-app-a"; dev.files = {"src/app-a.js"}; dev.deps = {"test-app-a"}; dev.gate.tests = test.files;
        dev.card.acceptance = {"every test in tests/app-a.test.mjs passes", "tests/app-a.test.mjs passes", "`tests/app-a.test.mjs` (unchanged) builds", "tests/app-a.test.mjs checks the title is Home",
                               "- `tests/app-a.test.mjs`: the count starts empty", "the title is Home (checked in tests/app-a.test.mjs)", "tests/app-a.test.mjs passes no option to run()"};
        plan.items = {test, dev};
        CHECK(demandOnTests(plan, "dev-app-a", dev.card.acceptance[3]) == &plan.items[0] && !demandOnTests(plan, "test-app-a", dev.card.acceptance[3]));
        const auto mends = mendPlan(plan);
        CHECK_EQ(std::ranges::count_if(mends, [](const std::string& m) { return m.contains("about a test file it does not write moved to 'test-app-a'"); }), std::ptrdiff_t{2});
        CHECK_EQ(plan.items[1].card.acceptance.size(), std::size_t{5});
        CHECK(plan.items[0].card.acceptance.size() == 3 && plan.items[0].card.acceptance[1] == "tests/app-a.test.mjs checks the title is Home");
        plan.items[1].card.acceptance = {"tests/app-a.test.mjs checks the title is Home"};
        (void)mendPlan(plan);
        CHECK(plan.items[1].card.acceptance == std::vector<std::string>{"every test in tests/app-a.test.mjs passes"} && plan.items[0].card.acceptance.size() == 3);
    }
    {   // a script written beside the page that the card keeps the page from loading: the gate refuses it whatever the worker writes (calc-haiku-full-9: 17 passes)
        Plan plan;
        plan.kit = "web/app@1";
        WorkItem entry, page;
        entry.id = "dev-app-entry"; entry.files = {"src/app-entry.js"};
        page.id = "dev-app-page"; page.files = {"index.html", "src/app-page.js"}; page.deps = {"dev-app-entry"};
        const auto script = [&](const std::string& contract, const std::string& context = {}) {
            page.card.contract = contract;
            page.card.context = context;
            plan.items = {entry, page};
            return unloadedScript(plan, plan.items[1]);
        };
        const std::string only = "index.html: <main>, then <script type='module' src='./src/app-entry.js'></script>. ", ids = "src/app-page.js: export function pageIds() returns the ids.";
        CHECK_EQ(script(only + ids), std::string{"src/app-page.js"});
        CHECK_EQ(script(only + ids + "\nindex.html must not import src/app-page.js; the tests import pageIds from './src/app-page.js'"), std::string{"src/app-page.js"});
        CHECK_EQ(script("index.html loads only ./src/app-entry.js and never loads ./src/app-page.js"), std::string{"src/app-page.js"});
        CHECK_EQ(script(ids, "a single module script, ./src/app-entry.js"), std::string{"src/app-page.js"});
        CHECK(script(ids).empty());                                                                          // the card does not say what the page loads
        CHECK(script(only + ids + " index.html loads src/app-page.js too").empty());
        CHECK(script("<script type=\"module\" src=\"./src/app-page.js\"></script>; it imports start from './src/app-entry.js'").empty());
        CHECK(script("index.html loads src/app-entry.js, which imports pageIds from './src/app-page.js'").empty());
        CHECK(!script(only + ids).empty() && toText(checkWebModules(plan)).contains("the gate refuses a script that the page does not load"));
        plan.items[0].deps = {"dev-app-page"};                                                               // another module is built with it
        CHECK(unloadedScript(plan, plan.items[1]).empty());
        entry.card.contract = "src/app-entry.js imports pageIds from './app-page.js'";                       // its script loads it (calc-haiku-full-8)
        CHECK(script(only + ids).empty());
        entry.card.contract.clear();
        CHECK(!script(only + ids).empty());
        page.files = {"index.html"};
        CHECK(script(only).empty());
    }
    {   // the verdict comes from the findings; a reply that was cut off judged nothing
        CHECK_EQ(readPlanReply("PASS 1\nFINDING | interface | dev-a | blocking | x\n").verdict, std::string{"revise"});
        CHECK_EQ(readPlanReply("FINDING | interface | dev-a | major | x\nVERDICT: accept\n").verdict, std::string{"revise"});
        CHECK_EQ(readPlanReply("FINDING | interface | dev-a | minor | x\n").verdict, std::string{"none"});
        CHECK_EQ(readPlanReply("PASS 1: the request").verdict, std::string{"none"});
        CHECK_EQ(readPlanReply("**VERDICT:** accept\n").findings.size(), std::size_t{0});
        CHECK_EQ(readPlanReply("VERDICT: accept\n").verdict, std::string{"accept"});
        const auto read = readPlanReply("- FINDING | domain | dev-a | blocking | `x` | `y`\nVERDICT: revise");
        CHECK(read.findings.size() == 1 && read.findings[0].item == "dev-a" && read.findings[0].text == "`x` | `y`");
        // a line with a column missing, or a severity in another spelling or of its own, is judged: a blocking one never ends in accept
        const auto shifted = readPlanReply("FINDING | dev-a | **Blocking** | no export\nVERDICT: accept\n");
        CHECK(shifted.verdict == "revise" && shifted.findings.size() == 1 && shifted.findings[0].item == "dev-a" && shifted.findings[0].blocks() && shifted.findings[0].text == "no export");
        const auto graded = readPlanReply("FINDING | interface | dev-a | critical | no export\nVERDICT: accept\n");
        CHECK(graded.verdict == "revise" && graded.findings[0].severity == "major" && graded.findings[0].text == "critical | no export");
        // the severity and the text in one column (calc-haiku-full-10: five of seven findings dropped); a colon in the text is only a colon
        const auto joined = readPlanReply("FINDING | interface | dev-a | major: no export `a|b`\nFINDING | domain | dev-b | **Blocking:** wrong sign\nFINDING | domain | dev-c | minor | unit: px\n");
        CHECK(joined.dropped.empty() && joined.findings.size() == 3 && joined.verdict == "revise");
        CHECK(joined.findings.size() == 3 && joined.findings[0].severity == "major" && joined.findings[0].item == "dev-a" && joined.findings[0].text == "no export `a|b`");
        CHECK(joined.findings.size() == 3 && joined.findings[1].blocks() && joined.findings[1].text == "wrong sign" && joined.findings[2].text == "unit: px");
        // The plan reviewer also writes severity first or between category and item. Its structured routing fields and quoted payload must survive.
        const auto transposed = readPlanReply("FINDING | blocking | composition | dev-app-a | unowned: nothing calls `dev-app-extra`\n"
                                              "FINDING | example | minor | dev-b | the example says `a|b` but the contract says `a||b`\n"
                                              "FINDING | dev-c | major | the example uses `a|b`\nVERDICT: accept\n");
        CHECK(transposed.verdict == "revise" && transposed.dropped.empty() && transposed.findings.size() == 3);
        if (transposed.findings.size() == 3) {
            CHECK(transposed.findings[0].category == "composition" && transposed.findings[0].item == "dev-app-a" && transposed.findings[0].blocks());
            CHECK(transposed.findings[0].text == "unowned: nothing calls `dev-app-extra`");
            CHECK(unownedNewModules(transposed.findings[0], {"app.a"}) == std::vector<std::string>{"app.extra"});
            const std::vector<std::string> sampleLeaves{"app.aiPilot", "app.enemy", "app.particles", "app.loop", "app.hud"};
            // Separator/case-folded, plural-stem, and 1-edit typo variants match existing modules instead of spawning duplicates.
            CHECK(unownedNewModules({"coverage", "dev-app-loop", "blocking", "unowned: `dev-app-aipilot` and `dev-app-ai-pilot` handle cruise"}, sampleLeaves).empty());
            CHECK(unownedNewModules({"coverage", "dev-app-loop", "blocking", "unowned: `dev-app-enemies` spawns waves"}, sampleLeaves).empty());
            CHECK(unownedNewModules({"coverage", "dev-app-loop", "blocking", "unowned: `dev-app-particls` emits sparks"}, sampleLeaves).empty());
            // Distinct new modules are still added; close names carry a proximity hint without silently merging.
            CHECK(unownedNewModules({"coverage", "dev-app-loop", "blocking", "unowned: `dev-app-aigunner` fires autonomously"}, sampleLeaves) == std::vector<std::string>{"app.aigunner"});
            CHECK(matchModuleProximity("app.aigunner", sampleLeaves).existingId.empty());
            const ModuleProximity nearLoop = matchModuleProximity("dev-app-gameloop", sampleLeaves);
            CHECK(!nearLoop.sameModule && nearLoop.existingId == "app.loop" && !nearLoop.hint.empty());
            const ModuleProximity nearHud = matchModuleProximity("app.hudoverlay", sampleLeaves);
            CHECK(!nearHud.sameModule && nearHud.existingId == "app.hud" && !nearHud.hint.empty());
            // Explicit parent/child hierarchy is intentional composition, not a proximity collision.
            CHECK(matchModuleProximity("app.page", {"app.page.keys", "app.page.view"}).existingId.empty());
            CHECK(matchModuleProximity("dev-app-page", {"app.page.keys", "app.page.view"}).existingId.empty());
            CHECK(matchModuleProximity("app.page.keys", {"app.page"}).existingId.empty());
            CHECK(transposed.findings[1].category == "example" && transposed.findings[1].item == "dev-b" && transposed.findings[1].severity == "minor");
            CHECK(transposed.findings[1].text == "the example says `a|b` but the contract says `a||b`");
            CHECK(transposed.findings[2].category.empty() && transposed.findings[2].item == "dev-c" && transposed.findings[2].text == "the example uses `a|b`");
        }
        // Missing severity is actionable at the conservative default, and its quoted amendment stays attached to the brief.
        const auto omitted = readPlanReply("FINDING | brief-errata | brief | wrong nullable contract\nREPLACE | returns a|null | returns b|null\nVERDICT: accept\n");
        CHECK(omitted.verdict == "revise" && omitted.dropped.empty() && omitted.findings.size() == 1);
        if (!omitted.findings.empty()) {
            CHECK(onBrief(omitted.findings[0]) && omitted.findings[0].severity == "major" && omitted.findings[0].text == "wrong nullable contract");
            CHECK(omitted.findings[0].replaces == std::vector<std::string>{" returns a|null | returns b|null"});
        }
        const auto malformed = readPlanReply("FINDING | interface | dev-a | blocking\nFINDING | major | composition | dev-a\nFINDING | brief-errata | brief |\n");
        CHECK(malformed.findings.empty() && malformed.dropped.size() == 3 && malformed.verdict == "none");
        const auto labelInText = readPlanReply("FINDING | dev-a | major | blocking: no export\nVERDICT: accept\n");
        CHECK(labelInText.findings.size() == 1 && labelInText.findings[0].category.empty() && labelInText.findings[0].item == "dev-a"
            && labelInText.findings[0].severity == "major" && labelInText.findings[0].text == "blocking: no export");
        const auto ownerless = readPlanReply("FINDING | blocking: missing setup\nVERDICT: accept\n");
        CHECK(ownerless.verdict == "revise" && ownerless.findings.size() == 1 && ownerless.findings[0].item.empty()
            && ownerless.findings[0].category.empty() && ownerless.findings[0].text == "missing setup");
    }
    {   // a finding on words an earlier plan has too was missed there; one on words written since, or that quotes no card, may be new
        Plan earlier;
        WorkItem page, entry;
        page.id = "dev-page"; page.card.contract = "loads ./src/main.js";
        entry.id = "dev-main"; entry.card.contract = "start(doc) -> void\nread() -> string|null";
        earlier.items = {page, entry};
        Plan judged = earlier;
        judged.items[1].card.acceptance = {"start is the only export"};
        const auto stands = [&](const char* text) { return standsIn({"composition", "dev-main", "blocking", text}, judged, earlier); };
        CHECK(stands("`start(doc) -> void` is exported and `./src/main.js` calls nothing. Fix: `start(document)` at load"));
        CHECK(!stands("`start(doc) -> void` is never called: \"start is the only export\""));
        CHECK(!stands("nothing starts the page") && !stands("add `boot()`"));
        const auto parsed = readPlanReply("FINDING | interface | dev-main | blocking | `read() -> string|null` is contradicted\nVERDICT: revise\n");
        CHECK(parsed.findings.size() == 1 && standsIn(parsed.findings[0], judged, earlier));
        // D5a: an unmodified target item's card counts as standing even with no verbatim quote, unless it names another item whose card changed
        CHECK(standsIn({"composition", "dev-page", "blocking", "nothing loads the page"}, judged, earlier));
        CHECK(!standsIn({"interface", "dev-page", "blocking", "dev-page disagrees with dev-main"}, judged, earlier));
        // Changing deps/files/gate.tests/goal on the target item means a quoteless finding may be about the new wiring and does not stand in `earlier`
        Plan rewired = earlier;
        rewired.items[0].deps.push_back("dev-main");
        CHECK(!standsIn({"composition", "dev-page", "blocking", "nothing loads the page"}, rewired, earlier));
    }
    {   // Experiment B: saysGateCannotPass catches runtime crash / test failure / contradiction signals without false positives on negated prose
        for (const char* fatal : {"calling f() throws on null input",
                                  "render() triggers a TypeError when root is absent",
                                  "dev-a fails the test for empty strings",
                                  "the two acceptance rules cannot both be met",
                                  "card.examples contradicts card.contract"}) {
            const PlanFinding f{"domain", "dev-a", "major", fatal};
            CHECK(f.saysGateCannotPass() && f.stops());
        }
        for (const char* benign : {"the stub never throws",
                                   "ensure no TypeError on empty input",
                                   "tests fail against the stub as expected",
                                   "does not contradict the design brief"}) {
            const PlanFinding f{"domain", "dev-a", "major", benign};
            CHECK(!f.saysGateCannotPass() && !f.stops());
        }
        const PlanFinding minorThrows{"domain", "dev-a", "minor", "calling f() throws"};
        CHECK(minorThrows.saysGateCannotPass() && !minorThrows.stops());
    }
    {   // standalone bare headers and placeholder PRIOR lines are ignored cleanly without bogus dropped-finding warnings
        const PlanReply clean = readPlanReply("PRIOR\nPRIOR:\n**PRIOR**\nPRIOR | (none shown)\nPRIOR | none\nPRIOR | (none)\nPRIOR | N/A\n"
                                              "FINDINGS\nFINDINGS:\n**FINDINGS**\nFINDINGS (none)\nFINDING\nVERDICT: accept\n");
        CHECK(clean.verdict == "accept" && clean.findings.empty() && clean.answers.empty() && clean.dropped.empty());
        CHECK(isEmptyFindingHeader("PRIOR | (none shown)") && isEmptyFindingHeader("PRIOR | none") && isEmptyFindingHeader("FINDINGS"));
        CHECK(!isEmptyFindingHeader("PRIOR | all | resolved") && !isEmptyFindingHeader("FINDING | nothing to say"));
    }
    {   // the reviewer's answers to what was open are read by its id, whatever markup is round them; a finding may begin with the id it is said again by
        const PlanReply said = readPlanReply("- PRIOR | F1 | resolved | \"in metres\"\n**PRIOR** | `F3` | Withdrawn: the harness adds it\nPRIOR | F2 | open | still so\nPRIOR | F9 | open | none such\n"
                                             "PRIOR | all | resolved\nFINDING | domain | dev-alpha | minor | F7: `n` is not described\nVERDICT: accept\n");
        CHECK(said.answers.size() == 4 && said.answers[1].state == "withdrawn" && said.dropped.size() == 1 && said.verdict == "accept");
        CHECK(said.findings.size() == 1 && said.findings[0].id == "F7" && said.findings[0].text == "`n` is not described" && said.findings[0].told() == "F7 [domain] `n` is not described");
    }
    {   // every card over its budget is named in one refusal, and what the harness copied into a test's card is counted in its developer's only
        Plan plan;
        plan.kit = "web/app@1";
        plan.items.resize(2);
        WorkItem *const test = &plan.items[0], *const dev = &plan.items[1];
        test->id = "test-app-main"; test->files = {"tests/app-main.test.mjs"}; test->gate.tests = test->files;
        dev->id = "dev-app-main"; dev->files = {"src/app-main.js"}; dev->gate.tests = test->files; dev->deps = {test->id};
        dev->card.contract = std::string(8000, 'c');
        test->card.contract = testsContract(*dev, test->files.front());
        const auto refused = plan.validate();
        CHECK(!refused && refused.error().text.contains("'" + dev->id + "'") && !refused.error().text.contains("'" + test->id + "'"));
        CHECK(plan.ownCardTokens(*test) < 1000 && plan.ownCardTokens(*dev) >= 2000);
        dev->card.contract += "d";   // a revision of the developer's card leaves the copy a copy
        CHECK(plan.ownCardTokens(*test) < 1000);
        test->card.contract = "tests " + std::string(8000, 't');   // one of its own is its own
        const auto both = plan.validate();
        CHECK(!both && both.error().text.contains("'" + dev->id + "'") && both.error().text.contains("'" + test->id + "'"));
        CHECK(!both && both.error().rule == "card-budget" && both.error().items.size() == 2 && std::ranges::contains(both.error().items, dev->id) && std::ranges::contains(both.error().items, test->id));
    }
    {   // a revision of a contract reaches the tests that check it: their card carries it and they take a revision of their own (calc-haiku-full-26, `test-app-form`)
        Plan plan;
        plan.kit = "web/app@1";
        plan.items.resize(3);
        WorkItem &test = plan.items[0], &dev = plan.items[1], &other = plan.items[2];
        test.id = "test-app-form"; test.files = {"tests/app-form.test.mjs"}; test.gate.tests = test.files;
        dev.id = "dev-app-form"; dev.files = {"src/app-form.js"}; dev.gate.tests = test.files; dev.deps = {test.id};
        other.id = "dev-app-main"; other.files = {"src/app-main.js"}; other.deps = {dev.id};
        dev.card.contract = "`read()` returns the text"; dev.card.examples = {"'1' -> '1'"}; dev.card.acceptance = {"reads the box"};
        other.card.notes = {"the text is trimmed"};
        test.card.contract = testsContract(dev, test.files.front()); test.card.examples = dev.card.examples;
        const auto changed = [](const char* path, std::vector<std::string> values, bool list) { ContractChange c; c.decision = "revised"; c.changes[path] = {std::move(values), list}; return c; };
        const auto revised = revisedPlan(plan, dev.id, changed("card.contract", {"`read()` returns the number"}, false));
        CHECK(revised && revised->items[1].rev == dev.rev + 1 && revised->items[1].card.contract == "`read()` returns the number");
        CHECK(revised && revised->items[0].rev == test.rev + 1 && revised->items[0].card.contract == testsContract(revised->items[1], test.files.front()) && revised->items[2].card.notes == other.card.notes && revised->items[2].rev == other.rev);
        // What the author alone is told (its notes, its context) asks nothing else of the item: the tests stand.
        const auto noted = revisedPlan(plan, dev.id, changed("card.notes", {"mind the box"}, true));
        CHECK(noted && noted->items[1].rev == dev.rev + 1 && noted->items[0].card.contract == test.card.contract && noted->items[0].rev == test.rev);
        // A line put right on every card that states it; ruled by the judge of the tests, they are not written again for it.
        ContractChange line;
        line.decision = "revised"; line.amends = {"the text | the trimmed text"};
        const auto amended = revisedPlan(plan, dev.id, line), ruled = revisedPlan(plan, dev.id, line, true);
        CHECK(amended && amended->items[0].rev == test.rev + 1 && amended->items[0].card.contract.contains("the trimmed text") && amended->items[2].card.notes[0].contains("the trimmed text"));
        CHECK(ruled && ruled->items[0].rev == test.rev && ruled->items[0].card.contract == amended->items[0].card.contract);
        CHECK(!revisedPlan(plan, "nobody", line) && !revisedPlan(plan, dev.id, changed("id", {"x"}, false)));
    }
    {   // taking an earlier round's plan back keeps the later cards nothing was found against whose contract did not move (calc-haiku-full-24)
        Plan was;
        const auto add = [&](const char* id, const char* file, const char* test, const char* contract) {
            WorkItem& item = was.items.emplace_back();
            item.id = id; item.files = {file}; item.gate.tests = {test}; item.card.contract = contract; item.card.acceptance = {"ok"};
        };
        add("test-app-view", "tests/view.test.mjs", "tests/view.test.mjs", "render()");
        add("dev-app-view", "src/view.js", "tests/view.test.mjs", "render()");
        add("test-app-model", "tests/model.test.mjs", "tests/model.test.mjs", "add()");
        add("dev-app-model", "src/model.js", "tests/model.test.mjs", "add()");
        add("test-app-parse", "tests/parse.test.mjs", "tests/parse.test.mjs", "parse()");
        add("dev-app-parse", "src/parse.js", "tests/parse.test.mjs", "parse()");
        Plan later = was;
        for (WorkItem& item : later.items) item.card.acceptance = {"focus the box first"};
        later.items[3].card.contract = "sum()";   // app.model's contract moved
        const PlanFinding named{"interface", "dev-app-parse", "blocking", "`parse()` is never called"};
        const PlanFinding minor{"testability", "test-app-view", "minor", "say it"};
        Plan plan = was;
        CHECK_EQ(carryUnfaulted(plan, later, {named, minor}), (std::vector<std::string>{"test-app-view", "dev-app-view"}));
        CHECK(plan.items[0].card.acceptance == later.items[0].card.acceptance && plan.items[2].card.acceptance == was.items[2].card.acceptance &&
              plan.items[4].card.acceptance == was.items[4].card.acceptance);
        plan = was;   // one that names a module or a file holds its items; one that names none may be about any
        CHECK(carryUnfaulted(plan, later, {named, {"domain", "brief", "major", "app.view shows nothing"}}).empty());
        CHECK(carryUnfaulted(plan, later, {named, {"domain", "brief", "major", "`view.js` shows nothing"}}).empty());
        CHECK(carryUnfaulted(plan, later, {named, {"domain", "brief", "major", "the rule is false"}}).empty());
    }
    {   // the same disagreement, told twice in other words
        const auto first = findingNames("`SPAWN_Z` is negative and `fireEnemyBolt(slot, at)` aims at `+Z` from `app.bolts`");
        CHECK(sameTopic(first, findingNames("the card of `fireEnemyBolt` puts `SPAWN_Z` ahead")));
        CHECK(!sameTopic(first, findingNames("`createHUD` has no `togglePause`")));
        CHECK(!sameTopic(first, findingNames("`SPAWN_Z` alone")));
    }
    {   // a fault with one right answer is put right without a model: the importer waits, and the stub exports what its contract states
        Plan plan;
        WorkItem a, b;
        a.id = "dev-a"; a.files = {"src/a.js"};
        b.id = "dev-b"; b.files = {"src/b.js"}; b.card.contract = "fire() and LIMIT";
        plan.items = {a, b};
        plan.kit = "web/app@1";
        plan.scaffold = {{"src/a.js", "import { fire, other } from './b.js';\n"}, {"src/b.js", "export const LIMIT = 0;\n"}};
        Canvas mended;
        const auto made = mendScaffoldImports(plan, &mended);
        CHECK_EQ(made.size(), std::size_t{2});
        // the mend is a transaction by the harness, kept in the canvas's log
        CHECK(mended.log().size() == 1 && mended.log().front().by == "harness" && mended.text("src/b.js") == plan.scaffold[1].content);
        CHECK(mended.textAt("src/b.js", 1) == "export const LIMIT = 0;\n");
        CHECK_EQ(plan.items[0].deps, (std::vector<std::string>{"dev-b"}));
        CHECK(plan.scaffold[1].content.find("export function fire()") != std::string::npos && plan.scaffold[1].content.find("other") == std::string::npos);
        CHECK(mendScaffoldImports(plan).empty());
    }
    {   // ... and in Python by the same code: the kit says how an import is written and what a stub is; a name the file declares or re-exports is not stubbed
        Plan plan;
        plan.kit = "py/app@1";
        WorkItem a, b;
        a.id = "dev-a"; a.files = {"calc/app.py"};
        b.id = "dev-b"; b.files = {"calc/engine.py"}; b.card.contract = "evaluate(text), parse(text) and tidy(text)";
        plan.items = {a, b};
        plan.scaffold = {{"calc/app.py", "from calc.engine import evaluate, parse, tidy\n"}, {"calc/engine.py", "def parse(text):\n    return text\nfrom calc.words import tidy\n"}};
        const auto made = mendScaffoldImports(plan);
        CHECK_EQ(made.size(), std::size_t{2});
        CHECK(plan.scaffold[1].content.ends_with("from calc.words import tidy\ndef evaluate(*args, **kwargs):\n    return None\n"));
    }
    {   // an import of a file the project type ships is not a missing scaffold file
        Plan plan;
        plan.kit = "web/3d@1";
        plan.scaffold = {{"src/a.js", "import * as THREE from '../vendor/three.module.min.js';\nexport function a() {}\n"}};
        CHECK(checkWebScaffoldImports(plan).empty());
    }
    {   // a finding that says nobody edits an existing file names it for an owner; an owned or unknown file is not named
        Plan plan;
        plan.base = {{"src/app-loop.js", ""}, {"src/app-state.js", ""}};
        WorkItem owns;
        owns.id = "dev-app-state";
        owns.files = {"src/app-state.js"};
        plan.items = {owns};
        CHECK_EQ(unownedExistingFiles(plan, "No item edits `src/app-loop.js`, so nothing runs; and no item edits src/app-state.js, and no item edits `src/new.js`"),
                 (std::vector<std::string>{"src/app-loop.js"}));
        CHECK(unownedExistingFiles(plan, "reads CORRIDOR_BOUNDS from src/app-loop.js").empty());
    }
    sub0squad::registerBuiltinRunners();   // the registry starts empty: this program is its own composition root
    {   // Every plan names an installed kit: one that names none, or no kit id, is not a plan; an unknown kit cannot be worked.
        Plan none = makePlan();
        none.kit.clear();
        CHECK(!Plan::fromJson(none.toJson()).has_value());
        Plan odd = makePlan();
        odd.kit = "mystery";
        CHECK(!Plan::fromJson(odd.toJson()).has_value());
        Plan absent = makePlan();
        absent.kit = "web/mystery@1";
        CHECK(!absent.validateKits(builtinKits()).has_value());
        CHECK(Plan::fromJson(makePlan().toJson()).has_value());
    }
    {   // Items may own regions of one file, only under the canvas-target switch and only when the regions do not nest.
        const auto setSwitch = [](const char* v) {
#ifdef _WIN32
            _putenv_s("SUB0SQUAD_CANVAS_TARGET", v);
#else
            setenv("SUB0SQUAD_CANVAS_TARGET", v, 1);
#endif
        };
        Plan p = makePlan();
        p.items[1].files = {"index.html"};
        p.items[2].files = {"index.html"};
        p.items[1].region = "app.core";
        p.items[2].region = "app.games";
        CHECK(!Plan::fromJson(p.toJson()).has_value());   // off by default: a run would overwrite one item's page with the other's
        setSwitch("1");
        const auto shared = Plan::fromJson(p.toJson());
        CHECK(shared && shared->items[1].region == "app.core" && shared->items[2].region == "app.games");
        p.items[2].region = "app.core.loop";
        const auto nested = Plan::fromJson(p.toJson());
        CHECK(!nested && nested.error().find("app.core.loop") != std::string::npos);
        p.items[2].region.clear();
        CHECK(!Plan::fromJson(p.toJson()).has_value());   // an item without a region owns the whole file
        setSwitch("");
    }
    { // plan validation
        CHECK(Plan::fromJson(makePlan().toJson()).has_value());
        Plan dup = makePlan(); dup.items[2].files = {"src/calc.js"};
        CHECK(!Plan::fromJson(dup.toJson()).has_value());                       // overlapping editable files
        Plan cyc = makePlan(); cyc.items[0].deps = {"b"};
        CHECK(!Plan::fromJson(cyc.toJson()).has_value());                       // cycle
        Plan unk = makePlan(); unk.items[1].deps = {"zzz"};
        CHECK(!Plan::fromJson(unk.toJson()).has_value());                       // unknown dependency
        Plan esc = makePlan(); esc.items[0].files = {"../evil.hpp"};
        CHECK(!Plan::fromJson(esc.toJson()).has_value());                       // path escape
        Plan abs = makePlan(); abs.items[0].files = {"/etc/passwd"};
        CHECK(!Plan::fromJson(abs.toJson()).has_value());
        CHECK(!Plan::fromJson("{\"schema\":\"plan-1\",\"items\":[]}").has_value());
    }
    {   // given: the plan author's acceptance tests. Kept through JSON, only under tests/ (never the helpers), never an item's editable file;
        // a plan without them keeps its bytes.
        CHECK(makePlan().toJson().find("\"given\"") == std::string::npos);
        Plan g = makePlan();
        g.given = {{"tests/accept.test.mjs", "test('x', () => {});\n"}};
        const auto back = Plan::fromJson(g.toJson());
        CHECK(back && back->given.size() == 1 && back->given[0].path == "tests/accept.test.mjs" && back->given[0].content == "test('x', () => {});\n");
        Plan helper = makePlan(); helper.given = {{"tests/helpers/check.mjs", "x"}};
        CHECK(!Plan::fromJson(helper.toJson()).has_value());                    // the harness's instruments are not the author's
        Plan source = makePlan(); source.given = {{"src/calc.js", "x"}};
        CHECK(!Plan::fromJson(source.toJson()).has_value());                    // only tests are given
        Plan owned = makePlan();
        owned.items[2].files = {"tests/t.test.mjs"};
        CHECK(Plan::fromJson(owned.toJson()).has_value());                      // valid with the tester owning its file...
        owned.given = {{"tests/t.test.mjs", "x"}};
        const auto refused = Plan::fromJson(owned.toJson());                    // ...not once the author gives that same file
        CHECK(!refused.has_value() && refused.error().find("item 'c' would edit it") != std::string::npos);
        Plan empty = makePlan(); empty.given = {{"tests/e.test.mjs", ""}};
        CHECK(!Plan::fromJson(empty.toJson()).has_value());
    }
    { // a fixture's plan (a plan-4) is valid; cards and gates are enforced; the work of a node is derived from its files, so none can disagree with them
        const std::string bp = findFixture("calculator-web")->plan;
        CHECK(Plan::fromJson(bp).has_value());
        CHECK(!Plan::fromJson(bp, 50).has_value());                                  // cards over the token budget are rejected
        auto swap = [&](const std::string& from, const std::string& to) { std::string t = bp; auto p = t.find(from); if (p != std::string::npos) t.replace(p, from.size(), to); return t; };
        CHECK(Plan::fromJson(swap("\"files\": [\"tests/eval.test.mjs\"]", "\"files\": [\"src/x.js\"]")).has_value());          // that node writes code now
        const auto fixture = Plan::fromJson(bp);
        CHECK(fixture.has_value());
        const std::string written = fixture ? fixture->toJson() : std::string{};
        CHECK(written.find("\"schema\":\"plan-4\"") != std::string::npos && written.find("\"rev\":1") != std::string::npos);
        // The earlier formats are refused, and the error names the one to write.
        for (const char* old : {"plan-2", "plan-3"}) {
            std::string earlier = written;
            earlier.replace(earlier.find("plan-4"), 6, old);
            const auto refused = Plan::fromJson(earlier);
            CHECK(!refused && refused.error().find(std::string{old} + " is retired: write plan-4") != std::string::npos);
        }
        const auto command = Plan::fromJson(swap("\"minTests\": 8", "\"minTests\": 8, \"kind\": \"shell\", \"command\": \"rm -rf\""));   // a plan cannot carry commands
        CHECK(command && command->toJson().find("shell") == std::string::npos && command->toJson().find("rm -rf") == std::string::npos);
        CHECK(!Plan::fromJson(swap("\"kit\": \"web/app@1\"", "\"kit\": \"mystery\"")).has_value());
        auto plan = Plan::fromJson(bp);
        CHECK(plan && plan->items.size() == 4 && plan->find("dev-engine")->card.include.size() == 1);
        // Triage: the first call.
        const TriageResult web = triage("write a scientific calculator as a web page");
        CHECK(web.blueprint == "calculator-web" && web.architect == "not needed" && web.split && web.projectType == "web/app@1");
        const TriageResult basic = triage("make a calculator");
        CHECK(basic.blueprint == "calculator-cpp" && basic.split && basic.projectType == "cpp/app@1");   // no platform named: the native one
        CHECK(isKnownTask("calculator-py") && isKnownTask("calculator-cpp") && !isKnownTask("calculator-basic"));   // a blueprint is what a fixture offers
        const TriageResult unknown = triage("build a unit converter page with length and mass");
        CHECK(unknown.blueprint.empty() && unknown.architect == "deferred" && unknown.projectType == "web/app@1");
        CHECK(needsPlanPacket("x", unknown, "w-1").find("plan-4 syntax") != std::string::npos);
        // A blueprint builds ONE thing: it takes a request FOR that thing, never one that only mentions it (an operating system with a calculator among its
        // apps was once answered with the calculator).
        for (const char* more : {"Build a browser-based operating system in a single HTML file with a calculator, a notes app and a paint app",
                                 "write a calculator and a unit converter as a web page", "write a web page with a calculator widget and a to-do list",
                                 "write a mortgage calculator web page", "write a calculator in C++ that keeps a history of results"}) {
            const TriageResult r = triage(more);
            CHECK(r.blueprint.empty() && r.architect == "deferred" && !r.platformAssumed);
        }
        // A kit's request word counts only as a word: "pip" is not in "pipeline".
        CHECK(triage("build a data pipeline").projectType != "py/app@1");
        CHECK(triage("a tool installed with pip").projectType == "py/app@1");
        {   // a comment that says "for (" is no loop; a loop is one
            Plan stubs;
            stubs.kit = "web/app@1";
            stubs.scaffold = {{"src/a.js", "// for (each) item\n/* while (true) */\nexport function a() { return 0; }\n"}};
            CHECK(checkWebScaffoldImports(stubs).empty());
            stubs.scaffold = {{"src/a.js", "export function a(n) { for (;;) return n; }\n"}};
            CHECK(!checkWebScaffoldImports(stubs).empty());
        }
        // Engine profiles: parse, round trip, loopback only.
        auto e = EngineProfile::parse("q=http://127.0.0.1:8342/v1,model=m,ctx=8192,slots=2");
        CHECK(e && e->model == "m" && e->contextTokens == 8192 && e->maxConcurrent == 2);
        CHECK(e && EngineProfile::parse(e->toArg()).has_value());
        // GW8: an engine whose prompts leave the machine (offmachine=1, or a host that is not loopback) is told apart; the submit refuses it without --allow-off-machine.
        CHECK(e && !e->leavesMachine());
        const auto hosted = EngineProfile::parse("h=http://127.0.0.1:9/v1,model=m,offmachine=1");
        CHECK(hosted && hosted->leavesMachine());
        // A Claude or Gemini model is served only off the machine: its loopback bridge, or the adapter that reaches it, does not make it local.
        for (const char* hostedModel : {"c=http://127.0.0.1:8193/v1,model=claude-haiku-5-5",
                                        "w=/opt/adapter,kind=cli-adapter,model=claude-sonnet-5-6",
                                        "gh=http://127.0.0.1:8195/v1,model=gemini-4-hydrogen",
                                        "gm=/opt/adapter,kind=cli-adapter,model=gemini-helium-medium",
                                        "gn=http://127.0.0.1:8195/v1,model=gemini-4-neon-high"}) {
            const auto profile = EngineProfile::parse(hostedModel);
            CHECK(profile && profile->leavesMachine());
        }
        EngineProfile remote;
        remote.endpoint = "http://203.0.113.5:8080/v1";
        CHECK(remote.leavesMachine());
        remote.endpoint = "http://localhost:8092/v1";
        CHECK(!remote.leavesMachine());
        remote.endpoint = "http://[::1]:8092/v1";
        CHECK(!remote.leavesMachine());
        auto seeded = EngineProfile::parse("q=http://127.0.0.1:8342/v1,model=m,slots=1,seed=42,cache=0");  // a deterministic profile
        CHECK(seeded && seeded->seed == 42 && !seeded->cachePrompt && e->seed == -1 && e->cachePrompt);
        auto again = seeded ? EngineProfile::parse(seeded->toArg()) : std::unexpected(std::string{"x"});
        CHECK(again && again->seed == 42 && !again->cachePrompt);
        // The keys a budget is derived from (docs/sessions/unified-workflow.md 7.1, 11.2), and every key written back.
        auto budget = EngineProfile::parse("x=http://127.0.0.1:1/v1,reply=4000,offmachine=1");
        CHECK(budget.has_value());
        CHECK(budget && budget->toArg().find(",reply=4000") != std::string::npos && budget->toArg().find(",offmachine=1") != std::string::npos);
        const std::string every = "x=http://127.0.0.1:1/v1,model=m,kind=k,ctx=9000,slots=3,thinking=1,temp=0.500000,top_p=0.900000,top_k=7,presence=1.500000,min_p=0.100000,effort=low,seed=5,cache=0,reply=4000,step=100000,reasoning=1200,offmachine=1,telemetry=llama";
        auto all = EngineProfile::parse(every);
        CHECK(all.has_value());
        if (all) CHECK_EQ(all->toArg(), every);
        auto plain = EngineProfile::parse("x=http://127.0.0.1:1/v1");
        CHECK(plain && plain->toArg().find("reply=") == std::string::npos && plain->toArg().find("reasoning=") == std::string::npos && plain->toArg().find("offmachine=") == std::string::npos && plain->toArg().find("telemetry=") == std::string::npos);
        CHECK(EngineProfile::parse("x=http://127.0.0.1:1/v1,reasoning=auto").has_value());
        for (const char* bad : {"reply=0", "reply=many", "reasoning=lots", "offmachine=maybe", "replies=4", "step=0", "step=low"})
            CHECK(!EngineProfile::parse(std::string("x=http://127.0.0.1:1/v1,") + bad).has_value());
    }
    { // A division on a web project keeps the parent as a coordinator, and refuses parts graded by the parent's own tests.
        Plan base; base.task = "x"; base.kit = "web/app@1";
        auto gate = [](const char* t) { GateSpec g; g.tests = {t}; g.minTests = 1; return g; };
        WorkItem tt; tt.id = "tt"; tt.files = {"tests/e.test.mjs"}; tt.gate = gate("tests/e.test.mjs");
        WorkItem eng; eng.id = "eng"; eng.files = {"src/e.js", "src/f.js"}; eng.deps = {"tt"}; eng.complexity = 3; eng.gate = gate("tests/e.test.mjs");
        WorkItem after; after.id = "after"; after.files = {"src/g.js"}; after.deps = {"eng"}; after.gate = gate("tests/g.test.mjs");
        WorkItem gt; gt.id = "gt"; gt.files = {"tests/g.test.mjs"}; gt.gate = gate("tests/g.test.mjs");
        after.deps.push_back("gt");
        base.items = {tt, eng, gt, after};
        Plan frag; frag.task = "x"; frag.kit = "web/app@1";
        WorkItem ft; ft.id = "t-f"; ft.files = {"tests/f.test.mjs"}; ft.gate = gate("tests/f.test.mjs");
        WorkItem fe; fe.id = "d-e"; fe.files = {"src/e.js"}; fe.gate = gate("tests/e.test.mjs");   // graded by the parent's tests
        WorkItem ff; ff.id = "d-f"; ff.files = {"src/f.js"}; ff.deps = {"t-f"}; ff.gate = gate("tests/f.test.mjs");
        frag.items = {ft, fe, ff};
        CHECK(!Plan::amended(base, "eng", frag).has_value());                                              // d-e is graded by tests/e.test.mjs, the parent's
        frag.items[1].deps = {"t-f"}; frag.items[1].gate = gate("tests/f.test.mjs");
        // a new module's stub comes in with the division; a file that has one keeps it
        base.scaffold = {{"src/e.js", "the plan's"}};
        CHECK(!base.toJson().contains("\"parts\""));
        PartUse choice;
        choice.module = "src/count.js";
        choice.origin = "local";
        choice.decision = "reuse";
        choice.ref = "team/count@1";
        choice.sha256 = std::string(64, 'a');
        choice.contract = "count words";
        choice.examples = {"count('a b') is 2"};
        choice.reason = "same API";
        choice.rejected = {"duplicate implementation"};
        choice.test = "tests/e.test.mjs";
        base.items[1].parts = {choice};
        const auto roundTrip = Plan::fromJson(base.toJson());
        CHECK(roundTrip && roundTrip->items[1].parts == base.items[1].parts);
        Plan wrong = base;
        wrong.items[1].parts.front().test = "tests/g.test.mjs";
        CHECK(!Plan::fromJson(wrong.toJson()));
        frag.scaffold = {{"src/e.js", "the division's"}, {"src/new.js", "export default () => {};"}};
        auto merged = Plan::amended(base, "eng", frag);
        CHECK(merged && merged->scaffold.size() == 2 && merged->scaffold[0].content == "the plan's" && merged->scaffold[1].path == "src/new.js");
        const WorkItem* coord = merged ? merged->find("eng") : nullptr;
        CHECK(coord && coord->parts == base.items[1].parts);
        CHECK(coord && workOf(*coord) == Work::compose && coord->files.empty() && coord->deps.size() == 2);   // the parent stays, waiting for both parts
        const WorkItem* dependent = merged ? merged->find("after") : nullptr;
        CHECK(dependent && std::find(dependent->deps.begin(), dependent->deps.end(), std::string{"eng"}) != dependent->deps.end());   // dependents still wait for it
    }
    { // The division the 9B wrote three times: tests for the lexer, parts for the functions and the parser, no part for src/lexer.js. The harness completes it.
        Plan base; base.task = "x"; base.kit = "web/app@1";
        auto gate = [](const char* t) { GateSpec g; g.tests = {t}; g.minTests = 3; return g; };
        WorkItem et; et.id = "eval-tests"; et.files = {"tests/eval.test.mjs"}; et.gate = gate("tests/eval.test.mjs");
        WorkItem eng; eng.id = "engine"; eng.files = {"src/calc.js", "src/lexer.js", "src/functions.js"}; eng.deps = {"eval-tests"}; eng.complexity = 3; eng.gate = gate("tests/eval.test.mjs");
        base.items = {et, eng};
        Plan frag; frag.task = "x"; frag.kit = "web/app@1";
        WorkItem lx; lx.id = "lexer"; lx.files = {"tests/lexer.test.mjs"}; lx.gate = gate("tests/lexer.test.mjs");
        WorkItem fn; fn.id = "functions"; fn.files = {"src/functions.js"}; fn.deps = {"lexer"}; fn.gate = gate("tests/lexer.test.mjs");
        WorkItem ps; ps.id = "parser"; ps.files = {"src/calc.js"}; ps.deps = {"lexer", "functions"}; ps.gate = gate("tests/lexer.test.mjs");
        frag.items = {lx, fn, ps};
        CHECK(!Plan::amended(base, "engine", frag).has_value());                       // as written: src/lexer.js is delivered by no part
        const auto added = completeDivision(frag, *base.find("engine"));
        CHECK(added.size() == 1 && added[0].find("src/lexer.js") != std::string::npos);
        const WorkItem* impl = frag.find("dev-lexer");
        CHECK(impl && workOf(*impl) == Work::code && impl->files == std::vector<std::string>{"src/lexer.js"} && impl->deps == std::vector<std::string>{"lexer"} && impl->gate.tests == std::vector<std::string>{"tests/lexer.test.mjs"});
        CHECK(std::find(frag.find("parser")->deps.begin(), frag.find("parser")->deps.end(), "dev-lexer") != frag.find("parser")->deps.end());   // the parser waits for the lexer's implementation
        CHECK(Plan::fromJson(frag.toJson()).has_value());
        CHECK(completeDivision(frag, *base.find("engine")).empty());                  // nothing left to add
    }
    { // An architect's card asked for a default import of a module that exports by name; seven passes followed the card. The exports are read from the code.
        const ModuleExports named = exportsOfModule("// export default nothing\nexport function createController(f) {}\nconst a = 1, b = 2;\nexport { a, b as c };\n");
        CHECK(!named.isDefault && named.named == (std::set<std::string>{"a", "c", "createController"}));
        const ModuleMap built = {{"src/controller.js", named}, {"src/evaluator.js", exportsOfModule("export default function evaluate() {}\n")}};
        CHECK_EQ(importLines(built), std::string{"import { a, c, createController } from './controller.js';\nimport evaluator from './evaluator.js';\n"});
        CHECK(wrongImports("imports evaluate from './evaluator.js' and createController from './controller.js'", built).contains("createController from './controller.js"));
        CHECK(!wrongImports("import x from './controller.js'", built).empty());
        CHECK(!wrongImports("import { nope } from './controller.js';", built).empty());
        CHECK(wrongImports("import { createController as make } from './controller.js'; imports evaluate from './evaluator.js'; reads entries from controller.js", built).empty());
    }
    { // what a gate's verdict says of the tests that failed (what is done about them: test_trial.cpp)
        const std::string verdict = R"({"tests":20,"failed":1,"findings":[{"class":"near_pass","test":"brackets: -(3 + 2) = -1","file":"tests/p.test.mjs","line":9,"expected":"-1","actual":"-5","hint":"x"}]})";
        CHECK(onlyRounding({"n", "f", 1, "0.3", "0.30000000000000004", "Expected values to be strictly equal: + 0.30000000000000004 - 0.3"}));
        CHECK(!onlyRounding({"n", "f", 1, "0.3", "0.30000000000000004", "'0.30000000000000004' !== '0.3'"}) && !onlyRounding({"n", "f", 1, "8", "10", "10 !== 8"}));
        CHECK(!onlyRounding({"n", "f", 1, "0", "-0", "+ -0 - 0"}));   // a sign is no digit
        CHECK(failingTestsIn(verdict) == (std::vector<std::pair<std::string, std::string>>{{"tests/p.test.mjs", "brackets: -(3 + 2) = -1"}}));
        CHECK(mostlyPassing(verdict) && !mostlyPassing(R"({"tests":20,"failed":4})") && mostlyPassing(R"({"tests":8,"failed":1})") && !mostlyPassing(R"({"tests":8,"failed":2})"));
    }
    { // A keyboard module's tests drove the page, which was written only after the module: no code of its could pass them.
        Plan plan;
        const auto item = [](const char* id, const char* file, std::vector<std::string> deps = {}) { WorkItem i; i.id = id; i.files = {file}; i.deps = std::move(deps); return i; };
        plan.items = {item("test-keys", "tests/keys.test.mjs"), item("dev-keys", "src/keys.js", {"test-keys"}), item("dev-page", "index.html", {"dev-keys"})};
        plan.items[1].gate.tests = {"tests/keys.test.mjs"};
        CHECK(unpassablePageTest(plan, "tests/keys.test.mjs", "page = await openPage();").value_or(Refusal{}).message.contains("dev-page"));
        CHECK(!unpassablePageTest(plan, "tests/keys.test.mjs", "page = await openPage({ html });"));
        for (const char* opens : {"const page = await openPage({ path: 'index.html' });", "openPage({ width: 300 })", "openPage({ path: '/' })", "openPage({ url: 'http://localhost:8080/index.html?x=1' })",
                                  "const page = await openPage({ html });\nawait page.goto('/index.html');",
                                  "async function withPage(run, options = {}) { const page = await openPage(options); await run(page); }\nwithPage(check, { width: 300 });",
                                  "openPage({ ...size })", "const open = () => openPage(size);"}) {
            const auto refused = unpassablePageTest(plan, "tests/keys.test.mjs", opens);
            CHECK(refused && refused->rule == "page-later" && refused->message.contains("index.html, which 'dev-page'"));
        }
        for (const char* own : {"openPage({ html: '<a, path: b>' })", "openPage({ path: 'other.html' })", "openPage({ path })", "const withPage = (options) => openPage(options);\nwithPage({ html: OWN_PAGE });",
                                "options.url = address;\nawait openPage(options);", "openPage({ ...{ html: OWN_PAGE } })", "function openPage(options) { return own(options); }\nopenPage(size);", "openPage({ html: OWN_PAGE, width: 3 })"})
            CHECK(!unpassablePageTest(plan, "tests/keys.test.mjs", own));
        // A const object literal passed by name is read where it is written (calc-haiku-full-19: `withPage(PAGE, ...)` got past the rule).
        const std::string helper = "import { withPage } from './helpers/browser.mjs';\n";
        for (const std::string& opens : {helper + "const PAGE = { path: 'index.html' };\ntest('a', () => withPage(PAGE, async (page) => {}));\ntest('b', () => withPage(PAGE, check));",
                                         std::string{"const PAGE = { width: 300 };\nconst page = await openPage(PAGE);"}}) {
            const auto refused = unpassablePageTest(plan, "tests/keys.test.mjs", opens);
            CHECK(refused && refused->rule == "page-later");
        }
        CHECK(!unpassablePageTest(plan, "tests/keys.test.mjs", helper + "const OWN = { html: '<p id=a></p>' };\nwithPage(OWN, async (page) => {});"));
        CHECK(!unpassablePageTest(plan, "tests/keys.test.mjs", "const OTHER = { path: 'other.html' };\nawait openPage(OTHER);"));
        CHECK(!unpassablePageTest(plan, "tests/keys.test.mjs", "const PAGE = { path: 'index.html' };\nPAGE.path = address;\nawait openPage(PAGE);"));
        CHECK(!unpassablePageTest(plan, "tests/keys.test.mjs", "const OWN = { html: '<p></p>' };\nawait helper(OWN);\nawait openPage(size);"));   // it may pass on what it names
        // The kits' helpers over openPage open the same page, where the file imports them.
        for (const char* helper : {"openMeasured", "withMeasured", "withPage"}) {
            const std::string name = helper, imported = "import { " + name + " } from './helpers/measure.mjs';\n";
            const auto refused = unpassablePageTest(plan, "tests/keys.test.mjs", imported + "await " + name + "({ width: 300 });");
            CHECK(refused && refused->rule == "page-later");
            CHECK(!unpassablePageTest(plan, "tests/keys.test.mjs", imported + "await " + name + "({ path: 'other.html' });"));
        }
        plan.items[2].deps.clear();   // the page does not wait for the module: the module can wait for it
        CHECK(!unpassablePageTest(plan, "tests/keys.test.mjs", "openPage()"));
        CHECK_EQ(testImportWaits(plan, "dev-keys", {"await openPage({ path: 'index.html' });"}), std::vector<std::string>{"dev-page"});
        // a test that reads the page and fakes the document tests its own copy of the page
        CHECK(unpassablePageTest(plan, "tests/keys.test.mjs", "const h = readFileSync('index.html');\nglobalThis.document = root;").value_or(Refusal{}).message.contains("copy of the page"));
        CHECK(unpassablePageTest(plan, "tests/keys.test.mjs", "const h = readFileSync('index.html');\nglobalThis.document = root;").value_or(Refusal{}).line == 2);
        CHECK(!unpassablePageTest(plan, "tests/keys.test.mjs", "const h = readFileSync('index.html'); if (globalThis.document === undefined) {}"));
        CHECK(!unpassablePageTest(plan, "tests/keys.test.mjs", "globalThis.document = createDom().document;"));
        // What the test does is read from its code: a dom-stub test that reads a JSON file and names the page only in a comment tests no copy of it.
        const std::string stub = "import { createDom } from './helpers/dom-stub.mjs';\n// mirrors the ids of index.html\n"
                                 "const ids = JSON.parse(readFileSync(new URL('./ids.json', import.meta.url), 'utf8'));\nglobalThis.document = createDom(ids).document;\n";
        CHECK(!unpassablePageTest(plan, "tests/keys.test.mjs", stub));
        CHECK(!unpassablePageTest(plan, "tests/keys.test.mjs", "// const h = readFileSync('index.html');\nglobalThis.document = root;\n"));
        const auto copy = unpassablePageTest(plan, "tests/keys.test.mjs", "const h = readFileSync(new URL('../index.html', import.meta.url));\n\nglobal.document = parse(h);\n");
        CHECK(copy && copy->rule == "page-copy" && copy->line == 3 && copy->match == "global.document");
        plan.items[2].deps = {"dev-keys"};
        CHECK(!unpassablePageTest(plan, "tests/keys.test.mjs", "// never: await openPage();\npage = await openPage({ html });\n"));   // a call in a comment is none
        CHECK(unpassablePageTest(plan, "tests/keys.test.mjs", "const s = 'openPage()';\npage = await openPage( );\n").value_or(Refusal{}).line == 2);
    }
    { // Tests are written after the plan: the parser's imported the tokenizer, which its item did not wait for, so every pass ran against the stub.
        Plan plan;
        const auto item = [](const char* id, const char* file, std::vector<std::string> deps = {}) { WorkItem i; i.id = id; i.files = {file}; i.deps = std::move(deps); return i; };
        plan.items = {item("dev-tokenizer", "src/tokenizer.js"), item("dev-parser", "src/parser.js"), item("dev-view", "src/view.js", {"dev-parser"})};
        const std::vector<std::string> tests = {"import { parse } from '../src/parser.js';\nimport { tokenize } from \"../src/tokenizer.js\";\nimport x from './helpers/x.mjs';\n",
                                                "const v = await import('../src/view.js');"};
        CHECK(testImportWaits(plan, "dev-parser", tests) == std::vector<std::string>{"dev-tokenizer"});   // not itself, and not the view, which waits for it
        CHECK(testImportWaits(plan, "dev-view", tests) == std::vector<std::string>{"dev-tokenizer"});
    }
    { // A card that says "using the evaluator" without a dependency on it: every pass ran against the evaluator's stub. The wait is added, never a cycle.
        Plan plan;
        const auto item = [](const char* id, const char* file, const char* contract, std::vector<std::string> deps = {}) {
            WorkItem i; i.id = id; i.files = {file}; i.card.contract = contract; i.deps = std::move(deps); return i;
        };
        plan.items = {item("dev-evaluator", "src/evaluator.js", "exports evaluate(text); used by the calculator"),
                      item("dev-calculator", "src/calculator.js", "Pressing equals evaluates the expression using the evaluator."),
                      item("dev-page", "index.html", "loads the calculator from './src/calculator.js'"),
                      item("dev-view", "src/view.js", "shows state; calls the page", {"dev-page"})};
        const auto added = waitForNamedModules(plan);
        CHECK(added.size() == 2 && plan.find("dev-calculator")->deps == std::vector<std::string>{"dev-evaluator"});
        CHECK(plan.find("dev-page")->deps == std::vector<std::string>{"dev-calculator"} && plan.find("dev-evaluator")->deps.empty());
        CHECK(waitForNamedModules(plan).empty());
    }
    { // The 'ui-js' division of the first real 9B run: a developer part graded by tests/ui-dom.test.mjs, which no item writes. It gets a tester.
        Plan base; base.task = "x"; base.kit = "web/app@1";
        auto gate = [](const char* t) { GateSpec g; g.tests = {t}; g.minTests = 3; return g; };
        WorkItem ut; ut.id = "ui-tests"; ut.files = {"tests/ui.test.mjs"}; ut.gate = gate("tests/ui.test.mjs");
        WorkItem js; js.id = "ui-js"; js.files = {"src/ui.js"}; js.deps = {"ui-tests"}; js.gate = gate("tests/ui.test.mjs");
        base.items = {ut, js};
        Plan frag; frag.task = "x"; frag.kit = "web/app@1";
        WorkItem ev; ev.id = "ui-eval"; ev.files = {"tests/ui-eval.test.mjs"}; ev.gate = gate("tests/ui-eval.test.mjs");
        WorkItem dom; dom.id = "ui-dom"; dom.files = {"src/ui.js"}; dom.deps = {"ui-eval"}; dom.gate = gate("tests/ui-dom.test.mjs");
        frag.items = {ev, dom};
        const auto added = completeDivision(frag, *base.find("ui-js"));
        CHECK(added.size() == 1 && added[0].find("tests/ui-dom.test.mjs") != std::string::npos);
        const WorkItem* t = frag.find("test-ui-dom");
        CHECK(t && workOf(*t) == Work::tests && t->files == std::vector<std::string>{"tests/ui-dom.test.mjs"});
        CHECK(std::find(frag.find("ui-dom")->deps.begin(), frag.find("ui-dom")->deps.end(), "test-ui-dom") != frag.find("ui-dom")->deps.end());
        CHECK(t && t->card.contract.starts_with("What follows is the contract of `ui-dom`") && t->card.contract.contains("You write only `tests/ui-dom.test.mjs`"));
        CHECK(completeDivision(frag, *base.find("ui-js")).empty());
    }
    { // Tolerant plan reading (what the 9B wrote: notes as one string) and an error that says where a type is wrong.
        const std::string base = "{\"schema\":\"plan-4\",\"task\":\"x\",\"kit\":\"web/app@1\",\"items\":[{\"id\":\"a\",\"title\":\"A\",\"goal\":\"g\",\"files\":%FILES%,\"deps\":[],\"complexity\":%CX%,"
                                  "\"card\":{\"context\":\"c\",\"contract\":\"k\",\"acceptance\":[\"ok\"],\"notes\":%NOTES%},\"gate\":{\"tests\":%TESTS%,\"minTests\":%MIN%}}]}";
        const auto make = [&](const char* files, const char* cx, const char* notes, const char* tests, const char* mn) {
            std::string t = base;
            for (const auto& [k2, v] : std::vector<std::pair<std::string, std::string>>{{"%FILES%", files}, {"%CX%", cx}, {"%NOTES%", notes}, {"%TESTS%", tests}, {"%MIN%", mn}})
                t.replace(t.find(k2), k2.size(), v);
            return t;
        };
        CHECK(Plan::fromJson(make("[\"src/a.js\"]", "2", "[\"n\"]", "[\"tests/a.test.mjs\"]", "3")).has_value());                       // the proper form
        const auto loose = Plan::fromJson(make("\"src/a.js\"", "\"2\"", "\"Output only src/a.js\"", "\"tests/a.test.mjs\"", "\"3\""));   // strings where lists, numbers and booleans are wanted
        CHECK(loose.has_value() && loose->items[0].card.notes.size() == 1 && loose->items[0].files.size() == 1 && loose->items[0].complexity == 2 && loose->items[0].gate.minTests == 3);
        const auto bad = Plan::fromJson(make("{\"x\":1}", "2", "[\"n\"]", "[\"t\"]", "3"));                                      // an object where a list is wanted: not repairable, but it names the field
        CHECK(!bad.has_value() && bad.error().find("item #1") != std::string::npos && bad.error().find("files") != std::string::npos);
        // Prose lists (notes, examples) tolerate structured objects or null instead of aborting a whole module reply.
        const auto structured = Plan::fromJson(make("[\"src/a.js\"]", "2", "[{\"topic\":\"order\",\"detail\":\"run first\"},null]", "[\"tests/a.test.mjs\"]", "3"));
        CHECK(structured.has_value() && structured->items[0].card.notes.size() == 1 && structured->items[0].card.notes[0].contains("run first"));
        const auto nullNotes = Plan::fromJson(make("[\"src/a.js\"]", "2", "null", "[\"tests/a.test.mjs\"]", "3"));
        CHECK(nullNotes.has_value() && nullNotes->items[0].card.notes.empty());
    }
    { // plan-4 (loop-core.md section 5.3): no kind of worker, a contract revision, constraints, budget and narrowing per node, acceptance and constraints at the root.
        const auto text = [](const std::string& items, const std::string& root = "") {
            return "{\"schema\":\"plan-4\",\"task\":\"t\",\"kit\":\"web/app@1\",\"project\":\"p\"," + root + "\"reasons\":[],\"scaffold\":[],\"items\":[" + items + "]}";
        };
        const auto node = [](const std::string& id, const std::string& files, const std::string& deps = "[]", const std::string& extra = "") {
            return "{\"id\":\"" + id + "\",\"title\":\"T\",\"goal\":\"g\",\"complexity\":2,\"card\":{\"context\":\"c\",\"contract\":\"k\",\"acceptance\":[\"one\",\"two\"],\"include\":[],\"notes\":[],\"examples\":[]},"
                   "\"gate\":{\"minTests\":1,\"tests\":[\"tests/" + id + ".test.mjs\"]},\"files\":" + files + ",\"deps\":" + deps + ",\"rev\":1" + extra + "}";
        };
        const std::string full = text(node("game", "[\"src/game.js\"]", "[]", ",\"constraints\":[\"one script\"],\"budget\":{\"passes\":3,\"tokens\":2000}") + "," +
                                      node("spec", "[\"tests/spec.test.mjs\"]") + "," + node("both", "[\"src/b.js\",\"tests/b.test.mjs\"]"),
                                      "\"acceptance\":[\"the page opens\"],\"constraints\":[\"no network\"],");
        const auto plan = Plan::fromJson(full);
        CHECK(plan.has_value());
        if (plan) {
            CHECK(plan->toJson() == full);                                           // read and written, byte for byte
            CHECK(plan->acceptance == std::vector<std::string>{"the page opens"} && plan->constraints == std::vector<std::string>{"no network"});
            const WorkItem& g = *plan->find("game");
            CHECK(g.rev == 1 && g.constraints == std::vector<std::string>{"one script"} && g.budget.passes == 3 && g.budget.tokens == 2000);
            // the work is derived from the files and no kind of worker is written
            CHECK(workOf(g) == Work::code && workOf(*plan->find("spec")) == Work::tests && workOf(*plan->find("both")) == Work::mixed);
            CHECK(plan->toJson().find("worker") == std::string::npos);
        }
        // a revision number and a budget with every field are read
        const auto loose = Plan::fromJson(text(node("a", "[\"src/a.js\"]", "[]", ",\"budget\":{\"passes\":2,\"tokens\":\"900\",\"costUnits\":0.5,\"wallSeconds\":30}")));
        CHECK(loose && loose->items[0].budget == (NodeBudget{2, 900, 0.5, 30}));
        // a key a plan-4 does not have is not read: the work of a node is its files'
        const auto stray = Plan::fromJson(text("{\"id\":\"a\",\"title\":\"T\",\"role\":\"tester\",\"goal\":\"g\",\"files\":[\"src/a.js\"],\"gate\":{\"tests\":[\"tests/a.test.mjs\"]}}"));
        CHECK(stray && workOf(stray->items[0]) == Work::code);
        // a plan is a plan-4 whatever made it, and what the engine writes it reads back
        const Plan written = makePlan();
        CHECK(written.toJson().find("\"schema\":\"plan-4\"") != std::string::npos);
        const auto back = Plan::fromJson(written.toJson());
        CHECK(back && back->toJson() == written.toJson());
        // the structure rules of a plan-4
        CHECK(!Plan::fromJson(text(node("a", "[\"src/a.js\"]", "[]", ",\"budget\":{\"colour\":1}"))) && Plan::fromJson(text(node("a", "[\"src/a.js\"]", "[]", ",\"budget\":{\"colour\":1}"))).error().find("budget has no 'colour'") != std::string::npos);
        CHECK(!Plan::fromJson(text(node("a", "[\"src/a.js\"]", "[]", ",\"budget\":{\"passes\":101}"))));
        const auto orphan = Plan::fromJson(text(node("a.b", "[\"src/a.js\"]")));
        CHECK(!orphan && orphan.error().find("its parent 'a' (the id up to the last dot) is not in the plan") != std::string::npos);
        CHECK(!Plan::fromJson(text(node("a..b", "[\"src/a.js\"]"))));
        const auto empty = Plan::fromJson(text(node("c", "[]")));
        CHECK(!empty && empty.error().find("composes other nodes' work and needs children or dependencies") != std::string::npos);
        CHECK(Plan::fromJson(text(node("a", "[\"src/a.js\"]") + "," + node("c", "[]", "[\"a\"]"))).has_value());                     // composes what it waits for
        CHECK(Plan::fromJson(text(node("a", "[\"src/a.js\"]") + "," + node("a.x", "[\"src/x.js\"]") + "," + node("a2", "[]", "[\"a.x\"]"))).has_value());
        CHECK(Plan::fromJson(text(node("a", "[]") + "," + node("a.x", "[\"src/x.js\"]"))).has_value());                              // composes its children
        CHECK(!Plan::fromJson(text(node("a", "[\"src/a.js\"]") + "," + node("b", "[\"src/a.js\"]"))));                                // files stay disjoint
        // a division of a plan-4 keeps it a plan-4 (the coordinator composes its parts) and is itself valid
        const auto base = Plan::fromJson(text(node("a", "[\"src/a.js\",\"src/b.js\"]")));
        Plan fragment;
        fragment.task = "t";
        fragment.kit = "web/app@1";
        fragment.items = {makePlan().items[0], makePlan().items[1]};
        fragment.items[0].files = {"src/a.js"};
        fragment.items[1].files = {"src/b.js"};
        fragment.items[1].deps = {};
        fragment.items[0].gate.tests = {"tests/p.test.mjs"};
        fragment.items[1].gate.tests = {"tests/q.test.mjs"};
        if (base) {
            const auto split = Plan::amended(*base, "a", fragment);
            CHECK(split.has_value());
            if (split) {
                CHECK(split->find("a")->files.empty() && split->find("a.a") && split->find("a.b"));
                CHECK(Plan::fromJson(split->toJson()).has_value());
            }
        }
    }
    {   // Static web ESM scaffold import, symbol parity, dep edge, and HTML script validation (plan-quality-hardening.md)
        Plan p;
        p.kit = "web/app@1";
        WorkItem a, b;
        a.id = "dev-constants"; a.files = {"src/app-constants.mjs"};
        b.id = "dev-game"; b.files = {"src/app-game.mjs", "index.html"};
        p.items = {a, b};
        p.scaffold = {
            {"src/app-constants.mjs", "export const COURT_WIDTH = 10.97;\nexport function getBounds() { return {}; }\n"},
            {"src/app-game.mjs", "import { COURT_WIDTH, MISSING_SYM } from './app-constants.mjs';\nimport { x } from './nope.mjs';\n"},
            {"index.html", "<!doctype html><body><script type=\"module\" src=\"./src/missing.mjs\"></script></body>\n"},
        };
        const auto probs = checkWebScaffoldImports(p);
        const auto hasProb = [&](const std::string& sub) {
            return std::ranges::any_of(probs, [&](const PlanProblem& s) { return s.text.contains(sub); });
        };
        CHECK(hasProb("src/nope.mjs"));
        CHECK(hasProb("MISSING_SYM"));
        CHECK(hasProb("without depending on it"));
        CHECK(hasProb("src/missing.mjs"));
        // Each says as data whose it is: the item that writes the file, and what it is over.
        const auto ofRule = [&](const std::string& rule) { const auto at = std::ranges::find(probs, rule, &PlanProblem::rule); return at == probs.end() ? PlanProblem{} : *at; };
        CHECK(std::ranges::all_of(probs, [](const PlanProblem& one) { return ofScaffoldImports(one.rule); }) && !ofScaffoldImports("card-budget"));
        CHECK(ofRule("import-without-dependency").items == std::vector<std::string>{p.items[1].id} && ofRule("import-without-dependency").over == std::vector<std::string>({"dev-constants", "src/app-constants.mjs"}));
        CHECK(ofRule("import-of-unknown-name").items == std::vector<std::string>{p.items[1].id} && std::ranges::contains(ofRule("import-of-unknown-name").over, "MISSING_SYM") && std::ranges::contains(ofRule("import-of-unknown-name").over, "dev-constants"));
        CHECK(ofRule("page-script-missing").over == std::vector<std::string>({"index.html", "src/missing.mjs"}));

        // Fix all four issues -> clean pass
        p.items[1].deps = {"dev-constants"};
        p.scaffold[1].content = "import { COURT_WIDTH, getBounds } from './app-constants.mjs';\nexport function start() { return [COURT_WIDTH, getBounds()]; }\n";
        p.scaffold[2].content = "<!doctype html><body><script type=\"module\" src=\"./src/app-game.mjs\"></script></body>\n";
        CHECK(checkWebScaffoldImports(p).empty());

        // Large non-functional stub with many exports (>60 lines) MUST be allowed (no arbitrary line cap)
        std::string largeFacade;
        for (int i = 0; i < 65; ++i) largeFacade += "export const SYM_" + std::to_string(i) + " = undefined;\n";
        largeFacade += "export const COURT_WIDTH = undefined;\nexport function getBounds() { return {}; }\n";
        p.scaffold[0].content = largeFacade;
        CHECK(checkWebScaffoldImports(p).empty());

        // An empty collection declares a shape; a filled one is data a stub has no business holding.
        p.scaffold[0].content = "export const COURT_WIDTH = undefined;\nexport const byId = new Map();\nexport const seen = new Set( );\nexport function getBounds() { return {}; }\n";
        CHECK(checkWebScaffoldImports(p).empty());
        for (const char* filled : {"new Map([[1, 2]])", "new Set(COURT_WIDTH)"}) {
            p.scaffold[0].content = std::string{"export const COURT_WIDTH = [];\nexport const byId = new Map();\nexport const held = "} + filled + ";\nexport function getBounds() { return {}; }\n";
            CHECK(!checkWebScaffoldImports(p).empty());
        }

        // Factory stubs returning an object literal of trivial 1-statement method stubs MUST be allowed.
        p.scaffold[0].content =
            "export const COURT_WIDTH = undefined;\n"
            "export function getBounds() {\n"
            "  return {\n"
            "    getWave: function() { return null; },\n"
            "    getBriefing: function() { return []; },\n"
            "    getEpilogue: function() { return []; },\n"
            "    getRadioLine: function() { return null; },\n"
            "    getNextBiome: function() { return ''; }\n"
            "  };\n"
            "}\n";
        CHECK(checkWebScaffoldImports(p).empty());

        // Multi-statement logic inside a nested factory method MUST still be refused.
        p.scaffold[0].content =
            "export const COURT_WIDTH = undefined;\n"
            "export function getBounds() { return { calc() { const a = 1; const b = 2; return a + b; } }; }\n";
        const auto nestedProbs = checkWebScaffoldImports(p);
        CHECK(std::ranges::any_of(nestedProbs, [](const PlanProblem& s) { return s.text.contains("statements"); }));

        // Structural implementation logic inside a stub (even short or single-line minified) MUST be refused
        p.scaffold[0].content = "export const COURT_WIDTH = undefined;\nexport function getBounds() { const m = new Map(); for (let i = 0; i < 3; ++i) m.set(i, i); return m; }\n";
        const auto implProbs = checkWebScaffoldImports(p);
        CHECK(std::ranges::any_of(implProbs, [](const PlanProblem& s) { return s.text.contains("implementation logic"); }));
        CHECK(std::ranges::any_of(implProbs, [](const PlanProblem& s) { return s.text.contains("statements"); }));

        // Export-less stub ('// stub') must be refused, for a module whose contract declares a function, so tests don't hit SyntaxError on import
        p.scaffold[0].content = "// stub\n";
        for (auto& item : p.items)
            if (std::ranges::find(item.files, p.scaffold[0].path) != item.files.end()) item.card.contract = "exports getBounds()";
        const auto emptyProbs = checkWebScaffoldImports(p);
        CHECK(std::ranges::any_of(emptyProbs, [](const PlanProblem& s) { return s.text.contains("no export declarations"); }));

        // Reverse import creates a cycle when the target already depends on the importer: never tell the author to add it to deps.
        Plan cyc;
        cyc.kit = "web/app@1";
        WorkItem collision, weapons, entry;
        collision.id = "dev-app-collision";
        collision.files = {"src/app-collision.js"};
        collision.card.contract = "checkHits() imports from './src/app-weapons.js'";
        weapons.id = "dev-app-weapons";
        weapons.files = {"src/app-weapons.js"};
        weapons.deps = {"dev-app-collision"};
        weapons.card.contract = "deactivateProjectile(id)";
        entry.id = "dev-app-game";
        entry.files = {"index.html", "src/app-game.js"};
        entry.deps = {"dev-app-weapons"};
        cyc.items = {collision, weapons, entry};
        cyc.scaffold = {
            {"src/app-collision.js", "import { deactivateProjectile } from './app-weapons.js';\nexport function checkHits() { return []; }\n"},
            {"src/app-weapons.js", "export function deactivateProjectile() {}\n"},
            {"src/app-game.js", "export function boot() {}\n"},
            {"index.html", "<!doctype html><body><script type=\"module\" src=\"./src/app-game.js\"></script></body>\n"},
        };
        CHECK(mendScaffoldImports(cyc).empty());   // refuses to add the cycle edge
        const auto cycScaffold = checkWebScaffoldImports(cyc);
        const auto cycImport = std::ranges::find(cycScaffold, "import-without-dependency", &PlanProblem::rule);
        CHECK(cycImport != cycScaffold.end() && cycImport->items == std::vector<std::string>{"dev-app-collision"} &&
              cycImport->text.contains("dependency cycle") && cycImport->text.contains("remove this import") && !cycImport->text.contains("add 'dev-app-weapons' to deps"));
        const auto cycMod = checkWebModules(cyc);
        const auto cycLoad = std::ranges::find(cycMod, "load-without-dependency", &PlanProblem::rule);
        CHECK(cycLoad != cycMod.end() && cycLoad->text.contains("dependency cycle") && !cycLoad->text.contains("add it to deps"));
    }
    {   // Card budget scales smoothly with coordinator fan-in and project size, while keeping small/leaf projects strictly at base and capping at 2x base.
        CHECK_EQ(Plan::scaledCardBudget(1500, 0, 1), 1500);
        CHECK_EQ(Plan::scaledCardBudget(1500, 3, 6), 1500);
        CHECK_EQ(Plan::scaledCardBudget(1500, 10, 12), 1500 + 7 * 60 + 6 * 20);
        CHECK_EQ(Plan::scaledCardBudget(1500, 50, 50), 3000);   // capped at 2x base

        Plan small = makePlan();
        small.items[0].card.contract = std::string(1700 * 4, 'x');   // 1700 tokens on a small 2-item plan -> refused at 1500
        CHECK(!small.validate().has_value());
        // up to a tenth over is taken, and listed
        small.items[0].card = {};
        CHECK(small.validate().has_value() && small.overLimit().empty());
        small.items[0].card.contract = std::string(1600 * 4, 'x');
        small.items[0].card.acceptance = {std::string(435, 'y')};
        small.items[0].card.contract.resize(small.items[0].card.contract.size() - 435);
        CHECK(small.validate().has_value());
        const auto over = small.overLimit();
        CHECK(over.size() == 2 && over[0].subject == small.items[0].id && over[0].text.contains("1600 tokens, its budget is 1500") && over[1].text.contains("entry 1 is 435 bytes"));
        small.items[0].card.acceptance = {std::string(441, 'y')};
        small.items[0].card.contract.clear();
        const auto refused = small.validate();
        CHECK(!refused && refused.error().text.contains("1 to 400 bytes: entry 1 is 441 bytes"));
        CHECK(!refused && refused.error().rule == "entry-length" && refused.error().items == std::vector<std::string>{small.items[0].id});

        Plan big;
        big.task = "emberwake";
        big.kit = "web/app@1";
        for (int i = 0; i < 10; ++i) {
            WorkItem ti; ti.id = "test-app-m" + std::to_string(i); ti.files = {"tests/m" + std::to_string(i) + ".test.mjs"}; ti.gate.tests = ti.files;
            WorkItem di; di.id = "dev-app-m" + std::to_string(i); di.files = {"src/m" + std::to_string(i) + ".js"}; di.deps = {ti.id}; di.gate.tests = ti.files;
            big.items.push_back(std::move(ti));
            big.items.push_back(std::move(di));
        }
        WorkItem tIdx; tIdx.id = "test-app-index"; tIdx.files = {"tests/index.test.mjs"}; tIdx.gate.tests = tIdx.files;
        tIdx.card.contract = std::string(1750 * 4, 'x');   // 1750 tokens: inherits dev-app-index's 10-dep fan-in + 11-module project scaling (budget 2020)
        WorkItem dIdx; dIdx.id = "dev-app-index"; dIdx.files = {"src/index.js"}; dIdx.gate.tests = tIdx.files; dIdx.deps = {"test-app-index"};
        for (int i = 0; i < 10; ++i) dIdx.deps.push_back("dev-app-m" + std::to_string(i));
        big.items.push_back(tIdx);
        big.items.push_back(dIdx);
        CHECK(big.validate().has_value());

        // Excessive coordinator card (> 2x base = 3000) is still refused.
        big.items[big.items.size() - 2].card.contract = std::string(3100 * 4, 'x');
        CHECK(!big.validate().has_value());
        // A pair over its budget is one problem that names both cards: told of one, its author would cut that one alone.
        big.items.back().card.contract = std::string(3200 * 4, 'x');
        const auto pair = big.validate();
        CHECK(!pair && pair.error().rule == "card-budget" && pair.error().items == std::vector<std::string>({"test-app-index", "dev-app-index"}));
        CHECK(!pair && pair.error().text.contains("item 'test-app-index'") && pair.error().text.contains("item 'dev-app-index'"));
    }
    {   // Every rule says as data whose it is; its key is the same in whatever order it is said, and another for another item.
        const auto of = [](const std::function<void(Plan&)>& change) {
            Plan p = makePlan();
            change(p);
            const auto ok = p.validate();
            return ok ? PlanProblem{} : ok.error();
        };
        const std::string first = makePlan().items[0].id, second = makePlan().items[1].id;
        const auto unknown = of([](Plan& p) { p.items[1].deps.push_back("nobody"); });
        CHECK(unknown.rule == "unknown-dependency" && unknown.items == std::vector<std::string>{second} && unknown.over == std::vector<std::string>{"nobody"});
        const auto both = of([](Plan& p) { p.items[1].files = p.items[0].files; });
        CHECK(both.rule == "file-of-two-items" && both.items == std::vector<std::string>{second} && both.over == std::vector<std::string>({first, makePlan().items[0].files[0]}));
        const auto cycle = of([](Plan& p) { p.items[0].deps = {p.items[1].id}; p.items[1].deps = {p.items[0].id}; });
        CHECK(cycle.rule == "dependency-cycle" && cycle.items.size() == 2);
        CHECK(of([](Plan& p) { p.items.clear(); }) == (PlanProblem{"no-items", {}, {}, "plan has no items"}));
        CHECK_EQ((PlanProblem{"r", {"b", "a"}, {"d", "c"}, "one"}).key(), (PlanProblem{"r", {"a", "b"}, {"c", "d"}, "another"}).key());
        CHECK((PlanProblem{"r", {"a"}, {}, ""}).key() != (PlanProblem{"r", {}, {"a"}, ""}).key());
        CHECK_EQ(toText(PlanProblems{{"r", {}, {}, "one"}, {"r", {}, {}, "two"}}), std::string{"one\ntwo"});
    }
    {   // C2: tolerant scalar/list reading and field-naming JSON type mismatch diagnostics.
        const std::string arrayContract = R"({"schema":"plan-4","task":"t","kit":"web/app@1","project":"app","reasons":["m"],"limitations":[],"items":[)"
                                          R"({"id":"dev-a","title":"A","goal":"g","files":"src/a.js","complexity":1,"card":{"context":["line 1","line 2"],"contract":["fnA() -> 1","fnB() -> 2"],"acceptance":"one check","include":"tests/a.test.mjs","notes":"note 1","examples":["ex 1"]},"gate":{"minTests":1,"tests":"tests/a.test.mjs"}}]})";
        const auto ok = Plan::read(arrayContract);
        CHECK(ok.has_value());
        if (ok) {
            CHECK(ok->items[0].files == std::vector<std::string>{"src/a.js"});
            CHECK(ok->items[0].card.context == "line 1\nline 2");
            CHECK(ok->items[0].card.contract == "fnA() -> 1\nfnB() -> 2");
            CHECK(ok->items[0].card.acceptance == std::vector<std::string>{"one check"});
            CHECK(ok->items[0].card.include == std::vector<std::string>{"tests/a.test.mjs"});
            CHECK(ok->items[0].gate.tests == std::vector<std::string>{"tests/a.test.mjs"});
        }
        const std::string badFiles = R"({"schema":"plan-4","task":"t","kit":"web/app@1","project":"app","reasons":["m"],"limitations":[],"items":[)"
                                     R"({"id":"dev-a","title":"A","goal":"g","files":42,"complexity":1,"card":{"context":"c","contract":"c","acceptance":[],"include":[],"notes":[],"examples":[]}}]})";
        const auto errFiles = Plan::read(badFiles);
        CHECK(!errFiles && errFiles.error().contains("field 'files'") && errFiles.error().contains("got number"));
        const std::string badContract = R"({"schema":"plan-4","task":"t","kit":"web/app@1","project":"app","reasons":["m"],"limitations":[],"items":[)"
                                        R"({"id":"dev-a","title":"A","goal":"g","files":["src/a.js"],"complexity":1,"card":{"context":"c","contract":123,"acceptance":[],"include":[],"notes":[],"examples":[]}}]})";
        const auto errContract = Plan::read(badContract);
        CHECK(!errContract && errContract.error().contains("field 'card'.contract") && errContract.error().contains("got number"));
        // C5: extra '}' closing card and item prematurely must not misreport INCORRECT_TYPE on card.notes / card.examples / card.include.
        for (const auto& [field, body] : {std::pair{"notes", R"("notes":["n"]})"},
                                          std::pair{"examples", R"("examples":["e"]})"},
                                          std::pair{"include", R"("include":["tests/a.test.mjs"]})"}}) {
            const std::string extraBrace =
                std::string{R"({"schema":"plan-4","task":"t","kit":"web/app@1","project":"app","reasons":["m"],"limitations":[],"items":[{"id":"dev-a","title":"A","goal":"g","files":["src/a.js"],"complexity":1,"card":{"context":"c","contract":"c",)" } +
                body + R"(}, "gate":{"minTests":1,"tests":["tests/a.test.mjs"]}}]})";
            const auto err = Plan::read(extraBrace);
            CHECK(!err.has_value());
            if (!err) {
                CHECK(!err.error().contains(field));
                CHECK(!err.error().contains("INCORRECT_TYPE"));
                CHECK(err.error().contains("item #2"));
            }
        }
    }
    return finish();
}
