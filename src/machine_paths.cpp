#include "sub0squad/machine_paths.hpp"

#include <cstdlib>
#include <string_view>
#include <system_error>

namespace sub0squad {

namespace fs = std::filesystem;

namespace {

/// Every mention of the directory `place` becomes `word`, and with `inside` a path below it is told without it. `/home/ann` is no part of `/home/anne`.
void replacePlace(std::string& text, const std::string& place, std::string_view word, bool inside)
{
    if (place.size() < 2) return;   // unset, or the root of the disk
    const auto inName = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-'; };
    for (std::size_t at = 0; (at = text.find(place, at)) != std::string::npos;) {
        const std::size_t end = at + place.size();
        if (end < text.size() && inName(text[end])) { at = end; continue; }
        const bool below = inside && end + 1 < text.size() && (text[end] == '/' || text[end] == '\\') && (inName(text[end + 1]) || text[end + 1] == '.');
        text.replace(at, place.size() + (below ? 1 : 0), below ? std::string_view{} : word);
        at += below ? 0 : word.size();
    }
}

/// The ways a directory is written: with `/`, and as the system writes it.
void replaceDirectory(std::string& text, const fs::path& dir, std::string_view word, bool inside)
{
    replacePlace(text, dir.generic_string(), word, inside);
    if (dir.string() != dir.generic_string()) replacePlace(text, dir.string(), word, inside);
}

}  // namespace

std::string withoutMachinePaths(std::string text, const fs::path& workflowDir)
{
    if (!workflowDir.empty()) {
        std::error_code ec;
        const fs::path given = fs::absolute(workflowDir, ec).lexically_normal(), real = fs::weakly_canonical(workflowDir, ec);
        for (const fs::path& dir : {real, given}) replaceDirectory(text, dir.has_filename() ? dir : dir.parent_path(), ".", true);
    }
    for (const char* variable : {"HOME", "USERPROFILE"})
        if (const char* home = std::getenv(variable); home && *home) {
            const fs::path dir{home};
            replaceDirectory(text, dir.has_filename() ? dir : dir.parent_path(), "~", false);
        }
    return text;
}

std::string promptLeavingMachine(std::string text)
{
    std::error_code ec;
    return withoutMachinePaths(std::move(text), fs::current_path(ec));
}

}  // namespace sub0squad
