#pragma once
/// @file run_store.hpp
/// Unified per-workflow Sub0Canvas store (`<workflowDir>/store/`): single-writer append-only `canvas-events-1` segments,
/// content-addressed immutable text bodies (`.bodies/<sha1>`), live streaming text channels (`feeds/`), and deterministic
/// replay across all segments (`loadRunStore`).

#include "sub0canvas/activity.hpp"
#include "sub0canvas/claims.hpp"
#include "sub0canvas/inbox.hpp"
#include "sub0canvas/store.hpp"
#include "sub0squad/engine.hpp"

#include <expected>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// Sanitizes an arbitrary writer name into a safe segment filename stem (`[A-Za-z0-9._-]+`).
[[nodiscard]] std::string safeSegmentName(std::string_view writer);

/// Stores `text` immutably under `<storeDir>/.bodies/<contentId>` if not already present and returns its 40-hex SHA-1 ID.
/// Returns an empty string if the directory or file could not be written.
[[nodiscard]] std::string storeBody(const std::filesystem::path& storeDir, std::string_view text);

/// Reads and content-verifies an immutable body from `<storeDir>/.bodies/<textId>`. Returns nullopt if absent, malformed, or mismatched.
[[nodiscard]] std::optional<std::string> readBody(const std::filesystem::path& storeDir, std::string_view textId);

/// Archives an existing file as `<prefix><n><ext>` in the same directory before overwriting it (preserving prior overrides/disputes).
void archiveExistingFile(const std::filesystem::path& path, std::string_view prefix);

/// Appends `canvas-events-1` events for one writer into a single-writer segment (`<storeDir>/segments/<safeWriter>.ndjson` or
/// `<storeDir>/orchestration.ndjson`), replaying any valid prior lines on open so Lamport timestamps remain strictly monotone.
class RunStoreWriter
{
public:
    /// Opens `segmentPath` for single-writer appends under `writerNs`/`writerName`. Replays valid prior events (discarding a torn final line).
    RunStoreWriter(const std::filesystem::path& segmentPath, std::string document, std::string writerName, std::string writerNs = "squad");
    ~RunStoreWriter();
    RunStoreWriter(const RunStoreWriter&) = delete;
    RunStoreWriter& operator=(const RunStoreWriter&) = delete;
    RunStoreWriter(RunStoreWriter&&) noexcept;
    RunStoreWriter& operator=(RunStoreWriter&&) noexcept;

    /// Canonical segment file path `<storeDir>/segments/<safeWriter>.ndjson`.
    [[nodiscard]] static std::filesystem::path segmentPath(const std::filesystem::path& storeDir, std::string_view writerName);

    [[nodiscard]] sub0canvas::Store& store();
    [[nodiscard]] const sub0canvas::Store& store() const;
    [[nodiscard]] const sub0canvas::WriterId& writer() const;

    [[nodiscard]] std::expected<sub0canvas::PutOutcome, std::string> putItem(const std::string& layer, const std::string& source,
                                                                              const sub0canvas::ItemInput& item);
    [[nodiscard]] sub0canvas::PutResult putLayer(const std::string& layer, const std::string& source,
                                                 const std::vector<sub0canvas::ItemInput>& items);
    [[nodiscard]] sub0canvas::PutResult putLayer(const std::string& layer, const std::string& source,
                                                 const std::vector<sub0canvas::LayerItem>& items);
    [[nodiscard]] std::expected<bool, std::string> setState(const std::string& key, sub0canvas::ItemState state,
                                                              const std::string& actor, const std::string& reason = {});
    [[nodiscard]] std::expected<bool, std::string> link(const std::string& key, const std::string& kind,
                                                          const std::string& target, const std::string& actor);
    [[nodiscard]] std::expected<void, std::string> emitActivity(const sub0canvas::ActivityTouch& touch);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

/// Writes live streaming text channels (`feeds/feeds.json` + `<key>-thinking` / `<key>-answer`) compatible with Sub0Canvas's live provider.
class LiveFeedWriter
{
public:
    LiveFeedWriter(const std::filesystem::path& storeDir, std::string key, std::string label, std::string subject, int tokenLimit = 0);
    ~LiveFeedWriter();
    LiveFeedWriter(const LiveFeedWriter&) = delete;
    LiveFeedWriter& operator=(const LiveFeedWriter&) = delete;
    LiveFeedWriter(LiveFeedWriter&&) noexcept;
    LiveFeedWriter& operator=(LiveFeedWriter&&) noexcept;

    /// Returns a `DeltaSink` that streams thinking and answer chunks into this feed's channel files and updates `feeds.json`.
    [[nodiscard]] DeltaSink deltaSink();

    /// Marks the feed ended and attaches the durable `control` layer record reference.
    void finish(const std::string& document, const std::string& layer, const std::string& recordKey, long tokensUsed = 0);

private:
    struct Impl;
    std::shared_ptr<Impl> impl_;
};

/// Result of replaying an entire `<workflowDir>/store/` directory (`orchestration.ndjson` + all `segments/*.ndjson`).
struct LoadedRunStore
{
    sub0canvas::Store store;
    std::vector<sub0canvas::Event> events;   ///< all parsed valid events before merge deduplication
};

/// The append-only event files in replay order (orchestration first, then sorted writer segments).
[[nodiscard]] std::vector<std::filesystem::path> runStoreEventFiles(const std::filesystem::path& storeDir);

/// Cached per-writer frontiers for append-only external segments.
class RunStoreFrontiers
{
public:
    /// Refresh selected files, parsing only segments which have changed.
    [[nodiscard]] sub0canvas::Frontier refresh(const std::vector<std::filesystem::path>& files);

private:
    struct Segment
    {
        std::uintmax_t size = 0;
        std::filesystem::file_time_type modified{};
        sub0canvas::Frontier frontier;
    };
    std::map<std::filesystem::path, Segment> segments_;
};

/// Loads and deterministically merges `orchestration.ndjson` and `segments/*.ndjson` under `storeDir` into one `sub0canvas::Store`
/// with core, subscription, and claim reducers registered.
[[nodiscard]] LoadedRunStore loadRunStore(const std::filesystem::path& storeDir);

/// Replays an explicitly selected set of writer segments, for independent projections such as the ledger.
[[nodiscard]] LoadedRunStore loadRunStoreFiles(const std::vector<std::filesystem::path>& files);

/// Builds a `ReducerRegistry` containing core, subscription, and claim reducers.
[[nodiscard]] sub0canvas::ReducerRegistry fullReducerRegistry();

/// Appends one `call-1` record per engine call to `<attemptDir>/calls.ndjson` (D3 audit log).
void recordCall(const std::filesystem::path& attemptDir, int turn, const std::string& engine, const ChatResult& reply);

}  // namespace sub0squad
