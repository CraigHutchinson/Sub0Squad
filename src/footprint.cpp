#include "sub0squad/footprint.hpp"

#include "sub0squad/host_guard.hpp"
#include "json_util.hpp"

#include <algorithm>
#include <cstdio>
#include <format>
#include <set>
#include <thread>


namespace sub0squad {

namespace {

constexpr std::size_t kRunawaySamples = 4;   // three doublings-worth of history
constexpr std::size_t kGrowthSamples = 12;   // about a minute at the daemon's tick

}  // namespace

std::vector<ProcessRow> readProcesses() { return sub0platform::processTable(); }

std::vector<ProcessRow> processTree(const std::vector<ProcessRow>& all, std::int64_t root)
{
    std::set<sub0platform::ProcessId> in{static_cast<sub0platform::ProcessId>(root)}, sessions;
    for (bool grew = true; grew;) {
        grew = false;
        for (const ProcessRow& p : all) {
            if (in.contains(p.id)) {
                if (p.session == p.id && sessions.insert(p.id).second) grew = true;
                continue;
            }
            if (in.contains(p.parent) || sessions.contains(p.session)) grew = in.insert(p.id).second || grew;
        }
    }
    std::vector<ProcessRow> out;
    for (const ProcessRow& p : all) if (in.contains(p.id)) out.push_back(p);
    return out;
}

Usage usageOf(const std::vector<ProcessRow>& rows)
{
    Usage u;
    for (const ProcessRow& p : rows) {
        ++u.processes;
        u.threads += static_cast<std::int64_t>(p.threads);
        u.rssMiB += static_cast<std::int64_t>(p.residentMiB);
    }
    return u;
}

HostRoom readHostRoom(const std::vector<ProcessRow>& all)
{
    HostRoom room;
    const HostMemory memory = readHostMemory();
    room.totalMiB = memory.totalMiB;
    room.availableMiB = memory.availableMiB;
    const std::uint64_t me = sub0platform::currentUser();
    for (const ProcessRow& p : all) if (p.user == me) room.userThreads += static_cast<std::int64_t>(p.threads);
    room.threadLimit = static_cast<std::int64_t>(sub0platform::processLimit().value_or(0));
    return room;
}

std::vector<FootprintWarning> FootprintMonitor::observe(const HostRoom& host, const std::map<std::string, Usage>& subjects)
{
    std::map<std::string, FootprintWarning> now;
    const auto warn = [&](const char* kind, const std::string& subject, std::string message) { now.emplace(std::string{kind} + " " + subject, FootprintWarning{kind, subject, std::move(message)}); };
    if (host.threadsShort()) warn("threads-low", "host", std::format("{} of {} permitted threads are in use: no new job is started until there is room", host.userThreads, host.threadLimit));
    if (host.totalMiB > 0 && host.availableMiB < host.totalMiB / 10) warn("memory-low", "host", std::format("{} of {} MiB are available", host.availableMiB, host.totalMiB));
    const auto cores = static_cast<std::int64_t>(std::max(1u, std::thread::hardware_concurrency()));
    for (const auto& [name, use] : subjects) {
        auto& past = history_[name];
        past.push_back(use);
        if (past.size() > kGrowthSamples) past.erase(past.begin());
        Usage& top = peaks_[name];
        top = {std::max(top.processes, use.processes), std::max(top.threads, use.threads), std::max(top.rssMiB, use.rssMiB)};
        if (name.starts_with("left:") && use.processes > 0)
            warn("left-behind", name, std::format("{} process(es) holding {} MiB are still alive after their job ended", use.processes, use.rssMiB));
        if (name != kDaemon && host.totalMiB > 0 && use.rssMiB > host.totalMiB / 4)
            warn("large-share", name, std::format("holds {} of the host's {} MiB", use.rssMiB, host.totalMiB));
        if (name != kDaemon && host.threadLimit > 0 && use.threads > host.threadLimit / 4)
            warn("large-share", name, std::format("holds {} of the {} permitted threads", use.threads, host.threadLimit));
        if (past.size() >= kRunawaySamples) {
            const auto first = past.end() - static_cast<std::ptrdiff_t>(kRunawaySamples);
            // already large when the window began and larger at every sample since: a program starting up (a browser's tree) climbs from almost nothing and then holds
            const bool climbing = std::adjacent_find(first, past.end(), [](const Usage& a, const Usage& b) { return b.processes <= a.processes; }) == past.end();
            if (climbing && first->processes >= cores && use.processes >= 2 * first->processes)
                warn("runaway", name, std::format("its processes keep multiplying: {} to {} over {} samples", first->processes, use.processes, kRunawaySamples));
        }
        if (name == kDaemon && past.size() == kGrowthSamples) {
            const auto grows = [&](auto member) {
                return std::is_sorted(past.begin(), past.end(), [&](const Usage& a, const Usage& b) { return a.*member < b.*member; }) && use.*member >= 2 * std::max<std::int64_t>(1, past.front().*member);
            };
            if (grows(&Usage::rssMiB) || grows(&Usage::threads))
                warn("daemon-growth", name, std::format("grew steadily from {} MiB and {} threads to {} MiB and {} threads", past.front().rssMiB, past.front().threads, use.rssMiB, use.threads));
        }
    }
    std::erase_if(history_, [&](const auto& entry) { return !subjects.contains(entry.first); });
    std::vector<FootprintWarning> raised;
    for (const auto& [key, warning] : now)
        if (!standing_.contains(key)) raised.push_back(warning);
    standing_ = std::move(now);
    return raised;
}

std::vector<FootprintWarning> FootprintMonitor::standing() const
{
    std::vector<FootprintWarning> out;
    for (const auto& [key, warning] : standing_) out.push_back(warning);
    return out;
}

Usage FootprintMonitor::peak(const std::string& subject) const
{
    const auto at = peaks_.find(subject);
    return at == peaks_.end() ? Usage{} : at->second;
}

std::string FootprintMonitor::json(const HostRoom& host, const std::map<std::string, Usage>& subjects) const
{
    json::Writer w;
    w.beginObject().kv("schema", "footprint-1");
    w.key("host").beginObject().kv("userThreads", host.userThreads).kv("threadLimit", host.threadLimit).kv("availableMiB", host.availableMiB).kv("totalMiB", host.totalMiB).endObject();
    w.key("subjects").beginArray();
    for (const auto& [name, use] : subjects) {
        const Usage top = peak(name);
        w.beginObject().kv("name", name).kv("processes", use.processes).kv("threads", use.threads).kv("rssMiB", use.rssMiB)
            .kv("peakProcesses", top.processes).kv("peakThreads", top.threads).kv("peakRssMiB", top.rssMiB).endObject();
    }
    w.endArray().key("warnings").beginArray();
    for (const FootprintWarning& warning : standing()) w.beginObject().kv("kind", warning.kind).kv("subject", warning.subject).kv("message", warning.message).endObject();
    w.endArray().endObject();
    return w.take();
}

}  // namespace sub0squad
