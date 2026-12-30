// The window kit (cpp/qt-app@1) through the `ctest` runner: what a file is compiled with comes from the project's own build, a project of Q_OBJECT classes links,
// its tests click and type in a real window, and the drive opens the delivered program and reports in the page drive's words (drive_report.hpp): a journey
// that holds, one that fails with its trace, a dialog with a loop of its own, a program that crashes, stops answering, ends or opens nothing; and NOT CHECKED,
// never a pass, when the program could not be driven. What needs no Qt (where it is looked for, the words for a window, the prompts' fields) always runs.
#include "kit_run.hpp"
#include "runner_workspace.hpp"
#include "sub0platform/file.hpp"
#include "sub0platform/proc.hpp"
#include "sub0platform/process.hpp"
#include "sub0squad/drive_report.hpp"
#include "sub0squad/fixtures.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/sandbox.hpp"
#include "sub0squad/surface.hpp"
#include "sub0squad/triage.hpp"

#include <algorithm>

using namespace sub0squad;
using namespace std::chrono_literals;
namespace fs = std::filesystem;

namespace {

/// The variable as it was, when this goes.
struct Setting
{
    Setting(std::string name, const std::string& value) : name_(std::move(name)), was_(sub0platform::getEnvironment(name_)) { sub0platform::setEnvironment(name_, value); }
    ~Setting() { if (was_) sub0platform::setEnvironment(name_, *was_); else sub0platform::unsetEnvironment(name_); }
    Setting(const Setting&) = delete;
    Setting& operator=(const Setting&) = delete;

private:
    std::string name_;
    std::optional<std::string> was_;
};

/// The counter fixture's project: its plan's scaffold, then its reference files.
struct CounterWorkspace : KitWorkspace
{
    explicit CounterWorkspace(const char* tag, bool written = true) : KitWorkspace("cpp/qt-app@1", tag)
    {
        const KitFixture* fixture = findFixture("counter-qt");
        CHECK(fixture != nullptr);
        if (!fixture) return;
        const auto plan = Plan::fromJson(fixture->plan);
        CHECK(plan.has_value());
        if (!plan) return;
        for (const PlanFile& f : plan->scaffold) put(f.path, f.content);
        if (written)
            for (const char* path : {"src/counter_window.cpp", "src/main.cpp", "tests/counter_window.test.cpp"}) put(path, fixture->file(path, false));
    }

    /// The window's source with `from` as `to`.
    void change(const std::string& from, const std::string& to) const
    {
        std::string text = sub0platform::readFileText(root / "src/counter_window.cpp");
        const auto at = text.find(from);
        CHECK(at != std::string::npos);
        if (at != std::string::npos) text.replace(at, from.size(), to);
        put("src/counter_window.cpp", text);
    }

    /// What the drive says of the project with these journeys ("": no checks file).
    [[nodiscard]] std::string driven(const std::string& journeys) const
    {
        std::error_code ec;
        fs::remove(root / "project-checks.json", ec);
        if (!journeys.empty()) put("project-checks.json", R"({"schema":"project-checks-1","journeys":)" + journeys + "}\n");
        RunRequest req = request();
        req.drive = true;
        req.perCheck = 15s;
        const Delivery done = runner->deliver(req);
        if (!done.ok) std::fprintf(stderr, "%s: %s\n%s\n", done.failed.c_str(), done.problems.empty() ? "" : done.problems.front().message.c_str(), done.buildLog.c_str());
        CHECK(done.ok);
        CHECK(done.program("start") == nullptr);   // the drive starts it
        return done.driven;
    }
};

/// Report `what` when `text` does not hold `part`, with the text.
void holds(const std::string& text, std::string_view part, const char* what)
{
    if (!text.contains(part)) std::fprintf(stderr, "%s: '%s' is not in:\n%s\n", what, std::string{part}.c_str(), text.c_str());
    CHECK(text.contains(part));
}

void checkWithoutQt()
{
    const KitManifest& kit = builtinKit("cpp/qt-app@1");
    const Surface *window = surfaceOf(kit), *page = surfaceOf(builtinKit("web/app@1"));
    CHECK(window && window->kind == Surface::Kind::window && window->entryFile == "src/main.cpp" && window->driveWord() == "window");
    CHECK(page && page->kind == Surface::Kind::page && page->entryFile == "index.html" && surfaceOf(builtinKit("web/3d@1")) == page);
    CHECK(surfaceOf(builtinKit("cpp/app@1")) == nullptr && surfaceOf(builtinKit("web/library@1")) == nullptr);

    // The prompt that asks for the journeys of a window names exactly the fields its drive reads, and no page's.
    const std::string steps = renderPrompt("validator/journey-steps", surfaceValues(kit));
    const auto from = steps.find("`expect` fields");
    const std::string fields = from == std::string::npos ? std::string{} : steps.substr(from, steps.find('\n', from) - from);
    for (const auto& [name, shape] : windowExpectFields()) CHECK(fields.contains("`" + name + "`"));
    CHECK(windowExpectFields().size() == static_cast<std::size_t>(std::ranges::count(fields, '`')) / 2 - 2);
    CHECK(!steps.contains("eval") && !steps.contains("canvas") && !steps.contains("browser"));
    for (const char* prompt : {"validator/check-system", "validator/test-audit-system", "validator/repair-system", "validator/visual-review-system"}) {
        const std::string text = renderPrompt(prompt, surfaceValues(kit));
        for (const char* ofPage : {"openPage", "index.html", "Chrome", ".mjs"}) CHECK(!text.contains(ofPage));
    }

    // Where Qt is: the prefix that is named and no other, in each layout an installation has; what is not there is said with what to do.
    const fs::path prefix = makeTempDir("qt-prefix");
    for (const char* lib : {"lib/x86_64-linux-gnu", "lib", "lib64"}) {
        const Setting chosen{"SUB0SQUAD_QT", (prefix / lib).string()};   // a prefix of its own for each
        const auto missing = hostTool("qt6");
        CHECK(!missing && missing.error().cls == FailureClass::toolMissing && missing.error().message.contains("SUB0SQUAD_QT names") && missing.error().hint.contains("SUB0SQUAD_QT"));
        const fs::path config = prefix / lib / lib / "cmake/Qt6/Qt6Config.cmake";
        fs::create_directories(config.parent_path());
        CHECK(sub0platform::writeFile(config, "\n").has_value());
        const auto found = hostTool("qt6");
        CHECK(found && *found == config);
    }
    removeTree(prefix);

    // The words that choose the kit, and those that do not.
    for (const char* request : {"C++ Qt GUI calculator", "Write a tiny calculator as a C++ desktop program with a Qt 6 Widgets GUI, built with CMake: one window with two number fields", "write a Qt calculator in C++", "a desktop to-do list with a window, in C++", "Build a Qt6 widgets text editor"})
        CHECK_EQ(triage(request).projectType, std::string{"cpp/qt-app@1"});
    for (const auto& [request, id] : std::vector<std::pair<const char*, const char*>>{{"write a native c++ calculator", "cpp/app@1"}, {"a C++ command line tool", "cpp/app@1"},
             {"a python program with a desktop gui window", "py/app@1"}, {"a web page with a desktop, windows and a gui", "web/app@1"}})
        CHECK_EQ(triage(request).projectType, std::string{id});
}

void checkBuildAndTests()
{
    const CounterWorkspace ws("window-build");
    const std::vector<std::string> files = {"src/counter_window.cpp", "src/main.cpp", "tests/counter_window.test.cpp"};
    for (const CheckFault& fault : ws.runner->check(ws.request(), files, false)) { std::fprintf(stderr, "%s", fault.output.c_str()); CHECK(false); }

    const Execution done = ws.runner->execute(ws.request({"tests/counter_window.test.cpp"}));
    const RunReport run = reportOf(done, ws.root);
    if (run.leafCount() != 4 || run.leafFailed() != 0) std::fprintf(stderr, "%s\n%s\n", done.buildLog.c_str(), done.programs.empty() ? "" : done.programs.front().proc.output.c_str());
    CHECK(run.leafCount() == 4 && run.leafFailed() == 0);

    ws.put("src/broken.cpp", "#include <QLabel>\nint broken() { QLabel label; return label.nothing(); }\n");
    const auto faults = ws.runner->check(ws.request(), std::vector<std::string>{"src/broken.cpp"}, false);
    CHECK(faults.size() == 1 && faults[0].findings.front().file == "src/broken.cpp" && faults[0].findings.front().line == 2);
    fs::remove(ws.root / "src/broken.cpp");

    // A test is told why its step could not be done, and one that opens a dialog with exec() is not left hanging in it.
    ws.put("tests/steps.test.cpp", R"CPP(#include "helpers/check.hpp"
#include "helpers/window.hpp"
struct Asking : QWidget
{
    Asking()
    {
        auto* layout = new QVBoxLayout(this);
        for (const char* name : {"ask", "off", "gone"}) { auto* b = new QPushButton(name); b->setObjectName(name); layout->addWidget(b); }
        findChild<QPushButton*>("off")->setEnabled(false);
        findChild<QPushButton*>("gone")->hide();
        connect(findChild<QPushButton*>("ask"), &QPushButton::clicked, this, [this] { QMessageBox::information(this, "Asked", "Really?"); });
    }
};
TEST(disabled) { Asking w; window::show(w); window::click("off"); }
TEST(hidden) { Asking w; window::show(w); CHECK(!window::shown("gone")); window::click("gone"); }
TEST(unknown) { Asking w; window::show(w); window::text("nobody"); }
TEST(exec_returns) { Asking w; window::show(w); window::click("ask"); }
)CPP");
    const Execution steps = ws.runner->execute(ws.request({"tests/steps.test.cpp"}));
    const std::string said = steps.programs.empty() ? steps.buildLog : steps.programs.front().proc.output;
    for (const char* why : {"\"off\" cannot be clicked: it is disabled", "\"gone\" cannot be clicked: it is hidden", "no widget is named \"nobody\"", "ask, off, gone", "with exec(), which does not return"})
        holds(said, why, "a step's refusal");
    fs::remove(ws.root / "tests/steps.test.cpp");

    // Packages come from the host's cache and nowhere else: one that is not there fails the build, saying so.
    const fs::path cache = makeTempDir("no-packages");
    {
        const Setting empty{"CPM_SOURCE_CACHE", cache.string()};
        ws.put("cmake/packages.cmake", "CPMAddPackage(\"gh:example/none@1.0\")\n");
        const auto refused = ws.runner->check(ws.request(), std::vector<std::string>{"src/main.cpp"}, false);
        CHECK(refused.size() == 1);
        if (refused.size() == 1) holds(refused[0].excerpt, "package cache holds no", "a package that is not there");
        CHECK(!fs::exists(cache / "cpm"));   // nothing was fetched
        fs::remove(ws.root / "cmake/packages.cmake");
    }
    removeTree(cache);
}

void checkStubsLink()
{
    const CounterWorkspace ws("window-stubs", false);
    const std::vector<std::string> units = {"src/counter_window.cpp", "src/main.cpp"};
    CHECK_EQ(ws.runner->linkFault(ws.request(), units), std::string{});
    ws.put("src/main.cpp", "#include \"counter_window.hpp\"\nvoid nowhere();\nint main() { nowhere(); }\n");
    holds(ws.runner->linkFault(ws.request(), units), "nowhere", "a function nobody defines");
}

void checkDrive()
{
    const CounterWorkspace ws("window-drive");
    const std::string report = ws.driven(R"([
 {"id":"counts","covers":["o1"],"steps":[{"action":"click","selector":"#add"},{"action":"clickText","text":"add"},{"action":"press","key":"+"},{"action":"screenshot","name":"three"}],
  "expect":{"mustShow":["count"],"mustHide":["nobody"],"domTextContains":["Reset",{"selector":"count","text":"3"}],"maxErrors":0}},
 {"id":"goes on","freshPage":false,"steps":[{"action":"press","key":"Alt+R"}],"expect":{"domTextContains":[{"selector":"count","text":"0"}]}},
 {"id":"afresh","steps":[{"action":"click","selector":"add"}],"expect":{"domTextContains":[{"selector":"count","text":"1"}]}},
 {"id":"wrong","covers":["o2"],"steps":[{"action":"click","selector":"add"},{"action":"click","selector":"nobody"},{"action":"eval","js":"1"}],
  "expect":{"domTextContains":[{"selector":"count","text":"7"}],"canvasMustAnimate":true}},
 {"id":"claims","covers":["o3"],"steps":[],"expect":{"maxErrors":0}},
 {"id":"exact","steps":[{"action":"click","selector":"add"},{"action":"press","key":"Tab"}],"expect":{"domTextIs":[{"selector":"count","text":"1"}],"focused":"reset"}},
 {"id":"inexact","steps":[{"action":"click","selector":"add"}],"expect":{"domTextIs":[{"selector":"count","text":""},{"selector":"nobody","text":""},"1"],"focused":"count"}}])");
    const DriveReading seen = readDrive(report);
    CHECK(seen.driven && seen.notChecked.empty() && seen.opened.contains("app (window \"Counter\""));
    CHECK_EQ(seen.journeys.size(), std::size_t{7});
    if (seen.journeys.size() != 7) { std::fprintf(stderr, "%s\n", report.c_str()); return; }
    CHECK(seen.journeys[0].passed && seen.journeys[0].lookedAtPage && seen.journeys[0].covers == std::vector<std::string>{"o1"});
    CHECK_EQ(seen.journeys[0].did, std::string{"click #add, clickText \"add\", press \"+\""});
    holds(seen.journeys[0].held, "count holds \"3\"", "what held");
    holds(seen.journeys[0].held, "nothing matches nobody", "what nothing matched");
    CHECK(seen.journeys[1].passed && seen.journeys[1].id == "goes-on" && seen.journeys[2].passed);
    CHECK(!seen.journeys[3].passed && seen.journeys[4].passed && !seen.journeys[4].lookedAtPage);
    for (const char* line : {"text missing: 7 in count (it shows \"1\")", "click target missing or not reachable: nobody", "step not understood, so not run", "no expect field \"canvasMustAnimate\"",
                             "  step 1: click add", "-> QPushButton#add"})
        holds(report, line, "a failing journey");
    CHECK(seen.journeys[5].passed && !seen.journeys[6].passed);
    CHECK_EQ(seen.journeys[5].held, std::string{"count holds exactly \"1\", reset has the focus"});
    for (const char* line : {"count holds \"1\", not exactly \"\"", "no widget nobody is shown, whose text is to be \"\"", "domTextIs takes {selector, text}", "the focus is on QPushButton#add, not on count"})
        holds(report, line, "what is not exactly so");
    CHECK_EQ(std::string{seen.verdict()}, std::string{"FAIL"});
    for (const char* shot : {"drive.png", "drive-counts.png", "drive-three.png", "drive-wrong.png"}) CHECK(fs::exists(ws.root / shot) && fs::file_size(ws.root / shot) > 100);

    // With nothing to run its buttons are clicked, and it passes as a program that opened and answered.
    const DriveReading opened = readDrive(ws.driven({}));
    CHECK(opened.verdict() == "PASS" && opened.journeys.empty());
    // A file of checks that cannot be read is no file of none.
    holds(ws.driven("7"), "check project-checks: FAIL", "a checks file with no list");
}

void checkFaults()
{
    const CounterWorkspace ws("window-faults");
    const std::string reset = "[this] { parts->set(0); }", journey = R"([{"id":"first","steps":[{"action":"click","selector":"add"},{"action":"click","selector":"reset"},{"action":"click","selector":"add"}],"expect":{"mustShow":["count"]}},
 {"id":"after","steps":[{"action":"click","selector":"add"}],"expect":{"domTextContains":[{"selector":"count","text":"1"}]}}])";
    const auto with = [&](const std::string& body, const std::string& journeys) {
        ws.put("src/counter_window.cpp", findFixture("counter-qt")->file("src/counter_window.cpp", false));
        ws.change(reset, "[this] { " + body + " }");
        ws.change("#include <QLabel>", "#include <QLabel>\n#include <QMessageBox>\n#include <QThread>");
        return ws.driven(journeys);
    };
    // What the program does wrong fails the journey it does it in, with the steps up to there, and the next one starts afresh.
    std::string report = with("int* gone = nullptr; parts->set(*gone);", journey);
    holds(report, "check first: FAIL (the program ", "a crash");
    holds(report, "at: click reset", "where it crashed");
    holds(report, "  step 1: click add", "the trace of a crash");
    holds(report, "check after: PASS", "the journey after a crash");
    CHECK(readDrive(report).verdict() == "FAIL");
    report = with("for (;;) QThread::msleep(100); parts->set(0);", journey);
    holds(report, "check first: FAIL (the program stopped answering", "a window that hangs");
    holds(report, "check after: PASS", "the journey after a hang");
    report = with("QCoreApplication::quit(); parts->set(0);", journey);
    holds(report, "check first: FAIL (the program ended (exit code 0)", "a program that ends");
    // Qt's own complaint is an error of the program.
    report = with("connect(this, SIGNAL(nothing()), this, SLOT(close())); parts->set(0);", journey);
    holds(report, "drive: errors: 1,", "a connection to nothing");
    holds(report, "error: QObject::connect: No such signal", "a connection to nothing");
    // A dialog with a loop of its own is driven like any other window, and what is behind it cannot be clicked.
    report = with("QMessageBox::information(this, \"Asked\", \"Really?\"); parts->set(0);", R"([{"id":"dialog","steps":[{"action":"click","selector":"add"},{"action":"click","selector":"reset"},{"action":"clickText","text":"OK"}],
  "expect":{"domTextContains":[{"selector":"count","text":"0"}]}},{"id":"behind","steps":[{"action":"click","selector":"reset"},{"action":"click","selector":"add"}],"expect":{"domTextContains":["Really?"]}}])");
    holds(report, "check dialog: PASS", "a dialog answered");
    holds(report, "behind the modal dialog \"Asked\"", "a click behind a dialog");

    ws.put("src/main.cpp", "#include <QApplication>\nint main(int argc, char** argv) { QApplication application(argc, argv); return 0; }\n");
    holds(ws.driven({}), "check opens: FAIL (the program ended (exit code 0)", "a program with no window");
    // Nothing was seen of a program the drive could not get into: that is no pass and no fault of the product's.
    ws.put("src/main.cpp", "#include <QThread>\nint main() { QThread::sleep(60); }\n");
    const DriveReading never = readDrive(ws.driven({}));
    CHECK(never.verdict() == "NOT CHECKED" && never.notChecked.contains("never started Qt's application") && never.notChecked.contains("never loaded"));
    fs::remove(ws.root / "src/main.cpp");
    CHECK(readDrive(ws.driven({})).notChecked.contains("no program"));
    ws.put("src/main.cpp", "int main() { return nothing; }\n");
    RunRequest req = ws.request();
    req.drive = true;
    const Delivery unbuilt = ws.runner->deliver(req);
    CHECK(!unbuilt.ok && unbuilt.driven == "drive: not checked: the delivery stopped before it, at 'build'\n");
}

/// The fixture's whole way without a model: the tests fail against the stubs, a defect is refused by name, the product is delivered and driven.
void checkWorkflow()
{
    const fs::path d = makeTempDir("window-run");
    CHECK_EQ(runMockPlanner({"--task", "counter-qt", "--out", (d / "plan.json").string()}), 0);
    adoptKits(d);
    const auto agent = [&](const char* item, const char* attempt, std::vector<std::string> more = {}) {
        more.insert(more.begin(), {"--workflow-dir", d.string(), "--item", item, "--tier", "local", "--attempt", attempt, "--delay-ms", "0"});
        CHECK_EQ(runMockAgent(more), 0);
        return kitGateCode({"--workflow-dir", d.string(), "--item", item, "--attempt", attempt});
    };
    CHECK_EQ(agent("test-counter-window", "1"), 0);
    holds(sub0platform::readFileText(d / "nodes/test-counter-window/pass-1/gate.txt"), "(4 tests, 4 failing", "the tests against the stubs");
    CHECK(agent("dev-counter-window", "1", {"--inject", "dev-counter-window:1"}) != 0);
    holds(sub0platform::readFileText(d / "nodes/dev-counter-window/pass-1/gate.txt"), "reset_goes_back_to_zero", "the defect's test");
    CHECK_EQ(agent("dev-counter-window", "2"), 0);
    CHECK_EQ(runKitIntegrate({"--workflow-dir", d.string(), "--drive", "1", "--drive-strict", "1"}), 0);
    const std::string report = sub0platform::readFileText(d / "drive.txt");
    const DriveReading drive = readDrive(report);
    if (drive.verdict() != "PASS") std::fprintf(stderr, "%s\n", report.c_str());
    CHECK(drive.verdict() == "PASS" && fs::exists(d / "product/drive.png") && fs::exists(d / "product/build/app"));
    removeTree(d);
}

}  // namespace

int main()
{
    registerBuiltinRunners();
    checkWithoutQt();
    const KitManifest& kit = builtinKit("cpp/qt-app@1");
    if (const auto missing = findRunner(kit.runner)->probe(kit); !missing.empty()) {
        std::printf("only what needs no Qt was tested: %s; %s\n", missing.front().message.c_str(), missing.front().hint.c_str());
        return finish();
    }
    checkBuildAndTests();
    checkStubsLink();
    checkDrive();
    checkFaults();
    checkWorkflow();
    return finish();
}
