#pragma once
/// @file kit_process.hpp
/// The one way a gate starts a program (docs/architecture/kit-core.md): a time budget that only shrinks (Deadline), a child whose whole process tree
/// ends with it (runTree), the record of those commands in a workflow's run store (ScopedRunStore) and the one table of the tools a host must have
/// (hostTool). The operating-system work is Sub0Platform's.

#include "sub0squad/test_report.hpp"

#include <chrono>
#include <cstddef>
#include <expected>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace sub0squad {

/// The time left for a piece of work; split, never extended. Built from the job's wall time.
class Deadline
{
public:
    /// From now on; a budget below zero is zero.
    explicit Deadline(std::chrono::steady_clock::duration budget);
    [[nodiscard]] std::chrono::milliseconds left() const;  ///< rounded up, never negative
    /// A child budget: `fraction` of left(), at least `floor`, and never more than left().
    [[nodiscard]] Deadline share(double fraction, std::chrono::milliseconds floor) const;
    [[nodiscard]] bool expired() const;

private:
    Deadline() = default;
    std::chrono::steady_clock::time_point at_{};
};

/// How one run of a program ended and what it wrote.
struct ProcResult
{
    int exitCode = -1;       ///< the program's exit code; -1 when a signal or the deadline ended it; 127 when it could not be started
    bool timedOut = false;   ///< the deadline passed and the tree was ended (or there was no time left to start it)
    bool killed = false;     ///< the program itself did not exit of its own accord
    bool leftovers = false;  ///< the program ended, and processes it had started still held its output or were still in its group: ended
    bool truncated = false;  ///< more than the cap was written; the middle was dropped
    std::string output;      ///< stdout and stderr, merged in the order written
    std::chrono::milliseconds took{};
    std::string outputId;    ///< the output's body in the run store; empty when no ScopedRunStore is active
};

/// Most output runTree keeps: the first eighth and the last seven of it.
inline constexpr std::size_t kMaxProcOutput = 8 * 1024 * 1024;

/// Run `argv` in `cwd` in a NEW process group (POSIX: its own session) or job object (Windows), never through a shell, and end the WHOLE tree:
/// at the deadline, and again when the program has ended but something it started is still there. `env` adds to the inherited environment.
///
/// A descendant that leaves the group (POSIX setsid) is found and ended at the deadline, while its ancestors still name it; one that leaves and
/// outlives a program that exits by itself is found only by a subreaper (the job shim, shim.hpp). The call returns in either case.
/// Being in its own session, the child does not get a Ctrl+C typed at the caller's terminal.
[[nodiscard]] ProcResult runTree(std::span<const std::string> argv, const std::filesystem::path& cwd, const Deadline& deadline,
                                 std::span<const std::pair<std::string, std::string>> env = {}, std::size_t maxOutput = kMaxProcOutput);

/// While one lives, every runTree on this thread records its command and output in the workflow's run store (`<workflowDir>/store`, writer
/// `gate-<item>-a<attempt>`). Nothing is recorded when the store is switched off or the workflow or item is unnamed. The innermost one records.
class ScopedRunStore
{
public:
    ScopedRunStore(const std::filesystem::path& workflowDir, const std::string& itemId, int attempt, bool precheck);
    ~ScopedRunStore();
    ScopedRunStore(const ScopedRunStore&) = delete;
    ScopedRunStore& operator=(const ScopedRunStore&) = delete;

    /// The record itself (kit_process.cpp).
    struct State;

private:
    std::unique_ptr<State> state_;
    State* previous_ = nullptr;
};

/// The program that serves `tool`, one of "node", "chrome", "cmake", "ninja", "cxx", "python3", "blender", "qt6" (a kit's `needs`): found on PATH; "cxx" is `CXX`
/// or g++; "chrome" is `SUB0SQUAD_CHROME` or a standard install path, as tests/helpers/browser.mjs looks; "qt6" is the Qt6Config.cmake of the
/// prefix `SUB0SQUAD_QT` names, or of the system's Qt. A missing tool is a `toolMissing`
/// finding, an unknown name a `harnessDefect`. What is found is remembered per process (and looked for again if PATH or the override changes).
[[nodiscard]] std::expected<std::filesystem::path, Diagnostic> hostTool(std::string_view tool);

/// How a program that was not stopped for its time ended, saying only what was seen: "crashed (a signal ended it)", "crashed (exit code N)" for a code a
/// signal gives (128 and up), else "ended (exit code N)". An early exit is not a crash.
[[nodiscard]] std::string endedHow(const ProcResult& proc);

}  // namespace sub0squad
