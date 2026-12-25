#pragma once
/// @file item_checks.hpp
/// What a worker asks about its item: the files it starts from, what it is told about the platform, the commit check and the self-check, each
/// answered by the item's kit in the workflow's snapshot (kit_gate.hpp). The agents, the mock worker and the proofs ask here.

#include "sub0squad/contract.hpp"
#include "sub0squad/kit.hpp"
#include "sub0squad/kit_gate.hpp"
#include "sub0squad/kit_snapshot.hpp"
#include "sub0squad/last_verdict.hpp"
#include "sub0squad/plan.hpp"

#include <cstddef>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// The checks of one item of one workflow. The plan is copied: the object outlives the caller's.
class ItemChecks
{
public:
    ItemChecks(std::filesystem::path workflowDir, Plan plan, std::string itemId);

    /// Whether the item can be judged at all.
    [[nodiscard]] bool canGate() const;
    /// The item's gate over `pass-N/out`, publishing nothing: it prints what the gate job would, leaves `gate.txt` (and `failures.txt`, `mend.json`)
    /// and returns 0 on a pass.
    int gate(int attempt) const;
    /// `said` as it stands under the tests as they are now. A superseded verdict on `draft` is replaced: the draft is judged again as what pass `attempt` starts
    /// from (it is laid in `pass-N/out`, and stays there), with no model asked. `said` itself, still superseded, when that cannot be done: a file of the draft
    /// or a test is missing, or the gate could not run.
    [[nodiscard]] GateVerdict judgedNow(const GateVerdict& said, const std::map<std::string, std::string>& draft, int attempt) const;
    /// The cheapest check over the files under `files`, laid over the item's workspace: "" when they pass or there is nothing to check them with.
    /// `partial`: a file is still being written in sections.
    [[nodiscard]] std::string precheck(int attempt, const std::filesystem::path& files, bool partial) const;
    /// The files the item's workspace starts with, before any accepted output.
    [[nodiscard]] std::map<std::string, std::string> startingFiles() const;
    /// The platform's part of the fixed system block (workerBrief).
    [[nodiscard]] std::string brief(SuppliedSeen seen = SuppliedSeen::told) const;
    /// Bytes of scaffold and stubs supplied without any agent.
    [[nodiscard]] std::size_t scaffoldBytes() const;
    /// The functions the stub of `path` defines: what the delivered file must define (contract.hpp).
    [[nodiscard]] std::vector<ContractFunction> contract(const std::string& path) const;

private:
    std::filesystem::path dir_;
    Plan plan_;
    std::string item_;
    std::optional<KitManifest> kit_;          ///< the item's kit from the snapshot; absent when the snapshot does not give it
};

}  // namespace sub0squad
