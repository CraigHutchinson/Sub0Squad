#pragma once
/// @file plan_check_desk.hpp
/// What the harness itself finds wrong with a plan its modules' authors wrote, on the findings desk (type `plan-check`): each problem (`PlanProblem`) is a finding with an
/// id, one holder and a history, so nobody is asked twice on the same cards, an author may dispute it by its id, and it is closed by the check passing and by nothing
/// else. The planner's side loops are passes over it: measure the plan, hand off what failed, tell what came of it, and measure again.
///
/// A pass has a name, the same in a job run again. What is on record of a pass that was gone through is given again: its hand-offs are those it made then, and
/// nothing that was learned later is read into it.

#include "plan_findings.hpp"
#include "sub0squad/finding_route.hpp"

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad::planning {

/// The rules of what the planner itself holds a plan to, beside those of plan_checks.hpp.
inline constexpr std::string_view kKeptSignature = "kept-signature", kAskedValue = "asked-value";

class PlanCheckDesk
{
public:
    /// What a problem is routed by, as it is when it is asked.
    struct Modules
    {
        std::vector<std::string> ids;
        FileWriter writerOf;
    };
    PlanCheckDesk(FindingDesk& desk, std::function<Modules()> modules) : desk_(desk), modules_(std::move(modules)) {}

    /// A problem put to whoever can settle it.
    struct Asked
    {
        PlanProblem problem;
        std::string id;
        Actor holder;
        std::vector<std::size_t> modules, beside;   ///< the authors who write for it; who is told of it when they write for another reason
        /// As an author is told it.
        [[nodiscard]] std::string told() const { return id + " [" + problem.rule + "] " + problem.text; }
    };

    /// Begins the pass `name` over `plan`.
    void begin(const std::string& name, const Plan& plan);
    /// Closes every open problem that was `measured` in this pass, by its rule and its key (`PlanProblem::key`), and is not among `found`: its check passed.
    void settle(const PlanProblems& found, const std::function<bool(std::string_view rule, const std::string& key)>& measured);
    /// Puts `found` on record. One an author's word has settled, or that the harness sets itself, stays settled.
    void raise(const PlanProblems& found);
    /// Raises them, and hands each to its next holder: nobody who has answered on the cards as they are, nor of what the harness sets.
    [[nodiscard]] std::vector<Asked> ask(const PlanProblems& found);
    /// What came of a hand-off of this pass: `now` is the plan the authors left.
    void answered(const Asked& asked, const std::vector<ModuleRevision>& revisions, const Plan& now);

private:
    [[nodiscard]] std::string cause(std::string_view step, const std::string& of) const { return "check/" + pass_ + "/" + std::string{step} + "/" + of; }
    [[nodiscard]] FindingEntry entry(FindingEvent event, Actor by, std::string text, const PlanProblem& about, const Plan& plan) const;
    void tell(const std::string& id, const std::string& cause, FindingEntry entry);
    /// All that the author of `module` wrote of `plan`: its cards, and the stubs and headers beside them that no item lists.
    [[nodiscard]] static std::string writtenBy(const Modules& modules, std::size_t module, const Plan& plan);
    [[nodiscard]] const FindingRecord* recordOf(const PlanProblem& problem) const;
    /// `found` with those of one key said together.
    [[nodiscard]] static PlanProblems once(const PlanProblems& found);

    FindingDesk& desk_;
    std::function<Modules()> modules_;
    Plan plan_;             ///< the plan of the pass
    std::string pass_;
    bool again_ = false;   ///< the pass was gone through before: only what it did then is done
};

/// The batch that puts `asked` to the authors: each is told what it has to put right, and what another is asked that concerns it, if it is asked something itself.
[[nodiscard]] std::vector<std::pair<std::size_t, std::vector<std::string>>> notesOf(const std::vector<PlanCheckDesk::Asked>& asked);

}  // namespace sub0squad::planning
