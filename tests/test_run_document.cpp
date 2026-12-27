#include "kit_run.hpp"
#include "check.hpp"
#include "e2e.hpp"
#include "recorded.hpp"

#include "sub0squad/client.hpp"
#include "sub0squad/design.hpp"
#include "sub0squad/runner.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/run_document.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0squad/run_store.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

bool contains(std::string_view hay, std::string_view needle) { return hay.find(needle) != std::string_view::npos; }

}  // namespace

int main(int argc, char** argv)
{
    sub0squad::registerBuiltinRunners();
    {   // 1. RunDocument broker: concurrent multi-region claims/commits, no spin-lock file, BlockIndex/carries, and K4 checkNoLostCommits.
        const fs::path dir = makeTempDir("sub0squad-run-document");
        const std::string page =
            "// #region app.core\nfunction coreFn() { return 0; }\n// #endregion\n"
            "// #region app.games\nfunction gameFn() { return 0; }\n// #endregion\n"
            "// #region app.clock\nfunction clockFn() { return 0; }\n// #endregion\n";

        auto created = sub0squad::RunDocument::create(dir, "w-doc", "page.js", page);
        CHECK(created.has_value());
        CHECK(!fs::exists(dir / "lock"));

        auto& doc = **created;
        CHECK(doc.claim("dev-core", "app.core", 100, 300).has_value());
        CHECK(doc.claim("dev-games", "app.games", 100, 300).has_value());
        CHECK(doc.claim("dev-clock", "app.clock", 100, 300).has_value());

        const auto conflict = doc.claim("dev-other", "app.core", 120, 300);
        CHECK(!conflict && contains(conflict.error(), "dev-core") && contains(conflict.error(), "400"));

        CHECK(doc.commitRegion("dev-core", "app.core", "function coreFn(x) { return x + 1; }", 130).has_value());
        CHECK(doc.commitRegion("dev-games", "app.games", "function gameFn() { return 2; }", 131).has_value());
        CHECK(doc.commitRegion("dev-clock", "app.clock", "function clockFn() { return 3; }", 132).has_value());

        CHECK(doc.checkNoLostCommits().empty());
        CHECK(contains(doc.text(), "return x + 1;"));
        CHECK(contains(doc.text(), "return 2;"));
        CHECK(contains(doc.text(), "return 3;"));
        CHECK(!doc.blockIndex().events().empty());
        CHECK(!fs::exists(dir / "lock"));

        {   // A page that cannot be written leaves the canvas as it was: the next commit is the next revision, over the same text.
            const std::string stood = doc.text();
            const int revision = doc.view().revision;
            fs::remove(dir / "page.js");
            fs::create_directories(dir / "page.js" / "in-the-way");
            CHECK(!doc.commitRegion("dev-core", "app.core", "function coreFn() { return 9; }", 133).has_value());
            CHECK(doc.text() == stood && doc.view().revision == revision);
            fs::remove_all(dir / "page.js");
            const auto again = doc.commitRegion("dev-core", "app.core", "function coreFn(x) { return x + 1; } // again", 134);
            CHECK(again.has_value() && again->revision == revision + 1);
        }

        // Expiry / renew / release:
        const auto renewOk = doc.renew("dev-core", "app.core", 200, 300);
        CHECK(renewOk.has_value() && renewOk->expires == 500);
        CHECK(!doc.claim("dev-other", "app.core", 450, 300).has_value());
        CHECK(doc.release("dev-core", "app.core", 460, "done").has_value());
        CHECK(doc.claim("dev-other", "app.core", 461, 300).has_value());

        created->reset();
        removeTree(dir);
    }

    {   // 2. Plan::document ("exclusive" | "shared") and DesignLimits::sharedCanvas lever.
        sub0squad::DesignLimits limits;
        CHECK(!limits.sharedCanvas);
        limits.sharedCanvas = true;
        CHECK(limits.sharedCanvas);

        const auto makeSharedPlan = [](std::string docMode, std::string r1, std::string r2) {
            sub0squad::Plan p;
            p.task = "custom";
            p.kit = "web/app@1";
            p.project = "shared-doc";
            p.document = std::move(docMode);
            sub0squad::WorkItem t;
            t.id = "test-ab";
            t.title = "tests";
            t.goal = "write tests";
           
            t.files = {"tests/ab.test.mjs"};
            t.gate = {{"tests/ab.test.mjs"}, 1};
            sub0squad::WorkItem a;
            a.id = "dev-a";
            a.title = "a";
            a.goal = "write a";
            a.files = {"src/page.js"};
            a.deps = {"test-ab"};
            a.gate = {{"tests/ab.test.mjs"}, 1};
            a.region = std::move(r1);
            sub0squad::WorkItem b;
            b.id = "dev-b";
            b.title = "b";
            b.goal = "write b";
            b.files = {"src/page.js"};
            b.deps = {"test-ab"};
            b.gate = {{"tests/ab.test.mjs"}, 1};
            b.region = std::move(r2);
            p.items = {t, a, b};
            return p;
        };

        const auto sharedPlan = makeSharedPlan("shared", "app.a", "app.b");
        const std::string json = sharedPlan.toJson();
        CHECK(contains(json, "\"document\":\"shared\""));
        const auto reparsed = sub0squad::Plan::fromJson(json);
        CHECK(reparsed.has_value() && reparsed->document == "shared");

        const auto overlap = makeSharedPlan("shared", "app.games", "app.games.racer");
        CHECK(!overlap.validate().has_value());

        const auto badDoc = makeSharedPlan("bogus", "app.a", "app.b");
        CHECK(!badDoc.validate().has_value());
    }

    {   // 2b. R1, K4 (cross-writer fault mapping), and L2-rest/M1 (`three-leaves-one-page`): writers take turns at one page, each in its own region.
        const fs::path dir = makeTempDir("sub0squad-three-leaves-one-page");
        const std::string initial =
            "// #region app.core\nfunction coreFn() {\n  return 0;\n}\n// #endregion\n"
            "// #region app.games\nfunction gameFn() {\n  return 0;\n}\n// #endregion\n"
            "// #region app.clock\nfunction clockFn() {\n  return 0;\n}\n// #endregion\n";
        auto created = sub0squad::RunDocument::create(dir, "w-leaves", "page.js", initial);
        CHECK(created.has_value());
        CHECK(!sub0squad::RunDocument::create(dir, "w-leaves", "page.js", initial).has_value());   // never over a page that is there
        auto& doc = **created;

        // R1: single writer editing a claimed region by its lines; another writer cannot edit it, and the refusal names the holder and changes nothing.
        CHECK(doc.claim("dev-core", "app.core", 100, 300).has_value());
        const auto trespass = doc.commitRegion("dev-intruder", "app.core", "function coreFn() { return 999; }", 105);
        CHECK(!trespass && contains(trespass.error(), "dev-core") && doc.text() == initial);
        CHECK(doc.commitRegionLines("dev-core", "app.core", 2, 2, "  return 10;", 110).has_value());
        CHECK(!doc.commitRegion("dev-core", "app.nothing", "x", 111).has_value());
        CHECK(!doc.commitRegion("dev-core", "app.core", "// #endregion", 112).has_value());   // the markers stay whole
        CHECK(doc.release("dev-core", "app.core", 115).has_value());

        // L2-rest / M1: three leaves hold their regions at once and commit in turns; nothing is lost.
        struct Leaf { const char* writer; const char* region; const char* function; };
        const Leaf leaves[] = {{"dev-core", "app.core", "coreFn"}, {"dev-games", "app.games", "gameFn"}, {"dev-clock", "app.clock", "clockFn"}};
        const auto body = [](const Leaf& leaf, int round) { return std::string{"function "} + leaf.function + "() {\n  return " + std::to_string(round) + ";\n}"; };
        for (const Leaf& leaf : leaves) CHECK(doc.claim(leaf.writer, leaf.region, 200, 300).has_value());
        for (int round = 1; round <= 5; ++round)
            for (const Leaf& leaf : leaves) CHECK(doc.commitRegion(leaf.writer, leaf.region, body(leaf, round), 200 + round).has_value());
        for (const Leaf& leaf : leaves) {
            CHECK_EQ(doc.regionText(leaf.region).value_or(""), body(leaf, 5));
            CHECK(doc.release(leaf.writer, leaf.region, 210).has_value());
        }
        CHECK(doc.checkNoLostCommits().empty());

        // K4 cross-writer fault mapping: attribute by line number AND by diagnostic message even after claims are released (last-committer fallback).
        const auto gameOwnerByFn = doc.ownerOfFault("TypeError: boom\n    at gameFn (page.js:7:3)", 300);
        CHECK(gameOwnerByFn.has_value() && gameOwnerByFn->region == "app.games" && gameOwnerByFn->writer == "dev-games");
        const auto clockOwnerByLine = doc.ownerOfLine(12, 300);
        CHECK(clockOwnerByLine.has_value() && clockOwnerByLine->region == "app.clock" && clockOwnerByLine->writer == "dev-clock");
        const auto coreOwnerByDiag = doc.ownerOfFault("SyntaxError in page.js:3: unexpected token", 300);
        CHECK(coreOwnerByDiag.has_value() && coreOwnerByDiag->region == "app.core" && coreOwnerByDiag->writer == "dev-core");
        created->reset();
        removeTree(dir);
    }
    {   // 2b2. A claim lives as long as its writer commits and ends when released; a function is its innermost region's, by its declaration or its `@@` stub.
        // The page has the name the daemon gives it when no scaffold does.
        const fs::path dir = makeTempDir("sub0squad-document-lease");
        auto created = sub0squad::RunDocument::create(dir, "w-lease", "page",
            "// #region app.games\n// #region app.games.racer\n@@ function drive(car)\n// #endregion\n// #endregion\n"
            "// #region app.clock\nfunction tick() {}\n// #endregion\n");
        CHECK(created.has_value());
        auto& doc = **created;
        CHECK(doc.claim("dev-a", "app.clock", 100, 100).has_value());
        CHECK(doc.commitRegion("dev-a", "app.clock", "function tick() { return 1; }", 190).has_value());
        CHECK(!doc.claim("dev-b", "app.clock", 250).has_value());   // the commit renewed it
        const auto wrong = doc.release("dev-b", "app.clock", 250);
        CHECK(!wrong && contains(wrong.error(), "app.clock"));
        CHECK(doc.release("dev-a", "app.clock", 250).has_value());
        CHECK(doc.claim("dev-b", "app.clock", 251).has_value());
        CHECK(doc.claim("dev-c", "app.games.racer", 251).has_value());
        const auto drive = doc.ownerOfFunction("drive", 260);
        CHECK(drive && drive->region == "app.games.racer" && drive->writer == "dev-c");
        const auto tick = doc.ownerOfFunction("tick", 260);
        CHECK(tick && tick->region == "app.clock" && tick->writer == "dev-b");
        CHECK(!doc.ownerOfFunction("driv", 260).has_value());
        CHECK(doc.commitRegion("dev-c", "app.games.racer", "function drive(car) {}", 260).has_value());
        const auto fault = doc.ownerOfFault("SyntaxError in page.js:7: unexpected token", 260);
        CHECK(fault && fault->region == "app.clock" && fault->writer == "dev-b");
        created->reset();
        removeTree(dir);
    }
    {   // 2b3. Lines are counted inside the region, so what others add above it never moves a writer's edit.
        const fs::path dir = makeTempDir("sub0squad-document-lines");
        auto created = sub0squad::RunDocument::create(dir, "w-lines", "page.js",
                                                      "// #region app.a\none\n// #endregion\n// #region app.b\nfirst\nsecond\nthird\n// #endregion\n");
        CHECK(created.has_value());
        auto& doc = **created;
        CHECK(doc.claim("dev-a", "app.a", 100).has_value() && doc.claim("dev-b", "app.b", 100).has_value());
        CHECK_EQ(doc.regionText("app.b").value_or(""), std::string{"first\nsecond\nthird"});
        CHECK(doc.commitRegion("dev-a", "app.a", "one\nmore\nand more", 110).has_value());
        CHECK(doc.commitRegionLines("dev-b", "app.b", 2, 2, "SECOND", 120).has_value());
        CHECK_EQ(doc.regionText("app.b").value_or(""), std::string{"first\nSECOND\nthird"});
        const auto past = doc.commitRegionLines("dev-b", "app.b", 3, 4, "x", 130);
        CHECK(!past && contains(past.error(), "3 lines"));
        CHECK(!doc.commitRegionLines("dev-a", "app.b", 1, 1, "x", 130).has_value());
        CHECK(!doc.regionText("app.nothing").has_value());
        created->reset();
        removeTree(dir);
    }

    {   // 2c. K3 revision-based acceptance: shared-document region item records {revision, region, document} in accepted.json.
        const fs::path dir = makeTempDir("sub0squad-k3-acceptance");
        sub0squad::Plan p;
        p.task = "custom";
        p.kit = "web/app@1";
        p.project = "k3-shared";
        p.document = "shared";
        sub0squad::WorkItem t;
        t.id = "test-core";
        t.title = "tests";
        t.goal = "write tests";
       
        t.files = {"tests/core.test.mjs"};
        t.gate = {{"tests/core.test.mjs"}, 1};
        sub0squad::WorkItem dev;
        dev.id = "dev-core";
        dev.title = "core";
        dev.goal = "write core";
       
        dev.files = {"src/page.js"};
        dev.region = "app.core";
        dev.deps = {"test-core"};
        dev.gate = {{"tests/core.test.mjs"}, 1};
        p.items = {t, dev};
        fs::create_directories(dir / "nodes" / "dev-core" / "pass-1" / "out" / "src");
        fs::create_directories(dir / "product");
        recorded::put(dir / "plan.json", p.toJson());
        CHECK(sub0squad::accept(dir, "test-core", {{"tests/core.test.mjs",
            "import test from 'node:test';\nimport assert from 'node:assert/strict';\ntest('passes', () => { assert.equal(1 + 1, 2); });\n"}}, "test-core").has_value());
        std::ofstream(dir / "nodes" / "dev-core" / "pass-1" / "out" / "src" / "page.js") << "// #region app.core\nexport const x = 1;\n// #endregion\n";
        std::ofstream(dir / "nodes" / "dev-core" / "pass-1" / "canvas.json") << R"({"files":{"src/page.js":4}})";

        adoptKits(dir);
        const int rc = sub0squad::runKitGate({"--workflow-dir", dir.string(), "--item", "dev-core", "--attempt", "1"});
        CHECK_EQ(rc, 0);
        const std::string accJson = e2e::slurp(dir / "nodes" / "dev-core" / "accepted.json");
        CHECK(contains(accJson, "\"document\":\"shared\"") && contains(accJson, "\"region\":\"app.core\"") && contains(accJson, "\"revision\":4"));
        removeTree(dir);
    }

    if (argc >= 2) {  // 3. Daemon-owned shared document RPCs (docView, docClaim, docRenew, docCommit, docRelease).
        const std::string exe = argv[1];
        e2e::Squad sq(exe, "sub0squad-rundoc-rpc");
        sq.startDaemon(2);

        const auto d = sq.cli({"do", "shared doc rpc test", "--agent", "mock", "--defaults"}, true);
        CHECK_EQ(d.exitCode, 0);

        const sub0squad::RuntimePaths paths = sub0squad::RuntimePaths::fromEnvironment();
        auto client = sub0squad::ControlClient::connect(paths);
        CHECK(client.has_value());
        if (client) {
            const auto view1 = client->request(
                "docView",
                "\"id\":\"w-000001\",\"spec\":{\"path\":\"page.js\",\"initialText\":\"// #region app.a\\nfunction alpha() { return 0; }\\n// #endregion\\n\"}");
            CHECK(view1.has_value() && contains(*view1, "\"ok\":true") && contains(*view1, "\"revision\":1"));

            const auto c1 = client->request("docClaim", "\"id\":\"w-000001\",\"spec\":{\"path\":\"page.js\",\"writer\":\"dev-a\",\"region\":\"app.a\",\"ttl\":300,\"now\":100}");
            CHECK(c1.has_value() && contains(*c1, "\"ok\":true") && contains(*c1, "\"holder\":\"dev-a\""));

            const auto c2 = client->request("docClaim", "\"id\":\"w-000001\",\"spec\":{\"path\":\"page.js\",\"writer\":\"dev-b\",\"region\":\"app.a\",\"ttl\":300,\"now\":120}");
            CHECK(c2.has_value() && contains(*c2, "\"ok\":false") && contains(*c2, "dev-a"));

            const auto r1 = client->request("docRenew", "\"id\":\"w-000001\",\"spec\":{\"path\":\"page.js\",\"writer\":\"dev-a\",\"region\":\"app.a\",\"ttl\":300,\"now\":150}");
            CHECK(r1.has_value() && contains(*r1, "\"ok\":true"));

            const auto cm1 = client->request(
                "docCommit",
                "\"id\":\"w-000001\",\"spec\":{\"path\":\"page.js\",\"writer\":\"dev-a\",\"region\":\"app.a\",\"body\":\"function alpha() { return 42; }\",\"now\":160}");
            CHECK(cm1.has_value() && contains(*cm1, "\"ok\":true") && contains(*cm1, "\"revision\":2") && contains(*cm1, "\"lostRegions\":[]"));

            const fs::path storeDir = sq.home() / "state" / "workflows" / "w-000001" / "store";
            const auto loaded = sub0squad::loadRunStore(storeDir);
            CHECK(sub0canvas::claimsOn(loaded.store, sub0canvas::TargetKind::region, "page.js#app.a", 170).size() == 1u);

            const auto rel = client->request("docRelease", "\"id\":\"w-000001\",\"spec\":{\"path\":\"page.js\",\"writer\":\"dev-a\",\"region\":\"app.a\",\"now\":170}");
            CHECK(rel.has_value() && contains(*rel, "\"ok\":true"));

            const auto c3 = client->request("docClaim", "\"id\":\"w-000001\",\"spec\":{\"path\":\"page.js\",\"writer\":\"dev-b\",\"region\":\"app.a\",\"ttl\":300,\"now\":171}");
            CHECK(c3.has_value() && contains(*c3, "\"ok\":true") && contains(*c3, "\"holder\":\"dev-b\""));
        }

        sq.stopDaemon();
    }

    return finish();
}
