#include "check.hpp"
#include "e2e.hpp"
#include "recorded.hpp"

#include "sub0canvas/inbox.hpp"
#include "sub0squad/job_store.hpp"
#include "sub0squad/orchestration_layer.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0squad/workflow.hpp"

#include <filesystem>
#include <fstream>
#include <string>

namespace {
/// The layer synced into `file` by a writer of its own, as the daemon syncs into its writer: the events the store then holds.
long syncLayer(const std::filesystem::path& file, const sub0squad::WorkflowRecord& wf, const sub0squad::JobStore& jobs, std::uint64_t lastJournalSeq)
{
    std::filesystem::create_directories(file.parent_path());
    sub0squad::RunStoreWriter writer(file, wf.id, "daemon");
    (void)sub0squad::syncOrchestrationStore(writer, wf, jobs, lastJournalSeq);
    return static_cast<long>(writer.store().events().size());
}
}  // namespace

namespace fs = std::filesystem;

namespace {

bool hasLink(const sub0canvas::StoredItem* item, std::string_view kind, std::string_view key)
{
    if (!item) return false;
    for (const auto& lk : item->links)
        if (lk.kind == kind && lk.key == key) return true;
    return false;
}

}  // namespace

int main(int argc, char** argv)
{
    {   // 1. Multi-item orchestration + runs projection with file anchors, journal linkage, and partOf/blocks links.
        const fs::path dir = makeTempDir("sub0squad-backbone-proj");
        const fs::path orchFile = dir / "store" / "orchestration.ndjson";

        sub0squad::WorkflowRecord wf;
        wf.id = "w-000001";
        wf.spec.task = "calc";
        wf.spec.agent = "mock";
        wf.spec.sandboxDir = dir.string();
        wf.state = sub0squad::WorkflowState::running;

        sub0squad::Plan p;
        sub0squad::WorkItem a;
        a.id = "a";
        a.title = "lexer";
        a.files = {"src/a.cpp"};
        sub0squad::WorkItem b;
        b.id = "b";
        b.title = "parser";
        b.deps = {"a"};
        b.files = {"src/b.cpp"};
        p.items = {a, b};
        wf.plan = p;

        sub0squad::JobStore jobs;
        {   // F2/SQ4: a raised concern and a design deficiency reach the `concerns` layer, linked `about` their work item.
            recorded::put(dir / "nodes" / "b" / "pass-1" / "concerns.md",
                "## CONCERN: spec-gap  (tester, turn 2)\n\nThe parser never says what unary minus binds to.\n\n"
                "## CONCERN: no-kind  (agent, turn 3)\n\nSecond one.\n\n");
            recorded::put(dir / "design-deficiencies.txt", "a: stopped-by-guard design.maxDepth 4\n");
        }
        sub0squad::JobSpec jsA;
        jsA.argv = {"mock-worker"};
        jsA.tool = "mock-agent";
        jsA.workflow = "w-000001";
        jsA.item = "a";
        jsA.role = "agent";
        sub0squad::JobSpec jsB;
        jsB.argv = {"mock-worker"};
        jsB.tool = "mock-agent";
        jsB.workflow = "w-000001";
        jsB.item = "b";
        jsB.role = "agent";
        jobs.apply({1, 100.0, "jobSubmitted", sub0squad::journalbody::submitted("j-000001", jsA)});
        jobs.apply({2, 101.0, "jobSubmitted", sub0squad::journalbody::submitted("j-000002", jsB)});
        CHECK_EQ(jobs.jobs().size(), 2u);

        const long n1 = syncLayer(orchFile, wf, jobs, 12);
        CHECK(n1 >= 5L);  // runs + 2 orchestration items + 2 partOf + blocks(a->b)
        const long n2 = syncLayer(orchFile, wf, jobs, 12);
        CHECK_EQ(n1, n2);

        const auto loaded = sub0squad::loadRunStore(dir / "store");
        const auto* runItem = loaded.store.state().find("w-000001");
        const auto* itemA = loaded.store.state().find("a");
        const auto* itemB = loaded.store.state().find("b");
        CHECK(runItem != nullptr && runItem->item.layer == "runs");
        if (runItem) CHECK(runItem->data.find("\"lastJournalSeq\":12") != std::string::npos);
        CHECK(itemA != nullptr && !itemA->item.anchors.empty() && itemA->item.anchors[0].path == "src/a.cpp");
        if (itemA) CHECK(itemA->data.find("\"j-000001\"") != std::string::npos);
        CHECK(itemB != nullptr && !itemB->item.anchors.empty() && itemB->item.anchors[0].path == "src/b.cpp");
        CHECK(hasLink(itemA, "partOf", "w-000001"));
        CHECK(hasLink(itemB, "partOf", "w-000001"));
        CHECK(hasLink(itemA, "blocks", "b"));
        {
            const auto* c0 = loaded.store.state().find("concern:b:pass-1:0");
            const auto* c1 = loaded.store.state().find("concern:b:pass-1:1");
            const auto* d0 = loaded.store.state().find("deficiency:0");
            CHECK(c0 != nullptr && c0->item.layer == "concerns" && c0->item.kind == "concern" && c0->item.title == "b: spec-gap");
            if (c0) CHECK(c0->item.detail == "The parser never says what unary minus binds to." && c0->data.find("\"raisedBy\":\"tester, turn 2\"") != std::string::npos);
            CHECK(c1 != nullptr && c1->item.detail == "Second one.");
            CHECK(d0 != nullptr && d0->item.kind == "deficiency" && d0->item.detail == "stopped-by-guard design.maxDepth 4");
            CHECK(hasLink(c0, "about", "b"));
            CHECK(hasLink(d0, "about", "a"));
        }
        // The journal head changes on unrelated events. A new head must not republish every node.
        const long n3 = syncLayer(orchFile, wf, jobs, 13);
        CHECK_EQ(n3, n2 + 1);  // the run summary alone carries the latest workflow sequence
        jobs.apply({14, 102.0, "jobSubmitted", sub0squad::journalbody::submitted("j-000003", jsA)});
        const long n4 = syncLayer(orchFile, wf, jobs, 14);
        CHECK_EQ(n4, n3 + 2);  // the run summary and the node with the additional job
        const auto after = sub0squad::loadRunStore(dir / "store");
        const auto* changedA = after.store.state().find("a");
        const auto* unchangedB = after.store.state().find("b");
        CHECK(changedA && changedA->data.find("\"lastJournalSeq\":14") != std::string::npos);
        CHECK(unchangedB && unchangedB->data.find("\"lastJournalSeq\":12") != std::string::npos);
        ++wf.plan->items.front().rev;
        CHECK_EQ(syncLayer(orchFile, wf, jobs, 15), n4 + 2);
        removeTree(dir);
    }

    if (argc >= 2) {  // 2. Live daemon B4 test: incremental orchestration projection + daemon-scheduler inbox subscription/ack.
        const std::string exe = argv[1];
        e2e::Squad sq(exe, "sub0squad-backbone-daemon");
        sq.startDaemon(2);

        const auto d = sq.cli({"do", "custom backbone test", "--agent", "mock", "--defaults"}, true);
        CHECK_EQ(d.exitCode, 0);

        const fs::path wfDir = sq.home() / "state" / "workflows" / "w-000001";
        const fs::path storeDir = wfDir / "store";

        // Drop an external worker segment while w-000001 is awaitingPlan so daemon-scheduler observes a cross-segment frontier once supplied.
        {
            sub0squad::RunStoreWriter workerSeg(sub0squad::RunStoreWriter::segmentPath(storeDir, "ext-worker"), "w-000001", "ext-worker");
            sub0canvas::ItemInput ii;
            ii.item.layer = "control";
            ii.item.key = "note-from-segment";
            ii.item.kind = "turn";
            ii.item.title = "worker ping";
            ii.item.detail = "segment notification";
            CHECK(workerSeg.putItem("control", "ext-worker", ii).has_value());
        }

        // A second workflow advances the daemon while the first awaits its plan.
        const auto calc = sq.cli({"do", "build a calculator", "--agent", "mock", "--defaults"}, true);
        CHECK_EQ(calc.exitCode, 0);

        const fs::path calcStoreDir = sq.home() / "state" / "workflows" / "w-000002" / "store";
        for (int i = 0; i < 300; ++i) {
            const auto st = sq.cli({"project", "status", "w-000002", "--json"});
            if (st.out.find("\"state\":\"succeeded\"") != std::string::npos || st.out.find("\"state\":\"failed\"") != std::string::npos) break;
            e2e::sleepMs(50);
        }

        // The completed workflow has acknowledged its own orchestration events.
        CHECK(fs::exists(calcStoreDir / "manifest.json"));
        CHECK(fs::exists(calcStoreDir / "orchestration.ndjson"));

        const auto loaded2 = sub0squad::loadRunStore(calcStoreDir);
        const auto* sub = sub0canvas::findSubscription(loaded2.store, "daemon-scheduler");
        CHECK(sub != nullptr);
        CHECK(sub0canvas::findSubscription(loaded2.store, "daemon-scheduler")->seen.seen({"squad", "daemon"}) > 0);
        CHECK(loaded2.store.state().find("w-000002") != nullptr);

        sub0canvas::InboxReader reader2(loaded2.store);
        const auto ib2 = reader2.inbox("daemon-scheduler");
        CHECK(ib2.has_value());
        CHECK(ib2->events.empty());  // already acknowledged incrementally by advanceWorkflows()

        // The external segment of the first workflow must also have been acknowledged.
        CHECK(fs::exists(storeDir / "manifest.json"));
        CHECK(fs::exists(storeDir / "orchestration.ndjson"));

        const auto loaded1 = sub0squad::loadRunStore(storeDir);
        const auto* externalSub = sub0canvas::findSubscription(loaded1.store, "daemon-scheduler");
        CHECK(externalSub != nullptr);
        CHECK(externalSub && externalSub->seen.seen({"squad", "ext-worker"}) ==
            loaded1.store.frontier().seen({"squad", "ext-worker"}));
        CHECK(loaded1.store.frontier().seen({"squad", "ext-worker"}) > 0);

        sq.stopDaemon();
    }

    return finish();
}
