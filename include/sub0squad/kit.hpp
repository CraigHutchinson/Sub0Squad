#pragma once
/// @file kit.hpp
/// A kit: how one kind of deliverable is scaffolded, checked and delivered, as DATA (`kit-1`). Code lives in runners
/// (docs/architecture/kit-core.md). Parsing, identity and the content hash are pure; only readKitDir, writeKitDir and KitCatalogue::load touch files.
///
/// A kit directory, wherever it is (embedded from `registry/kits/<family>/<kind>@<n>/`, a user's kits, a workflow's snapshot):
///   `kit.json`      the manifest; a long text (`brief`, `facts`, `ownScaffoldBrief`, `planBrief`, `planItems`, `discoveryBrief`) may be `"@file:<name>"`, a file
///                   beside it, whose last line break ends the file and not the text
///   `files/<path>`  every KitFile, at its workspace path
///   `roles.json`    `{"stub": ["<path>", ...]}`; absent: every file is an instrument
/// A manifest may name `"parts": ["<name>", ...]`: what several kits share, kept once under `registry/parts/<name>/` (KitPart) and resolved into the kit as it
/// is read. Once read, a kit is its fields, texts and files: the names are not kept, so the hash, a snapshot and `writeKitDir` see one self-contained kit.

#include "sub0squad/registry_files.hpp"

#include <array>
#include <compare>
#include <expected>
#include <filesystem>
#include <map>
#include <span>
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

/// One run of the delivered program that an integration must pass: it exits 0, writes `contains` when that is given, and, when it is the capture, writes
/// something, which becomes the screen capture of the report.
struct AcceptanceRun
{
    std::vector<std::string> args{};
    std::string contains{};
    bool capture = false;
};

/// The test rule the judge applies (docs/architecture/loop-core.md 5.7): each test is judged by what it says it is for (new, preserve, fix, guard) against the
/// baseline, not by how much of a suite fails on a stub. It is the only rule; a kit names it as `judge.testRule` and a kit that names the retired `testerRule` is refused.
inline constexpr std::string_view kTestRule = "intent";

/// What the judge needs; a rule set is named so a run records which one judged it.
struct JudgeRules
{
    std::string testRule = std::string{kTestRule};   ///< `intent`, the only rule (verdict.hpp applies it)
    int defaultMinTests = 1;              ///< used when an item gives none
    int nearPassMinTests = 3;             ///< a near pass needs at least this many tests ...
    int nearPassMaxFailPercent = 15;      ///< ... and at most this share failing, or one test
    int sameFailuresMinTests = 5;         ///< "the same tests fail again": the tests are suspect ...
    int sameFailuresMaxFailPercent = 40;
    bool countSubtests = true;            ///< leaf tests count toward the minimum (a parent with 3 subtests is 3)

    [[nodiscard]] std::string id() const;  ///< stable text of every field, recorded in the verdict

    /// The one near-pass rule: some tests fail, and either just one of `nearPassMinTests` or more, or at most `nearPassMaxFailPercent` of them. Such code is
    /// repaired, not divided, however small its suite.
    [[nodiscard]] bool nearPass(long total, long failed) const
    {
        return failed >= 1 && failed < total && total >= nearPassMinTests && (failed == 1 || failed * 100 <= total * nearPassMaxFailPercent);
    }
};

/// Where one field, one paragraph of a text or one file of a resolved kit came from (`kit show ID --sources`). Not part of the kit: neither hashed nor written.
struct KitSource
{
    std::string field;   ///< the manifest's name for it; `files/<path>` for a file
    std::string part;    ///< the part that gave it; "" : the kit's own directory
    std::string value;   ///< a text's paragraph, or the field's JSON; "" for a file
};

/// The manifest (`kit.json`) and its files.
struct KitManifest
{
    KitId id;
    std::string description;
    std::string runner;                     ///< a registered runner id ("node-test", "ctest", "unittest")
    std::vector<std::string> targets;       ///< where its output runs: "browser", "node", "native", "python"; "desktop" (a window); later "terminal"
    std::vector<std::string> children;      ///< kit ids without a version ("web/library") a node of this kit may contain
    std::vector<std::string> needs;         ///< host tools: "node", "chrome", "cmake", "ninja", "cxx", "python3", "qt6" (hostTool)
    std::vector<std::string> cannot;        ///< known limits, shown to the planner
    std::string testSuffix;                 ///< "tests/x<testSuffix>" tests "src/x.<ext>"
    std::string sourceGlob;                 ///< files a developer item may own
    std::string deliverableStyle, brief, facts, ownScaffoldBrief;
    bool divideBySections = false;
    /// The named rule set the plan of a project of this kit is mended and checked by (plan_checks.hpp, plan_scaffold.hpp); "" : none beyond every plan's.
    /// "cpp-interface": the plan carries the headers and a stub per developer file, which compile and link. "web-modules": a stub per developer script, an
    /// item that writes the page, and dependencies wherever one item loads another's file.
    std::string planRules{};
    std::string modulePath{};               ///< where a planned module's source goes, `{module}` standing for its name ("" = `src/{module}.js`)
    std::vector<std::string> hostCalls{};   ///< method names the platform's own objects have: `camera.lookAt()` is no call on a module `camera`
    // How this kit's language imports from the project and stubs a function (stubs.hpp); "" or empty: nothing is stubbed.
    std::string importPattern{};            ///< a regular expression with two groups: the names and the module (module first when `moduleFiles` is given)
    std::vector<std::string> moduleFiles{}; ///< for a dotted module, the files it may be, `{module}` standing for its path; empty: the module is a relative path
    std::string stubFunction{};             ///< a function that exists and does nothing right, `{name}` standing for its name
    // How a test of this kit's language carries the judge's test rule (describeTestRule, verdict.hpp); both or neither.
    std::string lineComment{};              ///< what starts a comment line: "//", "#"; "" : its tests hold no comment, and no worker is told the rule
    std::string stubFailure{};              ///< how a test of new behaviour fails against a stub: "a failed assertion rather than a hang"
    std::string planBrief{};                ///< what a plan for this kit must supply, as every planner is told; "" : nothing beyond every plan's
    std::string planItems{};                ///< which items it has and what they wait for, told only to a planner that decides them (describeKit); one
                                            ///< whose items the harness derives from the design is not given a second statement of them
    std::vector<std::string> requestWords;  ///< detection hints for triage
    std::vector<std::string> tasks{};       ///< positive discovery facets, independent of requestWords
    std::vector<std::string> themes{};      ///< positive discovery facets, independent of requestWords
    std::string authorDiscipline{};         ///< optional author ladder qualifier (for example modelling)
    std::string discoveryBrief{};          ///< specialist guidance for selecting and planning with this kit
    JudgeRules judge;
    std::vector<KitFile> files;             ///< sorted by path
    std::string contentHash;                ///< sub0canvas::contentId over toJson(*this) and every file's path, role and content
    std::vector<KitSource> sources{};       ///< what gave each piece, when it was read from a directory; a snapshot's pieces are all its own

    [[nodiscard]] const KitFile* file(std::string_view path) const;
    [[nodiscard]] std::vector<std::string> instrumentPaths() const;
};

/// The canonical `kit.json` of `kit`: every field in one order, long texts inline. parseKit of it (with the same files) gives the same hash.
[[nodiscard]] std::string toJson(const KitManifest& kit);

/// The kit as a planner is told of it, for every place that offers kits: its id, test suffix and targets, what it provides (the brief for a plan that
/// carries its own interface, where the kit has one), what it cannot do, which kits a project of it may contain, what its plan must supply and how its items are divided.
[[nodiscard]] std::string describeKit(const KitManifest& kit);

/// Parse `kit.json` text plus the files beside it. `texts` holds the side files a long field may name as `"@file:brief.md"` (brief, facts,
/// ownScaffoldBrief, planBrief, planItems, discoveryBrief). Refuses unknown or repeated fields, a wrong schema, id or type, a missing runner name, an unknown tester or plan rule, an
/// unresolved "@file:", duplicate file paths, and absolute or `..` paths.
[[nodiscard]] std::expected<KitManifest, std::string> parseKit(std::string_view manifestJson, std::vector<KitFile> files,
                                                              const std::map<std::string, std::string>& texts = {});

/// One axis kits share (a language, a page, a test helper), `registry/parts/<name>/`:
///   `part.json`   manifest fields: runner, testSuffix, modulePath, sourceGlob, planRules, importPattern, moduleFiles, stubFunction, hostCalls, lineComment,
///                 stubFailure, and needs and cannot, whose entries join the kit's (a part's first). What a kit is chosen by (id, description, facets,
///                 requestWords, children) is the kit's alone.
///   `brief.md`, `facts.md`, `plan.md`, `items.md`   a paragraph each, after the kit's own `brief`, `facts`, `planBrief` and `planItems`, in the order named
///   `files/`, `roles.json`   as a kit's
/// Every piece is optional. A field, entry or file given by two sources is refused, naming both: there is no override, so a part that fits only half is split.
struct KitPart
{
    std::string fields;                          ///< part.json; "" : none
    std::map<std::string, std::string> texts;    ///< by the manifest's field
    std::vector<KitFile> files;
};
using KitParts = std::map<std::string, KitPart>;

/// The built-in parts, by name. Throws std::runtime_error when one is wrong: a broken build.
[[nodiscard]] const KitParts& kitParts();

/// Read a kit directory (the layout above). Refuses what parseKit refuses, and: a symbolic link or other non-file, a file over 1 MiB, a directory
/// other than `files/`, a `roles.json` with another field or naming a file the kit does not have.
[[nodiscard]] std::expected<KitManifest, std::string> readKitDir(const std::filesystem::path& dir);

/// The fields of a kit directory's manifest (`judge.<name>` for one field of the judge's rules), and `part <name>: <field>` of each part it names, whose removal leaves the resolved kit, and so its content
/// hash, as it is: each restates what the kit has without it, a code default, and gives a rule a second home in data. Empty when the directory does not
/// resolve. `test_kit` holds every built-in kit to none.
[[nodiscard]] std::vector<std::string> restatedFields(const FileTree& kitDir);

/// Write `kit` as the directory `dir` (the canonical `kit.json`, long texts inline), replacing what is there. It is built beside `dir` and renamed
/// into place, so a reader never sees half a kit under that name. The snapshot taken at submit.
[[nodiscard]] std::expected<void, std::string> writeKitDir(const KitManifest& kit, const std::filesystem::path& dir);

/// Read-only catalogue filters. Nonempty facets intersect by exact, ASCII case-insensitive value.
struct KitQuery
{
    std::string_view task{}, theme{}, target{}, runner{};
    std::string_view text{};   ///< every ASCII alphanumeric query token must occur in the kit's ID, facets, runner or legacy description
    std::string_view suggestFor{};   ///< rank task/theme phrases found in a natural-language request, omitting kits with no positive match

    /// Set one named facet or query; false for an unknown key, an empty value or a repeated key.
    bool set(std::string_view key, std::string_view value);
};

/// Every kit that can be named: the built-ins, then a user's. Immutable once loaded.
class KitCatalogue
{
public:
    /// The built-ins and every `<userDir>/<family>/<kind>@<n>/`; an empty or absent `userDir` gives the built-ins alone. A user kit that cannot be
    /// read, whose id is not its directory's, or that takes a built-in's id fails the load: a kit that is silently not there would be worse.
    [[nodiscard]] static std::expected<KitCatalogue, std::string> load(const std::filesystem::path& userDir);
    /// Only the kits `<dir>/<family>/<kind>@<n>/`, no built-ins: a workflow's snapshot. A directory that is not there gives an empty catalogue.
    [[nodiscard]] static std::expected<KitCatalogue, std::string> readSnapshot(const std::filesystem::path& dir);
    [[nodiscard]] const KitManifest* find(const KitId& id) const;
    [[nodiscard]] const KitManifest* find(std::string_view text) const;  ///< "web/app@1"
    /// Query the whole catalogue in ID order, or suggestion score then ID when suggestFor is set. Results borrow this catalogue.
    [[nodiscard]] std::vector<const KitManifest*> query(const KitQuery& filters = {}) const;
    [[nodiscard]] std::span<const KitManifest> all() const { return kits_; }  ///< sorted by id

private:
    std::vector<KitManifest> kits_;
};

/// One concise row per result, including discovery facets; used for CLI queries and planner indexes.
[[nodiscard]] std::string kitIndex(std::span<const KitManifest* const> kits, bool asJson = false);

/// Compact, one-based page for a bounded planning prompt. All matching IDs remain reachable by page.
[[nodiscard]] std::string kitIndexPage(std::span<const KitManifest* const> kits, std::size_t page = 1);

/// Full inspection of one exact kit, including planning constraints, discovery guidance and file roles.
[[nodiscard]] std::string kitDetail(const KitManifest& kit, bool asJson = false);

/// The resolved kit piece by piece, each field, paragraph and file with the part (or the kit) it came from.
[[nodiscard]] std::string kitSources(const KitManifest& kit);

/// Initial planning presentation: complete compact index plus the leading task-specific kit details.
[[nodiscard]] std::string kitPlanningIndex(const KitCatalogue& kits, std::string_view request);

/// The built-in catalogue (registry_files.hpp), read on first use. Throws std::runtime_error when an embedded kit is wrong: a broken build.
[[nodiscard]] const KitCatalogue& builtinKits();
/// The built-in kit `id`. Throws std::runtime_error when there is none: for the ids the code itself names.
[[nodiscard]] const KitManifest& builtinKit(std::string_view id);

}  // namespace sub0squad
