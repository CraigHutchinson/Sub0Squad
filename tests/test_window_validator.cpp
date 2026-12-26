// The validator over a product with windows (cpp/qt-app@1), its model a fake engine: the audit is asked in the words of a window and answers with a journey, the
// drive finds by keyboard what the product's own tests do not try, the repair is shown that report, and the product passes when it is driven again. Needs Qt 6.
#include "fake_engine.hpp"
#include "kit_run.hpp"
#include "sub0platform/file.hpp"
#include "sub0squad/runner.hpp"
#include "sub0squad/sandbox.hpp"
#include "sub0squad/validator.hpp"

using namespace sub0squad;
namespace fs = std::filesystem;

int main()
{
    registerBuiltinRunners();
    const KitManifest& kit = builtinKit("cpp/qt-app@1");
    if (const auto missing = findRunner(kit.runner)->probe(kit); !missing.empty()) {
        std::printf("not tested: %s; %s\n", missing.front().message.c_str(), missing.front().hint.c_str());
        return finish();
    }
    const fs::path d = makeTempDir("window-validator");
    CHECK_EQ(runMockPlanner({"--task", "counter-qt", "--out", (d / "plan.json").string()}), 0);
    adoptKits(d);
    for (const char* item : {"test-counter-window", "dev-counter-window"}) {
        CHECK_EQ(runMockAgent({"--workflow-dir", d.string(), "--item", item, "--tier", "local", "--attempt", "1", "--delay-ms", "0"}), 0);
        CHECK_EQ(kitGateCode({"--workflow-dir", d.string(), "--item", item, "--attempt", "1"}), 0);
    }
    CHECK_EQ(runKitIntegrate({"--workflow-dir", d.string()}), 0);
    const fs::path source = d / "product/src/counter_window.cpp";
    std::string text = sub0platform::readFileText(source);
    const auto at = text.find("\"&Reset\"");   // its key is lost, and no test of the product presses it
    CHECK(at != std::string::npos);
    if (at == std::string::npos) return finish();
    CHECK(sub0platform::writeFile(source, text.replace(at, 8, "\"Reset\"")).has_value());

    std::string audited, repaired;
    int images = 0;
    fake::Engine engine([&](const fake::Request& r, int) -> fake::Reply {
        const std::string all = r.all();
        if (all.contains("VISUAL & UX REVIEWER")) { images = r.images; return {"VISUAL_VERDICT: pass\n"}; }
        if (all.contains("REPAIR ENGINEER")) {
            repaired = all;
            return {"=== EDIT: src/counter_window.cpp ===\n<<<<<<< SEARCH\nnew QPushButton(\"Reset\")\n=======\nnew QPushButton(\"&Reset\")\n>>>>>>> REPLACE\n=== END EDIT ===\n"};
        }
        if (!all.contains("TEST AUDITOR")) return {"NOTHING TO CORRECT: the request asks for the key\n"};
        audited = all;
        return {"=== FILE: project-checks.json ===\n{\"schema\":\"project-checks-1\",\"visualRubric\":[\"the count is legible\"],\"journeys\":[{\"id\":\"reset-by-key\",\"steps\":"
                "[{\"action\":\"click\",\"selector\":\"add\"},{\"action\":\"press\",\"key\":\"Alt+R\"}],\"expect\":{\"domTextContains\":[{\"selector\":\"count\",\"text\":\"0\"}],\"maxErrors\":0}}]}\n"
                "=== END FILE ===\n"};
    });
    CHECK_EQ(runLlmValidator({"--workflow-dir", d.string(), "--request", "A window that counts, with a key for each button", "--engine", engine.profile() + ",ctx=65536",
                              "--validation-rounds", "1", "--repair-attempts", "2"}), 0);
    CHECK(audited.contains("`window::show`") && audited.contains("objectName") && !audited.contains("openPage") && !audited.contains("index.html"));
    if (!repaired.contains("step 2: press")) std::fprintf(stderr, "%s\n", repaired.c_str());
    CHECK(repaired.contains("# Window Drive Report") && repaired.contains("check reset-by-key: FAIL (text missing: 0 in count (it shows \"1\")") && repaired.contains("step 2: press \"Alt+R\""));
    CHECK(images > 0);
    CHECK(sub0platform::readFileText(source).contains("\"&Reset\""));
    const std::string report = sub0platform::readFileText(d / "validation-report.md"), drive = sub0platform::readFileText(d / "drive.txt");
    if (!report.contains("window drive: PASS") || !drive.contains("check reset-by-key: PASS")) std::fprintf(stderr, "%s\n%s\n", report.c_str(), drive.c_str());
    CHECK(report.contains("window drive: PASS") && report.contains("## Final Window Drive Validation") && drive.contains("check reset-by-key: PASS"));
    removeTree(d);
    return finish();
}
