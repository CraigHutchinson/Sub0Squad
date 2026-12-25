#pragma once
/// @file planner.hpp
/// The planner role (docs/proving/experiments.md): a model turns the owner's request, and the owner's answers to the planning questions, into a plan
/// document with no blueprint to copy: `plan-4` over the workflow's kit snapshot. The reply is validated like any plan (`Plan::fromJson`,
/// `validateKits`), then by the mechanical plan checks (`checkPlan`) and the check
/// of the plan's own scaffold (plan_scaffold.hpp); every problem goes back to the planner on a repair turn, as a compiler's errors go back to a developer. The first
/// plan that passes is written to `<workflow-dir>/plan.json`; the record of every turn is kept in `<workflow-dir>/planner/` and `planner.json`.

#include "sub0squad/kit.hpp"
#include "sub0squad/plan.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace sub0squad {

/// Whether a card's acceptance says nothing but that the tests pass (or is empty): a plan is judged on what can be observed, so such a card is sent back.
[[nodiscard]] bool hollowAcceptance(const std::vector<std::string>& acceptance);

/// The leaf modules a plan-review finding is revised by: those whose id (or slug, `.` as `-`) its item names, and, when it names a parent module, every leaf under that
/// parent. Empty when the item names nothing in the design.
[[nodiscard]] std::vector<std::size_t> leavesForFinding(const std::string& item, const std::vector<std::string>& leafIds);

/// The item a plan check's line is about: every check names its subject first (`item 'X' ...`, `tester item 'X': ...`) or in brackets after a file
/// (`... for 'src/x.js' (item 'X')`); other items a line names are what it concerns. Empty when the line names no subject. Its owner alone can meet it
/// (calc-haiku-6: "item A ... does not depend on item B" went to B's author and a third, who could not change A's deps).
[[nodiscard]] std::string planCheckSubject(const std::string& line);

/// `llm-planner --workflow-dir DIR --engine PROFILE --request TEXT [--max-turns N] [--timeout SEC] [--max-tokens N] [--wall SEC] [--slots N] [--prose] [--min-speedup X]
/// [--stance baseline|specialist] [--kit-discovery]` (slots default to the engine profile's): exit 0 plan written (with `--min-speedup`, the plan that reaches that expected speedup on the
/// slots, else the best valid one, said so in `planner.json` as `barMet`; a plan that is serial only because the work is small is taken at once, with the reason in
/// `barWaived`: `serialByNature`, plan_lint.hpp), 1 no valid plan within the turns, 2 the engine failed, 64 usage.
[[nodiscard]] int runLlmPlanner(const std::vector<std::string>& args);

/// The system prompt: the planner's role, the plan form and its rules, and what each kit is and does. Exposed so a test can read it.
/// `slots` > 0 tells the planner how many requests the engine runs at once and asks it to over-allocate ready work (plan-lint measures the result).
/// `stance` (stance.hpp): `specialist` says every item becomes a dedicated assignment whose owner may contest the plan, so cards must carry the why.
/// `kits`: the catalogue the plan-4 asked for names one of. A nonempty `discoveryRequest` offers the compact catalogue and read-only lookup.
[[nodiscard]] std::string plannerSystemPrompt(int slots = 0, const std::string& stance = "baseline", const KitCatalogue& kits = builtinKits(),
                                              std::string_view discoveryRequest = {});

/// The prompt of the prose step (`--prose`): the planning lead decides the split, contracts and examples in plain words; a formatter turns them into the plan form.
[[nodiscard]] std::string prosePlannerPrompt(int slots = 0, const KitCatalogue& kits = builtinKits(),
                                              std::string_view discoveryRequest = {});

/// The `=== FILE: path === ... === END FILE ===` blocks of a reply (the plan's scaffold, as plain text); `rest` is the reply without them. Each file once:
/// a later whole block replaces an earlier one (a reply continued over turns begins the cut block again). A block with no end marker runs to the next header
/// or the end of the reply and is returned as far as it goes; `cut` (when asked for) names those files.
[[nodiscard]] std::vector<PlanFile> extractFileBlocks(const std::string& reply, std::string& rest, std::vector<std::string>* cut = nullptr);

/// The JSON object in a model's reply (fences and chatter around it dropped); "" when there is none.
[[nodiscard]] std::string extractJsonObject(const std::string& reply);

/// A model's JSON with the usual slips mended: a double quote inside a string escaped, a newline inside a string escaped, a bracket closed a level too early
/// or never, text after the object dropped. Tried only when the strict parse fails; "" when the reply holds no object.
[[nodiscard]] std::string repairJson(const std::string& reply);

}  // namespace sub0squad
