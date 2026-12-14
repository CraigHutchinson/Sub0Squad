#pragma once
/// @file item_checks.hpp
/// What a worker asks about its item, whichever path its workflow runs on (docs/architecture/kit-core.md section 13 step 6): the files it starts from,
/// what it is told about the platform, the commit check and the self-check. A workflow submitted under the kit core is answered by its kit snapshot
/// (kit_gate.hpp), any other by the plan's project harness. The agents, the mock worker and the proofs ask here and nowhere else, so removing the
/// harness path changes this one unit.

#include "sub0squad/contract.hpp"
#include "sub0squad/harness.hpp"
#include "sub0squad/kit.hpp"
#include "sub0squad/plan.hpp"

#include <cstddef>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// Whether the workflow at `workflowDir` was submitted under the kit core: it holds a kit snapshot (nothing else writes one).
[[nodiscard]] bool kitCoreWorkflow(const std::filesystem::path& workflowDir);

/// The checks of one item of one workflow. The plan is copied: the object outlives the caller's.
class ItemChecks
{
public:
    ItemChecks(std::filesystem::path workflowDir, Plan plan, std::string itemId);

    /// Whether the item can be judged at all.
    [[nodiscard]] bool canGate() const;
    /// The item's gate over `attempt-N/out`, publishing nothing: it prints what the gate job would, leaves `gate.txt` (and `failures.txt`, `mend.json`)
    /// and returns 0 on a pass.
    int gate(int attempt) const;
    /// The cheapest check over the files under `files`, laid over the item's workspace: "" when they pass or there is nothing to check them with.
    /// `partial`: a file is still being written in sections.
    [[nodiscard]] std::string precheck(int attempt, const std::filesystem::path& files, bool partial) const;
    /// The files the item's workspace starts with, before any accepted output.
    [[nodiscard]] std::map<std::string, std::string> startingFiles() const;
    /// The platform's part of the fixed system block.
    [[nodiscard]] std::string brief() const;
    /// Bytes of scaffold and stubs supplied without any agent.
    [[nodiscard]] std::size_t scaffoldBytes() const;
    /// The functions the stub of `path` defines: what the delivered file must define (contract.hpp).
    [[nodiscard]] std::vector<ContractFunction> contract(const std::string& path) const;

private:
    std::filesystem::path dir_;
    Plan plan_;
    std::string item_;
    bool kitCore_ = false;
    std::optional<KitManifest> kit_;          ///< the item's kit from the snapshot (kit core only; absent when the snapshot does not give it)
    const Harness* harness_ = nullptr;        ///< the plan's project harness (the other path only)
};

}  // namespace sub0squad
