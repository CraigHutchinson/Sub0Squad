// The `unittest` runner on tiny workspaces of py/app@1: a pass, a failure with its values, a file that does not load, a test that never ends, the
// parse check, and delivery.
#include "runner_workspace.hpp"

using namespace sub0squad;
using namespace std::chrono_literals;
namespace fs = std::filesystem;

namespace {

std::string testFile(const std::string& body)
{
    return "import time\nimport unittest\nfrom app.engine import add\n\n\nclass Add(unittest.TestCase):\n" + body;
}

void fill(const KitWorkspace& ws)
{
    ws.put("app/__init__.py", "");
    ws.put("app/__main__.py", "print('ready')\n");
    ws.put("app/engine.py", "def add(a, b):\n    return a + b\n");
}

void checkRuns()
{
    const KitWorkspace ws("py/app@1", "py-run");
    fill(ws);
    ws.put("tests/add_test.py", testFile("    def test_adds(self):\n        self.assertEqual(add(1, 2), 3)\n"));
    const RunReport good = ws.runner->run(ws.request({"tests/add_test.py"}));
    CHECK(good.complete && !good.timedOut && good.loadErrors.empty());
    CHECK_EQ(good.leafCount(), 1);
    CHECK_EQ(testFileReading(good, "tests/add_test.py"), std::string{"tests/add_test.py: 1 pass"});   // a passing test is in its file, though its TAP names none
    CHECK(judged(ws, good).outcome == Outcome::pass);

    ws.put("tests/add_test.py", testFile("    def test_wrong(self):\n        self.assertEqual(add(1, 2), 4)\n"));
    const RunReport bad = ws.runner->run(ws.request({"tests/add_test.py"}));
    CHECK_EQ(bad.leafFailed(), 1);
    const TestResult* t = testNamed(bad, "Add.test_wrong");
    CHECK(t != nullptr);
    if (t) {
        CHECK_EQ(t->expected, std::string{"4"});
        CHECK_EQ(t->actual, std::string{"3"});
        CHECK_EQ(t->file, std::string{"tests/add_test.py"});
        CHECK_EQ(t->line, 8);
    }

    ws.put("tests/add_test.py", "from app.engine import subtract\n");
    const RunReport unloaded = ws.runner->run(ws.request({"tests/add_test.py"}));
    CHECK_EQ(unloaded.loadErrors.size(), static_cast<std::size_t>(1));
    if (!unloaded.loadErrors.empty()) {
        CHECK_EQ(unloaded.loadErrors.front().file, std::string{"tests/add_test.py"});
        CHECK_EQ(unloaded.loadErrors.front().line, 1);
        CHECK(unloaded.loadErrors.front().message.find("cannot import name") != std::string::npos);
    }
    CHECK(judged(ws, unloaded).cls == FailureClass::interfaceGap);
}

void checkHang()
{
    const KitWorkspace ws("py/app@1", "py-hang");
    fill(ws);
    // Its own `except Exception` does not swallow the limit, and the tests after it still run.
    ws.put("tests/add_test.py", testFile("    def test_a_waits(self):\n        try:\n            time.sleep(30)\n        except Exception:\n            pass\n\n"
                                         "    def test_b_runs(self):\n        self.assertEqual(add(1, 2), 3)\n"));
    RunRequest req = ws.request({"tests/add_test.py"});
    req.perTest = 1s;
    const RunReport r = ws.runner->run(req);
    CHECK(!r.timedOut);
    CHECK_EQ(r.leafCount(), 2);
    CHECK_EQ(r.leafFailed(), 1);
    const TestResult* t = testNamed(r, "Add.test_a_waits");
    CHECK(t != nullptr && t->message.find("timed out after 1000 ms") != std::string::npos);

    // The file's own limit ends what no test limit reaches.
    ws.put("tests/load_test.py", "import time\ntime.sleep(30)\n");
    RunRequest loading = ws.request({"tests/load_test.py"});
    loading.perStep = 2s;
    const RunReport stuck = ws.runner->run(loading);
    CHECK(stuck.timedOut);
    CHECK_EQ(stuck.slowest, std::string{"tests/load_test.py"});
}

void checkPrecheckAndDeliver()
{
    const KitWorkspace ws("py/app@1", "py-deliver");
    fill(ws);
    ws.put("app/bad.py", "x = 1\ndef broken(:\n");
    const auto found = ws.runner->precheck(ws.request(), std::vector<std::string>{"app/engine.py", "app/bad.py"}, false);
    CHECK(found.size() == 1 && found.front().file == "app/bad.py" && found.front().line == 2);
    fs::remove(ws.root / "app/bad.py");

    ws.put("tests/add_test.py", testFile("    def test_adds(self):\n        self.assertEqual(add(1, 2), 3)\n"));
    const Delivery done = ws.runner->deliver(ws.request(testFilesIn(ws.root, ws.kit.testSuffix)));
    CHECK(done.ok);
    CHECK_EQ(done.passed, 1);
    CHECK(done.runIt.find("python3 -m app") != std::string::npos);
    CHECK(!done.items.empty() && done.items.front().path == "product/app/__main__.py");

    ws.put("app/engine.py", "def add(a, b):\n    return 0\n");
    const Delivery failing = ws.runner->deliver(ws.request({"tests/add_test.py"}));
    CHECK(!failing.ok && failing.failed == "tests/add_test.py");
}

}  // namespace

int main()
{
    checkRuns();
    checkHang();
    checkPrecheckAndDeliver();
    checkProbe(KitWorkspace("py/app@1", "py-probe"));
    return finish();
}
