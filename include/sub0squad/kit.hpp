#pragma once
/// @file kit.hpp
/// A kit: how one kind of deliverable is scaffolded, checked and delivered, as DATA (`kit-1`). Code lives in runners
/// (docs/architecture/kit-core.md). This unit is pure: parsing, identity and the content hash. Nothing here reads a file.

#include <compare>
#include <expected>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// `family/kind@version`, for example `web/app@1`. Parsed and printed in one place only.
struct KitId
{
    std::string family;  ///< [a-z0-9-]+
    std::string kind;    ///< [a-z0-9-]+
    int version = 0;     ///< 1 or more

    [[nodiscard]] std::string str() const;  ///< "web/app@1"
    /// The one accepted spelling is the one str() prints: no leading zero, no spaces, no upper case.
    [[nodiscard]] static std::expected<KitId, std::string> parse(std::string_view text);
    auto operator<=>(const KitId&) const = default;
};

/// One file a kit supplies to every workspace (helpers, build files, the stub page). `role` says who may touch it.
struct KitFile
{
    /// instrument: never editable by an item; stub: the plan may replace it.
    enum class Role { instrument, stub };

    std::string path;  ///< workspace-relative, generic separators
    std::string content;
    Role role = Role::instrument;
};

/// What the judge needs; a rule set is named so a run records which one judged it.
struct JudgeRules
{
    std::string testerRule = "share-70";  ///< "share-70" | "justified" (verdict.hpp)
    int defaultMinTests = 1;              ///< used when an item gives none
    int nearPassMinTests = 10;            ///< a near pass needs at least this many tests ...
    int nearPassMaxFailPercent = 15;      ///< ... and at most this share failing
    int sameFailuresMinTests = 5;         ///< "the same tests fail again": the tests are suspect ...
    int sameFailuresMaxFailPercent = 40;
    bool countSubtests = true;            ///< leaf tests count toward the minimum (a parent with 3 subtests is 3)

    [[nodiscard]] std::string id() const;  ///< stable text of every field, recorded in the verdict
};

/// The manifest (`kit.json`) and its files.
struct KitManifest
{
    KitId id;
    std::string description;
    std::string runner;                     ///< a registered runner id ("node-test", "ctest", "unittest")
    std::vector<std::string> targets;       ///< where its output runs: "browser", "node", "native", "python"; later "terminal", "desktop"
    std::vector<std::string> children;      ///< kit ids without a version ("web/library") a node of this kit may contain
    std::vector<std::string> needs;         ///< host tools: "node", "chrome", "cmake", "ninja", "cxx", "python3"
    std::vector<std::string> cannot;        ///< known limits, shown to the planner
    std::string testSuffix;                 ///< "tests/x<testSuffix>" tests "src/x.<ext>"
    std::string sourceGlob;                 ///< files a developer item may own
    std::string deliverableStyle, brief, facts, ownScaffoldBrief;
    bool divideBySections = false;
    std::vector<std::string> requestWords;  ///< detection hints for triage
    JudgeRules judge;
    std::vector<KitFile> files;             ///< sorted by path
    std::string contentHash;                ///< sub0canvas::contentId over toJson(*this) and every file's path, role and content

    [[nodiscard]] const KitFile* file(std::string_view path) const;
    [[nodiscard]] std::vector<std::string> instrumentPaths() const;
};

/// The canonical `kit.json` of `kit`: every field in one order, long texts inline. parseKit of it (with the same files) gives the same hash.
[[nodiscard]] std::string toJson(const KitManifest& kit);

/// Parse `kit.json` text plus the files beside it. `texts` holds the side files a long field may name as `"@file:brief.md"` (brief, facts,
/// ownScaffoldBrief). Refuses unknown or repeated fields, a wrong schema, id or type, a missing runner name, an unknown tester rule, an
/// unresolved "@file:", duplicate file paths, and absolute or `..` paths.
[[nodiscard]] std::expected<KitManifest, std::string> parseKit(std::string_view manifestJson, std::vector<KitFile> files,
                                                              const std::map<std::string, std::string>& texts = {});

}  // namespace sub0squad
