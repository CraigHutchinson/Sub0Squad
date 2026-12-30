#pragma once
// End-to-end harness: a real daemon process and the real CLI, in an isolated SUB0SQUAD_HOME under the build directory.
#include "check.hpp"

#include "tagged.hpp"
#include "sub0platform/proc.hpp"
#include "sub0platform/process.hpp"

#include <chrono>
#include <fstream>
#include <optional>
#include <sstream>
#include <thread>
#include <vector>

namespace e2e {

using sub0platform::ProcessId;

inline std::string slurp(const std::filesystem::path& p) { std::ifstream in(p, std::ios::binary); std::stringstream ss; ss << in.rdbuf(); return ss.str(); }
inline void sleepMs(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

/// Live processes of the mock worker run tagged `tag` (tagged.hpp).
inline std::vector<ProcessId> pidsByTag(const std::string& tag) { return tagged::processes(tag); }
inline void killByTag(const std::string& tag) { tagged::killAll(tag); }

struct Result { int exitCode = -1; std::string out; };

class Squad
{
public:
    Squad(std::string exe, const char* tag) : exe_(std::move(exe)), home_(makeTempDir(tag))
    {
        sub0platform::setEnvironment("SUB0SQUAD_HOME", home_.string());
        // A daemon that `up` starts for this test stops when the test ends, even when ctest kills it (startDaemon passes --exit-with as well).
        sub0platform::setEnvironment("SUB0SQUAD_EXIT_WITH", std::to_string(sub0platform::currentProcess()));
    }
    ~Squad()
    {
        stopDaemon();
        // Every workflow this daemon holds a plan for has its kit snapshot.
        std::error_code ec;
        for (std::filesystem::directory_iterator it(home_ / "state" / "workflows", ec), end; !ec && it != end; it.increment(ec))
            CHECK(!std::filesystem::exists(it->path() / "plan.json") || std::filesystem::is_directory(it->path() / "kits"));
        removeTree(home_);
    }

    void startDaemon(int maxJobs = 2, std::vector<std::string> extra = {})
    {
        // --exit-with this test: a test that ctest kills on its timeout runs no destructor, and its daemon would live on, holding the home and
        // whatever waits on the test's process tree.
        sub0platform::ProcessSpec spec{.argv = {exe_, "serve", "--max-jobs", std::to_string(maxJobs), "--exit-with",
                                                       std::to_string(sub0platform::currentProcess())},
                                              .stdoutTo = sub0platform::ToFile{home_ / "daemon.log", true}, .stderrTo = sub0platform::WithStdout{}};
        for (auto& e : extra) spec.argv.push_back(e);
        auto child = sub0platform::spawn(spec);
        CHECK(child.has_value());
        if (!child) return;
        daemon_ = std::move(*child);
        for (int i = 0; i < 500; ++i) { if (cli({"ping"}).exitCode == 0) return; sleepMs(10); }
        CHECK(false && "daemon did not come up");
        // Say why: the last ping's own words and the daemon's log (the home is removed with the test, so this is the only record).
        std::fprintf(stderr, "ping: %s\ndaemon.log:\n%s\n", cli({"ping"}, true).out.c_str(), slurp(home_ / "daemon.log").c_str());
    }
    /// Ask the daemon to stop (SIGTERM; on Windows its stop event) and wait for it.
    void stopDaemon() { if (daemon_.id() > 0) { (void)sub0platform::terminateProcess(daemon_.id()); (void)daemon_.wait(); daemon_ = {}; } }
    void killDaemon() { if (daemon_.id() > 0) { daemon_.kill(); (void)daemon_.wait(); daemon_ = {}; } }
    [[nodiscard]] ProcessId daemonPid() const { return daemon_.id(); }
    [[nodiscard]] const std::filesystem::path& home() const { return home_; }
    [[nodiscard]] const std::string& exe() const { return exe_; }

    /// Run the CLI to its end: its stdout, and its stderr too when `withStderr` (otherwise discarded).
    Result cli(std::vector<std::string> args, bool withStderr = false)
    {
        sub0platform::ProcessSpec spec{.argv = {exe_}};
        if (!withStderr) spec.stderrTo = sub0platform::NullDevice{};
        for (auto& a : args) spec.argv.push_back(a);
        auto ran = sub0platform::runCaptured(spec, {.timeout = std::chrono::minutes(10), .maxBytes = 64u << 20});
        CHECK(ran.has_value());
        if (!ran) {
            const auto& command = spec.argv.size() > 1 ? spec.argv[1] : spec.argv.front();
            std::fprintf(stderr, "Cannot run the Squad CLI command %s: %s\n", command.c_str(), ran.error().message.c_str());
            return {};
        }
        return Result{ran->status.exited() ? ran->status.code : -1, ran->output};
    }

    /// Submit `exe mock-worker <workerArgs>` with extra submit options; returns the job id.
    std::string submitWorker(const std::string& tag, std::vector<std::string> workerArgs, std::vector<std::string> submitOpts = {})
    {
        std::vector<std::string> a{"submit"};
        for (auto& o : submitOpts) a.push_back(o);
        a.insert(a.end(), {"--", exe_, "mock-worker", "--tag", tagged::scoped(tag)});
        for (auto& w : workerArgs) a.push_back(w);
        Result r = cli(a);
        CHECK(r.exitCode == 0);
        while (!r.out.empty() && (r.out.back() == '\n' || r.out.back() == ' ')) r.out.pop_back();
        return r.out;
    }

    /// Value of `"key":"..."` for the job in `status --json` (naive but enough for tests).
    std::string statusField(const std::string& id, const std::string& key)
    {
        const std::string s = cli({"status", id, "--json"}).out;
        const std::string pat = "\"" + key + "\":";
        auto p = s.find(pat);
        if (p == std::string::npos) return {};
        p += pat.size();
        if (s[p] == '"') { auto e = s.find('"', p + 1); return s.substr(p + 1, e - p - 1); }
        auto e = s.find_first_of(",}", p);
        return s.substr(p, e - p);
    }

    /// A loop script (`--loop-script`) whose judge holds the product at fault for the one test the injected defect of `item` fails on its first pass.
    std::string productFault(const std::string& item, const std::string& draft)
    {
        std::string escaped;
        for (const char c : draft) escaped += c == '"' || c == '\\' ? std::string{'\\', c} : std::string{c};
        const auto file = home_ / (item + "-" + std::to_string(++scriptSeq_) + ".script.json");
        CHECK(sub0platform::writeFile(file, "{\"schema\":\"loop-script-1\",\"rulings\":{\"" + item +
                                                "\":{\"1\":{\"rulings\":[{\"case\":1,\"ruling\":\"product\",\"quote\":\"calculator\",\"why\":\"the defect is injected\",\"draft\":\"" +
                                                escaped + "\"}]}}}}").has_value());
        return file.string();
    }

    bool waitState(const std::string& id, const std::string& want, int ms = 15000)
    {
        for (int i = 0; i < ms / 20; ++i) { if (statusField(id, "state") == want) return true; sleepMs(20); }
        return false;
    }

private:
    std::string exe_;
    std::filesystem::path home_;
    sub0platform::Child daemon_;
    int scriptSeq_ = 0;
};

}  // namespace e2e
