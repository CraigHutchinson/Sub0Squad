#include "laid_files.hpp"

#include "sub0platform/file.hpp"
#include "sub0squad/machine_paths.hpp"

#include <algorithm>
#include <print>
#include <sstream>

namespace sub0squad::agent {

namespace fs = std::filesystem;

namespace {

/// A path that stays where it is laid.
bool stays(const fs::path& path) { return !path.empty() && path.is_relative() && std::ranges::none_of(path.lexically_normal(), [](const fs::path& part) { return part == ".."; }); }

}  // namespace

LaidFiles::LaidFiles(fs::path workspace, fs::path list) : workspace_(std::move(workspace)), list_(std::move(list))
{
    std::istringstream left(sub0platform::readFileText(list_));
    for (std::string path; std::getline(left, path);)
        if (stays(path)) takeOut(path);
    std::error_code ec;
    fs::remove(list_, ec);
}

void LaidFiles::lay(const std::map<std::string, std::string>& texts, const std::set<std::string>& own, bool leavesMachine)
{
    std::error_code ec;
    std::string names = sub0platform::readFileText(list_);
    std::vector<std::string> paths;
    for (const auto& [path, text] : texts)
        if (stays(path) && !own.contains(path) && !fs::exists(workspace_ / path, ec)) {
            paths.push_back(path);
            names += path + "\n";
        }
    if (paths.empty()) return;
    if (const auto wrote = sub0platform::writeFile(list_, names); !wrote) {   // what is not on record is not laid
        std::println(stderr, "laid files: {} cannot be written, so nothing is laid", list_.string());
        return;
    }
    for (const std::string& path : paths) {
        const std::string text = leavesMachine ? promptLeavingMachine(texts.at(path)) : texts.at(path);
        const fs::path at = workspace_ / path;
        if (!sub0platform::writeFile(at, text)) continue;
        fs::permissions(at, fs::perms::owner_read | fs::perms::group_read | fs::perms::others_read, ec);
        laid_[path] = text;
    }
}

std::vector<std::string> LaidFiles::remove()
{
    std::vector<std::string> changed;
    for (const auto& [path, text] : laid_) {
        if (sub0platform::readFileText(workspace_ / path) != text) changed.push_back(path);
        takeOut(path);
    }
    laid_.clear();
    std::error_code ec;
    fs::remove(list_, ec);
    return changed;
}

void LaidFiles::takeOut(const std::string& path)
{
    std::error_code ec;
    const fs::path at = workspace_ / path;
    fs::permissions(at, fs::perms::owner_write, fs::perm_options::add, ec);
    fs::remove(at, ec);
    for (fs::path up = at.parent_path(); up != workspace_ && fs::is_empty(up, ec); up = up.parent_path()) fs::remove(up, ec);
}

std::vector<std::string> openedIn(std::string_view stream, const std::map<std::string, std::string>& laid)
{
    std::string calls;
    while (!stream.empty()) {
        const auto end = std::min(stream.find('\n'), stream.size());
        if (const std::string_view line = stream.substr(0, end); line.contains("\"tool_use\"")) calls += std::string{line} + "\n";
        stream.remove_prefix(std::min(end + 1, stream.size()));
    }
    std::vector<std::string> out;
    for (const auto& [path, text] : laid)
        if (calls.contains("\"" + path + "\"") || calls.contains("/" + path + "\"")) out.push_back(path);
    return out;
}

}  // namespace sub0squad::agent
