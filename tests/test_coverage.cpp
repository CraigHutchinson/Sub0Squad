// `run coverage` (GW16): a saved run's model calls (the `calls.ndjson` records) and the ones no canvas node reaches (no `control` transcript item in the
// workflow store). Report only.
#include "check.hpp"
#include "sub0squad/coverage.hpp"
#include "sub0squad/run_store.hpp"

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

static void put(const fs::path& p, const std::string& text)
{
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}

int main()
{
    const fs::path root = fs::temp_directory_path() / "sub0squad-coverage-test";
    fs::remove_all(root);
    put(root / "workflows/w-1/planner/calls.ndjson", "{\"schema\":\"call-1\",\"turn\":1}\n");
    put(root / "workflows/w-1/items/a/attempt-1/calls.ndjson", "{\"schema\":\"call-1\",\"turn\":0}\n{\"schema\":\"call-1\",\"turn\":1}\n");
    put(root / "workflows/w-1/items/a/attempt-1/conversation.md", "not a call");
    put(root / "journal/j.ndjson", "{}\n{}\n");
    put(root / "jobs/j-1.json", "{}");
    const auto before = sub0squad::coverageOf(root);
    CHECK_EQ(before.calls, 3);
    CHECK_EQ(before.reached, 0);
    CHECK_EQ(before.unaccounted.size(), 3u);
    CHECK_EQ(before.jobs, 1);
    // the journal directory's own lines are counted when the folder is named `journal`
    CHECK_EQ(before.journalRecords, 2);
    CHECK(sub0squad::coverageText(before).find("unaccounted: workflows/w-1/planner/calls.ndjson:1") != std::string::npos);
    {   // Unified workflow store (`<wf>/store/segments/`): planner and attempt calls reached by control layer items.
        const fs::path wf = root / "workflows/w-3";
        {
            sub0squad::RunStoreWriter pw(sub0squad::RunStoreWriter::segmentPath(wf / "store", "planner"), "w-3", "planner");
            sub0canvas::ItemInput in;
            in.item = {"control", 0, "transcript", "planner", "ok", {}, "call/planner/a1/t1"};
            CHECK(pw.putItem("control", "squad-agent", in).has_value());
        }
        {
            sub0squad::RunStoreWriter iw(sub0squad::RunStoreWriter::segmentPath(wf / "store", "item-x-a1"), "w-3", "item-x-a1");
            sub0canvas::ItemInput in;
            in.item = {"control", 0, "transcript", "x", "ok", {}, "call/x/a1/t0"};
            CHECK(iw.putItem("control", "squad-agent", in).has_value());
        }
        const auto unified = sub0squad::coverageOf(wf);
        CHECK_EQ(unified.calls, 2);
        CHECK_EQ(unified.reached, 2);
        CHECK(unified.unaccounted.empty());
    }
    {   // Unified-store-only workflow: calls.ndjson matched one-to-one against store `control` transcript items.
        const fs::path wf = root / "workflows/w-4";
        put(wf / "planner/calls.ndjson", "{\"schema\":\"call-1\",\"turn\":1}\n");
        put(wf / "items/z/attempt-1/calls.ndjson", "{\"schema\":\"call-1\",\"turn\":0}\n{\"schema\":\"call-1\",\"turn\":1}\n");
        {
            sub0squad::RunStoreWriter pw(sub0squad::RunStoreWriter::segmentPath(wf / "store", "planner"), "w-4", "planner");
            sub0canvas::ItemInput in;
            in.item = {"control", 0, "transcript", "planner", "ok", {}, "call/planner/a1/t1"};
            CHECK(pw.putItem("control", "squad-agent", in).has_value());
        }
        {
            sub0squad::RunStoreWriter iw(sub0squad::RunStoreWriter::segmentPath(wf / "store", "item-z-a1"), "w-4", "item-z-a1");
            sub0canvas::ItemInput in;
            in.item = {"control", 0, "transcript", "z t0", "ok", {}, "call/z/a1/t0"};
            CHECK(iw.putItem("control", "squad-agent", in).has_value());
        }
        // Only 1 control transcript item for z while calls.ndjson has 2 calls -> 1 reached, 1 unaccounted.
        const auto partial = sub0squad::coverageOf(wf);
        CHECK_EQ(partial.calls, 3);
        CHECK_EQ(partial.reached, 2);
        CHECK_EQ(partial.unaccounted.size(), 1u);
        {
            sub0squad::RunStoreWriter iw(sub0squad::RunStoreWriter::segmentPath(wf / "store", "item-z-a1"), "w-4", "item-z-a1");
            sub0canvas::ItemInput in;
            in.item = {"control", 0, "transcript", "z t1", "ok", {}, "call/z/a1/t1"};
            CHECK(iw.putItem("control", "squad-agent", in).has_value());
        }
        const auto full = sub0squad::coverageOf(wf);
        CHECK_EQ(full.calls, 3);
        CHECK_EQ(full.reached, 3);
        CHECK(full.unaccounted.empty());
    }
    {   // The live layout alone (L1 proof): call records and store transcripts, no reply file, no `store/events.ndjson`.
        const fs::path wf = root / "workflows/w-5";
        put(wf / "planner/calls.ndjson", "{\"schema\":\"call-1\",\"turn\":1}\n");
        put(wf / "items/q/attempt-1/calls.ndjson", "{\"schema\":\"call-1\",\"turn\":0}\n{\"schema\":\"call-1\",\"turn\":1}\n");
        const auto putTranscript = [&](const std::string& segment, const std::string& key) {
            sub0squad::RunStoreWriter w(sub0squad::RunStoreWriter::segmentPath(wf / "store", segment), "w-5", segment);
            sub0canvas::ItemInput in;
            in.item = {"control", 0, "transcript", segment, "ok", {}, key};
            CHECK(w.putItem("control", "squad-agent", in).has_value());
        };
        putTranscript("planner", "call/planner/a1/t1");
        putTranscript("item-q-a1", "call/q/a1/t0");
        putTranscript("item-q-a1", "call/q/a1/t1");
        const auto live = sub0squad::coverageOf(wf);
        CHECK_EQ(live.calls, 3);
        CHECK_EQ(live.reached, 3);
        CHECK(live.unaccounted.empty());
        // a store transcript in a bucket with no call record (an architect or designer call) is a reached call
        putTranscript("architect", "call/architect/a1/t0");
        const auto stored = sub0squad::coverageOf(wf);
        CHECK_EQ(stored.calls, 4);
        CHECK_EQ(stored.reached, 4);
        CHECK(stored.unaccounted.empty());
        // a call record with no transcript is unaccounted, by the record's own line
        put(wf / "items/r/attempt-1/calls.ndjson", "{\"schema\":\"call-1\",\"turn\":0}\n");
        const auto lost = sub0squad::coverageOf(wf);
        CHECK_EQ(lost.calls, 5);
        CHECK_EQ(lost.reached, 4);
        CHECK_EQ(lost.unaccounted.size(), 1u);
        CHECK(sub0squad::coverageText(lost).find("items/r/attempt-1/calls.ndjson:1") != std::string::npos);
    }
    CHECK_EQ(sub0squad::coverageOf(root / "missing").calls, 0);
    fs::remove_all(root);
    return finish();
}
