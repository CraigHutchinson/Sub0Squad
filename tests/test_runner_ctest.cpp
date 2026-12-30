// The `ctest` runner on tiny workspaces of cpp/app@1: a pass, a failed CHECK_EQ, a compile and a link error located, a crash, a test that never ends,
// the compile check, and delivery (which finds the program's name in the build).
#include "runner_workspace.hpp"

using namespace sub0squad;
using namespace std::chrono_literals;
namespace fs = std::filesystem;

namespace {

constexpr const char* kHeader = "#pragma once\nint add(int a, int b);\n";
constexpr const char* kSource = "#include \"add.hpp\"\nint add(int a, int b) { return a + b; }\n";
constexpr const char* kTest = "#include \"add.hpp\"\n#include \"helpers/check.hpp\"\nTEST(adds) { CHECK_EQ(add(1, 2), 3); }\n";

void fill(const KitWorkspace& ws)
{
    ws.put("include/add.hpp", kHeader);
    ws.put("src/add.cpp", kSource);
    ws.put("tests/add.test.cpp", kTest);
}

void checkRuns()
{
    const KitWorkspace ws("cpp/app@1", "ctest-run");
    fill(ws);
    const RunReport good = ws.runner->run(ws.request({"tests/add.test.cpp"}));
    CHECK(good.complete && !good.timedOut && good.buildErrors.empty());
    CHECK_EQ(good.leafCount(), 1);
    CHECK_EQ(good.leafFailed(), 0);
    CHECK_EQ(testFileReading(good, "tests/add.test.cpp"), std::string{"tests/add.test.cpp: 1 pass"});   // a passing test is in its file, though its TAP names none
    CHECK(judged(ws, good).outcome == Outcome::pass);
    CHECK(!fs::exists(ws.root / ".s0q"));

    ws.put("src/add.cpp", "#include \"add.hpp\"\nint add(int a, int b) { return a - b; }\n");
    const RunReport bad = ws.runner->run(ws.request({"tests/add.test.cpp"}));
    CHECK_EQ(bad.leafFailed(), 1);
    const TestResult* t = testNamed(bad, "adds");
    CHECK(t != nullptr);
    if (t) {
        CHECK(t->message.find("add(1, 2) is -1 but 3 is 3") != std::string::npos);
        CHECK_EQ(t->file, std::string{"tests/add.test.cpp"});
        CHECK_EQ(t->line, 3);
    }

    ws.put("src/add.cpp", "#include \"add.hpp\"\nint add(int a, int b) { return a + missing + b; }\n");
    const RunReport broken = ws.runner->run(ws.request({"tests/add.test.cpp"}));
    CHECK(!broken.buildErrors.empty());
    if (!broken.buildErrors.empty()) {
        CHECK_EQ(broken.buildErrors.front().file, std::string{"src/add.cpp"});
        CHECK_EQ(broken.buildErrors.front().line, 2);
        CHECK(broken.buildErrors.front().column > 0);
        CHECK(broken.buildErrors.front().message.find("missing") != std::string::npos);
    }
    CHECK(judged(ws, broken).forWorker.find("src/add.cpp:2:") != std::string::npos);

    ws.put("src/add.cpp", "#include \"add.hpp\"\n");   // declared, never defined
    const RunReport unlinked = ws.runner->run(ws.request({"tests/add.test.cpp"}));
    CHECK(!unlinked.buildErrors.empty() && unlinked.buildErrors.front().message.find("undefined reference") != std::string::npos);
    CHECK(judged(ws, unlinked).cls == FailureClass::interfaceGap);

    ws.put("src/add.cpp", "#include \"add.hpp\"\n#include <cstdlib>\nint add(int, int) { std::abort(); }\n");
    const RunReport crashed = ws.runner->run(ws.request({"tests/add.test.cpp"}));
    CHECK(!crashed.complete && !crashed.timedOut);
    CHECK(crashed.loadErrors.size() == 1 && crashed.loadErrors.front().message.find("before it reported a result") != std::string::npos);
    CHECK(judged(ws, crashed).outcome == Outcome::fail);

    ws.put("src/add.cpp", "#include \"add.hpp\"\nint add(int a, int) { volatile bool on = true; while (on) {} return a; }\n");
    RunRequest req = ws.request({"tests/add.test.cpp"});
    req.perTest = 2s;
    const RunReport hung = ws.runner->run(req);
    CHECK(hung.timedOut);
    CHECK_EQ(hung.slowest, std::string{"tests/add.test.cpp"});
}

void checkPrecheck()
{
    const KitWorkspace ws("cpp/app@1", "ctest-check");
    fill(ws);
    ws.put("src/unused.cpp", "static int never() { return 1; }\n");
    const std::vector<std::string> files = {"src/add.cpp", "src/unused.cpp", "include/add.hpp"};
    const RunRequest req = ws.request();
    const auto found = ws.runner->precheck(req, files, false);
    CHECK(found.size() == 1 && found.front().file == "src/unused.cpp" && found.front().line == 1);
    CHECK(ws.runner->precheck(req, files, true).empty());   // a file still written in sections
    CHECK(!fs::exists(ws.root / ".s0q"));
}

void checkDeliver()
{
    const KitWorkspace ws("cpp/app@1", "ctest-deliver");
    fill(ws);
    ws.put("src/main.cpp", "#include \"add.hpp\"\n#include <cstdio>\nint main() { std::printf(\"ready %d\\n\", add(1, 1)); }\n");
    const Delivery done = ws.runner->deliver(ws.request({"tests/add.test.cpp"}));
    CHECK(done.ok);
    if (!done.ok) std::fprintf(stderr, "%s: %s\n", done.failed.c_str(), done.buildLog.c_str());
    CHECK_EQ(done.passed, 1);
    CHECK_EQ(done.capture, std::string{"ready 2\n"});
    CHECK(!done.executable.empty() && done.executable.stem() == "app");   // as the kit's build names it
    CHECK(!done.items.empty() && done.items.front().path.find("product/build/app") == 0);
    CHECK(!fs::exists(ws.root / ".s0q"));

    ws.put("src/main.cpp", "#include <cstdlib>\nint main() { std::abort(); }\n");
    const Delivery crashing = ws.runner->deliver(ws.request({"tests/add.test.cpp"}));
    CHECK(!crashing.ok && crashing.failed == "start");
}

}  // namespace

int main()
{
    checkRuns();
    checkPrecheck();
    checkDeliver();
    checkProbe(KitWorkspace("cpp/app@1", "ctest-probe"));
    return finish();
}
