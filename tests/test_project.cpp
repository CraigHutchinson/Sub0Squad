// End-to-end: a project-scope task is delegated by an internal decision into work items, run in parallel through the squad, gated,
// retried, escalated to the stub frontier tier, integrated, and accounted in the ledger. Real compiler runs decide every outcome.
#include <sstream>
#include <fstream>
#include "e2e.hpp"
#include "fake_engine.hpp"
#include "recorded.hpp"
#include "sub0platform/file.hpp"
#include "sub0squad/base_product.hpp"
#include "sub0squad/design.hpp"
#include "sub0squad/enhance.hpp"
#include "sub0squad/finding_route.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/referee.hpp"
#include "sub0squad/plan_checks.hpp"
#include "sub0squad/loop_process.hpp"
#include "sub0squad/review.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0squad/stance.hpp"
#include "sub0squad/work_findings.hpp"

using namespace e2e;

static std::string field(const std::string& s, const std::string& key)
{
    const std::string pat = "\"" + key + "\":";
    auto p = s.find(pat);
    if (p == std::string::npos) return {};
    p += pat.size();
    if (s[p] == '"') return s.substr(p + 1, s.find('"', p + 1) - p - 1);
    return s.substr(p, s.find_first_of(",}", p) - p);
}

static std::string wfStatus(Squad& sq, const std::string& id) { return sq.cli({"project", "status", id, "--json"}).out; }

static bool waitWorkflow(Squad& sq, const std::string& id, const std::string& want, int ms = 90000, int* maxRunning = nullptr)
{
    for (int i = 0; i < ms / 100; ++i) {
        const std::string s = wfStatus(sq, id);
        if (maxRunning) {
            const std::string jobs = sq.cli({"status", "--json"}).out;
            int n = 0;
            for (auto p = jobs.find("\"state\":\"running\""); p != std::string::npos; p = jobs.find("\"state\":\"running\"", p + 1)) ++n;
            if (n > *maxRunning) *maxRunning = n;
        }
        if (field(s, "state") == want) return true;
        if (field(s, "state") != "running" && field(s, "state") != "") return false;
        sleepMs(100);
    }
    return false;
}

int main(int, char** argv)
{
    const std::string exe = argv[1];

    {   // an existing product's files are there to be imported; no stub rule judges them, and its tests are not the owner's eight given ones
        sub0squad::Plan p;
        sub0squad::WorkItem dev;
        dev.id = "dev-app-combat";
        dev.files = {"src/app-combat.js"};
        p.items = {dev};
        p.scaffold = {{"src/app-combat.js", "import { later } from './app-loop.js';\nexport const fire = () => {};\n"}};
        p.base = {{"src/app-loop.js", "export function start() { for (;;) {} }\n"}, {"tests/base-app-loop.test.mjs", "import './helpers/dom-stub.mjs';\n"}};
        CHECK(sub0squad::checkWebScaffoldImports(p).empty());
        CHECK(p.toJson().find("\"base\":[") != std::string::npos);
    }
    {   // what an existing module offers is read from its source, and a contract that changes it is found
        const std::string ship = "// { not code }\nexport function createShip(scene) {\n  function update(dt, shipState) { return `}`; }\n  function helper() {}\n"
                                 "  return { update, reset() { helper(); }, group };\n}\n";
        CHECK(sub0squad::publicSignatures(ship) == (std::vector<std::string>{"createShip(scene)", "update(dt, shipState)", "reset()"}));
        // A quote in a regular expression is no string's start: the functions after it are still read (a hand lexer blanked the rest of the file).
        const std::string quoted = "export function strip(s) { return s.replace(/[\"']/g, ''); }\nexport function count(s, by = 1) { return s.length * by; }\n";
        CHECK(sub0squad::publicSignatures(quoted) == (std::vector<std::string>{"strip(s)", "count(s, by)"}));
        sub0squad::Plan p;
        sub0squad::WorkItem dev, combat, camera;
        dev.id = "dev-app-ship";
        dev.files = {"src/app-ship.js"};
        dev.card.contract = "createShip(scene) returns { update(dt), reset() }; setInvulnerable(on) blinks.";
        combat.id = "dev-app-combat";
        combat.files = {"src/app-combat.js"};
        combat.card.contract = "on a hit calls ship.setInvulnerable(true)";
        p.items = {dev, combat};
        p.base = {{"src/app-ship.js", ship}};
        auto changed = sub0squad::changedSignatures(p);
        CHECK(changed.size() == 1 && changed.front().signature == "update(dt, shipState)");
        p.items[0].card.contract = "createShip(scene) returns { update(dt, shipState, health), reset() }; setInvulnerable(on) blinks.";
        CHECK(sub0squad::changedSignatures(p).empty());
        CHECK_EQ(sub0squad::waitForCalledModules(p).size(), std::size_t{1});   // the one module that declares what combat calls
        CHECK(p.items[1].deps == std::vector<std::string>{"dev-app-ship"});
        CHECK(!sub0squad::projectDesign("## app\n## The product that exists\nCheck: x\n").has_value());
    }
    {   // a design on an existing product may need what is already built
        const std::string md = "## app\n## app.loop\nNeeds: app.movement\nCheck: it runs\n";
        CHECK(!sub0squad::projectDesign(md).has_value());
        CHECK(sub0squad::projectDesign(md, {}, {"app.movement"}).has_value());
    }
    {   // a call that no dependency exports is found; a declared one, and a library's, are not
        sub0squad::Plan p;
        sub0squad::WorkItem ai, flow;
        ai.id = "dev-ai";
        ai.card.contract = "Exports getStates() and applyDamage(id, amount).";
        flow.id = "dev-game-flow";
        flow.deps = {"dev-ai"};
        flow.card.contract = "update(dt) reads ai.getStates() each frame, calls ai.applyWingmanDamage and calls camera.lookAt(x); Math.max(1, dt).";
        p.items = {ai, flow};
        const auto unmet = sub0squad::unmetCalls(p);
        CHECK_EQ(unmet.size(), std::size_t{1});
        CHECK(!unmet.empty() && unmet.front().item == "dev-game-flow" && unmet.front().name == "applyWingmanDamage");
        // Nor is a file's name, or what the contract says is not to be called (calc-haiku-qt-2: both sent sound cards back to be rewritten).
        p.items[1].card.contract = "Declared in ai.hpp (and defined in ai.cpp (this item)); read the states by getStates, never as `ai.result()`, not through ai.peek() and "
                                   "without calling `ai.reset()`. Does not throw and calls ai.think() once.";
        const auto said = sub0squad::unmetCalls(p);
        CHECK(said.size() == 1 && said.front().name == "think");
        // A bracket set apart is prose about a field, not a call; and a vendored library's method is no call on the module that shares the receiver's name.
        p.items[1].card.contract = "the field is ai.missiles (integer 0 to 8); toShip is ship.pos minus ai.pos (zero is z)";
        CHECK(sub0squad::unmetCalls(p).empty());
        p.kit = "web/3d@1";
        p.items[1].card.contract = "sets the aspect and calls ai.updateProjectionMatrix()";
        CHECK(sub0squad::unmetCalls(p).empty());
    }
    {   // a bare call of what only another item's stub exports is no declaration (tennis-haiku-full-3, `isPressure(match)` in the wiring): found once, unless the caller
        // depends on that item itself, says where it comes from, or has one of its own; and no dependency is added for it
        sub0squad::Plan p;
        sub0squad::WorkItem ai, adapter, wiring;
        ai.id = "dev-app-ai";
        ai.files = {"src/app-ai.js"};
        ai.card.contract = "isPressure(match) says whether a side is pressed.";
        adapter.id = "dev-app-adapter";
        adapter.files = {"src/app-adapter.js"};
        adapter.deps = {"dev-app-ai"};
        adapter.card.contract = "plan(live) uses isPressure(match).";
        wiring.id = "dev-app-wiring";
        wiring.files = {"src/app-wiring.js"};
        wiring.deps = {"dev-app-adapter"};
        const std::string bare = "wire(parts) sets pressed = isPressure(match); the banner is null when parts.ai.isPressure(match) is false.";
        wiring.card.contract = bare;
        p.items = {ai, adapter, wiring};
        p.scaffold = {{"src/app-ai.js", "export function isPressure(match) { return false; }\n"}, {"src/app-adapter.js", "export function plan(live) {}\n"}, {"src/app-wiring.js", "export function wire(parts) {}\n"}};
        const auto unmet = sub0squad::unmetCalls(p);
        CHECK(unmet.size() == 1 && unmet[0].bare && unmet[0].item == "dev-app-wiring" && unmet[0].name == "isPressure" && unmet[0].module == "dev-app-ai" && unmet[0].toText().contains("by its bare name"));
        CHECK(sub0squad::waitForCalledModules(p).empty());
        p.items[2].card.contract = "wire(parts) sets pressed = isPressure(match), from app.ai.";
        CHECK(sub0squad::unmetCalls(p).empty());
        p.items[2].card.contract = bare;
        p.items[2].deps.push_back("dev-app-ai");
        CHECK(sub0squad::unmetCalls(p).empty());
        p.items[2].deps.pop_back();
        p.scaffold[2].content += "function isPressure(match) {}\n";
        CHECK(sub0squad::unmetCalls(p).empty());
    }
    {   // when the exporter/owner of an unmet call already depends on the caller, say it would create a dependency cycle rather than inviting an import/dep
        sub0squad::Plan p;
        sub0squad::WorkItem score, weapons;
        score.id = "dev-app-score";
        score.files = {"src/app-score.js"};
        score.card.contract = "recordShot() tracks fire() calls and reads weapons.getAmmo().";
        weapons.id = "dev-app-weapons";
        weapons.files = {"src/app-weapons.js"};
        weapons.deps = {"dev-app-score"};
        weapons.card.contract = "fire() and getAmmo()";
        p.items = {score, weapons};
        p.scaffold = {{"src/app-score.js", "export function recordShot() {}\n"}, {"src/app-weapons.js", "export function fire() {}\nexport function getAmmo() { return 0; }\n"}};
        CHECK(sub0squad::waitForCalledModules(p).empty());
        const auto unmet = sub0squad::unmetCalls(p);
        CHECK_EQ(unmet.size(), std::size_t{2});
        const auto bare = std::ranges::find_if(unmet, [](const sub0squad::UnmetCall& c) { return c.bare && c.name == "fire"; });
        const auto qual = std::ranges::find_if(unmet, [](const sub0squad::UnmetCall& c) { return !c.bare && c.name == "getAmmo"; });
        CHECK(bare != unmet.end() && bare->cycleHolder == "dev-app-weapons" && bare->toText().contains("dependency cycle") && !bare->toText().contains("(the import"));
        CHECK(qual != unmet.end() && qual->cycleHolder == "dev-app-weapons" && qual->toText().contains("dependency cycle") && !qual->toText().contains("(and the dependency)"));
    }
    {   // a field read from a shared record that the record's own card never says is found, with the item that writes the record
        sub0squad::Plan p;
        sub0squad::WorkItem tuning, flight;
        tuning.id = "dev-app-tuning";
        tuning.files = {"src/app-tuning.js"};
        tuning.card.contract = "exports TUNING with keys dtClamp 1/30, cruiseSpeed 30, comboSteps [{hits: 3}], and SECTORS";
        flight.id = "dev-app-flight";
        flight.files = {"src/app-flight.js"};
        flight.card.contract = "speed is TUNING.cruiseSpeed; x stays within TUNING.halfWidth; TUNING.comboSteps.length and SECTORS.find(s) and SECTORS.length; "
                               "it does not read TUNING.gravity; as TUNING.js says";
        p.items = {tuning, flight};
        p.scaffold = {{"src/app-tuning.js", "export const TUNING = {};\nexport const SECTORS = [];\n"}};
        const auto unsaid = sub0squad::unmetCalls(p);
        CHECK(unsaid.size() == 1 && unsaid.front().name == "halfWidth" && unsaid.front().module == "TUNING" && unsaid.front().owner == "dev-app-tuning" &&
              unsaid.front().item == "dev-app-flight");
        const auto missing = sub0squad::missingIn("{}\n- MISSING | `app.tuning` | halfWidth, in metres\nnot MISSING | x | y\n");
        CHECK(missing.size() == 1 && missing.front().module == "app.tuning" && missing.front().what == "halfWidth, in metres");
    }
    {   // the enhancement rounds: each registered finding is taken once, the most valuable first, one guidance per node, and a spent round count takes nothing
        using namespace sub0squad;
        const std::vector<RegisteredFinding> found{{"dev-a", "dev-a|1", "handle the empty case", "a.js:3", 2}, {"dev-a", "dev-a|2", "name the axis", "", 1}, {"dev-b", "dev-b|1", "show the total", "", 3}};
        const Enhancement first = nextRound({}, found, 2, 1);
        CHECK_EQ(first.round, 1);
        CHECK_EQ(first.pending.size(), std::size_t{2});
        CHECK(first.pending.at("dev-a").find("handle the empty case (a.js:3)") != std::string::npos);
        CHECK_EQ(first.taken.size(), std::size_t{3});
        const std::filesystem::path dir = std::filesystem::temp_directory_path() / ("s0q-rolled-back-" + std::to_string(sub0platform::currentProcess()));
        std::filesystem::remove_all(dir);
        std::filesystem::create_directories(dir);
        CHECK(saveEnhancement(dir, first, "enhance").has_value());
        const std::string enhJson = slurp(dir / "enhancement.json");
        CHECK(!enhJson.contains("\"registered\"") && !enhJson.contains("\"taken\"") && !enhJson.contains("\"latest\"") && !enhJson.contains("\"rolledBack\"") && !enhJson.contains("\"unlanded\""));
        Enhancement applied = loadEnhancement(dir);
        CHECK_EQ(applied.pending.size(), std::size_t{2});
        applied.pending.clear();
        CHECK(nextRound(applied, found, 2, 1).pending.empty());                       // nothing new
        CHECK(nextRound({}, found, 0, 1).pending.empty());                            // no rounds
        CHECK_EQ(nextRound({}, found, 2, 3).pending.size(), std::size_t{1});          // only what is worth at least 3
        CHECK_EQ(nextRound({}, found, 2, 1, 135).taken.size(), std::size_t{2});      // what does not fit waits
        const std::string report = withEnhancementSection("# report\n", first);
        CHECK(report.find("[taken up] dev-b (value 3): show the total") != std::string::npos);
        CHECK_EQ(withEnhancementSection(report, first), report);                      // replaced, not appended twice
        // A round that was taken back is reported as that, not as taken up, and is not tried again.
        { std::ofstream f(dir / "report.md", std::ios::binary); f << report; }
        noteEnhancementRolledBack(dir);
        const std::string after = slurp(dir / "report.md");
        CHECK(after.find("[rolled back] dev-b (value 3): show the total") != std::string::npos && after.find("[taken up]") == std::string::npos);
        CHECK(nextRound(loadEnhancement(dir), found, 3, 1).pending.empty());
        std::filesystem::remove_all(dir);
        // What a round took up and did not land is not asked of that node again in other words; a round none of whose nodes improved ends the stage.
        const std::filesystem::path dir2 = std::filesystem::temp_directory_path() / ("s0q-unlanded-" + std::to_string(sub0platform::currentProcess()));
        std::filesystem::remove_all(dir2);
        std::filesystem::create_directories(dir2);
        Enhancement tried;
        const RegisteredFinding page{"dev-a", "dev-a|p1", "index.html shows no error", "", 2, "", {"index.html"}};
        const RegisteredFinding reworded{"dev-a", "dev-a|p2", "an error in index.html is not shown", "", 2, "", {"index.html"}};
        const RegisteredFinding fresh{"dev-a", "dev-a|p3", "a.js reads no empty case", "", 2, "", {"src/a.js"}};
        const RegisteredFinding old{"dev-b", "dev-b|p4", "said of an earlier pass", "", 3, "", {}, true};
        tried = nextRound({}, {page, {"dev-b", "dev-b|p5", "show the total", "", 2}, old}, 3, 1);
        CHECK(tried.taken.size() == 2 && !tried.taken.contains("dev-b|p4"));
        CHECK(withEnhancementSection("", tried).contains("[not of the accepted work] dev-b"));
        tried.reopened = {{"dev-a", 4}, {"dev-b", 2}};
        CHECK(settledRound(tried, [](const std::string&) { return 4; }).unlanded.empty());   // not applied yet
        CHECK(saveEnhancement(dir2, tried, "enhance").has_value());
        Enhancement applied2 = Enhancement::fromJson(readArtefact(dir2, artefact::enhancement, {}));
        applied2.pending.clear();
        CHECK(writeArtefact(dir2, artefact::enhancement, {}, applied2.toJson(), "daemon").has_value());
        const Enhancement half = settledRound(loadEnhancement(dir2), [](const std::string& node) { return node == "dev-a" ? 4 : 3; });
        CHECK(!half.ended && half.unlanded.size() == 1 && half.unlanded.at("dev-a").contains("index.html"));
        const Enhancement next = nextRound(half, {page, reworded, fresh}, 3, 1);
        CHECK(next.latest == std::set<std::string>{"dev-a|p3"});
        const Enhancement none = settledRound(loadEnhancement(dir2), [](const std::string& node) { return node == "dev-a" ? 4 : 2; });
        CHECK(none.ended && nextRound(none, {fresh}, 3, 1).pending.empty());
        std::filesystem::remove_all(dir2);
    }
    {   // what only joins a round opens none, and what is on record only is never work
        using namespace sub0squad;
        const std::filesystem::path dir = std::filesystem::temp_directory_path() / ("s0q-joined-" + std::to_string(sub0platform::currentProcess()));
        std::filesystem::remove_all(dir);
        std::filesystem::create_directories(dir);
        RegisteredFinding evidence{"test-a", "test-a|1", "no test checks the exports", "", 3};
        evidence.joins = true;
        RegisteredFinding recorded{"dev-a", "dev-a|2", "nothing to raise", "", 3};
        recorded.recordOnly = "it says nothing is wrong";
        const RegisteredFinding real{"dev-a", "dev-a|3", "handle the empty case", "", 2};
        CHECK(nextRound({}, {evidence, recorded}, 2, 1).pending.empty());
        const Enhancement joined = nextRound({}, {evidence, recorded, real}, 2, 1);
        CHECK(joined.taken == (std::set<std::string>{"test-a|1", "dev-a|3"}));
        CHECK(saveEnhancement(dir, joined, "enhance").has_value());
        const Enhancement read = loadEnhancement(dir);
        CHECK(read.registered[0].joins && read.registered[1].recordOnly == recorded.recordOnly);
        CHECK(withEnhancementSection("", read).contains("[on record: it says nothing is wrong] dev-a"));
        std::filesystem::remove_all(dir);
    }
    {   // which findings and concerns of a run are work: evidence asked of a test item only joins; a concern is work when its kind is listed, it raises
        // something, and it is not the accepted pass's author talking of its own files
        using namespace sub0squad;
        const std::filesystem::path dir = std::filesystem::temp_directory_path() / ("s0q-intake-" + std::to_string(sub0platform::currentProcess()));
        std::filesystem::remove_all(dir);
        std::filesystem::create_directories(dir);
        Plan plan;
        plan.task = "t";
        plan.kit = "py/app@1";
        WorkItem tests, dev;
        tests.id = "test-a"; tests.title = "T"; tests.goal = "g"; tests.files = {"tests/a_test.py"}; tests.gate.tests = tests.files;
        tests.card.acceptance = {"the total is tested"};
        dev.id = "dev-a"; dev.title = "D"; dev.goal = "g"; dev.files = {"src/a.py"}; dev.deps = {"test-a"}; dev.gate.tests = tests.files;
        plan.items = {tests, dev};
        recorded::put(dir / "plan.json", plan.toJson());
        for (const char* node : {"test-a", "dev-a"}) recorded::put(dir / "nodes" / node / "accepted.json", "{\"attempt\":1}");
        Review review;
        review.node = "test-a";
        review.pass = 1;
        review.reviewer = "reviewer:test";
        Finding finding;
        finding.id = "f1"; finding.text = "no test checks the exports"; finding.question = Question::evidence; finding.trace = "extra"; finding.value = 2;
        finding.proposed = Disposition::registered;
        Finding unseen = finding;
        unseen.id = "f2"; unseen.text = "the runner's script was not shown";
        review.findings = {finding, unseen};
        recorded::put(dir / "nodes" / "test-a" / "pass-1" / "review.json", toJson(review));
        CHECK(recordConcerns(dir, "test-a", 1, "test-a", 1, {{"contradictory", "src/a.py: a1 says otherwise"}}));
        CHECK(recordConcerns(dir, "dev-a", 1, "dev-a", 1, {{"wrong", "src/a.py keeps a trailing space"}, {"need-tool", "Nothing I could not do without a tool."},
                                                          {"missing", "Nothing is wrong with the contract."}, {"wrong", "tests/a_test.py asserts 2 where the contract says 3"}}));
        const auto found = registeredFindings(dir);
        const auto of = [&](std::string_view text) {
            const auto at = std::ranges::find_if(found, [&](const RegisteredFinding& f) { return f.text.contains(text); });
            CHECK(at != found.end());
            return at == found.end() ? RegisteredFinding{} : *at;
        };
        CHECK(of("says otherwise").node == "dev-a" && of("says otherwise").text.contains("a1 of 'test-a' (\"the total is tested\") says otherwise"));
        CHECK(of("was not shown").recordOnly.starts_with("it says what its reviewer was not shown"));
        CHECK(of("exports").joins && of("exports").recordOnly.empty());
        CHECK_EQ(of("trailing space").recordOnly, std::string{"raised by the author of the accepted pass about its own work"});
        CHECK_EQ(of("without a tool").recordOnly, std::string{"not a kind of concern"});
        CHECK_EQ(of("Nothing is wrong").recordOnly, std::string{"it says nothing is wrong"});
        CHECK(of("asserts 2").recordOnly.empty() && of("asserts 2").node == "test-a");
        // a test the harness set aside is not asked back, as missing evidence or by name (calc-haiku-full-18)
        recorded::setAside(dir, "dev-a", 1, {.file = "tests/a_test.py", .name = "test_exports", .id = "i", .number = 19, .from = 40, .to = 44, .why = "w"});
        CHECK(recordConcerns(dir, "dev-a", 1, "dev-a", 2, {{"missing", "the check test_exports was skipped"}, {"wrong", "it cannot pass (tests/a_test.py, test 19)"}, {"wrong", "tests/a_test.py:42 reads a file built later"}}));
        const auto after = registeredFindings(dir);
        for (const auto text : {"no test checks the exports", "test_exports was skipped", "test 19)", "a_test.py:42"}) {
            const auto at = std::ranges::find_if(after, [&](const RegisteredFinding& f) { return f.text.contains(text); });
            CHECK(at != after.end() && at->recordOnly == "the harness set that test aside as a known gap");
        }
        std::filesystem::remove_all(dir);
    }
    {   // polish levels decouple from scope; craft critique parses, tracks progression, caps nodes per round, enables rebuild, and ingests visual findings from kValidationDesk
        using namespace sub0squad;
        CHECK(knownPolish("none") && knownPolish("standard") && knownPolish("high") && knownPolish("max") && !knownPolish("ultra"));
        CHECK_EQ(polishLevel("", "asked").name, std::string{"none"});
        CHECK_EQ(polishLevel("", "relevant").name, std::string{"standard"});
        CHECK_EQ(polishLevel("", "ambitious").name, std::string{"high"});
        CHECK_EQ(polishLevel("max", "asked").critiqueRounds, 5);
        CHECK(polishLevel("high", "relevant").allowRebuild && !polishLevel("standard", "ambitious").allowRebuild);
        CHECK_EQ(polishLevel("none", "ambitious").critiqueRounds, 0);

        Plan plan;
        plan.task = "t";
        plan.kit = "web/3d@1";
        WorkItem tests;
        tests.id = "test-app"; tests.title = "Tests"; tests.goal = "g"; tests.files = {"tests/app.test.mjs"}; tests.gate.tests = {"tests/app.test.mjs"};
        plan.items.push_back(std::move(tests));
        for (const auto& [id, file] : std::vector<std::pair<std::string, std::string>>{
                 {"dev-app-corridor", "src/corridor.js"}, {"dev-app-ship", "src/ship.js"}, {"dev-app-asteroids", "src/asteroids.js"}, {"dev-app-hud", "src/hud.js"}}) {
            WorkItem it;
            it.id = id; it.title = id; it.goal = "g"; it.files = {file}; it.deps = {"test-app"}; it.gate.tests = {"tests/app.test.mjs"};
            plan.items.push_back(std::move(it));
        }

        const std::string reply =
            "CRAFT_SCORE: 5\n"
            "POLISH_VERDICT: IMPROVE\n"
            "CRAFT_FINDING | 3 | M | app.corridor | drive-stage2.png | rebuild | canyon walls are flat rectangles instead of sculpted rock strata\n"
            "CRAFT_FINDING | 3 | S | dev-app-asteroids | drive.png | rebuild | asteroids are smooth icosahedrons with no surface displacement\n"
            "CRAFT_FINDING | 2 | S | dev-app-ship | drive.png | tweak | add subtle panel contrast along the wings\n"
            "CRAFT_FINDING | 2 | S | dev-app-hud | drive.png | tweak | tighten top bar padding; retain `a|b`\n"
            "STILL_WEAK | Stage 3 boss arena was not captured in any screenshot\n";
        const CraftCritique c1 = parseCraftCritique(reply, &plan);
        CHECK_EQ(c1.score, 5);
        CHECK(c1.judged && !c1.converged);
        CHECK_EQ(c1.findings.size(), std::size_t{4});
        CHECK_EQ(c1.findings[0].node, std::string{"dev-app-corridor"});   // dotted module id resolved to dev-app-corridor
        CHECK_EQ(c1.findings[0].mode, std::string{"rebuild"});
        CHECK_EQ(c1.findings[0].screenshot, std::string{"drive-stage2.png"});
        CHECK(c1.findings[3].text.contains("`a|b`"));
        CHECK_EQ(c1.stillWeak.size(), std::size_t{1});

        {   // the critic names a node; the work goes to whoever can change what the finding names (calc-haiku-full-22: the page that repeats a stylesheet was
            // sent back for a rule only the view that writes it may add)
            Plan page = plan;
            page.items[2].deps.push_back("dev-app-corridor");
            const std::string css = ".card {\n  gap: 1rem;\n}\n.tag {\n  border: 1px solid;\n}\n", span = "<p id=\"result\"><span id=\"result-tag\" class=\"tag\"></span></p>";
            const AcceptedWork accepted{{"dev-app-corridor", {{"src/corridor.js", "export const CSS = `" + css + "`;\nexport const BODY = `" + span + "`;\n"}}},
                                        {"dev-app-ship", {{"src/ship.js", "<style>\n" + css + ".own {\n}\n.card {\n  gap: 2rem;\n}\n</style>\n" + span + "\n"}}},
                                        {"dev-app-hud", {{"src/hud.js", "const bar = 'hud-bar';\n"}}},
                                        {"test-app", {{"tests/app.test.mjs", "'#result-tag' '#only-tested'"}}}};
            const auto owner = [&](std::string_view text) { return fixOwner(page, accepted, "dev-app-ship", text); };
            CHECK_EQ(owner("Hide #result-tag and its border while the result is empty."), std::string{"dev-app-corridor"});
            CHECK_EQ(owner("Give `.tag` a softer border, #fff on black."), std::string{"dev-app-corridor"});
            CHECK_EQ(owner("Widen the gap of .card"), std::string{"dev-app-ship"});               // a rule of its own as well
            CHECK_EQ(owner("Tighten .own and #result-tag"), std::string{"dev-app-ship"});         // two owners: the critic's word stands
            CHECK_EQ(owner("Raise `hud-bar` above the wings"), std::string{"dev-app-hud"});       // only another holds it
            CHECK_EQ(owner("#only-tested is faint; the tag looks stray"), std::string{"dev-app-ship"});
            const CraftCritique routed = parseCraftCritique("CRAFT_FINDING | 3 | M | dev-app-ship | drive.png | tweak | Hide #result-tag while empty\n", &page, accepted);
            CHECK_EQ(routed.findings.at(0).node, std::string{"dev-app-corridor"});
        }

        Enhancement e;
        applyCritique(e, c1);
        CHECK(!e.ended && e.craftScores == std::vector<int>{5});
        // Worst-first node cap of 2 picks the two value-3 nodes and emits rebuild guidance.
        const Enhancement r1 = nextRound(e, c1.findings, 3, 2, 4000, 2, true);
        CHECK_EQ(r1.round, 1);
        CHECK_EQ(r1.pending.size(), std::size_t{2});
        CHECK(r1.pending.contains("dev-app-corridor") && r1.pending.contains("dev-app-asteroids"));
        CHECK(r1.pending.at("dev-app-corridor").contains("REBUILD PERMITTED"));
        // Desk + JSON round-trip preserves craft progression, stillWeak, mode, and screenshot without JSON finding lists.
        const std::filesystem::path rtDir = std::filesystem::temp_directory_path() / ("s0q-craft-rt-" + std::to_string(sub0platform::currentProcess()));
        std::filesystem::remove_all(rtDir);
        std::filesystem::create_directories(rtDir);
        CHECK(saveEnhancement(rtDir, r1, "enhance").has_value());
        Enhancement rt = loadEnhancement(rtDir);
        std::filesystem::remove_all(rtDir);
        CHECK(rt.craftScores == std::vector<int>{5});
        CHECK_EQ(rt.stillWeak.size(), std::size_t{1});
        CHECK_EQ(rt.registered.front().mode, std::string{"rebuild"});
        CHECK_EQ(rt.registered.front().screenshot, std::string{"drive-stage2.png"});
        // Diminishing returns (score 5 -> 5) stops further rounds and renders both report sections.
        rt.pending.clear();
        applyCritique(rt, parseCraftCritique("CRAFT_SCORE: 5\nPOLISH_VERDICT: IMPROVE\nSTILL_WEAK | lighting remains flat\n", &plan));
        CHECK(rt.ended && rt.craftScores == (std::vector<int>{5, 5}));
        CHECK(nextRound(rt, c1.findings, 3, 2, 4000, 2, true).pending.empty());
        const std::string rep = withEnhancementSection("# report\n", rt);
        CHECK(rep.contains("### Craft progression") && rep.contains("5/10 -> 5/10"));
        CHECK(rep.contains("### What remains weak or unchecked") && rep.contains("lighting remains flat"));

        {   // What was targeted and changed since is said again only with words of the product as it is now that show it (calc-haiku-full-25: five of six points of
            // the second critique were the first's, three of them put right by then).
            Enhancement worked;
            const auto was = [&](const char* node, const char* shot, const char* text) {
                worked.registered.push_back({.node = node, .key = std::string{node} + "|" + text, .text = std::string{"craft critique ("} + shot + "): " + text, .anchor = shot, .screenshot = shot});
                worked.taken.insert(worked.registered.back().key);
            };
            was("dev-app-hud", "drive-narrow.png", "The result text is inset about 12 px from the labels and inputs, so it does not align with the form column. Remove the inset.");
            was("dev-app-hud", "drive-zero.png", "The warning rule hangs about 12 px left of the text edge shared by the echo and the result. Align the rule.");
            was("dev-app-ship", "drive.png", "The wings are flat triangles without panel lines or engine glow anywhere on them.");
            worked.unlanded["dev-app-ship"] = {};   // put back: it stands as it was, and may be said again
            const auto targeted = targetedFindings(worked);
            CHECK_EQ(targeted.size(), std::size_t{2});
            CraftCritique again = parseCraftCritique(
                "CRAFT_SCORE: 6\nPOLISH_VERDICT: improve\n"
                "CRAFT_FINDING | 2 | S | dev-app-hud | drive-narrow.png | tweak | The result text is inset 12 px from the labels and inputs and does not align with the form column. Drop the inset.\n"
                "CRAFT_FINDING | 2 | S | dev-app-hud | drive-zero.png | tweak | The warning rule hangs about 12 px left of the text edge the echo and the result share. Align it.\n"
                "CRAFT_FINDING | 2 | S | dev-app-hud | drive-zero.png | tweak | The operator glyphs are small and light against flat grey buttons with no hover depth.\n"
                "CRAFT_FINDING | 2 | S | dev-app-ship | drive.png | tweak | The wings are flat triangles without panel lines or engine glow.\n"
                "STILL_THERE | T1 | .result { padding-left: 12px }\nSTILL_THERE | T2 | `.warning { margin-left: -0.75rem; }`\n", &plan);
            CHECK_EQ(again.stillThere.size(), std::size_t{2});
            checkRepeats(again, targeted, ".result {\n  padding: 0;\n}\n.warning {\n  margin-left: -0.75rem;\n}\n");
            CHECK(again.findings.size() == 4 && again.findings[0].recordOnly.starts_with("targeted before"));
            for (const std::size_t i : {1u, 2u, 3u}) CHECK(again.findings.at(i).recordOnly.empty());
            const Enhancement after = nextRound(worked, again.findings, 3, 1);
            CHECK(!after.taken.contains(again.findings[0].key) && after.taken.contains(again.findings[1].key));
            CHECK(withEnhancementSection("", after).contains("[on record: targeted before"));
        }

        // Validator persisted minor visual findings on `kValidationDesk` are ingested by registeredFindings().
        const std::filesystem::path dir = std::filesystem::temp_directory_path() / ("s0q-visfind-" + std::to_string(sub0platform::currentProcess()));
        std::filesystem::create_directories(dir);
        recorded::put(dir / "plan.json", plan.toJson());
        const std::vector<ShotRef> visShots{{"drive.png", "shot-drive-1"}};
        const std::vector<VisualShotRecord> visRecords{{{"shot-drive-1"}, "VISUAL_FINDING | minor | drive.png | display a|b in src/corridor.js"}};
        CHECK(recordVisualJudgement(dir, visShots, visRecords).has_value());
        CHECK(!std::filesystem::exists(dir / "visual-findings.txt"));
        const auto visFound = registeredFindings(dir);
        CHECK_EQ(visFound.size(), std::size_t{1});
        if (!visFound.empty()) {
            CHECK_EQ(visFound.front().node, std::string{"dev-app-corridor"});
            CHECK_EQ(visFound.front().from, std::string{"visual-reviewer"});
            CHECK_EQ(visFound.front().value, 2);
            CHECK(visFound.front().text.contains("a|b in src/corridor.js"));
        }
        std::filesystem::remove_all(dir);
    }
    {   // a finding that needs another node's files is registered for that node, whatever its reviewer proposed, and never re-opens the node it was found on
        using namespace sub0squad;
        const std::filesystem::path dir = std::filesystem::temp_directory_path() / ("s0q-owner-" + std::to_string(sub0platform::currentProcess()));
        std::filesystem::create_directories(dir / "nodes" / "dev-parse" / "pass-1");
        std::filesystem::create_directories(dir / "nodes" / "test-parse");
        Plan plan;
        plan.task = "t";
        plan.kit = "web/app@1";
        WorkItem tests, code;
        tests.id = "test-parse"; tests.title = "T"; tests.goal = "g"; tests.files = {"tests/parse.test.mjs"}; tests.gate.tests = {"tests/parse.test.mjs"};
        code.id = "dev-parse"; code.title = "D"; code.goal = "g"; code.files = {"src/parse.js"}; code.deps = {"test-parse"}; code.gate.tests = {"tests/parse.test.mjs"};
        plan.items = {tests, code};
        Review review;
        review.node = "dev-parse";
        review.verdict = "revise";
        Finding f;
        f.id = "f1"; f.question = Question::evidence; f.trace = "a2"; f.text = "add a test that the module reads no page"; f.anchor = "src/parse.js:1"; f.value = 2;
        f.fingerprint = fingerprintOf(f.text, f.anchor);
        review.findings = {f};
        recorded::put(dir / "plan.json", plan.toJson());
        recorded::put(dir / "nodes" / "dev-parse" / "pass-1" / "review.json", toJson(review));
        for (const char* node : {"dev-parse", "test-parse"}) recorded::put(dir / "nodes" / node / "accepted.json", "{}");
        const auto found = registeredFindings(dir);
        CHECK(found.size() == 1 && found.front().node == "test-parse" && found.front().from == "dev-parse");
        CHECK(nextRound({}, found, 1, 1).pending.empty());   // missing test evidence opens no round of its own
        std::vector<RegisteredFinding> opened = found;
        opened.push_back({"dev-other", "dev-other|1", "show the total", "", 1});
        const Enhancement round = nextRound({}, opened, 1, 1);
        CHECK(round.pending.contains("test-parse") && !round.pending.contains("dev-parse"));
        CHECK(withEnhancementSection("", round).contains("test-parse (value 2, raised on dev-parse)"));
        {
            CHECK(saveEnhancement(dir, round, "enhance").has_value());
            const Enhancement back = loadEnhancement(dir);
            CHECK_EQ(back.registered.front().from, std::string("dev-parse"));
        }
        // a concern raised on an accepted node reaches the node whose file it names (and the report), raised twice or not; one naming none stays with its node
        CHECK(recordConcerns(dir, "dev-parse", 2, "dev-parse", 1, {{"missing", "the guard belongs in tests/parse.test.mjs, which I may not edit"}}));
        CHECK(recordConcerns(dir, "dev-parse", 2, "dev-parse", 2, {{"missing", "the guard belongs in tests/parse.test.mjs, which I may not edit"}, {"better-idea", "trim once, at the edge"}}));
        const auto withConcerns = registeredFindings(dir);
        CHECK_EQ(withConcerns.size(), std::size_t{3});
        const auto concernFor = [&](const std::string& node) {
            return std::ranges::find_if(withConcerns, [&](const RegisteredFinding& r) { return r.node == node && r.text.starts_with("a worker's concern"); });
        };
        CHECK(concernFor("test-parse") != withConcerns.end() && concernFor("test-parse")->from == "dev-parse" && concernFor("test-parse")->text.contains("(missing)"));
        CHECK(concernFor("dev-parse") != withConcerns.end() && concernFor("dev-parse")->text.contains("trim once"));
        // both concerns are of pass 2, the finding of pass 1: only what was said of the accepted pass is taken up
        recorded::put(dir / "nodes" / "dev-parse" / "accepted.json", "{\"attempt\":2}");
        const auto ofAccepted = registeredFindings(dir);
        CHECK_EQ(ofAccepted.size(), std::size_t{3});
        for (const RegisteredFinding& r : ofAccepted) CHECK(r.elsewhere == !r.text.starts_with("a worker's concern"));
        CHECK(withEnhancementSection("", nextRound({}, withConcerns, 0, 1)).contains("[open] test-parse (value 2, raised on dev-parse): a worker's concern (missing)"));
        // the validation repaired the file since: the concern is not of the work as it stands, until the node's own author changes the file again
        const auto guard = [&] {
            const auto all = registeredFindings(dir);
            return std::ranges::any_of(all, [](const RegisteredFinding& r) { return r.node == "test-parse" && r.text.contains("the guard belongs") && r.elsewhere; });
        };
        CHECK(amendAccepted(dir, "test-parse", "tests/parse.test.mjs", "one\n", "test-parse").has_value() && !guard());
        CHECK(amendAccepted(dir, "test-parse", "tests/parse.test.mjs", "two\n", "validator").has_value() && guard());
        CHECK(amendAccepted(dir, "test-parse", "tests/parse.test.mjs", "three\n", "test-parse").has_value() && !guard());
        std::filesystem::remove_all(dir);
    }
    {   // after the build, a finding a reviewer registered re-opens its node once; integration runs again and the workflow succeeds
        Squad sq(exe, "projenhance");
        sub0squad::LoopProcess p = sub0squad::builtinProcess("standard");
        p.name = "mock-enhanced";
        sub0squad::RootStep enhance = p.root.back();
        enhance.name = "enhance";
        enhance.stage = sub0squad::LoopStage::integrate;
        enhance.when = "stage.integrate.done";
        enhance.done = "job(enhancer).succeeded";
        enhance.job = {"enhancer", "enhancement", "enhance", {"--workflow-dir", "${sandbox}", "--rounds", "2"}, "stub", 60, 0, "enhance"};
        p.root.push_back(enhance);
        std::filesystem::create_directories(sq.home() / "state" / "processes");
        { std::ofstream f(sq.home() / "state" / "processes" / "mock-enhanced.json", std::ios::binary); f << p.toJson(); }
        sq.startDaemon(4);
        const Result sent = sq.cli({"project", "submit", "--task", "calculator-py", "--process", "mock-enhanced", "--stop-after", "build"}, true);
        CHECK_EQ(sent.exitCode, 0);
        const std::string wf = sent.out.substr(0, 8);
        CHECK(waitWorkflow(sq, wf, "paused", 120000));
        CHECK_EQ(sq.cli({"project", "wait", wf, "--timeout", "30"}, true).exitCode, 4);   // paused: neither done nor failed
        const auto dir = sq.home() / "state" / "workflows" / wf;
        sub0squad::Review review;
        review.node = "dev-engine";
        review.reviewer = "reviewer:test";
        review.scripted = true;
        sub0squad::Finding finding;
        finding.id = "f1";
        finding.text = "say what an empty expression returns";
        finding.trace = "extra";
        finding.value = 2;
        finding.proposed = sub0squad::Disposition::registered;
        review.findings.push_back(finding);
        recorded::put(dir / "nodes" / "dev-engine" / "pass-1" / "review.json", sub0squad::toJson(review));
        CHECK_EQ(sq.cli({"project", "resume", wf}, true).exitCode, 0);
        CHECK(waitWorkflow(sq, wf, "succeeded", 240000));
        const sub0squad::Enhancement record = sub0squad::loadEnhancement(dir);
        CHECK_EQ(record.round, 1);
        CHECK(record.pending.empty() && record.taken.size() == 1);
        const std::string enhJson = slurp(dir / "enhancement.json");
        CHECK(!enhJson.contains("\"registered\"") && !enhJson.contains("\"taken\"") && !enhJson.contains("\"latest\"") && !enhJson.contains("\"rolledBack\"") && !enhJson.contains("\"unlanded\""));
        CHECK(std::filesystem::exists(dir / "nodes" / "dev-engine" / "pass-2"));   // the node was built again
        CHECK(std::filesystem::exists(dir / "nodes" / "dev-engine" / "pass-1") && !std::filesystem::exists(dir / "nodes" / "dev-engine" / "prior-retry-1"));   // beside the accepted pass, not in its place
        CHECK(slurp(dir / "report.md").find("[taken up] dev-engine") != std::string::npos);
    }

    {   // a finding that rewrites a test item: the code built against it is judged by the new tests as it stands, and no author is asked for it
        Squad sq(exe, "projretest");
        sub0squad::LoopProcess p = sub0squad::builtinProcess("standard");
        p.name = "mock-enhanced";
        sub0squad::RootStep enhance = p.root.back();
        enhance.name = "enhance";
        enhance.stage = sub0squad::LoopStage::integrate;
        enhance.when = "stage.integrate.done";
        enhance.done = "job(enhancer).succeeded";
        enhance.job = {"enhancer", "enhancement", "enhance", {"--workflow-dir", "${sandbox}", "--rounds", "1"}, "stub", 60, 0, "enhance"};
        p.root.push_back(enhance);
        std::filesystem::create_directories(sq.home() / "state" / "processes");
        { std::ofstream f(sq.home() / "state" / "processes" / "mock-enhanced.json", std::ios::binary); f << p.toJson(); }
        sq.startDaemon(4);
        const Result sent = sq.cli({"project", "submit", "--task", "calculator-py", "--process", "mock-enhanced", "--stop-after", "build"}, true);
        CHECK_EQ(sent.exitCode, 0);
        const std::string wf = sent.out.substr(0, 8);
        CHECK(waitWorkflow(sq, wf, "paused", 120000));
        const auto dir = sq.home() / "state" / "workflows" / wf;
        sub0squad::Review review;
        review.node = "test-engine";
        review.reviewer = "reviewer:test";
        review.scripted = true;
        sub0squad::Finding finding;
        finding.id = "f1";
        finding.text = "cover the empty expression";
        finding.trace = "extra";
        finding.value = 2;
        finding.proposed = sub0squad::Disposition::registered;
        review.findings.push_back(finding);
        recorded::put(dir / "nodes" / "test-engine" / "pass-1" / "review.json", sub0squad::toJson(review));
        CHECK_EQ(sq.cli({"project", "resume", wf}, true).exitCode, 0);
        CHECK(waitWorkflow(sq, wf, "succeeded", 240000));
        CHECK(std::filesystem::exists(dir / "nodes" / "test-engine" / "pass-2"));
        CHECK(!std::filesystem::exists(dir / "nodes" / "dev-engine" / "pass-2"));
        CHECK(std::filesystem::exists(dir / "nodes" / "dev-engine" / "pass-1" / "accepted"));   // the re-gate judged what was accepted
        CHECK(wfStatus(sq, wf).find("\"action\":\"retest\"") != std::string::npos);
    }

    { // The headline scenario, started by TASK NAME with no plan supplied: a blueprint of a registered harness loads itself. Parallel fan-out, a retry
      // that succeeds, an escalation, integration, a working calculator.
        Squad sq(exe, "proj");
        sq.startDaemon(4);
        const std::string id = sq.cli({"project", "submit", "--task", "calculator-py", "--inject", "dev-engine", "--inject", "test-engine:1"}).out;
        const std::string wf = id.substr(0, id.find('\n'));
        CHECK(wf == "w-000001");
        int maxRunning = 0;
        CHECK(waitWorkflow(sq, wf, "succeeded", 120000, &maxRunning));
        CHECK(maxRunning >= 2);  // independent items really ran in parallel
        const std::string s = wfStatus(sq, wf);
        for (const char* item : {"test-engine", "dev-engine", "test-app", "dev-app"}) {
            const std::string pat = std::string{"\"id\":\""} + item + "\",\"title\"";
            CHECK(s.find(pat) != std::string::npos);
        }
        CHECK(s.find("\"status\":\"failed\"") == std::string::npos && s.find("\"status\":\"pending\"") == std::string::npos);
        CHECK(s.find("\"action\":\"retry\"") != std::string::npos);      // test-engine: failed once, retried locally, passed
        CHECK(s.find("\"action\":\"escalate\"") != std::string::npos);   // dev-engine: local never passes, escalated once
        CHECK(s.find("\"frontier-stub\":{\"attempts\":2") != std::string::npos);  // one agent and one gate on the stub tier
        const double share = std::atof(field(s, "frontierTokenShare").c_str());
        CHECK(share > 0.0 && share < 0.5);                                // escalation is the exception, not the rule
        CHECK(s.find("\"stub\":true") != std::string::npos);
        // Row 31: the item the stub tier wrote is labelled NOT model-built in the status, the table and the report; the mock agent's items say mock.
        CHECK(s.find("\"id\":\"dev-engine\"") != std::string::npos && s.find("\"builtBy\":\"stub\"") != std::string::npos && s.find("\"builtBy\":\"mock\"") != std::string::npos);
        CHECK(sq.cli({"project", "status", wf}).out.find("[NOT model-built: frontier stub]") != std::string::npos);
        const std::string reportText = slurp(sq.home() / "state" / "workflows" / wf / "report.md");
        CHECK(reportText.find("## How each item was built") != std::string::npos && reportText.find("| dev-engine | stub |") != std::string::npos && reportText.find("| dev-app | mock |") != std::string::npos);
        CHECK(s.find("\"concerns\":0") != std::string::npos);   // GW26 (4): every item says how many concerns its workers raised, even none
        CHECK(s.find("\"checkedBy\":{\"gate\":") != std::string::npos);   // GW26 (8): an accepted item says what checked it
        CHECK(reportText.find("checked by its gate") != std::string::npos && reportText.find(" test(s), ") != std::string::npos);   // GW26 (1): the report says what each acceptance checked
        CHECK(reportText.find("0 of 4 items were built by a model") != std::string::npos);
        // The calculator the squad built works.
        const auto project = sq.home() / "state" / "workflows" / wf / "product";
        CHECK(std::filesystem::exists(project / "calc" / "engine.py") && std::filesystem::exists(sq.home() / "state" / "workflows" / wf / "report.md"));
        const Result r = sq.cli({"submit", "--cwd", project.string(), "--wall", "20", "--", "python3", "-m", "calc", "2^3^2"});
        CHECK(r.exitCode == 0);
        // Stopping the daemon leaves the workflow readable offline.
        sq.stopDaemon();
        const std::string off = sq.cli({"project", "status", wf, "--json"}).out;
        CHECK(field(off, "state") == "succeeded" && off.find("\"source\":\"journal\"") != std::string::npos);
    }

    { // Frontier off: the policy must fail the item after the ladder; no frontier job is ever created.
        Squad sq(exe, "projoff");
        sq.startDaemon(4, {"--frontier", "off"});
        const std::string wf = sq.cli({"project", "submit", "--task", "calculator-py", "--inject", "dev-engine"}).out.substr(0, 8);
        CHECK(waitWorkflow(sq, wf, "failed", 120000));
        const std::string s = wfStatus(sq, wf);
        CHECK(s.find("frontier mode is off") != std::string::npos);
        CHECK(s.find("frontier-stub") == std::string::npos);
        CHECK(s.find("\"id\":\"dev-engine\"") != std::string::npos && s.find("\"status\":\"failed\"") != std::string::npos);
        const auto invalid = sq.cli({"project", "retry", wf, "dev-engine", "--no-downstream", "--guide", "test-engine", "wrong scope"});
        CHECK(invalid.exitCode != 0);
        CHECK(field(wfStatus(sq, wf), "state") == "failed");
        const auto retry = sq.cli({"project", "retry", wf, "dev-engine", "--no-downstream", "--guide", "dev-engine", "Inspect the failing assertion before editing."});
        CHECK_EQ(retry.exitCode, 0);
        const auto node = sq.home() / "state" / "workflows" / wf / "nodes" / "dev-engine";
        CHECK(waitWorkflow(sq, wf, "failed", 120000));
        const std::string asked = sub0squad::askedOf(node.parent_path().parent_path(), "dev-engine").text;
        CHECK(asked.contains("Inspect the failing assertion before editing.") && !asked.contains("the node is retried"));
    }

    { // Round 5: a run that fails while an enhancement is unvalidated delivers the version that had passed; the unjudged one is kept beside it.
        Squad sq(exe, "projunvalidated");
        sq.startDaemon(4, {"--frontier", "off"});
        const auto box = sq.home() / "box";
        const std::string wf = sq.cli({"project", "submit", "--task", "calculator-py", "--inject", "dev-engine", "--sandbox", box.string(), "--stop-after", "plan"}).out.substr(0, 8);
        CHECK(waitWorkflow(sq, wf, "paused", 120000));
        for (const auto& [dir, text] : {std::pair{"product", "improved"}, std::pair{"validated-product", "passed"}}) {
            std::filesystem::create_directories(box / dir);
            std::ofstream(box / dir / "calc.txt") << text;
        }
        std::ofstream(box / "enhancement-unproved") << "\n";
        CHECK_EQ(sq.cli({"project", "resume", wf}).exitCode, 0);
        CHECK(waitWorkflow(sq, wf, "failed", 120000));
        CHECK_EQ(slurp(box / "product" / "calc.txt"), std::string{"passed"});
        CHECK_EQ(slurp(box / "unvalidated-product" / "calc.txt"), std::string{"improved"});
        // A run in a directory of its own is found by its id, as `status` finds it; an id no run has says where it looked.
        for (const std::string command : {"items", "bundle", "accepted", "check-record"}) {
            const Result byId = sq.cli({"project", command, wf}, true), byPath = sq.cli({"project", command, box.string()}, true);
            CHECK(byId.out.find("not found") == std::string::npos && !byId.out.empty());
            CHECK_EQ(byId.exitCode, byPath.exitCode);
            CHECK_EQ(byId.out, byPath.out);
            const Result unknown = sq.cli({"project", command, "w-000099"}, true);
            CHECK(unknown.exitCode != 0 && unknown.out.find("'w-000099' not found") != std::string::npos && unknown.out.find((sq.home() / "state" / "journal").string()) != std::string::npos);
        }
    }

    { // What the daemon cannot write, it says: a run is never started, or a plan taken, without the file it reads.
        Squad sq(exe, "projwrites");
        sq.startDaemon(2);
        const auto sandbox = sq.home() / "sandbox";
        std::filesystem::create_directories(sandbox / "mends.json");
        { std::ofstream f(sq.home() / "mends.json"); f << R"({"schema":"mends-1","mends":[]})"; }
        const Result refused = sq.cli({"project", "submit", "--task", "calculator-py", "--sandbox", sandbox.string(), "--mends", (sq.home() / "mends.json").string()}, true);
        CHECK(refused.exitCode != 0 && refused.out.find("cannot write") != std::string::npos);
        const std::string wf = sq.cli({"project", "submit", "--task", "world-domination", "--sandbox", (sq.home() / "plan-box").string()}).out.substr(0, 8);
        std::filesystem::create_directories(sq.home() / "plan-box" / "plan.json");
        const Result plan = sq.cli({"project", "plan", wf, "--file", std::string{SUB0SQUAD_SOURCE_DIR} + "/registry/fixtures/calculator-py/plan.json"}, true);
        CHECK(plan.exitCode != 0 && plan.out.find("cannot write") != std::string::npos);
        CHECK_EQ(field(wfStatus(sq, wf), "state"), "awaiting-plan");
        CHECK(!sub0squad::RunArtefacts::load(sq.home() / "plan-box").latest(sub0squad::artefact::plan, {}).has_value());   // a plan that was not taken is not recorded
    }

    { // Retrying a node answers its own open blocker: it would otherwise go on holding the node.
        Squad sq(exe, "projblocker");
        sq.startDaemon(4);
        const std::string wf = sq.cli({"project", "submit", "--task", "calculator-py", "--inject", "test-engine:1"}).out.substr(0, 8);
        for (int i = 0; i < 500 && wfStatus(sq, wf).find("\"id\":\"dev-engine\"") == std::string::npos; ++i) sleepMs(10);
        const std::string raised = sq.cli({"request", "raise", wf, "--kind", "blocker", "--scope", "dev-engine", "--blocking", "--title", "held"}, true).out;
        CHECK(raised.find("\"ok\":true") != std::string::npos);
        CHECK_EQ(sq.cli({"project", "pause", wf}, true).exitCode, 0);
        for (int i = 0; i < 500 && field(wfStatus(sq, wf), "jobsActive") != "0"; ++i) sleepMs(10);
        const Result retried = sq.cli({"project", "retry", wf, "dev-engine", "--no-downstream"}, true);
        CHECK_EQ(retried.exitCode, 0);
        const std::string listed = sq.cli({"request", "list", wf}).out;
        CHECK(listed.find("answered") != std::string::npos && listed.find("open") == std::string::npos);
        CHECK(waitWorkflow(sq, wf, "succeeded", 120000));
    }

    { // An unknown task name: no blueprint, so the workflow awaits a plan (the deferred architect) and can be cancelled while waiting.
        Squad sq(exe, "projbad");
        sq.startDaemon(2);
        const std::string wf = sq.cli({"project", "submit", "--task", "world-domination"}).out.substr(0, 8);
        CHECK(field(wfStatus(sq, wf), "state") == "awaiting-plan");
        CHECK(sq.cli({"project", "cancel", wf}).exitCode == 0);
        CHECK(field(wfStatus(sq, wf), "state") == "cancelled");
        // GW8: an engine whose prompts leave the machine is refused at submit, naming it and the flag; nothing is started.
        const Result hostedRefused = sq.cli({"do", "write a counter page", "--agent", "llm", "--engine", "h=http://127.0.0.1:9/v1,model=m,offmachine=1"}, true);
        CHECK_EQ(hostedRefused.exitCode, 2);
        CHECK(hostedRefused.out.find("--allow-off-machine") != std::string::npos && hostedRefused.out.find("leave this machine") != std::string::npos);
        {   // GW8: `--engine NAME` is a named profile: a file <state>/engines/NAME.profile holds the usual --engine text; an unknown name is refused and the known ones listed
            const auto enginesDir = sq.home() / "state" / "engines";
            std::filesystem::create_directories(enginesDir);
            { std::ofstream f(enginesDir / "cloud.profile"); f << "cloud=http://127.0.0.1:9/v1,model=m,offmachine=1" << std::endl; }
            const Result named = sq.cli({"do", "write a counter page", "--agent", "llm", "--engine", "cloud"}, true);
            CHECK_EQ(named.exitCode, 2);   // the profile resolved to an off-machine engine: refused for that reason, not as an unknown name
            CHECK(named.out.find("--allow-off-machine") != std::string::npos && named.out.find("cloud") != std::string::npos);
            const Result unknownProfile = sq.cli({"do", "write a counter page", "--agent", "llm", "--engine", "haiku"}, true);
            CHECK_EQ(unknownProfile.exitCode, 2);
            CHECK(unknownProfile.out.find("unknown engine profile 'haiku'") != std::string::npos && unknownProfile.out.find("there are: cloud") != std::string::npos);
        }
        // GW7a: waiting on a workflow the daemon does not know fails at once and names the ones it does (it used to wait the whole timeout).
        const auto began = std::chrono::steady_clock::now();
        const Result unknown = sq.cli({"project", "wait", "w-999999", "--timeout", "60"}, true);
        CHECK(unknown.exitCode == 2);
        CHECK(unknown.out.find("w-999999") != std::string::npos && unknown.out.find("unknown workflow") != std::string::npos && unknown.out.find(wf) != std::string::npos);
        CHECK(std::chrono::steady_clock::now() - began < std::chrono::seconds(20));
        // GW7b: the default `project status` is compact (a header, counts and spend); `--detail` adds the plan, items, decisions and ledger.
        const std::string compact = sq.cli({"project", "status", wf}).out;
        const std::string detailed = sq.cli({"project", "status", wf, "--detail"}).out;
        CHECK(compact.find(wf) != std::string::npos && compact.find("--detail") != std::string::npos);
        CHECK(std::count(compact.begin(), compact.end(), '\n') <= 6);
        CHECK(detailed.find("--detail for the items") == std::string::npos);
    }

    {   // Element E1's ledger: a hosted engine's planner job was recorded as a local stand-in that cost nothing. The engine's profile decides, not the job's tier.
        const std::string plan = slurp(std::filesystem::path{SUB0SQUAD_SOURCE_DIR} / "tests" / "data" / "plans" / "planner-wordcount.json");
        CHECK(!plan.empty());
        for (const bool hosted : {true, false}) {
            Squad sq(exe, hosted ? "projhosted" : "projlocal");
            fake::Engine engine({{plan}});
            // A hosted engine runs only in the owner's approved mode, for the named workflow, engine and data class.
            sq.startDaemon(2, hosted ? std::vector<std::string>{"--frontier", "owner_approved_run", "--approve-workflow", "w-000001", "--approve-engine",
                                                                "fake=http://127.0.0.1:" + std::to_string(engine.port()) + "/v1", "--approve-data", "public", "--approve-calls", "4"}
                                     : std::vector<std::string>{});
            std::vector<std::string> args{"do", "write a word counting library in C++", "--agent", "llm", "--process", "planned", "--engine",
                                          engine.profile(65536) + (hosted ? ",offmachine=1" : "")};
            if (hosted) args.insert(args.end(), {"--allow-off-machine", "--data-class", "public"});
            const Result started = sq.cli(args, true);
            CHECK_EQ(started.exitCode, 0);
            if (started.exitCode != 0) std::fprintf(stderr, "%s\n", started.out.c_str());
            std::string ledger;
            for (int i = 0; i < 600 && ledger.find("\"role\":\"planner\"") == std::string::npos; ++i) {
                sleepMs(50);
                std::error_code ec;
                for (std::filesystem::recursive_directory_iterator it(sq.home() / "state", ec), end; !ec && it != end; it.increment(ec))
                    if (it->is_regular_file(ec) && it->path().string().find("ledger") != std::string::npos) ledger += slurp(it->path());
            }
            const std::string status = wfStatus(sq, "w-000001");
            (void)sq.cli({"project", "cancel", "w-000001"});   // the workers have nothing to answer with; only the planner's record is under test
            CHECK(ledger.find("\"role\":\"planner\"") != std::string::npos);
            CHECK(ledger.find(hosted ? "\"tier\":\"hosted\"" : "\"tier\":\"local\"") != std::string::npos);
            CHECK(ledger.find(hosted ? "\"stub\":false" : "\"stub\":true") != std::string::npos);
            CHECK(ledger.find(hosted ? "\"offMachine\":true" : "\"offMachine\":false") != std::string::npos);
            CHECK((status.find("\"hosted\":{") != std::string::npos) == hosted);
        }
    }

    { // Round 5: the spend cap met by a hosted planning call pauses the run, saying how to go on; resumed, the planner runs and its plan is taken.
        const std::string plan = slurp(std::filesystem::path{SUB0SQUAD_SOURCE_DIR} / "tests" / "data" / "plans" / "planner-wordcount.json");
        Squad sq(exe, "projcap");
        fake::Engine engine({{.content = "spend cap, call limit or bucket used up", .status = 402}, {plan}});
        sq.startDaemon(2, {"--frontier", "owner_approved_run", "--approve-workflow", "w-000001", "--approve-engine", "fake=http://127.0.0.1:" + std::to_string(engine.port()) + "/v1",
                           "--approve-data", "public", "--approve-calls", "8"});
        const Result started = sq.cli({"do", "write a word counting library in C++", "--agent", "llm", "--process", "planned", "--engine", engine.profile(65536) + ",offmachine=1",
                                       "--allow-off-machine", "--data-class", "public", "--stop-after", "plan"}, true);
        CHECK_EQ(started.exitCode, 0);
        CHECK(waitWorkflow(sq, "w-000001", "paused", 60000));
        CHECK(wfStatus(sq, "w-000001").find("quota_exhausted") != std::string::npos);
        CHECK_EQ(engine.requestCount(), std::size_t{1});   // not asked again at once
        CHECK_EQ(sq.cli({"project", "resume", "w-000001"}).exitCode, 0);
        std::string status;
        for (int i = 0; i < 600 && status.find("\"items\":[{") == std::string::npos; ++i) { sleepMs(50); status = wfStatus(sq, "w-000001"); }
        CHECK(status.find("\"items\":[{") != std::string::npos);
        (void)sq.cli({"project", "cancel", "w-000001"});
    }

    { // Cancel mid-flight: every job is cancelled, the workflow is cancelled, nothing is left running.
        Squad sq(exe, "projcancel");
        sq.startDaemon(4);
        const std::string wf = sq.cli({"project", "submit", "--task", "calculator-py"}).out.substr(0, 8);
        for (int i = 0; i < 100 && wfStatus(sq, wf).find("\"jobsActive\":0") != std::string::npos; ++i) sleepMs(50);
        sleepMs(700);
        CHECK(sq.cli({"project", "cancel", wf}).exitCode == 0);
        CHECK(waitWorkflow(sq, wf, "cancelled"));
        CHECK(field(wfStatus(sq, wf), "jobsActive") == "0");
        CHECK(sq.cli({"project", "cancel", wf}).exitCode == 1);  // already finished
    }

    { // A daemon crash mid-workflow: jobs keep running, the next daemon adopts them and the level-triggered engine finishes the project.
        Squad sq(exe, "projcrash");
        sq.startDaemon(4);
        const std::string wf = sq.cli({"project", "submit", "--task", "calculator-py", "--inject", "test-engine:1"}).out.substr(0, 8);
        bool started = false;
        for (int attempt = 0; attempt < 100; ++attempt) {
            const auto status = wfStatus(sq, wf);
            const auto active = field(status, "jobsActive");
            if (field(status, "state") == "running" && !active.empty() && active != "0") {
                started = true;
                break;
            }
            sleepMs(20);
        }
        CHECK(started);
        sq.killDaemon();
        {   // With the daemon gone a running workflow cannot move: `project wait` says so (exit 3), where it used to poll the journal until its timeout.
            const auto began = std::chrono::steady_clock::now();
            const Result down = sq.cli({"project", "wait", wf, "--timeout", "60"}, true);
            if (down.exitCode != 3) std::fprintf(stderr, "wait after daemon crash returned %d: %s\n", down.exitCode, down.out.c_str());
            CHECK_EQ(down.exitCode, 3);
            CHECK(down.out.find("daemon is not running") != std::string::npos && down.out.find(wf) != std::string::npos);
            CHECK(std::chrono::steady_clock::now() - began < std::chrono::seconds(20));
        }
        sq.startDaemon(4);
        CHECK(waitWorkflow(sq, wf, "succeeded"));
        const std::string s = wfStatus(sq, wf);
        CHECK(s.find("\"status\":\"accepted\"") != std::string::npos && s.find("\"status\":\"failed\"") == std::string::npos);
    }
#ifndef _WIN32
    { // Action::pause raises a blocking request while keeping state == running and jobsActive == 0: `project wait` reports it and exits 4 promptly instead of timing out.
        Squad sq(exe, "projwaitpause");
        const auto adapter = sq.home() / "bad-adapter";
        {
            std::ofstream out(adapter);
            out << "#!/bin/sh\n";
            out << "out=\"\"\nwhile [ $# -gt 0 ]; do if [ \"$1\" = \"--output\" ]; then out=\"$2\"; shift 2; else shift; fi; done\n";
            out << "if [ -n \"$out\" ]; then printf 'not-json\\n' > \"$out\"; else printf 'not-json\\n'; fi\n";
            out << "exit 0\n";
        }
        std::filesystem::permissions(adapter, std::filesystem::perms::owner_exec, std::filesystem::perm_options::add);
        sq.startDaemon(4, {"--frontier", "off"});
        const std::string wf = sq.cli({"project", "submit", "--task", "calculator-py", "--agent", "llm", "--engine", "worker=" + adapter.string() + ",kind=cli-adapter"}).out.substr(0, 8);
        const auto began = std::chrono::steady_clock::now();
        const Result waited = sq.cli({"project", "wait", wf, "--timeout", "60"}, true);
        const auto elapsed = std::chrono::steady_clock::now() - began;
        if (waited.exitCode != 4) std::fprintf(stderr, "wait on Action::pause returned %d: %s\n", waited.exitCode, waited.out.c_str());
        CHECK_EQ(waited.exitCode, 4);
        CHECK(elapsed < std::chrono::seconds(30));
        CHECK(waited.out.find("blocking request r-1") != std::string::npos);
        CHECK(waited.out.find("request list") != std::string::npos);
        CHECK(waited.out.find("paused") != std::string::npos);
        const std::string st = wfStatus(sq, wf);
        CHECK_EQ(field(st, "state"), std::string("running"));
        CHECK_EQ(field(st, "jobsActive"), std::string("0"));
        CHECK_EQ(sq.cli({"project", "cancel", wf}).exitCode, 0);
        CHECK(waitWorkflow(sq, wf, "cancelled"));
    }
#endif
    { // Clarification blocking request with 0 active jobs: `project wait` exits 4 naming r-1, then exits 0 after `request answer`.
        Squad sq(exe, "projwaitclarify");
        sq.startDaemon(4);
        const Result started = sq.cli({"do", "write a calculator", "--process", "clarified"});
        CHECK_EQ(started.exitCode, 0);
        const auto at = started.out.find("workflow w-");
        const std::string wf = at == std::string::npos ? std::string{} : started.out.substr(at + 9, 8);
        CHECK_EQ(wf, std::string("w-000001"));
        const auto began = std::chrono::steady_clock::now();
        const Result waited = sq.cli({"project", "wait", wf, "--timeout", "60"}, true);
        const auto elapsed = std::chrono::steady_clock::now() - began;
        if (waited.exitCode != 4) std::fprintf(stderr, "wait on clarification returned %d: %s\n", waited.exitCode, waited.out.c_str());
        CHECK_EQ(waited.exitCode, 4);
        CHECK(elapsed < std::chrono::seconds(15));
        CHECK(waited.out.find("blocking request r-1") != std::string::npos);
        CHECK(waited.out.find("clarification") != std::string::npos);
        CHECK_EQ(sq.cli({"request", "answer", wf, "r-1", "--answer", "go"}).exitCode, 0);
        CHECK_EQ(sq.cli({"project", "wait", wf, "--timeout", "120"}, true).exitCode, 0);
    }
    { // G1 lifecycle: `down` pauses a running workflow (it can be resumed after `up`); `down --cancel` ends it, and `resume` re-opens that too.
        Squad sq(exe, "projdown");
        sq.startDaemon(4);
        const auto startRunning = [&](const std::string& wf) {
            for (int attempt = 0; attempt < 200; ++attempt) {
                const auto status = wfStatus(sq, wf);
                const auto active = field(status, "jobsActive");
                if (field(status, "state") == "running" && !active.empty() && active != "0") return true;
                sleepMs(20);
            }
            return false;
        };
        const std::string paused = sq.cli({"project", "submit", "--task", "calculator-py", "--inject", "test-engine:1"}).out.substr(0, 8);
        CHECK(startRunning(paused));
        const Result down = sq.cli({"down"});
        CHECK_EQ(down.exitCode, 0);
        CHECK(down.out.find("workflows paused: " + paused) != std::string::npos);
        CHECK(down.out.find("daemon: stopped") != std::string::npos);
        sq.startDaemon(4);
        CHECK_EQ(field(wfStatus(sq, paused), "state"), "paused");
        {   // a workflow paused by `down` has not finished: nothing is stamped on its report
            std::ifstream in(sq.home() / "state" / "workflows" / paused / "report.md"); std::ostringstream o; o << in.rdbuf();
            CHECK(o.str().find("finished: ") == std::string::npos);
        }
        CHECK_EQ(sq.cli({"project", "resume", paused}, true).exitCode, 0);
        CHECK(waitWorkflow(sq, paused, "succeeded"));   // the jobs `down` cancelled cost no attempt: the run finishes
        const std::string ended = sq.cli({"project", "submit", "--task", "calculator-py", "--inject", "test-engine:1"}).out.substr(0, 8);
        CHECK(startRunning(ended));
        CHECK_EQ(sq.cli({"down", "--bogus"}, true).exitCode, 2);   // an unknown option is refused, not read as --cancel
        const Result cancelled = sq.cli({"down", "--cancel"});
        CHECK(cancelled.out.find("workflows ended: " + ended) != std::string::npos);
        sq.startDaemon(4);
        CHECK_EQ(field(wfStatus(sq, ended), "state"), "cancelled");
        const auto reportOf = [&](const std::string& wfId) { std::ifstream in(sq.home() / "state" / "workflows" / wfId / "report.md"); std::ostringstream o; o << in.rdbuf(); return o.str(); };
        CHECK(reportOf(ended).find("finished: cancelled") != std::string::npos);   // G1b: the report says how the run ended
        CHECK_EQ(sq.cli({"project", "resume", ended}, true).exitCode, 0);   // a cancelled workflow has a route back
        CHECK(waitWorkflow(sq, ended, "succeeded"));
        CHECK(reportOf(ended).find("finished: succeeded") != std::string::npos && reportOf(ended).find("finished: cancelled") == std::string::npos);
        // `retry` re-opens a succeeded workflow on a root step by its node id, and refuses an unknown one.
        const Result plan = sq.cli({"project", "retry", ended, "root.plan"}, true);   // done by the plan being present: refused, not silently ignored
        CHECK_EQ(plan.exitCode, 1);
        CHECK(plan.out.find("plan or brief being present") != std::string::npos);
        const Result unknown = sq.cli({"project", "retry", ended, "root.no-such-step"}, true);
        CHECK_EQ(unknown.exitCode, 1);
        CHECK(unknown.out.find("unknown node") != std::string::npos);
        const Result reopened = sq.cli({"project", "retry", ended, "root.integrate", "--no-downstream"}, true);   // a root step by its node id, on a succeeded workflow
        CHECK_EQ(reopened.exitCode, 0);
        CHECK(reopened.out.find("\"retried\":[\"root.integrate\"]") != std::string::npos);
        CHECK(waitWorkflow(sq, ended, "succeeded"));
        {   // an item retry with --no-downstream still re-runs the integrate step: the rebuilt item must be integrated again
            const std::string before = sq.cli({"status", "--json"}).out;
            const auto count = [](const std::string& text) { std::size_t n = 0; for (auto at = text.find("kit-integrate"); at != std::string::npos; at = text.find("kit-integrate", at + 1)) ++n; return n; };
            const Result item = sq.cli({"project", "retry", ended, "dev-engine", "--no-downstream"}, true);
            CHECK_EQ(item.exitCode, 0);
            CHECK(item.out.find("root.integrate") != std::string::npos);
            CHECK(waitWorkflow(sq, ended, "succeeded"));
            CHECK(count(sq.cli({"status", "--json"}).out) > count(before));
        }
        const Result running = sq.cli({"project", "resume", ended}, true);
        CHECK_EQ(running.exitCode, 1);
        CHECK(running.out.find("succeeded") != std::string::npos && running.out.find("`project retry`") != std::string::npos);
    }
    { // `project watch`: returns at each milestone with a cursor, reports each once across calls, and says how the run stands in its exit code.
        Squad sq(exe, "projwatch");
        sq.startDaemon(4);
        const std::string wf = sq.cli({"project", "submit", "--task", "calculator-py"}).out.substr(0, 8);
        std::string cursor, all;
        int code = 0, calls = 0;
        while (code == 0 && calls < 40) {
            const Result r = sq.cli({"project", "watch", wf, "--since", cursor, "--timeout", "60"}, true);
            code = r.exitCode;
            ++calls;
            all += r.out;
            const auto at = r.out.find("cursor: ");
            CHECK(at != std::string::npos);
            if (at == std::string::npos) break;
            cursor = r.out.substr(at + 8, r.out.find_first_of("\r\n", at) - at - 8);
        }
        CHECK_EQ(code, 1);   // the run ended
        CHECK(calls >= 2);
        for (const char* item : {"test-engine", "dev-engine", "test-app", "dev-app"}) {
            const std::string line = std::string{"item "} + item + " accepted";
            const auto first = all.find(line);
            CHECK(first != std::string::npos && all.find(line, first + 1) == std::string::npos);
        }
        CHECK(all.find("run succeeded") != std::string::npos);
        const Result again = sq.cli({"project", "watch", wf, "--since", cursor, "--json"}, true);
        CHECK_EQ(again.exitCode, 1);
        CHECK(again.out.find("\"milestones\":[]") != std::string::npos && again.out.find("\"state\":\"succeeded\"") != std::string::npos);
        CHECK_EQ(sq.cli({"project", "watch", "w-999999"}, true).exitCode, 2);
        // A workflow waiting for a plan is reported once; after that there is nothing new (124).
        const std::string waiting = sq.cli({"project", "submit", "--task", "world-domination"}).out.substr(0, 8);
        const Result first = sq.cli({"project", "watch", waiting, "--timeout", "30"}, true);
        CHECK_EQ(first.exitCode, 0);
        CHECK(first.out.find("run awaiting-plan") != std::string::npos);
        const auto at = first.out.find("cursor: ");
        const std::string seen = at == std::string::npos ? std::string{} : first.out.substr(at + 8, first.out.find_first_of("\r\n", at) - at - 8);
        CHECK_EQ(sq.cli({"project", "watch", waiting, "--since", seen, "--timeout", "1"}, true).exitCode, 124);
        // Without a daemon it waits the grace, then says so.
        sq.killDaemon();
        sleepMs(400);
        const Result down = sq.cli({"project", "watch", waiting, "--since", seen, "--grace", "1", "--timeout", "60"}, true);
        CHECK_EQ(down.exitCode, 3);
        CHECK(down.out.find("daemon is not running") != std::string::npos);
    }

    { // design.first (docs/sessions/design-first.md, D1): a process with a `design` stage writes and checks design.md before anything is planned.
        Squad sq(exe, "projdesign");
        const auto fixture = sq.home() / "fixture.design.md";
        { std::ofstream f(fixture, std::ios::binary); f << "## app\n\n## app.core\nCheck: unit tests\n"; }
        sub0squad::LoopProcess p = sub0squad::builtinProcess("standard");
        p.name = "mock-designed";
        sub0squad::RootStep design = p.root.front();
        design.name = "design";
        design.stage = sub0squad::LoopStage::shape;
        design.done = "job(designer).succeeded";
        design.job = {"designer", "design", "mock-designer", {"--workflow-dir", "${sandbox}", "--design-file", fixture.generic_string()}, "stub", 60, 0, ""};
        p.root.front().when = "stage.design.done";
        p.root.insert(p.root.begin(), design);
        std::filesystem::create_directories(sq.home() / "state" / "processes");
        { std::ofstream f(sq.home() / "state" / "processes" / "mock-designed.json", std::ios::binary); f << p.toJson(); }
        sq.startDaemon(4);
        const Result sent = sq.cli({"project", "submit", "--task", "calculator-py", "--process", "mock-designed"}, true);
        CHECK_EQ(sent.exitCode, 0);
        const std::string wf = sent.out.substr(0, 8);
        CHECK(waitWorkflow(sq, wf, "succeeded", 120000));
        const std::string written = slurp(sq.home() / "state" / "workflows" / wf / "design.md");
        CHECK(written.find("## app.core") != std::string::npos);
        // A design that does not project fails the stage, and nothing is planned.
        { std::ofstream f(fixture, std::ios::binary); f << "## app\n"; }
        const std::string bad = sq.cli({"project", "submit", "--task", "calculator-py", "--process", "mock-designed"}).out.substr(0, 8);
        CHECK(waitWorkflow(sq, bad, "failed", 60000));
        CHECK(!std::filesystem::exists(sq.home() / "state" / "workflows" / bad / "plan.json"));
    }

    { // The web project with personas, test-first handoff, retry, escalation, and the work-versus-harness metrics.
        Squad sq(exe, "projweb");
        sq.startDaemon(4);
        const Result d = sq.cli({"do", "write a scientific calculator as a web page", "--inject", "test-engine:1", "--inject", "dev-engine", "--loop-script", sq.productFault("dev-engine", "return Math.pow(b, postfix());")});
        CHECK(d.exitCode == 0 && d.out.find("architect: not needed") != std::string::npos);
        const std::string wf = "w-000001";
        CHECK(waitWorkflow(sq, wf, "succeeded", 90000));
        const std::string s = wfStatus(sq, wf);
        CHECK(s.find("\"action\":\"retry\"") != std::string::npos && s.find("\"action\":\"escalate\"") != std::string::npos);
        CHECK(s.find("\"workRatio\":") != std::string::npos && field(s, "workRatio") != "0");
        CHECK(s.find("\"harnessBytes\":") != std::string::npos && s.find("\"harnessBytes\":0") == std::string::npos);  // the harness supplied its scaffold: work the agents did not do
        const auto project = sq.home() / "state" / "workflows" / wf / "product";
        CHECK(std::filesystem::exists(project / "index.html") && std::filesystem::exists(project / "src" / "calc.js") && std::filesystem::exists(project / "serve.mjs"));
        const Result t = sq.cli({"submit", "--cwd", project.string(), "--wall", "60", "--", "node", "--test", "tests/eval.test.mjs", "tests/ui.test.mjs"});   // node 22+ takes files, not a directory
        CHECK(t.exitCode == 0);
    }

    { // The whole escalation ladder through the daemon: local retries, a decompose job that declines, the tester revises the tests (send back to
      // the producer), a rearchitect job rewrites the card, then one escalation to the stub tier. Every rung counts as an attempt.
        Squad sq(exe, "projladder");
        sq.startDaemon(4);
        sq.cli({"do", "write a scientific calculator as a web page", "--inject", "dev-engine", "--loop-script", sq.productFault("dev-engine", "return Math.pow(b, postfix());")});
        const std::string wf = "w-000001";
        CHECK(waitWorkflow(sq, wf, "succeeded", 120000));
        const std::string s = wfStatus(sq, wf);
        for (const char* action : {"retry", "decompose", "reviseTests", "rearchitect", "escalate"})
            CHECK(s.find(std::string{"\"action\":\""} + action + "\"") != std::string::npos);
        CHECK(s.find("\"action\":\"disputed\"") != std::string::npos);   // the producer's earlier acceptance was voided
        const auto engine = sq.home() / "state" / "workflows" / wf / "nodes" / "dev-engine";
        bool revised = false;   // the dedicated job rewrote the card: a contract revision beside one of its attempts
        for (const auto& e : std::filesystem::directory_iterator(engine))
            if (e.is_directory() && std::filesystem::exists(e.path() / "contract.json")) revised = true;
        CHECK(revised);
        const auto tests = sq.home() / "state" / "workflows" / wf / "nodes" / "test-engine";
        CHECK(std::filesystem::exists(tests / "pass-2"));                  // the tester item was re-run after the dispute
        {   // the producer is told of the failing tests of the latest attempt that ran them, never an empty list (the 35B run of 2026-11-17)
            const std::string dispute = sub0squad::asBackground(tests.parent_path().parent_path(), "test-engine");
            CHECK(dispute.find("From pass ") != std::string::npos && dispute.find(" tests failed") != std::string::npos);
        }
        CHECK(field(wfStatus(sq, wf), "state") == "succeeded");
    }

    { // An unknown task: triage defers the architect as a file handoff; supplying the plan starts the workflow.
        Squad sq(exe, "projawait");
        sq.startDaemon(4);
        const Result d = sq.cli({"do", "build a unit converter page with length and mass"});
        CHECK(d.exitCode == 0 && d.out.find("architect: deferred") != std::string::npos && d.out.find("awaiting a plan") != std::string::npos);
        const std::string wf = "w-000001";
        CHECK(field(wfStatus(sq, wf), "state") == "awaiting-plan");
        const auto packet = sq.home() / "state" / "workflows" / wf / "needs-plan.md";
        // The handoff asks for plan-4 over the listed kits.
        CHECK(std::filesystem::exists(packet) && slurp(packet).find("plan-4 syntax") != std::string::npos);
        CHECK(slurp(packet).find("- web/app@1:") != std::string::npos);
        const auto planFile = sq.home() / "plan.json";
        { std::ofstream o(planFile); o << sq.cli({"blueprint", "calculator-web"}).out; }
        CHECK(sq.cli({"project", "plan", wf, "--file", (sq.home() / "missing.json").string()}).exitCode != 0);
        { std::ofstream o(sq.home() / "bad.json"); o << "{\"schema\":\"plan-4\",\"items\":[]}"; }
        CHECK(sq.cli({"project", "plan", wf, "--file", (sq.home() / "bad.json").string()}).exitCode != 0);  // an invalid plan is rejected with a reason
        CHECK(sq.cli({"project", "plan", wf, "--file", planFile.string()}).exitCode == 0);
        {   // the plan the owner supplied is the run's recorded plan, as a planner's would be: plan.json is its working copy
            const auto wfDir = sq.home() / "state" / "workflows" / wf;
            const auto recorded = sub0squad::RunArtefacts::load(wfDir).latest(sub0squad::artefact::plan, {});
            CHECK(recorded.has_value() && recorded->key == "planning/plan@r1" && recorded->text == slurp(wfDir / "plan.json"));
        }
        CHECK(waitWorkflow(sq, wf, "succeeded", 90000));
        CHECK(sq.cli({"project", "plan", wf, "--file", planFile.string()}).exitCode != 0);  // no longer awaiting
    }
    { // A bundle is made to be handed on: it names no directory of this machine, and a node's bundle holds that node's issues only.
        Squad sq(exe, "projbundle");
        const auto wfDir = sq.home() / "w-000009";
        std::filesystem::create_directories(wfDir);
        { std::ofstream o(wfDir / "report.md"); o << "Built in " << wfDir.string() << "/product\n"; }
        {
            sub0squad::RunStoreWriter w(sub0squad::RunStoreWriter::segmentPath(wfDir / "store", "gate"), "w-000009", "gate");
            for (const char* node : {"app", "dev-app"}) {
                sub0canvas::ItemInput in;
                in.item = {"issues", 0, "error", "t", std::string{"fault of "} + node, {}, std::string{"issues/"} + node + "/k"};
                in.data = std::string{"{\"item\":\""} + node + "\"}";
                CHECK(w.putItem("issues", "squad-gate", in).has_value());
            }
        }
        const std::string all = sq.cli({"project", "bundle", wfDir.string(), "--scope", "all"}).out;
        CHECK(all.find("# Workflow Bundle: w-000009") != std::string::npos && all.find("Built in product") != std::string::npos);
        CHECK(all.find(sq.home().string()) == std::string::npos);
        const std::string node = sq.cli({"project", "bundle", wfDir.string(), "--scope", "node:app"}).out;
        CHECK(node.find("fault of app") != std::string::npos && node.find("fault of dev-app") == std::string::npos);
        // A run from before the record is refused by name, rather than shown as one in which nothing was found.
        const auto older = sq.home() / "w-000008";
        std::filesystem::create_directories(older / "nodes" / "app" / "accepted");
        for (const std::string command : {"items", "accepted", "bundle", "check-record"}) {
            const Result refused = sq.cli({"project", command, older.string()}, true);
            CHECK(refused.exitCode != 0 && refused.out.find(older.string()) != std::string::npos && refused.out.find("old runs are not converted") != std::string::npos);
        }
        CHECK_EQ(sq.cli({"project", "items", wfDir.string()}).exitCode, 0);
        // Any reader outside the program asks for the record by layer, kind and node; what names this machine is counted, and shown only when asked for.
        recorded::put(wfDir / "nodes" / "app" / "pass-1" / "gate.txt", "GATE FAIL: 1 of 2 tests failed\n");
        recorded::put(wfDir / "nodes" / "app" / "pass-1" / "gate.txt", "GATE FAIL in " + wfDir.string() + "/ws\n");
        const std::string listed = sq.cli({"project", "items", wfDir.string(), "--layer", "gate", "--node", "app", "--texts", "--json"}).out;
        CHECK(listed.find("\"key\":\"gate/app/p1/gate-text@r1\"") != std::string::npos && listed.find("1 of 2 tests failed") != std::string::npos);
        CHECK(listed.find("\"linkedFrom\":[{\"kind\":\"revises\",\"key\":\"gate/app/p1/gate-text@r2\"}]") != std::string::npos);
        CHECK(listed.find("\"hidden\":1") != std::string::npos && listed.find(wfDir.string()) == std::string::npos);
        CHECK(sq.cli({"project", "items", wfDir.string(), "--layer", "gate", "--node", "dev-app", "--json"}).out.find("\"items\":[]") != std::string::npos);
        CHECK(sq.cli({"project", "show", wfDir.string(), "gate/app/p1/gate-text@r1"}).out.find("GATE FAIL: 1 of 2") != std::string::npos);
        CHECK_EQ(sq.cli({"project", "show", wfDir.string(), "gate/app/p9/gate-text@r1"}).exitCode, 1);
        CHECK(sub0squad::accept(wfDir, "app", {{"a.js", "let a;\n"}}, "app").has_value());
        CHECK(sq.cli({"project", "accepted", wfDir.string(), "app", "--json"}).out.find("\"nodes\":{\"app\":{\"a.js\":\"let a;\\n\"}}") != std::string::npos);
    }
    { // A request in any script arrives as it was typed: on Windows a program's arguments are in the system's code page unless it asks for UTF-8 (a request
      // with a dash like this one was refused by the daemon as invalid UTF-8). The escapes are UTF-8 bytes: an em dash, an e acute and a CJK character.
        Squad sq(exe, "projutf8");
        sq.startDaemon(2);
        const std::string words = "build a converter page \xE2\x80\x94 caf\xC3\xA9 \xE6\x97\xA5";
        const Result d = sq.cli({"do", words});
        CHECK(d.exitCode == 0);
        CHECK(slurp(sq.home() / "state" / "workflows" / "w-000001" / "needs-plan.md").find(words) != std::string::npos);
    }
    { // The request inbox from the CLI: raise a blocking question, see it open, answer it, see the answer.
        Squad sq(exe, "inbox");
        sq.startDaemon(2);
        const Result d = sq.cli({"do", "build a unit converter page with length and mass"});   // no blueprint: the workflow waits for a plan
        CHECK(d.exitCode == 0);
        const Result raised = sq.cli({"request", "raise", "w-000001", "--kind", "question", "--title", "metric only?", "--blocking", "--option", "metric", "--option", "metric and imperial"});
        CHECK(raised.exitCode == 0 && raised.out.find("\"rid\":\"r-1\"") != std::string::npos);
        const Result open = sq.cli({"request", "list", "w-000001"});
        CHECK(open.out.find("r-1") != std::string::npos && open.out.find("open") != std::string::npos && open.out.find("(blocking)") != std::string::npos);
        CHECK(sq.cli({"request", "raise", "w-000001", "--kind", "nonsense", "--title", "x"}).exitCode != 0);       // unknown kind refused
        CHECK(sq.cli({"request", "answer", "w-000001", "r-9", "--answer", "x"}).exitCode != 0);                    // unknown request refused
        CHECK(sq.cli({"request", "answer", "w-000001", "r-1", "--answer", "metric and imperial"}).exitCode == 0);
        const Result done = sq.cli({"request", "list", "w-000001"});
        CHECK(done.out.find("answered") != std::string::npos && done.out.find("=> metric and imperial") != std::string::npos);
        CHECK(sq.cli({"request", "answer", "w-000001", "r-1", "--answer", "again"}).exitCode != 0);                // already answered
        // The arbitrator's question of intent offers its decision as a word; that is no rule on trial, and words answer it.
        CHECK(sq.cli({"request", "raise", "w-000001", "--kind", "question", "--title", "the arbitrator decided what you meant", "--option", "uphold", "--option", "decide differently"}).exitCode == 0);
        CHECK(sq.cli({"request", "answer", "w-000001", "r-2", "--answer", "decide differently: the second review"}).exitCode == 0);
        // A request that judges a rule (it offers uphold, as a rule on trial does) is answered only with a resolution: an answer in words alone once read
        // as "the rule was wrong" and voided charged attempts. The refusal names the choices; `request list` shows them with the detail.
        CHECK(sq.cli({"request", "raise", "w-000001", "--kind", "blocker", "--title", "Rule x is disputed", "--detail", "line 3: x\nrule x", "--blocking",
                      "--option", "retry", "--option", "uphold", "--option", "stop the workflow"}).exitCode == 0);
        const Result listed = sq.cli({"request", "list", "w-000001"});
        CHECK(listed.out.find("      line 3: x\n      rule x\n") != std::string::npos);
        CHECK(listed.out.find("choices (choose one): retry (--resolution retry) | uphold (--resolution uphold) | stop the workflow (--resolution stop)") != std::string::npos);
        const Result words = sq.cli({"request", "answer", "w-000001", "r-3", "--answer", "uphold: the rule is right"}, true);
        CHECK(words.exitCode != 0 && words.out.find("uphold (uphold)") != std::string::npos && words.out.find("stop (stop the workflow)") != std::string::npos);
        CHECK(sq.cli({"request", "answer", "w-000001", "r-3", "--answer", "x", "--resolution", "maybe"}).exitCode != 0);   // unknown refused
        CHECK(sq.cli({"request", "answer", "w-000001", "r-3", "--answer", "the rule is right", "--resolution", "uphold"}).exitCode == 0);
        CHECK(sq.cli({"request", "list", "w-000001"}).out.find("=> the rule is right") != std::string::npos);
    }
    return finish();
}
