#pragma once
/// @file file_util.hpp
/// The file operations several units share: whole files and whole trees.

#include "sub0platform/file.hpp"

#include <expected>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace sub0squad::files {

/// The text of `p`; "" when it cannot be read.
[[nodiscard]] inline std::string slurp(const std::filesystem::path& p) { return sub0platform::readFileText(p); }

/// Write `text` to `p`, creating parent directories; false on failure.
inline bool writeFile(const std::filesystem::path& p, const std::string& text) { return sub0platform::writeFile(p, text).has_value(); }

/// Remove `dir` cleanly (NTFS/fuseblk-safe) and recreate it empty; false on failure.
inline bool resetDir(const std::filesystem::path& dir)
{
    (void)sub0platform::removeTree(dir);
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return !ec;
}

/// Recursive copy that overwrites; a missing source is not an error. What could not be copied is: a tree half there is judged, or delivered, as if it were whole.
[[nodiscard]] inline std::expected<void, std::string> copyTree(const std::filesystem::path& from, const std::filesystem::path& to)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::exists(from)) return {};
    fs::create_directories(to, ec);
    if (!ec) fs::copy(from, to, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
    if (ec) return std::unexpected("cannot copy '" + from.generic_string() + "' to '" + to.generic_string() + "': " + ec.message());
    return {};
}

/// Every file under `dir`, relative to it with generic separators, in the directory's own order.
[[nodiscard]] inline std::vector<std::string> filesUnder(const std::filesystem::path& dir)
{
    namespace fs = std::filesystem;
    std::vector<std::string> out;
    for (const auto& e : fs::recursive_directory_iterator(dir))
        if (e.is_regular_file()) out.push_back(fs::relative(e.path(), dir).generic_string());
    return out;
}

}  // namespace sub0squad::files
