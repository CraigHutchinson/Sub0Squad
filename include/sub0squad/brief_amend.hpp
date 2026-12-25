#pragma once
/// @file brief_amend.hpp
/// What a plan review changes in the design brief. A finding on the brief quotes the words that are wrong and gives the ones that take their place
/// (`REPLACE | <old> | <new>`), and the brief is edited: whoever reads it next is told one rule, not a rule and its correction. What cannot be edited in
/// (no quote, or one that is not there) is said ABOVE the brief, as is what a recurring disagreement was settled to. The history is the run record's: each
/// amended brief is a new revision of the artefact (run_artefacts.hpp).
///
/// A brief that has something above it reads: `## Decisions (...)`, `## Overrides (...)`, each a list, then `## Brief` and the brief itself.

#include "sub0squad/plan_checks.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// Whether a finding is about the design brief: its item says so, whatever its category, or its category does.
[[nodiscard]] bool onBrief(const PlanFinding& finding);

/// `brief` as the findings on it leave it, the outcome of each written to its `outcome`. An edit is refused, and what it says noted above the brief, when its
/// quote is not in the brief or is there more than once, or when it would lose what the harness reads there: a heading, an obligation's id, the kit. A
/// finding on a card may carry an edit too, which is made or dropped; an overruled finding changes nothing, and a minor one is never noted.
[[nodiscard]] std::string amendBrief(std::string_view brief, std::vector<PlanFinding>& findings);

/// `brief` with `rules` (one line each) among its decisions. An earlier decision about the same names as one of them is superseded, and goes.
[[nodiscard]] std::string decideInBrief(std::string_view brief, const std::vector<std::string>& rules);

/// The decisions a brief holds, heading and list; "" when it has none.
[[nodiscard]] std::string decisionsOf(std::string_view brief);

}  // namespace sub0squad
