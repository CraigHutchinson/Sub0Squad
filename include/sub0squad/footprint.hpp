#pragma once
/// @file footprint.hpp
/// What the daemon and every job it runs are using (processes, threads, resident memory), what room the host has left, and the warnings that follow. Every
/// threshold is a share of what this host has or a change against the subject's own history, never a fixed size. Where the system gives no process table
/// nothing is read and nothing is reported (no sample is written), rather than a quiet host claimed. The facts come from
/// sub0platform/proc.hpp.

#include "sub0platform/proc.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace sub0squad {

using ProcessRow = sub0platform::ProcessFacts;

/// The processes of the host now; empty where the system does not give them.
[[nodiscard]] std::vector<ProcessRow> readProcesses();

struct Usage
{
    std::int64_t processes = 0, threads = 0, rssMiB = 0;
};

/// `root`, everything it started, and everything in a session one of those leads (a job's processes that lost their parent stay in its session).
[[nodiscard]] std::vector<ProcessRow> processTree(const std::vector<ProcessRow>& all, std::int64_t root);
[[nodiscard]] Usage usageOf(const std::vector<ProcessRow>& rows);

struct HostRoom
{
    std::int64_t userThreads = 0;   ///< threads of every process of this user (what the process limit counts)
    std::int64_t threadLimit = 0;   ///< the user's process limit; 0: none
    std::int64_t availableMiB = 0, totalMiB = 0;
    /// Fewer than a tenth of the permitted threads are left: a new job may be refused a thread, which ends programs that do not expect it.
    [[nodiscard]] bool threadsShort() const { return threadLimit > 0 && threadLimit - userThreads < threadLimit / 10; }
};
[[nodiscard]] HostRoom readHostRoom(const std::vector<ProcessRow>& all);

struct FootprintWarning
{
    std::string kind, subject, message;
};

/// Watches samples over time. `observe` returns the warnings raised by this sample that were not already standing; a warning stands until its cause goes.
class FootprintMonitor
{
public:
    /// The subject name of the daemon itself; every other subject is a job, or `left:<job>` for processes still alive after their job ended.
    static constexpr const char* kDaemon = "daemon";

    std::vector<FootprintWarning> observe(const HostRoom& host, const std::map<std::string, Usage>& subjects);
    [[nodiscard]] std::vector<FootprintWarning> standing() const;
    [[nodiscard]] Usage peak(const std::string& subject) const;
    /// The latest sample, the peaks and the standing warnings, as `footprint-1` JSON.
    [[nodiscard]] std::string json(const HostRoom& host, const std::map<std::string, Usage>& subjects) const;

private:
    std::map<std::string, std::vector<Usage>> history_;
    std::map<std::string, Usage> peaks_;
    std::map<std::string, FootprintWarning> standing_;   // key: kind + subject
};

}  // namespace sub0squad
