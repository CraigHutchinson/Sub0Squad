#include "check.hpp"

#include "sub0squad/harness_diagnostics.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/record_check.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0squad/stance.hpp"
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
    const auto accepting = [&](const std::string& text) { CHECK(writeArtefact(run, artefact::acceptance, {"app"}, marker(text), "gate").has_value()); };
    accepting("one\n");
    CHECK(checkRecord(run).empty());
    CHECK(amendAccepted(run, "app", "a.js", "two\n", "validator").has_value());   // a later repair: the log says who made it
    CHECK(checkRecord(run).empty());

    put(run / "plan.json", "{\"edited\":1}");   // a writer that went round the record
    CHECK(names("plan.json", "planning/plan@r1"));
    CHECK(writeArtefact(run, artefact::plan, {}, "{\"edited\":1}", "daemon").has_value());
    CHECK(checkRecord(run).empty());

    accepting("never\n");
    CHECK(names("nodes/app/accepted.json", "never accepted"));
    CHECK(withdrawArtefact(run, artefact::acceptance, {"app"}, "daemon", "the node is retried").has_value());   // begun again: its accepted files stand till the next
    CHECK(checkRecord(run).empty());
    CHECK(accept(run, "stray", {{"b.js", "b\n"}}, "stray").has_value());
    CHECK(names("nodes/stray/accepted.files", "no acceptance"));
    fs::remove_all(layout.nodeDir("stray"));
    accepting("one\n");
    put(acceptedList(run, "app"), storeBody(run / "store", "three\n") + "\ta.js\n");
    CHECK(names("nodes/app/accepted.files", "edit log"));
    CHECK(accept(run, "app", {{"a.js", "one\n"}}, "app").has_value());

    CHECK(recordConcerns(run, "app", 1, "app", 1, {{"wrong", "the interface has no reset"}}));   // the layer is made of them by the daemon, which has not seen this one
    CHECK(names("nodes/app/pass-1/concerns.md", "concerns layer"));

    const auto faults = checkRecord(run);
    CHECK_EQ(faults.size(), std::size_t{1});
    CHECK(reportRecordFaults(run, faults));
    const auto groups = harnessReportGroups(run);
    CHECK(groups.size() == 1 && groups[0].source == "harness" && groups[0].category == "contradictory");

    fs::remove_all(run);
    return finish();
}
