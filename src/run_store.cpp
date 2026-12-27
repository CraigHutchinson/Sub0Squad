#include "sub0squad/harness_diagnostics.hpp"
#include "sub0squad/run_store.hpp"
#include "text_util.hpp"

#include "json_util.hpp"
#include "sub0canvas/canvas_events.hpp"
#include "sub0canvas/view.hpp"
#include "sub0canvas/virtual_blocks.hpp"
#include "sub0canvas/content_id.hpp"
#include "sub0platform/file.hpp"

#include <cstdio>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <format>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <sstream>
#include <print>

namespace sub0squad {

namespace fs = std::filesystem;

namespace {

std::string isoUtcNow()
{
    const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    const auto days = std::chrono::floor<std::chrono::days>(now);
    const std::chrono::year_month_day ymd{days};
    const std::chrono::hh_mm_ss hms{now - days};
    return std::format("{:04d}-{:02d}-{:02d}T{:02d}:{:02d}:{:02d}Z",
                       static_cast<int>(ymd.year()), static_cast<unsigned>(ymd.month()), static_cast<unsigned>(ymd.day()),
                       hms.hours().count(), hms.minutes().count(), hms.seconds().count());
}

bool isHex40(std::string_view id)
{
    if (id.size() != 40) return false;
    return std::ranges::all_of(id, [](unsigned char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

/// Reads valid `canvas-events-1` events from `file`. Discards a torn final line if it fails to parse.
/// `rewroteTruncated` is set when the file ended with a torn final line (or lacked a header) and needs rewrite before append.
std::vector<sub0canvas::Event> readSegmentFile(const fs::path& file, bool& hasHeader, bool& hadTornTail)
{
    hasHeader = false;
    hadTornTail = false;
    std::ifstream in(file, std::ios::binary);
    if (!in) return {};
    std::vector<sub0canvas::Event> events;
    bool first = true;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (first && line.contains("\"canvas-events-1\"")) {
            first = false;
            hasHeader = true;
            continue;
        }
        first = false;
        auto event = sub0canvas::parseEvent(line);
        hadTornTail = !event;
        if (event) events.push_back(std::move(*event));
    }
    return events;
}

class SegmentLog final : public sub0canvas::Log
{
public:
    SegmentLog(const fs::path& path, const std::string& document, const std::string& producer, bool truncateRewrite,
               const std::vector<sub0canvas::Event>& existing)
    {
        for (const auto& e : existing) memory_.append(e);
        if (path.empty()) return;
        std::error_code ec;
        fs::create_directories(path.parent_path(), ec);
        if (truncateRewrite || !fs::exists(path, ec) || fs::file_size(path, ec) == 0) {
            out_.open(path, std::ios::binary | std::ios::trunc);
            if (out_) {
                out_ << sub0canvas::eventsHeaderLine(document, {{"sub0squad", producer}}) << '\n';
                for (const auto& e : existing) out_ << sub0canvas::eventJson(e) << '\n';
                out_.flush();
            }
        } else {
            out_.open(path, std::ios::binary | std::ios::app);
        }
    }

    void append(const sub0canvas::Event& e) override
    {
        memory_.append(e);
        if (out_) {
            out_ << sub0canvas::eventJson(e) << '\n';
            out_.flush();
        }
    }

    [[nodiscard]] std::vector<sub0canvas::Event> since(std::uint64_t from) const override { return memory_.since(from); }
    [[nodiscard]] std::uint64_t size() const override { return memory_.size(); }

private:
    sub0canvas::MemoryLog memory_;
    std::ofstream out_;
};

std::string safeFeedFileBase(std::string_view key)
{
    std::string out;
    out.reserve(key.size() + 2);
    for (unsigned char c : key) {
        if (c >= 'a' && c <= 'z') out.push_back(static_cast<char>(c));
        else if (c >= 'A' && c <= 'Z') out.push_back(static_cast<char>(c - 'A' + 'a'));
        else if ((c >= '0' && c <= '9') || c == '_' || c == '-') out.push_back(static_cast<char>(c));
        else out.push_back('-');
    }
    if (out.empty() || out.front() == '-' || out.front() == '_') out.insert(out.begin(), 'f');
    return out;
}

struct FeedState
{
    std::string key, label, subject, phase = "waiting";
    std::string thinkingFile, answerFile;
    long used = 0;
    int limit = 0;
    bool hasRecord = false;
    std::string recordDoc, recordLayer, recordKey;
};

std::mutex& feedsMutex()
{
    static std::mutex m;
    return m;
}

void writeFeedEntry(const fs::path& feedsDir, const FeedState& mine)
{
    const fs::path indexFile = feedsDir / "feeds.json";
    std::lock_guard<std::mutex> lock(feedsMutex());
    std::error_code ec;
    fs::create_directories(feedsDir, ec);
    std::vector<FeedState> all;
    const std::string existing = sub0platform::readFileText(indexFile);
    if (!existing.empty()) {
        try {
            simdjson::ondemand::parser parser;
            simdjson::padded_string padded{existing};
            auto doc = parser.iterate(padded);
            for (auto elem : doc.get_array()) {
                FeedState fs;
                for (auto f : elem.get_object()) {
                    const std::string_view k = json::keyOf(f);
                    auto v = f.value();
                    if (k == "key") fs.key = json::toString(v);
                    else if (k == "label") fs.label = json::toString(v);
                    else if (k == "subject") fs.subject = json::toString(v);
                    else if (k == "phase") fs.phase = json::toString(v);
                    else if (k == "thinking") {
                        for (auto tf : v.get_object())
                            if (json::keyOf(tf) == "file") fs.thinkingFile = json::toString(tf.value());
                    } else if (k == "answer") {
                        for (auto af : v.get_object())
                            if (json::keyOf(af) == "file") fs.answerFile = json::toString(af.value());
                    } else if (k == "usage") {
                        for (auto uf : v.get_object()) {
                            const auto uk = json::keyOf(uf);
                            if (uk == "used") fs.used = static_cast<long>(uf.value().get_int64());
                            else if (uk == "limit") fs.limit = static_cast<int>(uf.value().get_int64());
                        }
                    } else if (k == "record") {
                        fs.hasRecord = true;
                        for (auto rf : v.get_object()) {
                            const auto rk = json::keyOf(rf);
                            if (rk == "document") fs.recordDoc = json::toString(rf.value());
                            else if (rk == "layer") fs.recordLayer = json::toString(rf.value());
                            else if (rk == "key") fs.recordKey = json::toString(rf.value());
                        }
                    }
                }
                if (!fs.key.empty() && fs.key != mine.key) all.push_back(std::move(fs));
            }
        } catch (const simdjson::simdjson_error&) {
            all.clear();
        }
    }
    all.push_back(mine);
    json::Writer w;
    w.beginArray();
    for (const auto& entry : all) {
        w.beginObject().kv("key", entry.key).kv("label", entry.label).kv("subject", entry.subject).kv("phase", entry.phase);
        if (!entry.thinkingFile.empty()) w.key("thinking").beginObject().kv("file", entry.thinkingFile).kv("start", 0).endObject();
        if (!entry.answerFile.empty()) w.key("answer").beginObject().kv("file", entry.answerFile).kv("start", 0).endObject();
        if (entry.used > 0 || entry.limit > 0) w.key("usage").beginObject().kv("used", entry.used).kv("limit", entry.limit).endObject();
        if (entry.hasRecord) {
            w.key("record").beginObject().kv("document", entry.recordDoc).kv("layer", entry.recordLayer).kv("key", entry.recordKey).endObject();
        }
        w.endObject();
    }
    w.endArray();
    (void)sub0platform::writeFileAtomic(indexFile, w.take() + "\n");
}

}  // namespace

std::string safeSegmentName(std::string_view writer)
{
    std::string out;
    out.reserve(writer.size());
    for (unsigned char c : writer) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
        out.push_back(ok ? static_cast<char>(c) : '_');
    }
    if (out.empty()) return "writer";
    return out;
}

std::string storeBody(const fs::path& storeDir, std::string_view text)
{
    const std::string id = sub0canvas::contentId(text);
    const fs::path dir = storeDir / ".bodies";
    const fs::path dst = dir / id;
    std::error_code ec;
    if (fs::is_regular_file(dst, ec)) return id;
    fs::create_directories(dir, ec);
    if (ec) return {};
    if (!sub0platform::writeFileAtomic(dst, text)) return {};
    return id;
}

std::optional<std::string> readBody(const fs::path& storeDir, std::string_view textId)
{
    if (!isHex40(textId)) return std::nullopt;
    const fs::path p = storeDir / ".bodies" / std::string{textId};
    std::error_code ec;
    if (!fs::is_regular_file(p, ec)) return std::nullopt;
    std::ifstream in(p, std::ios::binary);
    if (!in) return std::nullopt;
    std::ostringstream ss;
    ss << in.rdbuf();
    std::string body = ss.str();
    if (sub0canvas::contentId(body) != textId) return std::nullopt;
    return body;
}

sub0canvas::ReducerRegistry fullReducerRegistry()
{
    auto reg = sub0canvas::ReducerRegistry::core();
    (void)sub0canvas::registerSubscriptionReducers(reg);
    (void)sub0canvas::registerClaimReducers(reg, sub0canvas::ClaimPolicy::standard());
    (void)sub0canvas::registerCanvasReducers(reg);
    (void)sub0canvas::registerViewReducers(reg);   // view.put@1: what each role keeps open
    (void)sub0canvas::registerVirtualBlockReducers(reg);
    return reg;
}

struct RunStoreWriter::Impl
{
    std::unique_ptr<SegmentLog> log;
    sub0canvas::Store store;
    fs::path workflowDir;   ///< whose `store/segments/` this writes to; empty: a segment of its own somewhere

    Impl(const fs::path& segmentPath, const std::string& document, const std::string& writerName, const std::string& writerNs)
        : log(nullptr), store(makeOptions(segmentPath, document, writerName, writerNs)),
          workflowDir(segmentPath.parent_path().filename() == "segments" ? segmentPath.parent_path().parent_path().parent_path() : fs::path{})
    {}

    sub0canvas::StoreOptions makeOptions(const fs::path& segmentPath, const std::string& document, const std::string& writerName, const std::string& writerNs)
    {
        bool hasHeader = false, hadTornTail = false;
        std::vector<sub0canvas::Event> existing;
        if (!segmentPath.empty()) existing = readSegmentFile(segmentPath, hasHeader, hadTornTail);
        log = std::make_unique<SegmentLog>(segmentPath, document, writerName, hadTornTail || (!existing.empty() && !hasHeader), existing);
        sub0canvas::StoreOptions opts;
        opts.writer = {writerNs, writerName};
        opts.registry = fullReducerRegistry();
        opts.sink = log.get();
        opts.clock = isoUtcNow;
        return opts;
    }

    void replayExisting()
    {
        if (log && log->size() > 0) store.replay(*log, 0);
    }
};

RunStoreWriter::RunStoreWriter(const fs::path& segmentPath, std::string document, std::string writerName, std::string writerNs)
    : impl_(std::make_unique<Impl>(segmentPath, document, writerName, writerNs))
{
    impl_->replayExisting();
}

RunStoreWriter::~RunStoreWriter() = default;
RunStoreWriter::RunStoreWriter(RunStoreWriter&&) noexcept = default;
RunStoreWriter& RunStoreWriter::operator=(RunStoreWriter&&) noexcept = default;

fs::path RunStoreWriter::segmentPath(const fs::path& storeDir, std::string_view writerName)
{
    return storeDir / "segments" / (safeSegmentName(writerName) + ".ndjson");
}

sub0canvas::Store& RunStoreWriter::store() { return impl_->store; }
const sub0canvas::Store& RunStoreWriter::store() const { return impl_->store; }
const sub0canvas::WriterId& RunStoreWriter::writer() const { return impl_->store.writer(); }

// Everything that enters the store does so here: its text is made valid first (one bad byte of a compiler's or a model's must not cost the record), and what
// the store still refuses is said, since most callers carry on whatever the answer.
namespace {

sub0canvas::LayerItem readable(sub0canvas::LayerItem item)
{
    for (std::string* field : {&item.layer, &item.kind, &item.title, &item.detail, &item.key}) *field = text::validUtf8(*field);
    for (auto& anchor : item.anchors) { anchor.blockId = text::validUtf8(anchor.blockId); anchor.path = text::validUtf8(anchor.path); }
    return item;
}

sub0canvas::ItemInput readable(sub0canvas::ItemInput in)
{
    in.item = readable(std::move(in.item));
    in.data = text::validUtf8(in.data);
    in.detailFormat = text::validUtf8(in.detailFormat);
    return in;
}

template <class Item>
std::vector<Item> readable(const std::vector<Item>& items)
{
    std::vector<Item> out;
    out.reserve(items.size());
    for (const Item& item : items) out.push_back(readable(item));
    return out;
}

sub0canvas::PutResult said(sub0canvas::PutResult result, const std::string& layer)
{
    if (result.rejected != 0) std::println(stderr, "run store: {} item(s) of layer '{}' were refused", result.rejected, layer);
    return result;
}

/// Leaves what the store refused in the run's record: its own report of it cannot be refused in turn.
void recordRefused(RunStoreWriter& writer, const fs::path& workflowDir, const std::string& layer, const std::string& subject, const std::string& why)
{
    if (workflowDir.empty() || layer == kHarnessLayer) return;
    (void)publishHarnessReports(writer, workflowDir, {"run-store", "layer " + layer, ""}, {{"harness", "dropped", subject, "the run store refused it: " + why}});
}

template <class T>
std::expected<T, std::string> said(std::expected<T, std::string> result, const char* what, const std::string& key)
{
    if (!result) std::println(stderr, "run store: {} of '{}' was refused: {}", what, key, result.error());
    return result;
}

}  // namespace

std::expected<sub0canvas::PutOutcome, std::string> RunStoreWriter::putItem(const std::string& layer, const std::string& source,
                                                                           const sub0canvas::ItemInput& item)
{
    auto put = said(impl_->store.putItem(layer, text::validUtf8(source), readable(item)), "an item", item.item.key);
    if (!put) recordRefused(*this, impl_->workflowDir, layer, item.item.key.empty() ? item.item.title : item.item.key, put.error() + ": " + item.item.detail);
    return put;
}

sub0canvas::PutResult RunStoreWriter::putLayer(const std::string& layer, const std::string& source,
                                               const std::vector<sub0canvas::ItemInput>& items)
{
    auto put = said(impl_->store.putLayer(layer, text::validUtf8(source), readable(items)), layer);
    if (put.rejected != 0) recordRefused(*this, impl_->workflowDir, layer, layer, std::to_string(put.rejected) + " item(s) of the layer");
    return put;
}

sub0canvas::PutResult RunStoreWriter::putLayer(const std::string& layer, const std::string& source,
                                               const std::vector<sub0canvas::LayerItem>& items)
{
    auto put = said(impl_->store.putLayer(layer, text::validUtf8(source), readable(items)), layer);
    if (put.rejected != 0) recordRefused(*this, impl_->workflowDir, layer, layer, std::to_string(put.rejected) + " item(s) of the layer");
    return put;
}

std::expected<bool, std::string> RunStoreWriter::setState(const std::string& key, sub0canvas::ItemState state,
                                                          const std::string& actor, const std::string& reason)
{
    return said(impl_->store.setState(text::validUtf8(key), state, text::validUtf8(actor), text::validUtf8(reason)), "a state change", key);
}

std::expected<bool, std::string> RunStoreWriter::link(const std::string& key, const std::string& kind,
                                                      const std::string& target, const std::string& actor)
{
    return said(impl_->store.link(text::validUtf8(key), kind, text::validUtf8(target), text::validUtf8(actor)), "a link", key);
}

std::expected<void, std::string> RunStoreWriter::emitActivity(const sub0canvas::ActivityTouch& touch)
{
    sub0canvas::ActivityTouch clean = touch;
    for (std::string* field : {&clean.because, &clean.reason}) *field = text::validUtf8(*field);
    for (auto& target : clean.targets)
        for (std::string* field : {&target.path, &target.item}) *field = text::validUtf8(*field);
    auto ev = sub0canvas::makeActivityEvent(impl_->store.writer(), impl_->store.head() + 1, isoUtcNow(), clean);
    if (!ev) return std::unexpected(ev.error());
    (void)impl_->store.append(*ev);
    return {};
}

struct LiveFeedWriter::Impl
{
    fs::path feedsDir;
    FeedState state;
    std::ofstream thinkingOut, answerOut;
    bool finished = false;
    std::mutex mu;

    Impl(const fs::path& storeDir, std::string key, std::string label, std::string subject, int tokenLimit)
        : feedsDir(storeDir / "feeds")
    {
        const std::string base = safeFeedFileBase(key);
        state.key = std::move(key);
        state.label = std::move(label);
        state.subject = std::move(subject);
        state.phase = "waiting";
        state.thinkingFile = base + "-thinking";
        state.answerFile = base + "-answer";
        state.limit = tokenLimit;
        std::error_code ec;
        fs::create_directories(feedsDir, ec);
        thinkingOut.open(feedsDir / state.thinkingFile, std::ios::binary | std::ios::trunc);
        answerOut.open(feedsDir / state.answerFile, std::ios::binary | std::ios::trunc);
        writeFeedEntry(feedsDir, state);
    }

    ~Impl()
    {
        if (!finished) finish({}, {}, {}, 0);
    }

    void append(std::string_view content, std::string_view reasoning)
    {
        std::lock_guard<std::mutex> lock(mu);
        bool phaseChanged = false;
        if (!reasoning.empty()) {
            if (thinkingOut) { thinkingOut.write(reasoning.data(), static_cast<std::streamsize>(reasoning.size())); thinkingOut.flush(); }
            if (state.phase == "waiting") { state.phase = "thinking"; phaseChanged = true; }
        }
        if (!content.empty()) {
            if (answerOut) { answerOut.write(content.data(), static_cast<std::streamsize>(content.size())); answerOut.flush(); }
            if (state.phase != "answering") { state.phase = "answering"; phaseChanged = true; }
        }
        if (phaseChanged) writeFeedEntry(feedsDir, state);
    }

    void finish(const std::string& document, const std::string& layer, const std::string& recordKey, long tokensUsed)
    {
        std::lock_guard<std::mutex> lock(mu);
        if (finished) return;
        finished = true;
        if (thinkingOut) thinkingOut.close();
        if (answerOut) answerOut.close();
        state.phase = "ended";
        if (tokensUsed > 0) state.used = tokensUsed;
        if (!document.empty() && !layer.empty() && !recordKey.empty()) {
            state.hasRecord = true;
            state.recordDoc = document;
            state.recordLayer = layer;
            state.recordKey = recordKey;
        }
        writeFeedEntry(feedsDir, state);
    }
};

LiveFeedWriter::LiveFeedWriter(const fs::path& storeDir, std::string key, std::string label, std::string subject, int tokenLimit)
    : impl_(std::make_shared<Impl>(storeDir, std::move(key), std::move(label), std::move(subject), tokenLimit))
{}

LiveFeedWriter::~LiveFeedWriter() = default;
LiveFeedWriter::LiveFeedWriter(LiveFeedWriter&&) noexcept = default;
LiveFeedWriter& LiveFeedWriter::operator=(LiveFeedWriter&&) noexcept = default;

DeltaSink LiveFeedWriter::deltaSink()
{
    std::weak_ptr<Impl> weak = impl_;
    return [weak](std::string_view content, std::string_view reasoning) {
        if (auto p = weak.lock()) p->append(content, reasoning);
    };
}

void LiveFeedWriter::finish(const std::string& document, const std::string& layer, const std::string& recordKey, long tokensUsed)
{
    if (impl_) impl_->finish(document, layer, recordKey, tokensUsed);
}

std::vector<fs::path> runStoreEventFiles(const fs::path& storeDir)
{
    std::error_code ec;
    std::vector<fs::path> files;
    if (!fs::is_directory(storeDir, ec)) return files;
    const fs::path orch = storeDir / "orchestration.ndjson";
    if (fs::is_regular_file(orch, ec)) files.push_back(orch);
    const fs::path segDir = storeDir / "segments";
    if (fs::is_directory(segDir, ec)) {
        std::vector<fs::path> segs;
        for (const auto& e : fs::directory_iterator(segDir, ec))
            if (e.is_regular_file(ec) && e.path().extension() == ".ndjson") segs.push_back(e.path());
        std::sort(segs.begin(), segs.end());
        files.insert(files.end(), segs.begin(), segs.end());
    }
    return files;
}

sub0canvas::Frontier RunStoreFrontiers::refresh(const std::vector<fs::path>& files)
{
    std::erase_if(segments_, [&](const auto& entry) { return std::ranges::find(files, entry.first) == files.end(); });
    sub0canvas::Frontier frontier;
    for (const auto& path : files) {
        std::error_code ec;
        const auto size = fs::file_size(path, ec);
        if (ec) continue;
        const auto modified = fs::last_write_time(path, ec);
        if (ec) continue;
        auto it = segments_.find(path);
        if (it == segments_.end() || it->second.size != size || it->second.modified != modified) {
            bool hasHeader = false, hadTornTail = false;
            Segment segment{size, modified, {}};
            for (const auto& event : readSegmentFile(path, hasHeader, hadTornTail)) {
                if (!sub0canvas::isEphemeral(event.kind)) segment.frontier.raise(event.writer, event.lamport);
            }
            it = segments_.insert_or_assign(path, std::move(segment)).first;
        }
        frontier.join(it->second.frontier);
    }
    return frontier;
}

LoadedRunStore loadRunStore(const fs::path& storeDir)
{
    return loadRunStoreFiles(runStoreEventFiles(storeDir));
}

LoadedRunStore loadRunStoreFiles(const std::vector<fs::path>& files)
{
    sub0canvas::StoreOptions opts;
    opts.registry = fullReducerRegistry();
    LoadedRunStore loaded{sub0canvas::Store(std::move(opts)), {}};
    for (const auto& f : files) {
        bool hasHeader = false, hadTornTail = false;
        auto batch = readSegmentFile(f, hasHeader, hadTornTail);
        loaded.events.insert(loaded.events.end(), std::make_move_iterator(batch.begin()), std::make_move_iterator(batch.end()));
    }
    loaded.store.merge(loaded.events);
    return loaded;
}

void recordCall(const std::filesystem::path& attemptDir, int turn, const std::string& engine, const ChatResult& reply)
{
    static std::mutex mu;
    json::Writer w;
    w.beginObject()
        .kv("schema", "call-1")
        .kv("turn", turn)
        .kv("engine", engine)
        .kv("finish", reply.finishReason)
        .kv("tokensIn", reply.promptTokens)
        .kv("tokensOut", reply.completionTokens)
        .endObject();
    std::scoped_lock lk(mu);
    std::error_code ec;
    fs::create_directories(attemptDir, ec);
    std::ofstream out(attemptDir / "calls.ndjson", std::ios::binary | std::ios::app);
    out << w.take() << '\n';
    out.flush();
}

}  // namespace sub0squad
