#pragma once
/// @file part_workflow.hpp
/// Frozen, in-house module discovery and immutable workflow selections.
#include "sub0squad/part.hpp"
#include "sub0squad/plan.hpp"

#include <expected>

namespace sub0squad {

struct EngineProfile;
/// Local HTTP completion engines only. Known loopback relays are hosted even if mislabelled.
[[nodiscard]] bool localPartsEngine(const EngineProfile& engine);

/// Verified files for the consuming workspace. Only the producer check sees package tests.
struct PartMount
{
    std::map<std::string, PartPackage> selected;
    std::map<std::string, std::string> sources;
    std::string lock;
    /// Check what the actual kit ran or delivered, including links and missing sources.
    [[nodiscard]] std::expected<void, std::string> check(const std::filesystem::path& root) const;
};

/// A decision, including the explicit choice to build, requires an opted-in workflow.
[[nodiscard]] bool usesParts(const Plan& plan);
/// Whether a writer proposes a new release rather than just consuming a module.
[[nodiscard]] bool developsParts(const Plan& plan);
/// Seed editable sources and mandatory predecessor tests from the verified workflow copy.
[[nodiscard]] std::expected<void, std::string> preparePartOutputs(const std::filesystem::path& dir, Plan& plan,
                                                                std::string_view expected);
/// Identity of an ordered set of revision pins, independent of its storage location.
[[nodiscard]] std::string partsCatalogueId(const std::map<std::string, std::string>& pins);
/// Freeze eligible personal releases or only the approved project releases and their approved dependencies.
[[nodiscard]] std::expected<std::string, std::string> freezeParts(const LocalParts& source, const std::filesystem::path& dir,
    const std::map<std::string, std::string>* approved = nullptr);
/// Open only the workflow's copy, matching the journal identity when supplied.
[[nodiscard]] LocalParts frozenParts(const std::filesystem::path& dir, std::string_view expected = {});
/// Compact metadata for a human or local planner. No source code or tests.
[[nodiscard]] std::string partBrief(const std::filesystem::path& dir, std::string_view expected, bool local = true);
/// Preview only, first plan adoption, or revalidation of an existing lock.
enum class PartAction { preview, adopt, verify };
/// Resolve the closed set of exact pins with no live catalogue fallback.
[[nodiscard]] std::expected<PartMount, std::string> resolveParts(const std::filesystem::path& dir, const Plan& plan,
    PartAction action = PartAction::verify, std::string_view expected = {}, const std::string& item = {});
/// Validation sees the read-only modules as existing files. Never serialise the projection.
/// A snapshot identity permits preview before adoption. Without it, an existing lock is required.
[[nodiscard]] std::expected<Plan, std::string> projectParts(const std::filesystem::path& dir, const Plan& plan, std::string_view expected = {});
} // namespace sub0squad
