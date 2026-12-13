#include "check.hpp"
#include "e2e.hpp"

#include "sub0squad/client.hpp"
#include "sub0squad/design.hpp"
#include "sub0squad/harness_registry.hpp"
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
