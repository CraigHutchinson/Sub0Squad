#pragma once
/// @file triage.hpp
/// Triage is the first call (SQUAD_UX_AND_HARNESS.md section 1 (archived: docs/archive.md)): a cheap, rule-based decision (a small local model later) about
/// what kind of project this is, whether a known blueprint covers it, how it should be split and whether an architect is needed.
/// Architect and project manager roles exist only when triage says so; an unknown task is DEFERRED as a file handoff, never sent anywhere.

#include "sub0squad/kit.hpp"

#include <string>
#include <vector>

namespace sub0squad {

struct TriageResult
{
    std::string projectType;             ///< a kit id ("web/app@1") or "unknown"
    std::string blueprint;               ///< known task name, or empty
    bool platformAssumed = false;        ///< a blueprint was chosen although the request names no platform (the default one): what the planning questions ask about
    int complexity = 1;                  ///< 1..5
    bool split = false;
    std::vector<std::string> work;       ///< the kinds of work the plan will use (tests, code)
    std::string architect;               ///< "not needed" or "deferred"
    int cardBudgetTokens = 1500;
    std::vector<std::string> reasons;

    [[nodiscard]] std::string toJson() const;
};

/// The words that name a kind of project are each kit's `requestWords`; a kit of `kits` beside the three platform kits is chosen when the request uses
/// more of its words than of any of theirs.
[[nodiscard]] TriageResult triage(const std::string& taskText, const KitCatalogue& kits = builtinKits());
/// True for task names the mock planner can plan itself (the blueprints).
[[nodiscard]] bool isKnownTask(const std::string& task);

/// The kit a design is for: the designer's own `Kit: <id>` line in its brief, else what the request says, else `web/app@1`, else the catalogue's first.
[[nodiscard]] std::string kitOfDesign(std::string_view designBrief, const std::string& request, const KitCatalogue& kits);

/// The kit's brief as every role is shown it whose words bind another's work (the design, the plan, their reviews, the judge of the checks), with what makes it
/// binding (`common/kit-brief`): one text, so no prompt says it again. `chosen` false: the project's kit is not settled; this is the one its request suggests.
[[nodiscard]] std::string kitBriefSection(const KitManifest& kit, bool chosen = true);
/// The `needs-plan.md` handoff: everything an architect (a frontier model or a person) needs to answer with one plan-4 file over `kits` (the
/// workflow's snapshot).
[[nodiscard]] std::string needsPlanPacket(const std::string& taskText, const TriageResult& t, const std::string& workflowId, const KitCatalogue& kits = builtinKits());

}  // namespace sub0squad
