// `run coverage` (GW16): a saved run's model calls and the ones no canvas node reaches. Report only; today nothing writes a control layer, so every call is
// unaccounted, and a run that has one in an attempt's store counts that attempt's calls as reached.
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
    put(root / "workflows/w-1/planner/turn-1.txt", "plan");
    put(root / "workflows/w-1/planner/turn-2-read-1.txt", "read");
    put(root / "workflows/w-1/items/a/attempt-1/reply-1.txt", "x");
    put(root / "workflows/w-1/items/a/attempt-1/reply-2.txt", "y");
    put(root / "workflows/w-1/items/a/attempt-1/conversation.md", "not a call");
    put(root / "journal/j.ndjson", "{}\n{}\n");
    put(root / "jobs/j-1.json", "{}");
    const auto before = sub0squad::coverageOf(root);
    CHECK_EQ(before.calls, 4);
    CHECK_EQ(before.reached, 0);
    CHECK_EQ(before.unaccounted.size(), 4u);
    CHECK_EQ(before.jobs, 1);
    // the journal directory's own lines are counted when the folder is named `journal`
    CHECK_EQ(before.journalRecords, 2);
    // an attempt that has a control layer in its store: its two calls are reached
    put(root / "workflows/w-1/items/a/attempt-1/store/events.ndjson", "{\"layer\":\"control\"}\n");
    const auto after = sub0squad::coverageOf(root);
    CHECK_EQ(after.calls, 4);
    CHECK_EQ(after.reached, 2);
    CHECK_EQ(after.unaccounted.size(), 2u);
    CHECK(sub0squad::coverageText(after).find("unaccounted: workflows/w-1/planner/turn-1.txt") != std::string::npos);
    {   // D3: an attempt with call records counts its records, and a reply file beyond them is a call with no record
        const fs::path rec = root / "workflows/w-2/items/b/attempt-1";
        put(rec / "calls.ndjson", R"({"schema":"call-1","turn":1})" "\n" R"({"schema":"call-1","turn":2})" "\n");
        put(rec / "reply-1.txt", "a");
        put(rec / "reply-2.txt", "b");
        const auto same = sub0squad::coverageOf(root);
        CHECK_EQ(same.calls, after.calls + 2);                         // two records, two reply files: two calls, not four
        put(rec / "reply-3.txt", "c");
        const auto extra = sub0squad::coverageOf(root);
        CHECK_EQ(extra.calls, after.calls + 3);
        CHECK(sub0squad::coverageText(extra).find("reply-3.txt (no call record)") != std::string::npos);
        CHECK(sub0squad::coverageText(extra).find("calls.ndjson:2") != std::string::npos);
        put(rec / "reply-10.txt", "d");                                 // the unrecorded ones are the last by turn number, not by name or listing order
        const std::string ten = sub0squad::coverageText(sub0squad::coverageOf(root));
        CHECK(ten.find("reply-10.txt (no call record)") != std::string::npos && ten.find("reply-3.txt (no call record)") != std::string::npos);
        CHECK(ten.find("reply-2.txt (no call record)") == std::string::npos);
    }
    {   // Unified workflow store (`<wf>/store/segments/`): planner and attempt calls reached by control layer items.
        const fs::path wf = root / "workflows/w-3";
        put(wf / "planner/turn-1.txt", "p1");
        put(wf / "items/x/attempt-1/reply-1.txt", "x1");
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
    {   // Unified-store-only workflow (zero legacy reply-*.txt / turn-*.txt files): calls.ndjson matched one-to-one against store `control` transcript items.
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
