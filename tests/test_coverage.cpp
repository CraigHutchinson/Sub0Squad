// `run coverage` (GW16): a saved run's model calls and the ones no canvas node reaches. Report only; today nothing writes a control layer, so every call is
// unaccounted, and a run that has one in an attempt's store counts that attempt's calls as reached.
#include "check.hpp"
#include "sub0squad/coverage.hpp"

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
    CHECK_EQ(sub0squad::coverageOf(root / "missing").calls, 0);
    fs::remove_all(root);
    return finish();
}
