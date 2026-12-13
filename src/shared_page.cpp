#include "sub0squad/shared_page.hpp"

#include "sub0squad/run_document.hpp"

namespace sub0squad {

namespace {
constexpr const char* kPage = "page";
}  // namespace

std::expected<void, std::string> createSharedPage(const std::filesystem::path& dir, const std::string& text)
{
    return shared_doc::create(dir, kPage, text);
}

std::expected<void, std::string> claimRegion(const std::filesystem::path& dir, const std::string& writer, const std::string& region,
                                             std::int64_t now, std::int64_t ttl)
{
    return shared_doc::claim(dir, kPage, writer, region, now, ttl);
}

std::expected<void, std::string> releaseRegion(const std::filesystem::path& dir, const std::string& writer, const std::string& region,
                                               std::int64_t now)
{
    return shared_doc::release(dir, kPage, writer, region, now);
}

std::optional<RegionOwner> ownerOfFunction(const std::filesystem::path& dir, const std::string& function, std::int64_t now)
{
    auto owned = shared_doc::ownerOfFunction(dir, kPage, function, now);
    if (!owned) return std::nullopt;
    return RegionOwner{std::move(owned->region), std::move(owned->writer)};
}

std::expected<void, std::string> commitRegion(const std::filesystem::path& dir, const std::string& writer, const std::string& region,
                                              const std::string& body, std::int64_t now)
{
    return shared_doc::commit(dir, kPage, writer, region, body, now);
}

std::optional<std::string> regionText(const std::filesystem::path& dir, const std::string& region)
{
    return shared_doc::regionText(dir, kPage, region);
}

std::expected<void, std::string> commitRegionLines(const std::filesystem::path& dir, const std::string& writer, const std::string& region,
                                                   int from, int to, const std::string& text, std::int64_t now)
{
    return shared_doc::commitLines(dir, kPage, writer, region, from, to, text, now);
}

std::string sharedPageText(const std::filesystem::path& dir)
{
    return shared_doc::text(dir, kPage);
}

}  // namespace sub0squad
