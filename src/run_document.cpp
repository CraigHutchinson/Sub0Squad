#include "sub0squad/run_document.hpp"

#include "sub0canvas/blocks.hpp"
#include "sub0canvas/markers.hpp"
#include "sub0canvas/skeleton.hpp"
#include "sub0platform/file.hpp"

#include <algorithm>
#include <fstream>
#include <mutex>
#include <sstream>

namespace sub0squad {

namespace fs = std::filesystem;
using namespace sub0canvas;

namespace {

const OutlineNode* findRegionNode(const std::vector<OutlineNode>& nodes, const std::string& name)
{
    for (const OutlineNode& n : nodes) {
        if (n.kind == "region" && n.name == name) return &n;
        if (const OutlineNode* inner = findRegionNode(n.children, name)) return inner;
    }
    return nullptr;
}

std::string indexPathFor(const std::string& docPath)
{
    return docPath == "page" ? "page.js" : docPath;
}

std::string regionTarget(const std::string& docPath, const std::string& region)
{
    return docPath + "#" + region;
}

std::string claimOf(const Store& store, const std::string& docPath, const std::string& writer, const std::string& region, Instant now)
{
    for (const Claim& c : claimsOn(store, TargetKind::region, regionTarget(docPath, region), now))
        if (c.holder == WriterId{"squad", writer}) return c.id;
    return {};
}

std::optional<std::string> extractRegionText(const std::string& page, const std::string& docPath, const std::string& region)
{
    if (page.empty()) return std::nullopt;
    const Outline outline = markerOutline(docPath, page);
    const OutlineNode* node = findRegionNode(outline.nodes, region);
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

StoreOptions makeBrokerStoreOptions()
{
    StoreOptions opts;
    opts.writer = WriterId{"squad", "doc-broker"};
    opts.registry = fullReducerRegistry();
    return opts;
}

std::string normalizeNewlines(std::string_view text)
{
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        if (c != '\r') out.push_back(c);
    }
    return out;
}

}  // namespace

struct RunDocument::Impl
{
    fs::path dir;
    fs::path storeDir;
    fs::path filePath;
    std::string docId;
    std::string docPath;
    Canvas canvas;
    BlockIndex blockIndex;
    ClaimPolicy policy = ClaimPolicy::standard();
    Store mergedStore;
    std::unique_ptr<RunStoreWriter> brokerWriter;
    std::map<std::string, std::unique_ptr<RunStoreWriter>> writers;
    std::map<std::string, std::string> committedRegions;
    std::map<std::string, std::string> lastRegionWriter;

    Impl(fs::path d, fs::path sd, fs::path fp, std::string id, std::string dp)
        : dir(std::move(d)), storeDir(std::move(sd)), filePath(std::move(fp)), docId(std::move(id)), docPath(std::move(dp)),
          mergedStore(makeBrokerStoreOptions())
    {}

    void loadInitialStore()
    {
        std::error_code ec;
        fs::create_directories(storeDir / "segments", ec);
        auto loaded = loadRunStore(storeDir);
        mergedStore = std::move(loaded.store);
        brokerWriter = std::make_unique<RunStoreWriter>(RunStoreWriter::segmentPath(storeDir, "doc-broker"), docId, "doc-broker");
        if (!mergedStore.events().empty()) brokerWriter->store().merge(mergedStore.events());
    }

    RunStoreWriter& writerFor(const std::string& writerName)
    {
        auto& w = writers[writerName];
        if (!w) {
            w = std::make_unique<RunStoreWriter>(RunStoreWriter::segmentPath(storeDir, "doc-" + writerName), docId, writerName);
        }
        if (!mergedStore.events().empty()) w->store().merge(mergedStore.events());
        return *w;
    }

    void absorbLast(RunStoreWriter& w, std::size_t beforeSize)
    {
        const auto& evs = w.store().events();
        if (evs.size() <= beforeSize) return;
        std::vector<Event> added(evs.begin() + static_cast<std::ptrdiff_t>(beforeSize), evs.end());
        mergedStore.merge(std::move(added));
    }
};

RunDocument::~RunDocument() = default;
RunDocument::RunDocument(RunDocument&&) noexcept = default;
RunDocument& RunDocument::operator=(RunDocument&&) noexcept = default;

std::expected<std::unique_ptr<RunDocument>, std::string> RunDocument::create(
    const fs::path& dir, std::string documentId, std::string docPath, const std::string& initialText, fs::path storeDir)
{
    if (docPath.empty()) return std::unexpected("document path must not be empty");
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec) return std::unexpected("cannot create document directory " + dir.string() + ": " + ec.message());
    const fs::path fp = dir / docPath;
    if (fs::exists(fp, ec)) return std::unexpected(dir.string() + " already holds a page");
    if (fp.has_parent_path()) fs::create_directories(fp.parent_path(), ec);
    if (!sub0platform::writeFileAtomic(fp, initialText)) return std::unexpected("cannot write the page in " + dir.string());

    if (storeDir.empty()) storeDir = dir / "store";
    auto doc = std::unique_ptr<RunDocument>(new RunDocument());
    doc->impl_ = std::make_unique<Impl>(dir, std::move(storeDir), fp, std::move(documentId), std::move(docPath));
    doc->impl_->loadInitialStore();
    doc->impl_->canvas.addFile(doc->impl_->docPath, initialText);
    doc->impl_->blockIndex.setTurn(1);
    doc->impl_->blockIndex.setBirthRevision("r1");
    doc->impl_->blockIndex.update(indexPathFor(doc->impl_->docPath), initialText);
    return doc;
}

std::expected<std::unique_ptr<RunDocument>, std::string> RunDocument::open(
    const fs::path& dir, std::string documentId, std::string docPath, fs::path storeDir, std::optional<std::string> seedIfMissing)
{
    if (docPath.empty()) return std::unexpected("document path must not be empty");
    const fs::path fp = dir / docPath;
    std::error_code ec;
    if (!fs::is_regular_file(fp, ec)) {
        if (seedIfMissing) return create(dir, std::move(documentId), std::move(docPath), *seedIfMissing, std::move(storeDir));
        return std::unexpected("missing shared document: " + fp.string());
    }
    const std::string initialText = sub0platform::readFileText(fp);
    if (storeDir.empty()) storeDir = dir / "store";
    auto doc = std::unique_ptr<RunDocument>(new RunDocument());
    doc->impl_ = std::make_unique<Impl>(dir, std::move(storeDir), fp, std::move(documentId), std::move(docPath));
    doc->impl_->loadInitialStore();
    doc->impl_->canvas.addFile(doc->impl_->docPath, initialText);
    doc->impl_->blockIndex.setTurn(1);
    doc->impl_->blockIndex.setBirthRevision("r1");
    doc->impl_->blockIndex.update(indexPathFor(doc->impl_->docPath), initialText);
    return doc;
}

const std::string& RunDocument::path() const { return impl_->docPath; }

std::string RunDocument::text() const { return impl_->canvas.text(impl_->docPath); }

std::optional<std::string> RunDocument::regionText(const std::string& region) const
{
    return extractRegionText(text(), impl_->docPath, region);
}

DocumentView RunDocument::view(const std::string& region, Instant now) const
{
    DocumentView v;
    v.revision = impl_->canvas.revision(impl_->docPath);
    v.path = impl_->docPath;
    v.text = text();
    if (!region.empty()) v.regionText = regionText(region);
    v.claims = liveClaims(impl_->mergedStore, now);
    return v;
}

std::expected<Claim, std::string> RunDocument::claim(const std::string& writer, const std::string& region, Instant now, std::int64_t ttl)
{
    if (writer.empty() || region.empty()) return std::unexpected("claim requires writer and region");
    ClaimRequest request;
    request.kind = TargetKind::region;
    request.target = regionTarget(impl_->docPath, region);
    request.path = impl_->docPath;
    request.mode = "write";
    request.ttl = std::clamp<std::int64_t>(ttl, 1, impl_->policy.modes.at("write").maxTtl);
    const auto bound = bindClaimRegions(impl_->canvas, std::move(request), &impl_->blockIndex);
    if (!bound) return std::unexpected(bound.error());

    RunStoreWriter& w = impl_->writerFor(writer);
    const std::size_t before = w.store().events().size();
    const auto res = takeClaim(w.store(), impl_->policy, w.writer(), *bound, now);
    impl_->absorbLast(w, before);
    if (!res) return std::unexpected(res.error().message);
    return *res;
}

std::expected<Claim, std::string> RunDocument::renew(
    const std::string& writer, const std::string& region, Instant now, std::optional<std::int64_t> ttl)
{
    const std::string id = claimOf(impl_->mergedStore, impl_->docPath, writer, region, now);
    if (id.empty()) return std::unexpected(writer + " holds no live claim on " + region);
    RunStoreWriter& w = impl_->writerFor(writer);
    const std::size_t before = w.store().events().size();
    const auto res = renewClaim(w.store(), w.writer(), id, ttl, now, impl_->policy);
    impl_->absorbLast(w, before);
    if (!res) return std::unexpected(res.error());
    return *res;
}

std::expected<void, std::string> RunDocument::release(
    const std::string& writer, const std::string& region, Instant now, const std::string& reason)
{
    const std::string id = claimOf(impl_->mergedStore, impl_->docPath, writer, region, now);
    if (id.empty()) return std::unexpected(writer + " holds no claim on " + region);
    RunStoreWriter& w = impl_->writerFor(writer);
    const std::size_t before = w.store().events().size();
    const auto res = releaseClaim(w.store(), w.writer(), id, now, reason);
    impl_->absorbLast(w, before);
    if (!res) return std::unexpected(res.error());
    return {};
}

std::expected<DocumentCommitResult, std::string> RunDocument::commitRegion(
    const std::string& writer, const std::string& region, const std::string& body, Instant now)
{
    const std::string curText = text();
    const Outline outline = markerOutline(impl_->docPath, curText);
    const OutlineNode* node = findRegionNode(outline.nodes, region);
    if (!node) return std::unexpected("the page has no region " + region);

    Transaction tx;
    tx.path = impl_->docPath;
    tx.baseRevision = impl_->canvas.revision(impl_->docPath);
    tx.by = writer;
    CanvasOp op;
    if (node->last > node->first + 1) {
        op.kind = CanvasOp::Kind::replaceLines;
        op.from = node->first + 1;
        op.to = node->last - 1;
    } else {
        op.kind = CanvasOp::Kind::insertAfter;
        op.from = node->first;
    }
    op.text = body;
    tx.ops.push_back(std::move(op));

    Canvas scratch = impl_->canvas;
    const TxResult applied = applyWithinClaims(scratch, tx, impl_->mergedStore, WriterId{"squad", writer}, now, &impl_->blockIndex);
    if (!applied.ok) return std::unexpected(applied.error);

    const std::string nextText = scratch.text(impl_->docPath);
    if (!sub0platform::writeFileAtomic(impl_->filePath, nextText)) {
        return std::unexpected("cannot write the page in " + impl_->dir.string());
    }
    impl_->canvas = std::move(scratch);

    const std::size_t prevEvs = impl_->blockIndex.events().size();
    impl_->blockIndex.setTurn(applied.revision);
    impl_->blockIndex.setBirthRevision("r" + std::to_string(applied.revision));
    impl_->blockIndex.update(indexPathFor(impl_->docPath), nextText);

    std::size_t carries = 0;
    if (impl_->brokerWriter && impl_->blockIndex.events().size() > prevEvs) {
        const std::size_t beforeBroker = impl_->brokerWriter->store().events().size();
        carries = emitBlockCarries(impl_->brokerWriter->store(), impl_->blockIndex.events(), prevEvs);
        impl_->absorbLast(*impl_->brokerWriter, beforeBroker);
    }

    impl_->committedRegions[region] = normalizeNewlines(body);
    impl_->lastRegionWriter[region] = writer;

    bool renewed = false;
    if (const std::string id = claimOf(impl_->mergedStore, impl_->docPath, writer, region, now); !id.empty()) {
        auto r = renew(writer, region, now, std::nullopt);
        if (!r) return std::unexpected(r.error());
        renewed = true;
    }
    return DocumentCommitResult{applied.revision, carries, renewed};
}

std::expected<DocumentCommitResult, std::string> RunDocument::commitRegionLines(
    const std::string& writer, const std::string& region, int from, int to, const std::string& replacement, Instant now)
{
    const auto body = regionText(region);
    if (!body) return std::unexpected("the page has no region " + region);
    std::vector<std::string> lines;
    std::istringstream in(*body);
    for (std::string line; std::getline(in, line);) lines.push_back(line);
    if (from < 1 || to < from || to > static_cast<int>(lines.size())) {
        return std::unexpected(region + " has " + std::to_string(lines.size()) + " lines: " + std::to_string(from) + "-" + std::to_string(to) +
                               " is not among them");
    }
    lines.erase(lines.begin() + from - 1, lines.begin() + to);
    if (!replacement.empty()) lines.insert(lines.begin() + from - 1, replacement);
    std::string next;
    for (std::size_t i = 0; i < lines.size(); ++i) next += (i ? "\n" : "") + lines[i];
    return commitRegion(writer, region, next, now);
}

std::optional<DocumentOwner> RunDocument::ownerOfFunction(const std::string& function, Instant now) const
{
    const std::string cur = text();
    const auto declared = cur.contains("@@ ") ? expandSkeleton(cur, indexPathFor(impl_->docPath)) : Skeleton{};
    const Outline outline = markerOutline(indexPathFor(impl_->docPath), declared.text.empty() ? cur : declared.text);
    std::vector<std::string> parents, around;
    std::size_t matches = 0;
    const auto locate = [&](const auto& self, const std::vector<OutlineNode>& nodes) -> void {
        for (const auto& node : nodes) {
            if ((node.kind == "function" || node.kind == "method") && (node.name == function || node.qualifiedName == function)) {
                around = parents;
                ++matches;
            }
            const bool isRegion = node.kind == "region";
            if (isRegion) parents.push_back(node.name);
            self(self, node.children);
            if (isRegion) parents.pop_back();
        }
    };
    locate(locate, outline.nodes);
    if (matches != 1 || around.empty()) return std::nullopt;
    DocumentOwner owner{around.back(), {}};
    for (auto name = around.rbegin(); name != around.rend() && owner.writer.empty(); ++name) {
        for (const Claim& c : claimsOn(impl_->mergedStore, TargetKind::region, regionTarget(impl_->docPath, *name), now)) {
            owner.writer = c.holder.writer;
        }
        if (owner.writer.empty()) {
            if (auto it = impl_->lastRegionWriter.find(*name); it != impl_->lastRegionWriter.end()) owner.writer = it->second;
        }
    }
    return owner;
}

std::optional<DocumentOwner> RunDocument::ownerOfLine(int line, Instant now) const
{
    if (line <= 0) return std::nullopt;
    const std::string cur = text();
    const Outline outline = markerOutline(indexPathFor(impl_->docPath), cur);
    std::vector<std::string> parents, around;
    const auto locate = [&](const auto& self, const std::vector<OutlineNode>& nodes) -> void {
        for (const auto& node : nodes) {
            if (node.kind == "region" && line >= node.first && line <= node.last) {
                parents.push_back(node.name);
                around = parents;
                self(self, node.children);
                parents.pop_back();
            } else {
                self(self, node.children);
            }
        }
    };
    locate(locate, outline.nodes);
    if (around.empty()) return std::nullopt;
    DocumentOwner owner{around.back(), {}};
    for (auto name = around.rbegin(); name != around.rend() && owner.writer.empty(); ++name) {
        for (const Claim& c : claimsOn(impl_->mergedStore, TargetKind::region, regionTarget(impl_->docPath, *name), now)) {
            owner.writer = c.holder.writer;
        }
        if (owner.writer.empty()) {
            if (auto it = impl_->lastRegionWriter.find(*name); it != impl_->lastRegionWriter.end()) owner.writer = it->second;
        }
    }
    return owner;
}

std::optional<DocumentOwner> RunDocument::ownerOfFault(std::string_view diagnostic, Instant now) const
{
    // 1. Try `:line` (e.g. `page.js:12` or `page.js:12:5`) or `line N`.
    const auto parsePos = [](std::string_view s, std::size_t pos) -> int {
        if (pos >= s.size() || !std::isdigit(static_cast<unsigned char>(s[pos]))) return 0;
        int n = 0;
        while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos])) && n < 1'000'000) {
            n = n * 10 + (s[pos++] - '0');
        }
        return n;
    };
    const std::string fileMatch = indexPathFor(impl_->docPath) + ":";
    for (std::size_t pos = diagnostic.find(fileMatch); pos != std::string_view::npos; pos = diagnostic.find(fileMatch, pos + 1)) {
        if (const int ln = parsePos(diagnostic, pos + fileMatch.size()); ln > 0) {
            if (auto own = ownerOfLine(ln, now)) return own;
        }
    }
    for (std::size_t pos = diagnostic.find("line "); pos != std::string_view::npos; pos = diagnostic.find("line ", pos + 5)) {
        if (const int ln = parsePos(diagnostic, pos + 5); ln > 0) {
            if (auto own = ownerOfLine(ln, now)) return own;
        }
    }
    // 2. Try stack frame `at <fn> (` or `function <fn>` or `<fn> is not defined`.
    const auto identAt = [](std::string_view s, std::size_t pos) -> std::string {
        std::size_t end = pos;
        while (end < s.size() && (std::isalnum(static_cast<unsigned char>(s[end])) || s[end] == '_' || s[end] == '$')) ++end;
        return std::string{s.substr(pos, end - pos)};
    };
    for (std::size_t pos = diagnostic.find("at "); pos != std::string_view::npos; pos = diagnostic.find("at ", pos + 3)) {
        const std::string fn = identAt(diagnostic, pos + 3);
        if (!fn.empty()) {
            if (auto own = ownerOfFunction(fn, now)) return own;
        }
    }
    for (std::size_t pos = diagnostic.find("function "); pos != std::string_view::npos; pos = diagnostic.find("function ", pos + 9)) {
        const std::string fn = identAt(diagnostic, pos + 9);
        if (!fn.empty()) {
            if (auto own = ownerOfFunction(fn, now)) return own;
        }
    }
    return std::nullopt;
}

std::vector<std::string> RunDocument::checkNoLostCommits() const
{
    std::vector<std::string> lost;
    const std::string cur = text();
    for (const auto& [region, expected] : impl_->committedRegions) {
        const auto curRegion = extractRegionText(cur, impl_->docPath, region);
        if (!curRegion || normalizeNewlines(*curRegion) != expected) lost.push_back(region);
    }
    return lost;
}

const Store& RunDocument::store() const { return impl_->mergedStore; }
const BlockIndex& RunDocument::blockIndex() const { return impl_->blockIndex; }

// ---- shared_doc: in-process synchronized cache -------------------------------------------------------------------------

namespace shared_doc {

namespace {

struct CacheEntry
{
    std::mutex mutex;
    std::unique_ptr<RunDocument> doc;
};

std::mutex gCacheMutex;
std::map<std::string, std::shared_ptr<CacheEntry>> gCache;

std::string cacheKey(const fs::path& dir, const std::string& docPath)
{
    std::error_code ec;
    const fs::path canon = fs::weakly_canonical(dir / docPath, ec);
    return (ec ? (dir / docPath) : canon).lexically_normal().string();
}

std::shared_ptr<CacheEntry> entryFor(const fs::path& dir, const std::string& docPath)
{
    const std::string k = cacheKey(dir, docPath);
    std::lock_guard lock(gCacheMutex);
    auto& ptr = gCache[k];
    if (!ptr) ptr = std::make_shared<CacheEntry>();
    return ptr;
}

std::expected<RunDocument*, std::string> ensureOpened(CacheEntry& e, const fs::path& dir, const std::string& docPath)
{
    if (!e.doc) {
        auto opened = RunDocument::open(dir, dir.filename().string().empty() ? "shared" : dir.filename().string(), docPath);
        if (!opened) return std::unexpected(opened.error());
        e.doc = std::move(*opened);
    }
    return e.doc.get();
}

}  // namespace

std::expected<void, std::string> create(const fs::path& dir, const std::string& docPath, const std::string& initialText)
{
    auto entry = entryFor(dir, docPath);
    std::lock_guard lock(entry->mutex);
    auto created = RunDocument::create(dir, dir.filename().string().empty() ? "shared" : dir.filename().string(), docPath, initialText);
    if (!created) return std::unexpected(created.error());
    entry->doc = std::move(*created);
    return {};
}

std::expected<void, std::string> claim(const fs::path& dir, const std::string& docPath, const std::string& writer,
                                       const std::string& region, std::int64_t now, std::int64_t ttl)
{
    auto entry = entryFor(dir, docPath);
    std::lock_guard lock(entry->mutex);
    auto doc = ensureOpened(*entry, dir, docPath);
    if (!doc) return std::unexpected(doc.error());
    auto c = (*doc)->claim(writer, region, now, ttl);
    if (!c) return std::unexpected(c.error());
    return {};
}

std::expected<void, std::string> renew(const fs::path& dir, const std::string& docPath, const std::string& writer,
                                       const std::string& region, std::int64_t now, std::optional<std::int64_t> ttl)
{
    auto entry = entryFor(dir, docPath);
    std::lock_guard lock(entry->mutex);
    auto doc = ensureOpened(*entry, dir, docPath);
    if (!doc) return std::unexpected(doc.error());
    auto c = (*doc)->renew(writer, region, now, ttl);
    if (!c) return std::unexpected(c.error());
    return {};
}

std::expected<void, std::string> release(const fs::path& dir, const std::string& docPath, const std::string& writer,
                                         const std::string& region, std::int64_t now)
{
    auto entry = entryFor(dir, docPath);
    std::lock_guard lock(entry->mutex);
    auto doc = ensureOpened(*entry, dir, docPath);
    if (!doc) return std::unexpected(doc.error());
    return (*doc)->release(writer, region, now);
}

std::optional<DocumentOwner> ownerOfFunction(const fs::path& dir, const std::string& docPath,
                                             const std::string& function, std::int64_t now)
{
    auto entry = entryFor(dir, docPath);
    std::lock_guard lock(entry->mutex);
    auto doc = ensureOpened(*entry, dir, docPath);
    if (!doc) return std::nullopt;
    return (*doc)->ownerOfFunction(function, now);
}

std::optional<DocumentOwner> ownerOfLine(const fs::path& dir, const std::string& docPath, int line, std::int64_t now)
{
    auto entry = entryFor(dir, docPath);
    std::lock_guard lock(entry->mutex);
    auto doc = ensureOpened(*entry, dir, docPath);
    if (!doc) return std::nullopt;
    return (*doc)->ownerOfLine(line, now);
}

std::optional<DocumentOwner> ownerOfFault(const fs::path& dir, const std::string& docPath,
                                          std::string_view diagnostic, std::int64_t now)
{
    auto entry = entryFor(dir, docPath);
    std::lock_guard lock(entry->mutex);
    auto doc = ensureOpened(*entry, dir, docPath);
    if (!doc) return std::nullopt;
    return (*doc)->ownerOfFault(diagnostic, now);
}

std::expected<void, std::string> commit(const fs::path& dir, const std::string& docPath, const std::string& writer,
                                        const std::string& region, const std::string& body, std::int64_t now)
{
    auto entry = entryFor(dir, docPath);
    std::lock_guard lock(entry->mutex);
    auto doc = ensureOpened(*entry, dir, docPath);
    if (!doc) return std::unexpected(doc.error());
    auto res = (*doc)->commitRegion(writer, region, body, now);
    if (!res) return std::unexpected(res.error());
    return {};
}

std::expected<void, std::string> commitLines(const fs::path& dir, const std::string& docPath, const std::string& writer,
                                             const std::string& region, int from, int to, const std::string& replacement, std::int64_t now)
{
    auto entry = entryFor(dir, docPath);
    std::lock_guard lock(entry->mutex);
    auto doc = ensureOpened(*entry, dir, docPath);
    if (!doc) return std::unexpected(doc.error());
    auto res = (*doc)->commitRegionLines(writer, region, from, to, replacement, now);
    if (!res) return std::unexpected(res.error());
    return {};
}

std::optional<std::string> regionText(const fs::path& dir, const std::string& docPath, const std::string& region)
{
    auto entry = entryFor(dir, docPath);
    std::lock_guard lock(entry->mutex);
    auto doc = ensureOpened(*entry, dir, docPath);
    if (!doc) return std::nullopt;
    return (*doc)->regionText(region);
}

std::string text(const fs::path& dir, const std::string& docPath)
{
    auto entry = entryFor(dir, docPath);
    std::lock_guard lock(entry->mutex);
    auto doc = ensureOpened(*entry, dir, docPath);
    if (!doc) return sub0platform::readFileText(dir / docPath);
    return (*doc)->text();
}

void close(const fs::path& dir, const std::string& docPath)
{
    const std::string k = cacheKey(dir, docPath);
    std::shared_ptr<CacheEntry> entry;
    {
        std::lock_guard lock(gCacheMutex);
        auto it = gCache.find(k);
        if (it == gCache.end()) return;
        entry = std::move(it->second);
        gCache.erase(it);
    }
    if (entry) {
        std::lock_guard lock(entry->mutex);
        entry->doc.reset();
    }
}

}  // namespace shared_doc

}  // namespace sub0squad
