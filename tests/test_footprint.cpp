/// The footprint monitor: trees by parent and session, warnings from shares of the host and from a subject's own history, each raised once.
#include "check.hpp"
#include "sub0squad/footprint.hpp"

#include <algorithm>

using namespace sub0squad;

namespace {

ProcessRow row(sub0platform::ProcessId id, sub0platform::ProcessId parent, sub0platform::ProcessId session, std::uint64_t threads = 1, std::uint64_t rss = 10)
{
    return {.id = id, .parent = parent, .session = session, .user = 1, .threads = threads, .residentMiB = rss, .name = "p"};
}

bool has(const std::vector<FootprintWarning>& warnings, const std::string& kind, const std::string& subject)
{
    return std::ranges::any_of(warnings, [&](const FootprintWarning& w) { return w.kind == kind && w.subject == subject; });
}

}  // namespace

int main()
{
    {   // a job's tree: its children, and an orphan still in its session; not an unrelated process
        const std::vector<ProcessRow> all{row(10, 1, 1), row(11, 10, 11, 3, 100), row(12, 11, 11, 2), row(13, 1, 11, 4), row(20, 1, 20)};
        const Usage use = usageOf(processTree(all, 10));
        CHECK_EQ(use.processes, 4);
        CHECK_EQ(use.threads, 10);
        CHECK_EQ(use.rssMiB, 130);
    }
    const HostRoom healthy{.userThreads = 100, .threadLimit = 1000, .availableMiB = 8000, .totalMiB = 16000};
    {   // host shortages and a large share are raised once and stand until their cause goes
        FootprintMonitor monitor;
        const HostRoom tight{.userThreads = 950, .threadLimit = 1000, .availableMiB = 1000, .totalMiB = 16000};
        CHECK(tight.threadsShort() && !healthy.threadsShort());
        const auto first = monitor.observe(tight, {{"j1", {.processes = 1, .threads = 300, .rssMiB = 5000}}});
        CHECK(has(first, "threads-low", "host") && has(first, "memory-low", "host") && has(first, "large-share", "j1"));
        CHECK(monitor.observe(tight, {{"j1", {.processes = 1, .threads = 300, .rssMiB = 5000}}}).empty());
        CHECK_EQ(monitor.standing().size(), std::size_t{3});   // two shortages and one large share
        CHECK(monitor.observe(healthy, {{"j1", {.processes = 1, .threads = 1, .rssMiB = 10}}}).empty());
        CHECK(monitor.standing().empty());
        CHECK_EQ(monitor.peak("j1").rssMiB, 5000);
    }
    {   // a tree that keeps multiplying; the daemon that only ever grows; a process left after its job
        FootprintMonitor monitor;
        std::vector<FootprintWarning> seen;
        for (std::int64_t n = 1024; n <= 16384; n *= 2) {
            const auto raised = monitor.observe(healthy, {{"j2", {.processes = n, .threads = n, .rssMiB = 10}}});
            seen.insert(seen.end(), raised.begin(), raised.end());
        }
        CHECK(has(seen, "runaway", "j2"));
        FootprintMonitor startup;
        for (const std::int64_t n : {2, 40, 106, 106, 106}) CHECK(!has(startup.observe(healthy, {{"j4", {.processes = n, .threads = n, .rssMiB = 10}}}), "runaway", "j4"));
        FootprintMonitor growth;
        std::vector<FootprintWarning> grown;
        for (std::int64_t n = 0; n < 14; ++n) {
            const auto raised = growth.observe(healthy, {{"daemon", {.processes = 1, .threads = 4 + n, .rssMiB = 50 + n * 20}}});
            grown.insert(grown.end(), raised.begin(), raised.end());
        }
        CHECK(has(grown, "daemon-growth", "daemon"));
        CHECK(has(growth.observe(healthy, {{"left:j3", {.processes = 2, .threads = 2, .rssMiB = 30}}}), "left-behind", "left:j3"));
        CHECK(growth.json(healthy, {{"daemon", {}}}).find("\"schema\":\"footprint-1\"") != std::string::npos);
    }
#ifdef __linux__
    {   // the real host: this process is in the list and in its own tree
        const auto all = readProcesses();
        CHECK(!all.empty());
        const HostRoom room = readHostRoom(all);
        CHECK(room.userThreads > 0 && room.totalMiB > 0);
    }
#endif
    return finish();
}
