#include "cmd_archive.hpp"

#include "sub0squad/client.hpp"

#include <cctype>
#include <cstdio>
#include <chrono>
#include <format>
#include <filesystem>
#include <print>

namespace sub0squad {

namespace fs = std::filesystem;

int runArchiveCommand(const std::vector<std::string>& args, const RuntimePaths& paths)
{
    std::string label;
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--label" && i + 1 < args.size()) label = args[++i];
        else { std::println(stderr, "archive [--label TEXT]: unknown option '{}'", args[i]); return 2; }
    }
    for (const char c : label)
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_')) { std::println(stderr, "archive: a label is letters, digits, '-' and '_' (it becomes part of a directory name)"); return 2; }
    if (label.size() > 40) { std::println(stderr, "archive: a label is at most 40 characters"); return 2; }
    if (auto client = ControlClient::connect(paths)) {
        std::println(stderr, "archive: the daemon is running and has the journal open: stop it first (`sub0squad down`), then archive");
        return 1;
    }
    std::error_code ec;
    if (!fs::is_directory(paths.stateDir, ec) || fs::is_empty(paths.stateDir, ec)) { std::println("nothing to archive: {} is empty", paths.stateDir.string()); return 0; }
    const std::string stamp = std::format("{:%Y%m%dT%H%M%SZ}", std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()));   // UTC
    const fs::path root = paths.stateDir.parent_path() / "archive";
    fs::path target = root / (std::string{stamp} + (label.empty() ? "" : "-" + label));
    for (int n = 2; fs::exists(target, ec) && n < 100; ++n) target = root / (std::string{stamp} + (label.empty() ? "" : "-" + label) + "-" + std::to_string(n));   // two archives in one second
    fs::create_directories(target, ec);
    if (ec) { std::println(stderr, "archive: cannot create {}: {}", target.string(), ec.message()); return 1; }
    fs::rename(paths.stateDir, target / "state", ec);
    if (ec) { std::println(stderr, "archive: cannot move {} to {}: {} (nothing was changed)", paths.stateDir.string(), (target / "state").string(), ec.message()); fs::remove(target, ec); return 1; }
    fs::create_directories(paths.stateDir, ec);
    if (ec) { std::println(stderr, "archive: moved the state to {} but cannot create a new {}: {}", target.string(), paths.stateDir.string(), ec.message()); return 1; }
    const fs::path processes = target / "state" / "processes";
    if (fs::is_directory(processes, ec)) {
        fs::copy(processes, paths.stateDir / "processes", fs::copy_options::recursive, ec);
        if (ec) std::println(stderr, "archive: could not carry the registered processes over ({}); they are in {}", ec.message(), processes.string());
    }
    std::println("archived to {}\n{} is new and empty{}", target.string(), paths.stateDir.string(), fs::is_directory(paths.stateDir / "processes", ec) ? " (your registered processes were kept)" : "");
    return 0;
}

}  // namespace sub0squad
