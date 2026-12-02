#include "sub0squad/shared_page.hpp"

#include "sub0platform/file.hpp"
#include "sub0canvas/blocks.hpp"
#include "sub0canvas/canvas.hpp"
#include "sub0canvas/claims.hpp"

#include <chrono>
#include <fstream>
#include <thread>
#include <vector>

namespace sub0squad {

namespace {

namespace fs = std::filesystem;
using namespace sub0canvas;

constexpr const char* kPage = "page";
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
        if (n.name == name) return &n;
        if (const OutlineNode* inner = find(n.children, name)) return inner;
    }
    return nullptr;
}

}  // namespace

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
    const auto claim = takeClaim((*held)->store, ClaimPolicy::standard(), WriterId{"squad", writer}, request, now);
    if (!claim) return std::unexpected(claim.error().message);
    std::ofstream out(dir / kClaims, std::ios::binary | std::ios::app);
    for (const Event& e : (*held)->made.since(0)) out << eventJson(e) << '\n';
    out.flush();
    if (!out) return std::unexpected("cannot record the claim in " + dir.string());
    return {};
}

std::expected<void, std::string> commitRegion(const fs::path& dir, const std::string& writer, const std::string& region, const std::string& body, std::int64_t now)
{
    auto held = open(dir, writer);
    if (!held) return std::unexpected(held.error());
    const std::string text = sharedPageText(dir);
    const Outline outline = nestInMarkerRegions({}, text);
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
    return {};
}

std::string sharedPageText(const fs::path& dir) { return sub0platform::readFileText(dir / kPage); }

}  // namespace sub0squad
