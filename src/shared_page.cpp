#include "sub0squad/shared_page.hpp"

#include "sub0platform/file.hpp"
#include "sub0canvas/blocks.hpp"
#include "sub0canvas/canvas.hpp"
#include "sub0canvas/claims.hpp"
#include "sub0canvas/markers.hpp"
#include "sub0canvas/skeleton.hpp"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <sstream>
#include <thread>
#include <vector>

namespace sub0squad {

namespace {

namespace fs = std::filesystem;
using namespace sub0canvas;

constexpr const char* kPage = "page";
constexpr const char* kPageSource = "page.js";   // the language the page is read as: the library reads no code in a file whose name says nothing
constexpr const char* kClaims = "claims.ndjson";

/// The claim store replayed from the directory, held with its lock: what it emits is appended to the file.
struct Held
{
    sub0platform::FileLock lock;
    MemoryLog made;
    Store store;
};

std::expected<std::unique_ptr<Held>, std::string> open(const fs::path& dir, const std::string& writer)
{
    for (int tries = 0; tries < 2000; ++tries) {
        auto lock = sub0platform::FileLock::tryExclusive(dir / "lock");
        if (!lock) return std::unexpected("cannot lock " + dir.string() + ": " + lock.error().message);
        if (!*lock) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            continue;
        }
        StoreOptions options;
        options.writer = WriterId{"squad", writer};
        auto held = std::unique_ptr<Held>(new Held{std::move(**lock), {}, Store{StoreOptions{}}});
        options.sink = &held->made;
        if (!registerClaimReducers(options.registry)) return std::unexpected(std::string{"the claim reducers are already registered"});
        held->store = Store(std::move(options));
        std::vector<Event> events;
        std::ifstream in(dir / kClaims, std::ios::binary);
        for (std::string line; std::getline(in, line);) {
            auto e = parseEvent(line);
            if (!e) return std::unexpected("a claim event cannot be read: " + e.error());
            events.push_back(std::move(*e));
        }
        held->store.merge(std::move(events));
        return held;
    }
    return std::unexpected(dir.string() + " stayed locked");
}

const OutlineNode* find(const std::vector<OutlineNode>& nodes, const std::string& name)
{
    for (const OutlineNode& n : nodes) {
        if (n.kind == "region" && n.name == name) return &n;
        if (const OutlineNode* inner = find(n.children, name)) return inner;
    }
    return nullptr;
}

/// Appends the claim events `held` made to the file.
std::expected<void, std::string> record(const Held& held, const fs::path& dir)
{
    std::ofstream out(dir / kClaims, std::ios::binary | std::ios::app);
    for (const Event& e : held.made.since(0)) out << eventJson(e) << '\n';
    out.flush();
    if (!out) return std::unexpected("cannot record the claim in " + dir.string());
    return {};
}

std::string regionTarget(const std::string& region) { return std::string{kPage} + "#" + region; }

/// The id of `writer`'s live claim on exactly `region`; empty: none.
std::string claimOf(const Store& store, const std::string& writer, const std::string& region, std::int64_t now)
{
    for (const Claim& c : claimsOn(store, TargetKind::region, regionTarget(region), now))
        if (c.holder == WriterId{"squad", writer}) return c.id;
    return {};
}

}  // namespace

std::expected<void, std::string> releaseRegion(const fs::path& dir, const std::string& writer, const std::string& region, std::int64_t now)
{
    auto held = open(dir, writer);
    if (!held) return std::unexpected(held.error());
    const std::string id = claimOf((*held)->store, writer, region, now);
    if (id.empty()) return std::unexpected(writer + " holds no claim on " + region);
    if (auto done = releaseClaim((*held)->store, WriterId{"squad", writer}, id, now); !done) return std::unexpected(done.error());
    return record(**held, dir);
}

std::optional<RegionOwner> ownerOfFunction(const fs::path& dir, const std::string& function, std::int64_t now)
{
    auto held = open(dir, "reader");
    if (!held) return std::nullopt;
    const std::string text = sharedPageText(dir);
    const auto declared = text.contains("@@ ") ? expandSkeleton(text, kPageSource) : Skeleton{};
    const Outline outline = markerOutline(kPageSource, declared.text.empty() ? text : declared.text);
    std::vector<std::string> parents, around;
    std::size_t matches = 0;
    const auto locate = [&](const auto& self, const std::vector<OutlineNode>& nodes) -> void {
        for (const auto& node : nodes) {
            if ((node.kind == "function" || node.kind == "method") &&
                (node.name == function || node.qualifiedName == function)) {
                around = parents;
                ++matches;
            }
            const bool region = node.kind == "region";
            if (region) parents.push_back(node.name);
            self(self, node.children);
            if (region) parents.pop_back();
        }
    };
    locate(locate, outline.nodes);
    if (matches != 1) return std::nullopt;
    if (around.empty()) return std::nullopt;
    RegionOwner owner{around.back(), {}};
    for (auto name = around.rbegin(); name != around.rend() && owner.writer.empty(); ++name)
        for (const Claim& c : claimsOn((*held)->store, TargetKind::region, regionTarget(*name), now)) owner.writer = c.holder.writer;
    return owner;
}

std::expected<void, std::string> createSharedPage(const fs::path& dir, const std::string& text)
{
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (fs::exists(dir / kPage, ec)) return std::unexpected(dir.string() + " already holds a page");
    if (!sub0platform::writeFileAtomic(dir / kPage, text)) return std::unexpected("cannot write the page in " + dir.string());
    return {};
}

std::expected<void, std::string> claimRegion(const fs::path& dir, const std::string& writer, const std::string& region, std::int64_t now, std::int64_t ttl)
{
    auto held = open(dir, writer);
    if (!held) return std::unexpected(held.error());
    ClaimRequest request;
    request.kind = TargetKind::region;
    request.target = std::string{kPage} + "#" + region;
    request.ttl = ttl;
    Canvas canvas;
    canvas.addFile(kPage, sharedPageText(dir));
    const auto bound = bindClaimRegions(canvas, std::move(request));
    if (!bound) return std::unexpected(bound.error());
    const auto claim = takeClaim((*held)->store, ClaimPolicy::standard(), WriterId{"squad", writer}, *bound, now);
    if (!claim) return std::unexpected(claim.error().message);
    return record(**held, dir);
}

std::expected<void, std::string> commitRegion(const fs::path& dir, const std::string& writer, const std::string& region, const std::string& body, std::int64_t now)
{
    auto held = open(dir, writer);
    if (!held) return std::unexpected(held.error());
    const std::string text = sharedPageText(dir);
    const Outline outline = markerOutline(kPage, text);
    const OutlineNode* node = find(outline.nodes, region);
    if (!node) return std::unexpected("the page has no region " + region);
    Canvas canvas;
    canvas.addFile(kPage, text);
    Transaction tx;
    tx.path = kPage;
    tx.baseRevision = 1;
    tx.by = writer;
    CanvasOp op;
    if (node->last > node->first + 1) {
        op.from = node->first + 1;
        op.to = node->last - 1;
    } else {
        op.kind = CanvasOp::Kind::insertAfter;
        op.from = node->first;
    }
    op.text = body;
    tx.ops.push_back(op);
    const TxResult done = applyWithinClaims(canvas, tx, (*held)->store, WriterId{"squad", writer}, now);
    if (!done.ok) return std::unexpected(done.error);
    if (!sub0platform::writeFileAtomic(dir / kPage, canvas.text(kPage))) return std::unexpected("cannot write the page in " + dir.string());
    // The commit may have been allowed by a claim on a region around this one: only the writer's claim on the region itself is renewed.
    if (const std::string id = claimOf((*held)->store, writer, region, now); !id.empty())
        if (auto renewed = renewClaim((*held)->store, WriterId{"squad", writer}, id, std::nullopt, now, ClaimPolicy::standard()); !renewed)
            return std::unexpected(renewed.error());
    return record(**held, dir);
}

std::optional<std::string> regionText(const fs::path& dir, const std::string& region)
{
    const std::string page = sharedPageText(dir);
    const Outline outline = markerOutline(kPage, page);
    const OutlineNode* node = find(outline.nodes, region);
    if (!node) return std::nullopt;
    std::string body;
    std::istringstream in(page);
    int line = 0;
    for (std::string text; std::getline(in, text);) {
        if (++line <= node->first || line >= node->last) continue;
        if (!text.empty() && text.back() == '\r') text.pop_back();
        body += (line == node->first + 1 ? "" : "\n") + text;
    }
    return body;
}

std::expected<void, std::string> commitRegionLines(const fs::path& dir, const std::string& writer, const std::string& region, int from, int to,
                                                   const std::string& text, std::int64_t now)
{
    // Only the region's holder may change it, so what is read here is still what the commit replaces.
    const auto body = regionText(dir, region);
    if (!body) return std::unexpected("the page has no region " + region);
    std::vector<std::string> lines;
    std::istringstream in(*body);
    for (std::string line; std::getline(in, line);) lines.push_back(line);
    if (from < 1 || to < from || to > static_cast<int>(lines.size()))
        return std::unexpected(region + " has " + std::to_string(lines.size()) + " lines: " + std::to_string(from) + "-" + std::to_string(to) + " is not among them");
    lines.erase(lines.begin() + from - 1, lines.begin() + to);
    if (!text.empty()) lines.insert(lines.begin() + from - 1, text);
    std::string next;
    for (std::size_t i = 0; i < lines.size(); ++i) next += (i ? "\n" : "") + lines[i];
    return commitRegion(dir, writer, region, next, now);
}

std::string sharedPageText(const fs::path& dir) { return sub0platform::readFileText(dir / kPage); }

}  // namespace sub0squad
