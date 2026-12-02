#pragma once
// One document many jobs write (design-first.md 3.8, M1): the page, its claim events and a lock in one directory, so separate processes share them. A writer
// claims a `// #region <name>` and replaces what is inside it; Sub0Canvas's region claims decide (claims.hpp), and every change is made under the lock.
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>

namespace sub0squad {

/// Writes the first revision; refuses a directory that already holds a page.
[[nodiscard]] std::expected<void, std::string> createSharedPage(const std::filesystem::path& dir, const std::string& text);

/// A write claim on `region` until `now + ttl`; the error names the holder in the way and its expiry.
[[nodiscard]] std::expected<void, std::string> claimRegion(const std::filesystem::path& dir, const std::string& writer, const std::string& region, std::int64_t now,
                                                          std::int64_t ttl = 3600);

/// Ends `writer`'s claim on `region`.
[[nodiscard]] std::expected<void, std::string> releaseRegion(const std::filesystem::path& dir, const std::string& writer, const std::string& region, std::int64_t now);

struct RegionOwner
{
    std::string region;   // the innermost region declaring the function
    std::string writer;   // its holder at `now`, or that of the nearest region around it; empty: nobody
};

/// Where a failure naming `function` goes; nothing when no region declares it (as `function name(` or an `@@` stub).
[[nodiscard]] std::optional<RegionOwner> ownerOfFunction(const std::filesystem::path& dir, const std::string& function, std::int64_t now);

/// Replaces the lines between the region's markers with `body`, when `writer` holds it, and renews that claim. Refused, changing nothing: no such region, not held, or markers broken.
[[nodiscard]] std::expected<void, std::string> commitRegion(const std::filesystem::path& dir, const std::string& writer, const std::string& region,
                                                           const std::string& body, std::int64_t now);

/// The lines between the region's markers, without the last line end; nothing when there is no such region.
[[nodiscard]] std::optional<std::string> regionText(const std::filesystem::path& dir, const std::string& region);

/// Replaces lines `from..to` of the region, 1-based inside it, so edits elsewhere on the page never move them; as `commitRegion` otherwise.
[[nodiscard]] std::expected<void, std::string> commitRegionLines(const std::filesystem::path& dir, const std::string& writer, const std::string& region,
                                                                int from, int to, const std::string& text, std::int64_t now);

/// The page as it stands ("" when there is none).
[[nodiscard]] std::string sharedPageText(const std::filesystem::path& dir);

}  // namespace sub0squad
