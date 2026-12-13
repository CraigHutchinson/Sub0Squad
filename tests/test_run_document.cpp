#include "check.hpp"
#include "e2e.hpp"

#include "sub0squad/client.hpp"
#include "sub0squad/design.hpp"
#include "sub0squad/harness_registry.hpp"
#include "sub0squad/harness_web.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/run_document.hpp"
#include "sub0squad/run_store.hpp"

#include <atomic>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace {

bool contains(std::string_view hay, std::string_view needle) { return hay.find(needle) != std::string_view::npos; }

}  // namespace

int main(int argc, char** argv)
{
    sub0squad::registerBuiltinHarnesses();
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
            p.harness = "web-static";
            p.project = "shared-doc";
            p.document = std::move(docMode);
            sub0squad::WorkItem t;
            t.id = "test-ab";
            t.title = "tests";
            t.goal = "write tests";
            t.persona = "tester";
            t.files = {"tests/ab.test.mjs"};
            t.gate = {"node-test", {"tests/ab.test.mjs"}, 1, true};
            sub0squad::WorkItem a;
            a.id = "dev-a";
            a.title = "a";
            a.goal = "write a";
            a.files = {"src/page.js"};
            a.deps = {"test-ab"};
            a.gate = {"node-test", {"tests/ab.test.mjs"}, 1, false};
            a.region = std::move(r1);
            sub0squad::WorkItem b;
            b.id = "dev-b";
            b.title = "b";
            b.goal = "write b";
            b.files = {"src/page.js"};
            b.deps = {"test-ab"};
            b.gate = {"node-test", {"tests/ab.test.mjs"}, 1, false};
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

    {   // 2b. R1, K4 (cross-writer fault mapping), and L2-rest/M1 (`three-leaves-one-page` concurrent writers).
        const fs::path dir = makeTempDir("sub0squad-three-leaves-one-page");
        const std::string initial =
            "// #region app.core\nfunction coreFn() {\n  return 0;\n}\n// #endregion\n"
            "// #region app.games\nfunction gameFn() {\n  return 0;\n}\n// #endregion\n"
            "// #region app.clock\nfunction clockFn() {\n  return 0;\n}\n// #endregion\n";
        CHECK(sub0squad::shared_doc::create(dir, "page.js", initial).has_value());

        // R1: single writer editing a claimed region via commitLines; another writer cannot edit it.
        CHECK(sub0squad::shared_doc::claim(dir, "page.js", "dev-core", "app.core", 100, 300).has_value());
        CHECK(!sub0squad::shared_doc::commit(dir, "page.js", "dev-intruder", "app.core", "function coreFn() { return 999; }", 105).has_value());
        CHECK(sub0squad::shared_doc::commitLines(dir, "page.js", "dev-core", "app.core", 2, 2, "  return 10;", 110).has_value());
        CHECK(sub0squad::shared_doc::release(dir, "page.js", "dev-core", "app.core", 115).has_value());

        // L2-rest / M1: three concurrent leaf writers claim, edit, and release disjoint regions of one page.
        struct Leaf { const char* writer; const char* region; const char* body; };
        const std::vector<Leaf> leaves = {
            {"dev-core", "app.core", "function coreFn(x) {\n  return x + 10;\n}"},
            {"dev-games", "app.games", "function gameFn() {\n  return 42;\n}"},
            {"dev-clock", "app.clock", "function clockFn() {\n  return '12:00';\n}"},
        };
        std::atomic<int> failures{0};
        std::vector<std::thread> threads;
        for (std::size_t i = 0; i < leaves.size(); ++i) {
            threads.emplace_back([&, i] {
                const auto& lf = leaves[i];
                const std::int64_t t = 200 + static_cast<std::int64_t>(i) * 10;
                if (!sub0squad::shared_doc::claim(dir, "page.js", lf.writer, lf.region, t, 300)) { ++failures; return; }
                if (!sub0squad::shared_doc::commit(dir, "page.js", lf.writer, lf.region, lf.body, t + 2)) { ++failures; return; }
                if (!sub0squad::shared_doc::release(dir, "page.js", lf.writer, lf.region, t + 4)) { ++failures; return; }
            });
        }
        for (auto& th : threads) th.join();
        CHECK_EQ(failures.load(), 0);

        const std::string finalPage = sub0squad::shared_doc::text(dir, "page.js");
        CHECK(contains(finalPage, "return x + 10;") && contains(finalPage, "return 42;") && contains(finalPage, "return '12:00';"));

        // K4 cross-writer fault mapping: attribute by line number AND by diagnostic message even after claims are released (last-committer fallback).
        const auto gameOwnerByFn = sub0squad::shared_doc::ownerOfFault(dir, "page.js", "TypeError: boom\n    at gameFn (page.js:7:3)", 300);
        CHECK(gameOwnerByFn.has_value() && gameOwnerByFn->region == "app.games" && gameOwnerByFn->writer == "dev-games");
        const auto clockOwnerByLine = sub0squad::shared_doc::ownerOfLine(dir, "page.js", 12, 300);
        CHECK(clockOwnerByLine.has_value() && clockOwnerByLine->region == "app.clock" && clockOwnerByLine->writer == "dev-clock");
        const auto coreOwnerByDiag = sub0squad::shared_doc::ownerOfFault(dir, "page.js", "SyntaxError in page.js:3: unexpected token", 300);
        CHECK(coreOwnerByDiag.has_value() && coreOwnerByDiag->region == "app.core" && coreOwnerByDiag->writer == "dev-core");

        sub0squad::shared_doc::close(dir, "page.js");
        removeTree(dir);
    }

    {   // 2c. K3 revision-based acceptance: shared-document region item records {revision, region, document} in accepted.json without copying files into accepted/.
        const fs::path dir = makeTempDir("sub0squad-k3-acceptance");
        sub0squad::Plan p;
        p.task = "custom";
        p.harness = "web-static";
        p.project = "k3-shared";
        p.document = "shared";
        sub0squad::WorkItem t;
        t.id = "test-core";
        t.title = "tests";
        t.goal = "write tests";
        t.persona = "tester";
        t.files = {"tests/core.test.mjs"};
        t.gate = {"node-test", {"tests/core.test.mjs"}, 1, true};
        sub0squad::WorkItem dev;
        dev.id = "dev-core";
        dev.title = "core";
        dev.goal = "write core";
        dev.persona = "developer";
        dev.files = {"src/page.js"};
        dev.region = "app.core";
        dev.deps = {"test-core"};
        dev.gate = {"node-test", {"tests/core.test.mjs"}, 1, false};
        p.items = {t, dev};
        fs::create_directories(dir / "items" / "test-core" / "accepted" / "tests");
        fs::create_directories(dir / "items" / "dev-core" / "attempt-1" / "out" / "src");
        fs::create_directories(dir / "project");
        std::ofstream(dir / "plan.json") << p.toJson();
        std::ofstream(dir / "items" / "test-core" / "accepted" / "tests" / "core.test.mjs")
            << "import test from 'node:test';\nimport assert from 'node:assert/strict';\ntest('passes', () => { assert.equal(1 + 1, 2); });\n";
        std::ofstream(dir / "items" / "dev-core" / "attempt-1" / "out" / "src" / "page.js") << "// #region app.core\nexport const x = 1;\n// #endregion\n";
        std::ofstream(dir / "items" / "dev-core" / "attempt-1" / "canvas.json") << R"({"files":{"src/page.js":4}})";

        const int rc = sub0squad::runHarnessGate({"--workflow-dir", dir.string(), "--item", "dev-core", "--attempt", "1"});
        CHECK_EQ(rc, 0);
        const std::string accJson = e2e::slurp(dir / "items" / "dev-core" / "accepted.json");
        CHECK(contains(accJson, "\"document\":\"shared\"") && contains(accJson, "\"region\":\"app.core\"") && contains(accJson, "\"revision\":4"));
        CHECK(!fs::exists(dir / "items" / "dev-core" / "accepted" / "src" / "page.js"));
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
