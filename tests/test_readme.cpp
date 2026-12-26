// The README's "First use" section cannot rot: this test RUNS the commands printed there, in order, exactly as written (the word `sub0squad` becomes the
// built binary), against a private home and a free portal port, with the mock agent (no model). Every command must succeed, the project the README
// promises must exist where it says, and nothing may be left running. argv[1] is the binary, argv[2] the README, and argv[3], when given, a file this test
// writes its home's path to: the run the real writer wrote, which validation/golden_run.py compares with tests/data/golden-run.
#include "check.hpp"
#include "readme_commands.hpp"
#include "sub0platform/proc.hpp"
#include "sub0platform/process.hpp"

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

struct Result { int exitCode = -1; std::string out; };

static Result run(std::vector<std::string> argv)
{
    auto ran = sub0platform::runCaptured(sub0platform::ProcessSpec{.argv = std::move(argv)}, {.timeout = std::chrono::minutes(10), .maxBytes = 16u << 20});
    if (!ran) return Result{-1, ran.error().message};
    return Result{ran->status.exited() ? ran->status.code : -1, ran->output};
}

int main(int argc, char** argv)
{
    if (argc < 3) { std::fprintf(stderr, "usage: test_readme <sub0squad> <README.md> [<file for the home's path>]\n"); return 2; }
    const std::string exe = fs::absolute(argv[1]).string();
    std::ifstream in(argv[2]);
    std::stringstream ss;
    ss << in.rdbuf();
    const std::string readme = ss.str();
    const auto begin = readme.find("<!-- first-use:begin -->"), end = readme.find("<!-- first-use:end -->");
    CHECK(begin != std::string::npos && end != std::string::npos && begin < end);
    if (gFailures) return finish();

    const std::vector<std::vector<std::string>> commands = firstUseCommands(readme, exe);
    CHECK(commands.size() >= 11);   // doctor, up, do, wait, status, process list/add, do --process, wait, process show, down

    const fs::path home = makeTempDir("readme");
    if (argc > 3) {   // handed on to test_golden_run, which reads this run after this program ended: the next run of this test removes it
        std::string before;
        std::getline(std::ifstream{argv[3]}, before);
        if (const fs::path last{before}; last.filename().string().starts_with("s0q-readme-")) removeTree(last);
        std::ofstream{argv[3], std::ios::binary | std::ios::trunc} << home.string() << "\n";
        keepTempDir(home);
    }
    sub0platform::unsetEnvironment("SUB0SQUAD_TEST_TMP");   // this test's switch, not the program's: a run records the switches it was given
    sub0platform::unsetEnvironment("SUB0SQUAD_QT");         // and where this host keeps Qt is no part of the golden run
    sub0platform::setEnvironment("SUB0SQUAD_HOME", home.string());
    sub0platform::setEnvironment("SUB0SQUAD_EXIT_WITH", std::to_string(sub0platform::currentProcess()));   // `up`'s daemon ends with this test
    // Port 0: the portal takes a free pair from the system and `up` prints the one it got, so neither a real portal nor a parallel test can collide.
    sub0platform::setEnvironment("SUB0SQUAD_PORTAL_PORT", "0");
    bool sawDo = false, sawUp = false, sawDown = false, sawDoctor = false, sawProcessAdd = false;
    int doCount = 0;
    for (const auto& c : commands) {
        const Result r = run(c);
        std::string shown;
        for (std::size_t i = 1; i < c.size(); ++i) shown += " " + c[i];
        if (r.exitCode != 0) std::fprintf(stderr, "README command failed (exit %d): sub0squad%s\n%s\n", r.exitCode, shown.c_str(), r.out.c_str());
        CHECK_EQ(r.exitCode, 0);
        if (c[1] == "doctor") { sawDoctor = true; CHECK(r.out.find("FIX") == std::string::npos); }
        if (c[1] == "up") { sawUp = true; CHECK(r.out.find("daemon: started") != std::string::npos && r.out.find("portal: http://127.0.0.1:") != std::string::npos); }
        if (c[1] == "do") { sawDo = true; ++doCount; CHECK(r.out.find("workflow w-00000" + std::to_string(doCount)) != std::string::npos && r.out.find("awaiting a plan") == std::string::npos); }   // the blueprint loaded itself
        if (c[1] == "process" && c.size() > 2 && c[2] == "add") sawProcessAdd = true;
        if (c[1] == "process" && c.size() > 2 && c[2] == "show") CHECK(r.out.find("\"name\":\"my-flow\"") != std::string::npos && r.out.find("\"branch\":6") != std::string::npos && r.out.find("\"name\":\"review\"") != std::string::npos);
        if (c[1] == "process" && c.size() > 2 && c[2] == "list") CHECK(r.out.find("standard") != std::string::npos && r.out.find("sections") != std::string::npos && r.out.find("reviewed") != std::string::npos);
        if (c[1] == "down") { sawDown = true; CHECK(r.out.find("daemon: stopped") != std::string::npos && r.out.find("portal: stopped") != std::string::npos); }
        if (c[1] == "project" && c.size() > 2 && c[2] == "status") CHECK(r.out.find("succeeded") != std::string::npos);
    }
    CHECK(sawDoctor && sawUp && sawDo && sawDown && sawProcessAdd);
    CHECK_EQ(doCount, 2);
    // What the README says is there, is there.
    const fs::path wf = home / "state" / "workflows" / "w-000001";
    CHECK(fs::exists(wf / "report.md"));
    CHECK(fs::exists(wf / "product" / "build" / "app") || fs::exists(wf / "product" / "build" / "app.exe"));
    // The built-in processes are `process-2` files at version 2; one the README adds is the user's own, at version 1.
    const std::string processVersion = "2";
    // The second workflow ran the process the README made, kept in its spec (the daemon is down: the journal is read offline).
    CHECK(fs::exists(home / "state" / "workflows" / "w-000002" / "report.md"));
    CHECK(fs::exists(home / "state" / "processes" / "my-flow.json"));
    const Result second = run({exe, "project", "status", "w-000002", "--json"});
    CHECK(second.out.find("\"process\":\"my-flow@1\"") != std::string::npos && second.out.find("\"state\":\"succeeded\"") != std::string::npos);
    // ... and that process has a stage the standard one lacks: it ran (a real `qa` job through the daemon) and is done, after the three standard stages.
    CHECK(second.out.find("{\"name\":\"review\",\"kind\":\"job\",\"state\":\"done\",\"waitingOn\":\"\"}") != std::string::npos);
    CHECK(second.out.find("all items accepted; integration passed; review passed") != std::string::npos);
    const Result jobs = run({exe, "status", "--json"});
    CHECK(jobs.out.find("\"role\":\"qa\"") != std::string::npos);
    const Result first = run({exe, "project", "status", "w-000001", "--json"});
    CHECK(first.out.find("\"process\":\"standard@" + processVersion + "\"") != std::string::npos);
    CHECK(readme.find("state/workflows/w-000001/product") != std::string::npos && readme.find("report.md") != std::string::npos);
    // Nothing is left running, whatever happened above.
    (void)run({exe, "down"});
    CHECK(run({exe, "ping"}).exitCode != 0);
    return finish();
}
