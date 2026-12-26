#pragma once
/// @file gate_records.hpp
/// What a gate writes and reads about a workflow's items beside its verdict: the accepted output with its provenance, the test-name ratchet, the known
/// repair of a failure, and the record of who built each item.

#include "sub0squad/contract.hpp"
#include "sub0squad/mends.hpp"
#include "sub0squad/plan.hpp"

#include <expected>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace sub0squad {

/// One file of the project as accepted: its text, and whose work it is.
struct AcceptedFile
{
    std::string text;
    std::string item;
};

/// The pass an acceptance record (`accepted.json`) says was accepted; 0 when it names none.
[[nodiscard]] int acceptedPassIn(std::string_view acceptance);

/// The accepted work of a workflow as ONE project: what the items of `only` (nullptr: every item) have had accepted, by project path. Items are taken in plan
/// order, so a later item's file wins the same way for every reader: a gate's workspace, the product and what a worker reads.
[[nodiscard]] std::map<std::string, AcceptedFile> acceptedFiles(const Plan& plan, const std::filesystem::path& workflowDir, const std::set<std::string>* only = nullptr);

/// A markdown section "How each item was built" for the final report: one row per item and a sentence that says how much of the project a model wrote.
/// Who built an accepted item is read from the accepted attempt's `agent.json`, so it is a fact of the files, not of the workflow's settings: "model",
/// "stub" (the frontier stub tier wrote the reference, which says nothing about the model), "mock" (no model at all) or "parts" (a coordinator).
[[nodiscard]] std::string provenanceMarkdown(const Plan& plan, const std::filesystem::path& workflowDir);

/// The contract of one of an item's files (contract.hpp).
using ContractOfFile = std::function<std::vector<ContractFunction>(const std::string&)>;
/// The mend the workflow's table (the built-in one and `<workflow>/mends.json`) has for the failure text of a developer's attempt: the first whose
/// pattern matches the first error and whose requirement holds for the attempt's files (`attemptDir/out`).
[[nodiscard]] std::optional<MendMatch> gateMend(const std::filesystem::path& workflowDir, const std::filesystem::path& attemptDir, const WorkItem& item,
                                                const std::string& failure, const ContractOfFile& contract);
/// The test-name ratchet (docs/sessions/design-first.md 5.2 H1): the names once accepted for the item that are neither in `ran` nor recorded as removed
/// ("; " between them). When none is missing and `keep`, `ran` becomes the item's list.
[[nodiscard]] std::string suiteRatchet(const std::filesystem::path& workflowDir, const std::string& itemId, const std::vector<std::string>& ran, bool keep);
/// Records what other items had accepted at each of `item`'s files when its attempt began (`<pass>/pin/`): what the acceptance lands against.
void pinAccepted(const Plan& plan, const WorkItem& item, int attempt, const std::filesystem::path& workflowDir);
/// The attempt's files in `staged` (path to text, rewritten where merged) landed over what other items have had accepted since its pin (docs/sessions/canvas-view-adoption.md step 4): a change to
/// other lines is merged, one that meets theirs, or that was made without seeing their file, is refused naming them. Attempts that pinned nothing (mock and
/// human workers) are accepted as they are.
[[nodiscard]] std::expected<void, std::string> landOverAccepted(const Plan& plan, const WorkItem& item, int attempt, const std::filesystem::path& workflowDir,
                                                               std::map<std::string, std::string>& staged);
/// What others have had accepted at `item`'s files since its attempt's pin: the lines that landing would refuse a change to. Empty when nothing has, or the
/// attempt pinned nothing.
[[nodiscard]] std::string landedSincePin(const Plan& plan, const WorkItem& item, int attempt, const std::filesystem::path& workflowDir);
/// Publish an accepted attempt into the run record (run_record.hpp) and `accepted.json` (provenance; `extra` adds string fields). On failure what was accepted before stands.
[[nodiscard]] std::expected<void, std::string> publishAccepted(const Plan& plan, const WorkItem& item, int attempt, const std::filesystem::path& workflowDir, int tests, int failing,
                     const std::vector<std::pair<std::string, std::string>>& extra = {});

}  // namespace sub0squad
