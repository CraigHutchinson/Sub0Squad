#pragma once
/// @file harness.hpp
/// The harness registry (DESIGN_AUDIT.md section 3.1 (archived: docs/archive.md)): a project harness is described by one entry, so the workflow, the agents and the plan
/// validator ask the registry instead of comparing harness names. Entries are plain function pointers and data; a new harness is one new entry.
///
/// The registry itself is kernel code (layer 0) and starts EMPTY: the layers above fill it. The harnesses layer provides `registerBuiltinHarnesses()`
/// (harness_registry.hpp), which the composition root (main) and each test that needs harnesses call once, before any thread is started. Registration
/// is explicit because the layers are static libraries linked in layer order: a lower layer cannot name a higher one, and a registration by a static
/// object would be dropped by the linker when nothing refers to it (docs/architecture/components.md).

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// What a project harness provides. Functions may be null where a harness has no such part.
struct Harness
{
    const char* name = "";                                   ///< the plan's `harness` value
    const char* gateCommand = "";                            ///< CLI command of the per-item gate job (`<exe> <gateCommand> --workflow-dir D --item I --attempt N`)
    const char* integrateCommand = "";                       ///< CLI command of the integrator job
    std::string (*brief)() = nullptr;                        ///< short description for the fixed system block
    std::string (*facts)() = nullptr;                        ///< what an expert needs to know about how the harness behaves
    std::size_t (*scaffoldBytes)() = nullptr;                ///< bytes of scaffold and stubs the harness supplies itself
    int (*gate)(const std::vector<std::string>& args) = nullptr;       ///< in-process gate (the agent's self-check); same arguments as the gate command
    std::string (*mockFile)(const std::string& path, bool buggy) = nullptr;  ///< mock deliverable (empty if unknown)
    std::string (*mockBugTarget)(const std::string& item) = nullptr;
    const char* gateKind = "node-test";                      ///< the plan's declarative gate `kind` this harness judges
    const char* testSuffix = ".test.mjs";                    ///< a test file for `src/x.<ext>` is `tests/x<testSuffix>`
    const char* deliverableStyle = "plain ES module, no dependencies";  ///< what a developer's card says about the shape of the code
    std::string (*blueprint)(const std::string& name) = nullptr;       ///< a hand-written plan-2 for a known task (empty if unknown)
    bool (*claimsTask)(const std::string& lowercaseTask) = nullptr;     ///< whether the task text names this harness's kind of project
    /// The cheapest check alone (a syntax or compile check that names file and line), over candidate files that are NOT yet the attempt's output: the commit
    /// gate of a canvas transaction (docs/architecture/canvas.md). Arguments: `--workflow-dir D --item I --attempt N --files-dir DIR`. Returns "" when the files pass.
    std::string (*precheck)(const std::vector<std::string>& args) = nullptr;
    /// Work is divided by SECTIONS of a file under a skeleton (the fork executor), never into new modules: in a compiled language a new module needs a
    /// header that declares its interface and no item of a division owns one (docs/proving/interventions.md row 45, docs/architecture/canvas.md).
    bool divideBySections = false;
    /// The harness's own version of a scaffold file (the stub or header every workspace starts from), "" when it supplies none at that path. The stub of a
    /// deliverable is its CONTRACT: the functions it defines are the ones the delivered file must define (contract.hpp, catalogue row 59).
    std::string (*scaffoldFile)(const std::string& path) = nullptr;
    /// The paths of every scaffold file.
    std::vector<std::string> (*scaffoldPaths)() = nullptr;
    /// Whether the scaffold a PLAN carries (its own headers and stubs) is sound on this platform: given the plan as JSON, the problems a planner must fix (a
    /// stub that does not compile, ...), "" when fine. Null: nothing to check. A plan-time check, run before any worker starts (docs/proving/experiments.md).
    std::string (*checkPlanScaffold)(const std::string& planJson) = nullptr;
    /// The brief for a plan that carries its own scaffold (its interface and stubs): what the harness provides WITHOUT naming any project's files. Also the
    /// planner's account of the harness. Null: `brief` serves.
    std::string (*ownScaffoldBrief)() = nullptr;
};

/// Add `harness` to the registry. The entry must outlive the program's use of the registry (entries are constants). Registering a name twice keeps the
/// first entry, so calling a layer's registration function more than once is harmless. Not thread safe: call it at start-up, before threads exist.
void registerHarness(const Harness& harness);
/// The harness named `name`, or nullptr (an empty, unknown or not yet registered name).
[[nodiscard]] const Harness* findHarness(std::string_view name);
/// Whether any registered harness judges gates of this kind.
[[nodiscard]] bool knownGateKind(std::string_view kind);
/// The first harness whose blueprint knows `name`, or nullptr.
[[nodiscard]] const Harness* harnessWithBlueprint(const std::string& name);
/// Names of all registered harnesses, for error messages and help.
[[nodiscard]] std::vector<std::string> harnessNames();

}  // namespace sub0squad
