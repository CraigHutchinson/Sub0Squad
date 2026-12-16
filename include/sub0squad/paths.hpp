#pragma once
/// @file paths.hpp
/// Where the daemon keeps its state and its control socket. Linux backend of the future IRuntimePaths seam
/// (DESIGN.md section 20 (archived: docs/archive.md)); nothing else in the tree decides a location.

#include <filesystem>
#include <string>
#include <string_view>
#include <utility>

namespace sub0squad {

/// All locations derived from one root. `SUB0SQUAD_HOME` (tests, side-by-side instances) puts everything under one directory;
/// otherwise state follows `XDG_STATE_HOME` and the control socket `XDG_RUNTIME_DIR`.
struct RuntimePaths
{
    std::filesystem::path stateDir;    ///< journal, jobs, ledger
    std::filesystem::path runtimeDir;  ///< control socket, instance lock (0700)

    /// Resolve from the environment. Never creates anything.
    [[nodiscard]] static RuntimePaths fromEnvironment();

    [[nodiscard]] std::filesystem::path controlSocket() const { return runtimeDir / "control.sock"; }
    [[nodiscard]] std::filesystem::path instanceLock() const { return runtimeDir / "daemon.lock"; }
    [[nodiscard]] std::filesystem::path ledgerFile() const { return stateDir / "ledger.ndjson"; }
    [[nodiscard]] std::filesystem::path workflowsDir() const { return stateDir / "workflows"; }
    /// The project's record of answered planning questions (clarify.hpp): asked once, then remembered.
    [[nodiscard]] std::filesystem::path projectAnswersFile() const { return stateDir / "project-answers.json"; }
    [[nodiscard]] std::filesystem::path journalDir() const { return stateDir / "journal"; }
    [[nodiscard]] std::filesystem::path jobsDir() const { return stateDir / "jobs"; }
    [[nodiscard]] std::filesystem::path jobDir(const std::string& id) const { return jobsDir() / id; }
    [[nodiscard]] std::filesystem::path runDir(const std::string& id, int run) const
    {
        return jobDir(id) / ("run-" + std::to_string(run));
    }

    /// Create the directories (runtimeDir with mode 0700). Returns an error text, empty on success.
    [[nodiscard]] std::string ensureDirectories() const;
};

/// Where everything of ONE workflow lives under its directory (`<state>/workflows/<id>`): the one place that builds these paths, so a layout change is one edit.
/// The directory names are decided here and nowhere else (a guard in `test_topic` refuses them as literals in `src/` and `include/`).
///   `nodes/<id>/pass-N/`  one pass of a node (the root node's are `root/pass-N/`), `nodes/<id>/accepted/` what the node last had accepted,
///   `product/` the built output, `kits/` the kit snapshot. Pure: builds paths, touches nothing.
struct WorkflowLayout
{
    std::filesystem::path dir;   ///< the workflow's own directory (`WorkflowRecord::spec.sandboxDir`)

    WorkflowLayout() = default;
    explicit WorkflowLayout(std::filesystem::path workflowDir) : dir(std::move(workflowDir)) {}

    /// The directory holding every node's directory.
    [[nodiscard]] std::filesystem::path nodesDir() const;
    /// One node's directory; an empty id is the root node, which keeps its passes under `root/`.
    [[nodiscard]] std::filesystem::path nodeDir(std::string_view node) const;
    /// Pass `pass` of a node (an empty id is the root node).
    [[nodiscard]] std::filesystem::path passDir(std::string_view node, int pass) const;
    /// What the node last had accepted.
    [[nodiscard]] std::filesystem::path acceptedDir(std::string_view node) const;
    /// The built output of the workflow.
    [[nodiscard]] std::filesystem::path productDir() const;
    /// The workflow's kit snapshot.
    [[nodiscard]] std::filesystem::path kitsDir() const;

    /// The name of a pass directory (`pass-3`), and its number back (0 when the name is not one).
    [[nodiscard]] static std::string passDirName(int pass);
    [[nodiscard]] static int passOfDirName(std::string_view name);
    /// True when a directory name is a pass directory.
    [[nodiscard]] static bool isPassDirName(std::string_view name) { return passOfDirName(name) > 0; }
    /// The names of the three directories, for code that matches a name met while walking a tree (a path relative to the workflow, or one component).
    [[nodiscard]] static std::string_view nodesDirName();
    [[nodiscard]] static std::string_view productDirName();
    /// A path relative to the workflow directory, with `/` separators: `nodes/<id>/` (the prefix of every file of a node) and one pass's.
    [[nodiscard]] static std::string nodeRelPrefix(std::string_view node);
    [[nodiscard]] static std::string passRelDir(std::string_view node, int pass);
    /// A path inside the product, relative to the workflow directory (`product/` + `rel`; an empty `rel` is the product directory itself, with its trailing `/`).
    [[nodiscard]] static std::string productRel(std::string_view rel = {});
};

}  // namespace sub0squad
