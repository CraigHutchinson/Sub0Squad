#include "job_args.hpp"
#include "sub0squad/host_guard.hpp"

#include "sub0squad/event_channel.hpp"
#include "sub0platform/host.hpp"
#include "sub0platform/process.hpp"

#include <cstdio>
#include <cstdlib>
#include <format>
#include <fstream>
#include <sstream>
#include <utility>
#include <print>

namespace sub0squad {

namespace fs = std::filesystem;

HostMemory readHostMemory()
{
    const sub0platform::MemoryFacts m = sub0platform::memory();
    return {.totalMiB = m.totalMiB, .availableMiB = m.availableMiB};
}

std::int64_t freeDiskMiB(const fs::path& path)
{
    return sub0platform::freeDiskMiB(path).value_or(-1);
}

std::expected<void, std::string> requireMemory(std::int64_t needMiB, std::int64_t reserveMiB)
{
    const HostMemory m = readHostMemory();
    if (needMiB + reserveMiB > m.availableMiB)
        return std::unexpected("not enough free memory: need " + std::to_string(needMiB) + " MiB plus a " + std::to_string(reserveMiB) + " MiB reserve, " + std::to_string(m.availableMiB) +
                               " MiB of " + std::to_string(m.totalMiB) + " MiB are available (stop or unload something first)");
    return {};
}

std::expected<void, std::string> requireDisk(const fs::path& path, std::int64_t needMiB, std::int64_t reserveMiB)
{
    const std::int64_t free = freeDiskMiB(path);
    if (free < 0) return std::unexpected("cannot read the free disk space for " + path.string());
    if (needMiB + reserveMiB > free)
        return std::unexpected("not enough free disk space at " + path.string() + ": need " + std::to_string(needMiB) + " MiB plus a " + std::to_string(reserveMiB) + " MiB reserve, " + std::to_string(free) + " MiB free");
    return {};
}

std::expected<sub0platform::MachineLease, std::string> requireMachineLease(sub0platform::LeaseMode mode, std::string_view job)
{
    using sub0platform::MachineLease;
    const auto path = MachineLease::defaultLockFile();
    if (!path) return std::unexpected(std::format("machine lease unavailable: {}", path.error().message));

    auto lease = MachineLease::acquire(mode, "sub0squad", std::string{job}, *path);
    if (!lease) return std::unexpected(std::format("machine lease unavailable: {}", lease.error().message));
    if (*lease) return std::move(**lease);

    std::string message = "machine lease busy";
    const auto owners = MachineLease::readOwners(*path);
    if (owners.empty()) return std::unexpected(message + "; retry once the current holder finishes");
    for (const auto& owner : owners) {
        message += std::format("\n{}", sub0platform::describeLeaseOwner(owner));
    }
    return std::unexpected(std::move(message));
}

namespace {

/// A helper program's exit code and, when captured, its stdout (stderr goes to ours, so curl's errors reach the person running the fetch).
struct Run { int code = -1; std::string out; };
Run run(const std::vector<std::string>& argv, bool capture)
{
    Run r;
    if (capture) {
        const auto ran = sub0platform::runCaptured({.argv = argv, .stdinFrom = sub0platform::Inherit{}, .stderrTo = sub0platform::Inherit{}}, {.maxBytes = 1024 * 1024});
        if (!ran) { std::println(stderr, "{}", ran.error().message); return r; }
        r.code = ran->status.exited() ? ran->status.code : -1;
        r.out = ran->output;
        return r;
    }
    auto child = sub0platform::spawn({.argv = argv, .stdinFrom = sub0platform::Inherit{}});
    if (!child) { std::println(stderr, "{}", child.error().message); return r; }
    const auto status = child->wait().value_or(sub0platform::ExitStatus{});
    r.code = status.exited() ? status.code : -1;
    return r;
}
}  // namespace

int runGuard(const std::vector<std::string>& args)
{
    const HostMemory m = readHostMemory();
    std::println("memory: {} MiB available of {} MiB", static_cast<long long>(m.availableMiB), static_cast<long long>(m.totalMiB));
    int rc = 0;
    if (const std::string need = jobArg(args, "memory-mib"); !need.empty()) {
        auto ok = requireMemory(std::atoll(need.c_str()), std::atoll(jobArg(args, "reserve-mib", "2048").c_str()));
        std::println("memory guard: {}", ok ? "ok" : ok.error());
        if (!ok) rc = 1;
    }
    if (const std::string path = jobArg(args, "disk-path"); !path.empty()) {
        std::println("disk at {}: {} MiB free", path, static_cast<long long>(freeDiskMiB(path)));
        if (const std::string need = jobArg(args, "disk-mib"); !need.empty()) {
            auto ok = requireDisk(path, std::atoll(need.c_str()));
            std::println("disk guard: {}", ok ? "ok" : ok.error());
            if (!ok) rc = 1;
        }
    }
    return rc;
}

int runFetchModel(const std::vector<std::string>& args)
{
    const std::string url = jobArg(args, "url"), out = jobArg(args, "out");
    std::string sha = jobArg(args, "sha256");
    if (url.rfind("https://", 0) != 0 || out.empty()) { std::println(stderr, "fetch-model: --url https://... and --out FILE are required"); return 64; }
    if (url.find("huggingface.co/") == std::string::npos && jobArg(args, "any-host").empty()) { std::println(stderr, "fetch-model: only huggingface.co is allowed (pass --any-host 1 to override)"); return 64; }
    if (const char* token = std::getenv("HF_TOKEN"); token && *token) std::println(stderr, "fetch-model: HF_TOKEN is set but this stopgap does not send it (gated models are not supported yet)");
    events::progress(0, 4, "inspecting");
    // 1. what are we about to download: size and checksum from the response headers (Hugging Face LFS files expose both).
    const Run head = run({"curl", "-sIL", "--max-time", "60", url}, true);
    long long size = -1;
    {
        std::istringstream in(head.out);
        std::string line;
        while (std::getline(in, line)) {
            std::string lower = line;
            for (auto& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (lower.rfind("x-linked-size:", 0) == 0) size = std::atoll(line.c_str() + 14);
            else if (size < 0 && lower.rfind("content-length:", 0) == 0) { const long long v = std::atoll(line.c_str() + 15); if (v > 100000) size = v; }
            else if (sha.empty() && lower.rfind("x-linked-etag:", 0) == 0) {
                const auto q1 = line.find('"'), q2 = line.rfind('"');
                if (q1 != std::string::npos && q2 > q1 + 1) sha = line.substr(q1 + 1, q2 - q1 - 1);
            }
        }
    }
    if (size <= 0) { std::println(stderr, "fetch-model: could not determine the file size from the server"); return 2; }
    std::println("file: {}\nsize: {} bytes ({:.2f} GiB)\nsha256: {}", out, size, static_cast<double>(size) / (1024.0 * 1024.0 * 1024.0), sha.empty() ? "(unknown, not verified)" : sha);
    std::fflush(stdout);
    // 2. guards: disk first, explicitly (a partial file already on disk counts toward what is needed)
    const fs::path outPath{out}, part = out + ".part";
    std::error_code ec;
    const long long have = fs::exists(part, ec) ? static_cast<long long>(fs::file_size(part, ec)) : 0;
    if (auto ok = requireDisk(outPath, (size - have) / (1024 * 1024) + 1); !ok) { std::println(stderr, "fetch-model: {}", ok.error()); return 1; }
    if (fs::exists(outPath) && static_cast<long long>(fs::file_size(outPath, ec)) == size) std::println("already complete: {}", out);
    else {
        fs::create_directories(outPath.parent_path(), ec);
        events::progress(1, 4, "downloading");
        events::metric("download.bytes_total", static_cast<double>(size));
        std::println("downloading (resumable) from byte {}", have);
        std::fflush(stdout);
        const Run dl = run({"curl", "-fL", "-C", "-", "--retry", "5", "--retry-delay", "5", "-sS", "-o", part.string(), url}, false);
        if (dl.code != 0) { std::println(stderr, "fetch-model: download failed (curl exit {}); the partial file is kept for resume", dl.code); return 2; }
        if (static_cast<long long>(fs::file_size(part, ec)) != size) { std::println(stderr, "fetch-model: size mismatch after download"); return 2; }
        fs::rename(part, outPath, ec);
        if (ec) { std::println(stderr, "fetch-model: cannot move the file into place: {}", ec.message()); return 1; }
    }
    // 3. verify
    events::progress(3, 4, "verifying");
    if (!sha.empty()) {
        const Run sum = run({"sha256sum", out}, true);
        const std::string got = sum.out.substr(0, 64);
        if (got != sha) { std::println(stderr, "fetch-model: CHECKSUM MISMATCH (expected {}, got {}); removing the file", sha, got); fs::remove(outPath, ec); return 2; }
        std::println("sha256 verified");
    }
    events::progress(4, 4, "done");
    std::println("fetched {}", out);
    return 0;
}

}  // namespace sub0squad
