#pragma once
/// @file run_document.hpp
/// Daemon-owned shared document broker (K2-K4): coordinates a mutable shared document via `sub0canvas::Canvas`, `sub0canvas::BlockIndex`,
/// `sub0canvas::ClaimPolicy::standard()`, and single-writer `RunStoreWriter` segments (`store/segments/doc-*.ndjson` and `doc-broker.ndjson`)
/// with no file spin-locks.

#include "sub0canvas/block_index.hpp"
#include "sub0canvas/canvas.hpp"
#include "sub0canvas/claims.hpp"
#include "sub0squad/run_store.hpp"

#include <cstdint>
#include <expected>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace sub0squad {

/// Result of inspecting a shared document or one named region inside it.
struct DocumentView
{
    int revision = 0;
    std::string path;
    std::string text;
    std::optional<std::string> regionText;
    std::vector<sub0canvas::Claim> claims;
};

/// Result of resolving which region and live claim holder own a declared function.
struct DocumentOwner
{
    std::string region;
    std::string writer;
};

/// Result of committing an edit inside a claimed region of the shared document.
struct DocumentCommitResult
{
    int revision = 0;
    std::size_t blockCarriesEmitted = 0;
    bool renewed = false;
};

/// Single-owner broker for a shared document backed by unified run-store segments and `sub0canvas::Claims`.
class RunDocument
{
public:
    RunDocument() = default;
    ~RunDocument();
    RunDocument(const RunDocument&) = delete;
    RunDocument& operator=(const RunDocument&) = delete;
    RunDocument(RunDocument&&) noexcept;
    RunDocument& operator=(RunDocument&&) noexcept;

    /// Creates `<dir>/<docPath>` with `initialText`; fails if `<dir>/<docPath>` already exists.
    [[nodiscard]] static std::expected<std::unique_ptr<RunDocument>, std::string> create(
        const std::filesystem::path& dir, std::string documentId, std::string docPath, const std::string& initialText,
        std::filesystem::path storeDir = {});

    /// Opens an existing document (replaying any `store/segments/doc-*.ndjson` claim/carry segments). If missing and `seedIfMissing` is provided,
    /// writes it as revision 1.
    [[nodiscard]] static std::expected<std::unique_ptr<RunDocument>, std::string> open(
        const std::filesystem::path& dir, std::string documentId, std::string docPath, std::filesystem::path storeDir = {},
        std::optional<std::string> seedIfMissing = std::nullopt);

    [[nodiscard]] const std::string& path() const;
    [[nodiscard]] std::string text() const;
    [[nodiscard]] std::optional<std::string> regionText(const std::string& region) const;
    [[nodiscard]] DocumentView view(const std::string& region = {}, sub0canvas::Instant now = 0) const;

    [[nodiscard]] std::expected<sub0canvas::Claim, std::string> claim(
        const std::string& writer, const std::string& region, sub0canvas::Instant now, std::int64_t ttl = 300);

    [[nodiscard]] std::expected<sub0canvas::Claim, std::string> renew(
        const std::string& writer, const std::string& region, sub0canvas::Instant now, std::optional<std::int64_t> ttl = std::nullopt);

    [[nodiscard]] std::expected<void, std::string> release(
        const std::string& writer, const std::string& region, sub0canvas::Instant now, const std::string& reason = {});

    [[nodiscard]] std::expected<DocumentCommitResult, std::string> commitRegion(
        const std::string& writer, const std::string& region, const std::string& body, sub0canvas::Instant now);

    [[nodiscard]] std::expected<DocumentCommitResult, std::string> commitRegionLines(
        const std::string& writer, const std::string& region, int from, int to, const std::string& replacement, sub0canvas::Instant now);

    [[nodiscard]] std::optional<DocumentOwner> ownerOfFunction(const std::string& function, sub0canvas::Instant now) const;
    /// K4 cross-writer fault mapping: resolves a 1-based line number in the composed document to its innermost enclosing `#region`
    /// and owning writer (live claim holder, falling back to the last committer of that region).
    [[nodiscard]] std::optional<DocumentOwner> ownerOfLine(int line, sub0canvas::Instant now) const;
    /// K4 cross-writer fault mapping: parses a compile/script/test diagnostic for a `:line` / `line N` or function name and maps it to `{region, writer}`.
    [[nodiscard]] std::optional<DocumentOwner> ownerOfFault(std::string_view diagnostic, sub0canvas::Instant now) const;

    /// K4 invariant: returns any committed region whose latest committed body is no longer present inside its markers (empty = none lost).
    [[nodiscard]] std::vector<std::string> checkNoLostCommits() const;

    [[nodiscard]] const sub0canvas::Store& store() const;
    [[nodiscard]] const sub0canvas::BlockIndex& blockIndex() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

/// In-process mutex-synchronized broker cache for multi-threaded local callers (`shared_page.cpp`) with no file spin-locks.
namespace shared_doc {

[[nodiscard]] std::expected<void, std::string> create(const std::filesystem::path& dir, const std::string& docPath, const std::string& text);
[[nodiscard]] std::expected<void, std::string> claim(const std::filesystem::path& dir, const std::string& docPath, const std::string& writer,
                                                     const std::string& region, std::int64_t now, std::int64_t ttl);
[[nodiscard]] std::expected<void, std::string> renew(const std::filesystem::path& dir, const std::string& docPath, const std::string& writer,
                                                     const std::string& region, std::int64_t now, std::optional<std::int64_t> ttl);
[[nodiscard]] std::expected<void, std::string> release(const std::filesystem::path& dir, const std::string& docPath, const std::string& writer,
                                                       const std::string& region, std::int64_t now);
[[nodiscard]] std::optional<DocumentOwner> ownerOfFunction(const std::filesystem::path& dir, const std::string& docPath,
                                                           const std::string& function, std::int64_t now);
[[nodiscard]] std::optional<DocumentOwner> ownerOfLine(const std::filesystem::path& dir, const std::string& docPath,
                                                       int line, std::int64_t now);
[[nodiscard]] std::optional<DocumentOwner> ownerOfFault(const std::filesystem::path& dir, const std::string& docPath,
                                                        std::string_view diagnostic, std::int64_t now);
[[nodiscard]] std::expected<void, std::string> commit(const std::filesystem::path& dir, const std::string& docPath, const std::string& writer,
                                                      const std::string& region, const std::string& body, std::int64_t now);
[[nodiscard]] std::expected<void, std::string> commitLines(const std::filesystem::path& dir, const std::string& docPath, const std::string& writer,
                                                           const std::string& region, int from, int to, const std::string& text, std::int64_t now);
[[nodiscard]] std::optional<std::string> regionText(const std::filesystem::path& dir, const std::string& docPath, const std::string& region);
[[nodiscard]] std::string text(const std::filesystem::path& dir, const std::string& docPath);
/// Releases the cached `RunDocument` and its open store segment handles for `<dir>/<docPath>`.
void close(const std::filesystem::path& dir, const std::string& docPath);

}  // namespace shared_doc

}  // namespace sub0squad
