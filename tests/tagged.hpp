#pragma once
// The mock worker's processes, found by their command line on every system: the worker (`mock-worker --tag TAG ...`), its server
// (`mock-worker --idle s0q-srv-TAG`) and its escapee (`mock-worker --idle s0q-esc-TAG`). The tag must match exactly, so "k1" never finds "k10".
// A zombie has no command line any more, so only live processes are found.
// The process table is the whole machine's, so every tag is scoped to the test process that started it (`scoped`): two tests, or two
// checkouts testing at once, never count or kill each other's workers.
#include "sub0platform/proc.hpp"

#include <chrono>
#include <string>
#include <thread>
#include <vector>

namespace tagged {

/// The tag a worker of this test process is started with.
inline std::string scoped(const std::string& tag) { return tag + "-" + std::to_string(sub0platform::currentProcess()); }

inline bool isTagged(const std::vector<std::string>& argv, const std::string& tag)
{
    if (argv.size() < 3 || argv[1] != "mock-worker") return false;
    for (std::size_t i = 2; i < argv.size(); ++i) {
        if (argv[i] == "--tag" && i + 1 < argv.size() && argv[i + 1] == tag) return true;
        if (argv[i] == "--idle" && i + 1 < argv.size() && (argv[i + 1] == "s0q-srv-" + tag || argv[i + 1] == "s0q-esc-" + tag)) return true;
    }
    return false;
}

/// Live processes of the mock worker run tagged `tag`.
inline std::vector<sub0platform::ProcessId> processes(const std::string& tag)
{
    std::vector<sub0platform::ProcessId> out;
    for (const auto id : sub0platform::allProcesses())
        if (auto argv = sub0platform::commandLine(id); argv && isTagged(*argv, scoped(tag))) out.push_back(id);
    return out;
}

inline int count(const std::string& tag) { return static_cast<int>(processes(tag).size()); }
inline void killAll(const std::string& tag) { for (const auto id : processes(tag)) (void)sub0platform::killProcess(id); }
/// Wait until `n` processes of the run are alive. A readiness wait, not a measurement: the bound only ends a run that never starts,
/// so it is far above what a loaded machine needs.
inline bool waitFor(const std::string& tag, int n, std::chrono::seconds limit = std::chrono::seconds(60))
{
    const auto deadline = std::chrono::steady_clock::now() + limit;
    while (count(tag) < n) {
        if (std::chrono::steady_clock::now() >= deadline) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return true;
}

}  // namespace tagged
