#include "check.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0canvas/content_id.hpp"
#include "sub0platform/proc.hpp"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

static std::string readAll(const fs::path& p)
{
    std::ifstream in(p, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

int main()
{
    const fs::path root = makeTempDir("run-store");
    const fs::path storeDir = root / "store";

    // 2. Content-addressed body store round-trips and catches corruption.
    const std::string bodyA = "hello run store\nline 2\n";
    const std::string idA = sub0squad::storeBody(storeDir, bodyA);
    CHECK_EQ(idA, sub0canvas::contentId(bodyA));
    const auto gotA = sub0squad::readBody(storeDir, idA);
    CHECK(gotA.has_value() && *gotA == bodyA);
    CHECK(!sub0squad::readBody(storeDir, "not-a-sha").has_value());
    {
        std::ofstream corrupt(storeDir / ".bodies" / idA, std::ios::binary | std::ios::trunc);
        corrupt << "tampered";
    }
    CHECK(!sub0squad::readBody(storeDir, idA).has_value());

    // 3. Single-writer segments replay across reopen, discard torn final line, and merge deterministically.
    const fs::path seg1 = sub0squad::RunStoreWriter::segmentPath(storeDir, "item/dev-a:1");
    {
        sub0squad::RunStoreWriter w(seg1, "w-1", "item-dev-a-1");
        sub0canvas::ItemInput in;
        in.item = {"control", 0, "transcript", "Turn 1", "ok", {}, "call/dev-a/1"};
        in.data = "{\"turn\":1}";
        CHECK(w.putItem("control", "squad-agent", in).has_value());
        sub0canvas::ActivityTouch touch;
        touch.actor = {"agent", "dev-a", "developer"};
        touch.conversation = {"dev-a", "", "", 1};
        touch.part = "dev-a";
        touch.call = "call/dev-a/1";
        touch.verb = "edit";
        touch.outcome = "committed";
        touch.attempt = 1;
        sub0canvas::ActivityTarget target;
        target.path = "src/calc.cpp";
        target.revision = "r2";
        target.from = 1;
        target.to = 5;
        touch.targets = {target};
        CHECK(w.emitActivity(touch).has_value());
    }
    // Simulate a crash leaving a torn final line on seg1.
    {
        std::ofstream appendTorn(seg1, std::ios::binary | std::ios::app);
        appendTorn << "{\"kind\":\"item.put@1\",\"torn\":";
    }
    {
        sub0squad::RunStoreWriter w(seg1, "w-1", "item-dev-a-1");
        CHECK_EQ(w.store().head(), static_cast<std::uint64_t>(2));
        sub0canvas::ItemInput in;
        in.item = {"bench", 0, "turn", "Turn 1 bench", "100 tok", {}, "bench/dev-a/1"};
        in.data = "{\"tokensOut\":100}";
        CHECK(w.putItem("bench", "squad-agent", in).has_value());
        CHECK_EQ(w.store().head(), static_cast<std::uint64_t>(3));
    }
    {
        sub0squad::RunStoreWriter orch(storeDir / "orchestration.ndjson", "w-1", "daemon");
        sub0canvas::ItemInput node;
        node.item = {"orchestration", 0, "running", "dev-a: impl", "status running", {}, "dev-a"};
        CHECK(orch.putItem("orchestration", "squad-daemon", node).has_value());
        CHECK(orch.link("dev-a", "partOf", "w-1", "daemon").has_value());
    }

    const auto loaded = sub0squad::loadRunStore(storeDir);
    CHECK(loaded.store.item("call/dev-a/1") != nullptr);
    CHECK(loaded.store.item("bench/dev-a/1") != nullptr);
    CHECK(loaded.store.item("dev-a") != nullptr);
    CHECK_EQ(loaded.events.size(), static_cast<std::size_t>(5));

    // The scheduler's lightweight frontier agrees with a full replay and handles external changes.
    sub0squad::RunStoreFrontiers frontiers;
    CHECK(frontiers.refresh({seg1}) == sub0squad::loadRunStoreFiles({seg1}).store.frontier());
    const auto beforeAppend = frontiers.refresh({seg1});
    {
        sub0squad::RunStoreWriter writer(seg1, "w-1", "item-dev-a-1");
        sub0canvas::ItemInput item;
        item.item = {"control", 0, "turn", "new turn", "", {}, "call/dev-a/2"};
        CHECK(writer.putItem("control", "squad-agent", item).has_value());
    }
    CHECK(frontiers.refresh({seg1}) != beforeAppend);
    CHECK(frontiers.refresh({seg1}) == sub0squad::loadRunStoreFiles({seg1}).store.frontier());
    const auto orchPath = storeDir / "orchestration.ndjson";
    CHECK(frontiers.refresh({seg1, orchPath}) == sub0squad::loadRunStore(storeDir).store.frontier());
    CHECK(frontiers.refresh({orchPath}) == sub0squad::loadRunStoreFiles({orchPath}).store.frontier());
    CHECK(frontiers.refresh({}).empty());

    // 4. LiveFeedWriter creates feeds.json and channel files, transitions phase, and closes with record.
    {
        sub0squad::LiveFeedWriter feed(storeDir, "call/dev-a/1", "dev-a turn 1", "control/call/dev-a/1", 3000);
        auto sink = feed.deltaSink();
        sink("", "thinking step 1");
        CHECK(readAll(storeDir / "feeds" / "feeds.json").contains("\"phase\":\"thinking\""));
        sink("answer body", "");
        CHECK(readAll(storeDir / "feeds" / "feeds.json").contains("\"phase\":\"answering\""));
        feed.finish("w-1", "control", "call/dev-a/1", 42);
        const std::string idx = readAll(storeDir / "feeds" / "feeds.json");
        CHECK(idx.contains("\"phase\":\"ended\"") && idx.contains("\"used\":42") && idx.contains("\"limit\":3000"));
        CHECK(readAll(storeDir / "feeds" / "call-dev-a-1-thinking") == "thinking step 1");
        CHECK(readAll(storeDir / "feeds" / "call-dev-a-1-answer") == "answer body");
    }

    // 5. Bytes that are not UTF-8 (a compiler's, a model's) cost the bytes, never the record: the item is there when the store is read back.
    {
        const auto dir = root / "utf8";
        {
            sub0squad::RunStoreWriter writer(sub0squad::RunStoreWriter::segmentPath(dir, "bytes"), "w-1", "bytes");
            sub0canvas::ItemInput in;
            in.item = {"issues", 0, "error", "bad \xff title", "cut \xe2\x82", {}, "issues/bytes"};
            in.data = "{\"said\":\"\xc0\xaf\"}";
            CHECK(writer.putItem("issues", "squad-gate", in).has_value());
            CHECK(writer.setState("issues/bytes", sub0canvas::ItemState::held, "squad", "because \x80").has_value());
        }
        const auto loaded = sub0squad::loadRunStore(dir);
        const auto* held = loaded.store.item("issues/bytes");
        CHECK(held && held->item.title == "bad \xEF\xBF\xBD title" && held->state == sub0canvas::ItemState::held);
    }

    {   // The run's record of its artefacts (run_artefacts.hpp): a revision is a new item that revises the last, the working copy is the latest one's text.
        using namespace sub0squad;
        const fs::path run = makeTempDir("run-artefacts");
        const auto first = writeArtefact(run, artefact::plan, {}, "{\"v\":1}", "planner", "planning/design@r1");
        CHECK(first.has_value() && *first == "planning/plan@r1");
        CHECK(writeArtefact(run, artefact::plan, {}, "{\"v\":1}", "daemon") == first);   // the same text is no new revision, whoever writes it
        const auto second = writeArtefact(run, artefact::plan, {}, "{\"v\":2}", "daemon");   // another process's writer: its own segment
        CHECK(second.has_value() && *second == "planning/plan@r2");
        const RunArtefacts record = RunArtefacts::load(run);
        CHECK_EQ(record.text(artefact::plan, {}), std::string{"{\"v\":2}"});
        CHECK_EQ(readAll(run / "plan.json"), std::string{"{\"v\":2}"});
        const auto history = record.history(artefact::plan, {});
        CHECK(history.size() == 2 && history[0].text == "{\"v\":1}" && history[1].writer == "record-daemon-root");
        const auto* item = record.store().item("planning/plan@r2");
        CHECK(item && item->links.size() == 1 && item->links[0].kind == "revises" && item->links[0].key == "planning/plan@r1" && item->tags.empty());
        CHECK(record.store().linksTo("planning/design@r1").size() == 1);
        // A text that names this machine is hidden from every query that does not ask for it, and still read by the run's own roles.
        CHECK(writeArtefact(run, artefact::plan, {}, fs::absolute(run).generic_string() + "/x", "daemon").has_value());
        const RunArtefacts after = RunArtefacts::load(run);
        CHECK(after.latest(artefact::plan, {})->revision == 3);
        CHECK_EQ(after.store().items().size(), std::size_t{2});
        // What cannot be written where its readers look is not recorded.
        const fs::path blocked = makeTempDir("run-artefacts-blocked");
        fs::create_directories(blocked / "plan.json" / "x");
        CHECK(!writeArtefact(blocked, artefact::plan, {}, "{}", "daemon").has_value() && !RunArtefacts::load(blocked).latest(artefact::plan, {}));
        // Taken back: none in force, its copy gone, what it said still in its history; the next text is a further revision.
        CHECK(writeArtefact(run, artefact::ownerRequirements, {"app"}, "test 3 is wrong", "daemon").has_value());
        CHECK(withdrawArtefact(run, artefact::ownerRequirements, {"app"}, "worker", "given to pass 2").has_value());
        CHECK(readArtefact(run, artefact::ownerRequirements, {"app"}).empty() && !fs::exists(run / artefactPath(artefact::ownerRequirements, {"app"})));
        CHECK(withdrawArtefact(run, artefact::ownerRequirements, {"app"}, "worker", "again").has_value());   // nothing to take back
        CHECK(*writeArtefact(run, artefact::ownerRequirements, {"app"}, "test 3 is wrong", "daemon") == "guidance/app/owner-requirements@r3");
        const auto disputes = RunArtefacts::load(run, "app").history(artefact::ownerRequirements, {"app"});
        CHECK(disputes.size() == 3 && disputes[0].text == "test 3 is wrong" && disputes[1].withdrawn);
        CHECK(RunArtefacts::load(run).store().item("guidance/app/owner-requirements@r2")->lastTransition->reason == "given to pass 2");
        // A node begun again: its passes' findings are history, what the owner said of it stands, another node's are its own.
        for (const int pass : {1, 2}) CHECK(writeArtefact(run, artefact::gateText, {"app", pass}, "GATE FAIL", "gate").has_value());
        CHECK(writeArtefact(run, artefact::gateText, {"dev-app", 1}, "GATE PASS", "gate").has_value());
        CHECK(writeArtefact(run, artefact::ownerRequirements, {"app"}, "keep it small", "daemon").has_value());
        CHECK(RunArtefacts::load(run, "app").passes(artefact::gateText, "app") == std::vector<int>({1, 2}));
        CHECK(withdrawNode(run, "app", "daemon", "retried").has_value());
        CHECK(RunArtefacts::load(run).passes(artefact::gateText, "app").empty() && RunArtefacts::load(run).passes(artefact::gateText, "dev-app") == std::vector<int>{1});
        CHECK_EQ(readArtefact(run, artefact::ownerRequirements, {"app"}), std::string{"keep it small"});
        // A run from before the record is refused by name, and its files are not read as if they were one; a run handed only a plan is not such a run.
        const fs::path older = makeTempDir("run-artefacts-older"), handed = makeTempDir("run-artefacts-handed");
        const auto put = [](const fs::path& at, const std::string& text) { fs::create_directories(at.parent_path()); std::ofstream(at, std::ios::binary) << text; };
        put(older / "plan.json", "{}");
        CHECK(checkRecorded(older).empty());
        put(older / artefactPath(artefact::gateText, {"app", 1}), "GATE FAIL: 1 of 3 tests failed");
        CHECK(checkRecorded(older).contains(older.string()) && checkRecorded(older).contains("run the workflow again"));
        CHECK(readArtefact(older, artefact::gateText, {"app", 1}).empty() && !fs::exists(older / "store"));
        put(handed / "nodes" / "app" / "accepted" / "a.js", "let a;");   // how accepted work was kept then
        CHECK(!checkRecorded(handed).empty() && !hasAccepted(handed, "app"));
        CHECK(writeArtefact(handed, artefact::plan, {}, "{}", "daemon").has_value() && checkRecorded(handed).empty() && checkRecorded(run).empty());
        for (const fs::path& done : {run, blocked, older, handed}) fs::remove_all(done);
    }

    std::error_code ec;
    fs::remove_all(root, ec);
    return finish();
}
