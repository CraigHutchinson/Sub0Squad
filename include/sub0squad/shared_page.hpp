#pragma once
// One document many jobs write (design-first.md 3.8, M1): the page, its claim events and a lock in one directory, so separate processes share them. A writer
// claims a `// #region <name>` and replaces what is inside it; Sub0Canvas's region claims decide (claims.hpp), and every change is made under the lock.
#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>

namespace sub0squad {

/// Writes the first revision; refuses a directory that already holds a page.
[[nodiscard]] std::expected<void, std::string> createSharedPage(const std::filesystem::path& dir, const std::string& text);

/// A write claim on `region` until `now + ttl`; the error names the holder in the way and its expiry.
[[nodiscard]] std::expected<void, std::string> claimRegion(const std::filesystem::path& dir, const std::string& writer, const std::string& region, std::int64_t now,
                                                          std::int64_t ttl = 3600);

/// Replaces the lines between the region's markers with `body`, when `writer` holds it. Refused, changing nothing: no such region, not held, or markers broken.
[[nodiscard]] std::expected<void, std::string> commitRegion(const std::filesystem::path& dir, const std::string& writer, const std::string& region,
                                                           const std::string& body, std::int64_t now);

/// The page as it stands ("" when there is none).
[[nodiscard]] std::string sharedPageText(const std::filesystem::path& dir);

}  // namespace sub0squad
