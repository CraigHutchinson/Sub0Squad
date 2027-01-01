#pragma once
/// @file part.hpp
/// Local project components. A KitPart contributes to a kit, a PartRevision is consumed by a project.

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// Immutable qualified name. Omitting the namespace or version at capture uses local and 1.
struct PartRef
{
    std::string owner, name, version;
    /// Parse owner/name@version or a capture shorthand.
    [[nodiscard]] static PartRef parse(std::string_view ref);
    /// Canonical spelling, independent of catalogue location.
    [[nodiscard]] std::string str() const;
};

/// One retained file relative to the component root.
struct PartFile
{
    std::string role, sha256;
    std::int64_t bytes = 0;
};

/// A predecessor is evidence of ancestry, never an implicit runtime dependency.
struct PartChange
{
    std::string mode, parent, sha256, reason, migration;
    /// Refuse silent rebinding, an invalid pin or an incorrect identity for this operation.
    void validate(const PartRef& output) const;
};

/// The portable part-1 manifest. Scope and mutable catalogue state never enter the digest.
struct PartRevision
{
    PartRef ref;
    std::string purpose, contract, kit, kitHash, licence, origin;
    std::vector<std::string> tasks, themes, targets, examples, acceptance, limits;
    std::map<std::string, PartFile> files;
    std::map<std::string, std::string> dependencies;
    int tests = 0;
    PartChange change{};
    /// Stable manifest in path order.
    [[nodiscard]] std::string manifest() const;
    /// SHA-256 of the canonical manifest.
    [[nodiscard]] std::string digest() const;
};

/// A manifest together with its verified payloads.
struct PartPackage
{
    PartRevision revision;
    std::map<std::string, std::string> contents;
    /// Attach exactly one regular file, rejecting aliases and collisions.
    void add(std::string path, std::string role, std::string bytes);
};

/// All supplied filters must match.
struct PartQuery
{
    std::string task, theme, target, kit, text;
    /// Filter only on public descriptive fields.
    [[nodiscard]] bool matches(const PartRevision& part) const;
};

/// One source of immutable revisions. Inspection and fetch have no execution side effects.
class PartSource
{
public:
    virtual ~PartSource() = default;
    /// Whether this source has any visible bindings.
    [[nodiscard]] virtual bool probe() const = 0;
    /// Matching metadata in stable name order.
    [[nodiscard]] virtual std::vector<PartRevision> search(const PartQuery& query) const = 0;
    /// Read one exact manifest and check its digest.
    [[nodiscard]] virtual PartRevision inspect(const PartRef& ref) const = 0;
    /// Read and verify every payload, including the dependency closure.
    [[nodiscard]] virtual PartPackage fetch(const PartRef& ref) const = 0;
};

/// A single scope in the installation. Empty project selects the personal catalogue.
/// Throws std::runtime_error with the invalid reference or path on a refused operation.
class LocalParts final : public PartSource
{
public:
    /// Drafts are kept separate and are never normal search candidates.
    LocalParts(std::filesystem::path root, std::string_view project, bool drafts = false);
    [[nodiscard]] bool probe() const override;
    [[nodiscard]] std::vector<PartRevision> search(const PartQuery& query) const override;
    [[nodiscard]] PartRevision inspect(const PartRef& ref) const override;
    [[nodiscard]] PartPackage fetch(const PartRef& ref) const override;
    /// Require exact scope membership before reading any payload, including dependencies.
    [[nodiscard]] PartPackage fetchPinned(const PartRef& ref, const std::map<std::string, std::string>& approved) const;
    /// Atomically bind a verified revision. Repeating the same write is harmless.
    void retain(const PartPackage& part) const;
    /// Promote the entire verified closure into the personal catalogue.
    void promote(const PartRef& ref) const;
private:
    std::filesystem::path root_, scope_;
    bool drafts_;
    using Pins = std::map<std::string, std::string>;
    [[nodiscard]] Pins bindings() const;
    void bind(const Pins& pins) const;
    [[nodiscard]] PartRevision readRevision(const std::string& name, const std::string& id) const;
    [[nodiscard]] PartPackage verified(const PartRef& ref, Pins& closure, const Pins& pins) const;
};

/// SHA-256 of arbitrary bytes, including binary artefacts.
[[nodiscard]] std::string partDigest(std::string_view bytes);
/// Read an explicitly selected in-house descriptor and its named inputs without executing anything.
[[nodiscard]] PartPackage importPart(const std::filesystem::path& dir);
/// Capture only the files judged in the accepted pass and its matching tests.
[[nodiscard]] PartPackage capturePart(const std::filesystem::path& dir, const std::string& node, const PartRef& ref,
                                      const std::string& licence, const std::map<std::string, PartPackage>& dependencies);
/// A new empty directory for an isolated gate or staged publication. Removed on scope exit.
class PartStage
{
public:
    explicit PartStage(const std::filesystem::path& parent);
    PartStage(const PartStage&) = delete;
    PartStage& operator=(const PartStage&) = delete;
    ~PartStage();
    /// Atomically move the staged directory into an unused destination.
    void publish(const std::filesystem::path& destination);
    std::filesystem::path path;
};

} // namespace sub0squad
