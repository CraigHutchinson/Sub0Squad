#include "check.hpp"

#include "sub0squad/harness_diagnostics.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/record_check.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0canvas/content_id.hpp"
#include "sub0platform/file.hpp"

#include <algorithm>
#include <filesystem>

namespace fs = std::filesystem;
using namespace sub0squad;

int main()
{
    const fs::path run = makeTempDir("record-check");
    const WorkflowLayout layout{run};
    const auto put = [](const fs::path& at, const std::string& text) { CHECK(sub0platform::writeFile(at, text).has_value()); };
    const auto names = [&](std::string_view path, std::string_view text) {
        const auto faults = checkRecord(run);
        return std::ranges::any_of(faults, [&](const RecordFault& f) { return f.path == path && f.text.contains(text); });
    };
    const auto marker = [](const std::string& text) { return R"({"item":"app","files":[{"path":"a.js","textId":")" + sub0canvas::contentId(text) + R"("}]})"; };

    CHECK(writeArtefact(run, artefact::plan, {}, "{}", "planner").has_value());
    CHECK(accept(run, "app", {{"a.js", "one\n"}}, "app").has_value());
    put(layout.nodeDir("app") / "accepted.json", marker("one\n"));
    CHECK(checkRecord(run).empty());
    CHECK(amendAccepted(run, "app", "a.js", "two\n", "validator").has_value());   // a later repair: the log says who made it
    CHECK(checkRecord(run).empty());

    put(run / "plan.json", "{\"edited\":1}");   // a writer that went round the record
    CHECK(names("plan.json", "planning/plan@r1"));
    CHECK(writeArtefact(run, artefact::plan, {}, "{\"edited\":1}", "daemon").has_value());
    CHECK(checkRecord(run).empty());

    put(layout.nodeDir("app") / "accepted.json", marker("never\n"));
    CHECK(names("nodes/app/accepted.json", "never accepted"));
    fs::remove(layout.nodeDir("app") / "accepted.json");
    CHECK(names("nodes/app/accepted.files", "no acceptance"));
    put(layout.nodeDir("app") / "accepted.json", marker("one\n"));
    put(acceptedList(run, "app"), storeBody(run / "store", "three\n") + "\ta.js\n");
    CHECK(names("nodes/app/accepted.files", "edit log"));
    CHECK(accept(run, "app", {{"a.js", "one\n"}}, "app").has_value());

    put(layout.passDir("app", 1) / "concerns.md", "## CONCERN: wrong  (app, turn 1)\nthe interface has no reset\n");
    CHECK(names("nodes/app/pass-1/concerns.md", "concerns layer"));

    const auto faults = checkRecord(run);
    CHECK_EQ(faults.size(), std::size_t{1});
    CHECK(reportRecordFaults(run, faults));
    const auto groups = harnessReportGroups(run);
    CHECK(groups.size() == 1 && groups[0].source == "harness" && groups[0].category == "contradictory");

    fs::remove_all(run);
    return finish();
}
