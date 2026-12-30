#pragma once
/// @file plan_replay.hpp
/// One arm of an experiment on how plans converge (docs/architecture/findings-desk.md, Experiments): a copy of a run, cut back to what stood when a review round had
/// been told and nobody had been asked yet, is planned on from there with another `findings` setting. The arms share the design, the cards and the rounds before the
/// cut, so what differs after it is the setting's. The run itself is only read.

#include "sub0squad/context_policy.hpp"
#include "sub0squad/finding_policy.hpp"

#include <expected>
#include <filesystem>
#include <string>
#include <vector>

namespace sub0squad {

struct PlanReplayOptions
{
    std::filesystem::path dir;               ///< the run's directory
    std::filesystem::path out;               ///< where the copy goes; empty: `<dir>/replays/plan-<setting>-<time>`
    FindingPolicy policy;                    ///< what is not said is at its default, whatever the run had
    ContextPolicy context;                   ///< the same
    int after = 1;                           ///< the judged round the arms part after
    int rounds = 0;                          ///< the most reviews the arm may ask for, and no polish; 0: what the run allowed
    std::string engine, reviewEngine;        ///< in place of the run's
    std::vector<std::string> plannerArgs;    ///< the planner's arguments, for a run that did not record them
    bool prepareOnly = false;                ///< make the copy and say the command, and ask no model
};

/// Copies `from`, what planning needs of it, to `to`, which must not exist, and takes back in the copy all that was recorded of the plan after its review round `after`.
[[nodiscard]] std::expected<void, std::string> cutBackToRound(const std::filesystem::path& from, const std::filesystem::path& to, int after);

/// Prepares the arm, plans on, and prints what each review found. The planner's exit code (a plan that is held is an outcome, not a fault); 2 when it cannot be made.
[[nodiscard]] int replayPlan(const PlanReplayOptions& options);

}  // namespace sub0squad
