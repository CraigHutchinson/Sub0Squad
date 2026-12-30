#pragma once
/// @file plan_findings.hpp
/// What a plan review found, on the findings desk (finding_desk.hpp): a review's reply told as raises and answers, who is asked to put each finding right, and
/// what became of that. The rounds as `plan-review.json` records them say it in the reviewer's words; the desk says where each finding stands. Together with the
/// latest plan revision they are all a planning job needs to go on where another stopped.

#include "sub0squad/finding_desk.hpp"
#include "sub0squad/finding_route.hpp"
#include "sub0squad/plan_checks.hpp"

#include <expected>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad::planning {

/// The fact of a review's session that holds the planner's arguments as a JSON list, without the workflow's directory.
inline constexpr const char* kReviewArgs = "args";

/// The part of a planning job a round belongs to.
enum class ReviewStage { review, polish, polished };

/// One round of the plan review, as `plan-review.json` records it.
struct PlanReviewRound
{
    int round = 0, turn = 0;
    std::string verdict, raw{};
    std::vector<PlanFinding> findings{};
    ReviewStage stage = ReviewStage::review;   ///< `polish`: a polish round, no review; `polished`: a review of what polish wrote
    std::vector<std::string> dropped{};        ///< finding lines that could not be read
    std::vector<FindingAnswer> answers{};      ///< what it said of the findings open before it
    std::vector<std::string> asked{};          ///< the ids of those it was shown
    std::vector<std::string> alone{};          ///< ... and of those it was asked about once more on their own
    std::string planKey{}, briefKey{}, designKey{};   ///< the exact revisions this round was shown
    std::vector<std::string> changed{};        ///< the modules it read, where it was only shown what had changed; empty: the whole plan
    bool whole = true;                         ///< false: its reply was continued past its limit
    [[nodiscard]] bool judged() const { return stage != ReviewStage::polish && verdict != "none"; }
};
/// `plan-review.json` (`plan-review-1`), as the portal, the run history and the plan benchmark read it.
[[nodiscard]] std::string planReviewJson(const std::vector<PlanReviewRound>& rounds);
/// The rounds of such a record; only `raw` is not in it.
[[nodiscard]] std::expected<std::vector<PlanReviewRound>, std::string> readPlanReview(std::string_view text);

/// What one module's authors made of a revision they were asked for.
struct ModuleRevision
{
    std::size_t module = 0;
    bool written = false;                      ///< its cards were written again
    std::string refused{};                     ///< the harness refused them twice running for this reason: what was asked cannot be done
    std::vector<FindingDispute> disputes{};
};

/// A finding put to whoever can settle it.
struct PlanHandOff
{
    PlanFinding finding;
    Actor holder;                        ///< `contract-owner:<module>`; without a node where it has no single owner; empty: a ruling to be carried out
    std::vector<std::size_t> modules;    ///< the authors who write for it
    std::vector<std::size_t> beside;     ///< who is told of it when it writes for another reason
};

class PlanFindings
{
public:
    /// `rounds` are the session's, which the caller adds to; `brief` the design brief as it stands.
    PlanFindings(FindingDesk desk, const std::filesystem::path& dir, const std::vector<PlanReviewRound>& rounds, const std::string& brief)
        : desk_(std::move(desk)), dir_(dir), rounds_(rounds), brief_(brief) {}

    /// The plan is `plan` and its modules are `modules`, by id, from here on: what an entry says it rests on is read from them.
    void now(const Plan& plan, std::vector<std::string> modules) { plan_ = &plan; modules_ = std::move(modules); }

    /// Tells the desk what the review `round` said, and names each finding of `reply` by its id. A finding the harness fixed before is marked `overruled`; one of
    /// `asked` the reviewer answers `open` without writing it again is a finding of the reply too; the verdict follows. An answer about any other id is
    /// dropped, and so is a closing one of a reply that judged nothing. `call` is the reply's record.
    void take(PlanReply& reply, int round, const std::string& call, const std::vector<std::string>& asked);
    /// Of `asked`, what the reply leaves unanswered though the review before it did too, and was not asked about on its own yet (a finding is not closed by silence).
    [[nodiscard]] std::vector<PlanFinding> overdue(const PlanReply& reply, const std::vector<std::string>& asked) const;

    /// The findings to be acted on that nothing has settled, in the words last said of them.
    [[nodiscard]] std::vector<PlanFinding> open() const;
    /// What a reviewer is told beside them: the disputes of their authors, and what is settled against or beside the cards: by a ruling, or by a check of the harness.
    [[nodiscard]] std::string disputes() const;
    /// The open findings nobody is asked about, for the polisher; "" when there are none.
    [[nodiscard]] std::string minors() const;

    /// Who is asked now, of what `round` left open: each finding's next holder, recorded. One whose holder has answered waits for the next review.
    /// `stopping`: only those the plan may not go to the workers with. `added`: by finding id, a module that was made for it.
    struct Asking { std::vector<PlanHandOff> work; std::vector<PlanFinding> disputed; };   ///< `disputed`: its authors have had their say, and somebody else must rule
    [[nodiscard]] Asking handOffs(int round, bool stopping, const std::map<std::string, std::size_t>& added = {});
    /// The ruling `by` gave in `round` on `finding`: `rules`, which now stand in the brief. Whom it concerns is among the next `handOffs` of the round. No
    /// rules: none was given.
    void ruled(int round, const PlanFinding& finding, const Actor& by, const std::vector<std::string>& rules);
    /// What became of a hand-off: disputed, refused by the harness, or answered by the plan as it now is (`planKey`). `were` is the plan that was judged.
    void answered(int round, const PlanHandOff& asked, const std::vector<ModuleRevision>& revisions, const Plan& were, const std::string& planKey);
    /// Whether anything that `round` handed out was answered or carried out.
    [[nodiscard]] bool acted(int round) const;
    /// The plan goes on as it was at the review `round`: what was found in its revisions since is withdrawn, but what holds for it too; what they had settled is open again.
    void putBack(int round, const std::string& planKey, const Plan& dropped);
    /// How often the open finding raised most was raised, of those an arbitrator has ruled on.
    [[nodiscard]] int raisedThoughRuled() const;

    /// The open findings the plan may not go to the workers with.
    [[nodiscard]] std::vector<PlanFinding> stopping() const;
    /// Whether the review `round` raised at least as many new findings that stop the plan as it closed: another revision then trades faults, it does not remove them.
    [[nodiscard]] bool churned(int round) const;
    /// Whether one module can put `finding` right by itself: it is that module's, what it asks for names no item or file of another's, and it does not say that an
    /// item cannot pass its gate, which no worker can change. To import from a file of a module it depends on already is its own to do.
    [[nodiscard]] bool localised(const PlanFinding& finding) const;
    /// Accepts the plan `planKey` with `findings` open, each carried by the author of its module's work, where every one of them may be: it is localised and whoever
    /// was asked has answered. False, and nothing is recorded, where one may not.
    [[nodiscard]] bool carry(int round, const std::vector<PlanFinding>& findings, const std::string& planKey);
    /// Carries the major findings still open that may be carried so, each by itself: the plan is accepted, and its workers would otherwise not hear of them.
    void carryMajors(int round, const std::string& planKey);
    /// The findings the plan is accepted with.
    [[nodiscard]] std::vector<PlanFinding> carried() const;
    /// The modules `finding` names: whose it is, and those beside it.
    [[nodiscard]] std::vector<std::string> modulesOf(const PlanFinding& finding) const;

    [[nodiscard]] FindingDesk& desk() { return desk_; }

    /// The cards of module `at` in `plan`, as one text.
    [[nodiscard]] static std::string cardsOf(const Plan& plan, const std::string& module);

private:
    [[nodiscard]] static std::string cause(int round, std::string_view step, const std::string& id) { return "r" + std::to_string(round) + "/" + std::string{step} + "/" + id; }
    [[nodiscard]] Grounds grounds(const PlanFinding& finding, const std::string& reading = {}) const;
    [[nodiscard]] std::optional<PlanFinding> said(const std::string& id) const;
    [[nodiscard]] PlanRoute route(const PlanFinding& finding) const { return routeOf(finding, modules_); }
    [[nodiscard]] FindingEntry entry(FindingEvent event, Actor by, std::string text, std::vector<std::string> evidence, const PlanFinding& about) const;
    void tell(const std::string& id, const std::string& cause, FindingEntry entry);
    [[nodiscard]] bool carriable(const PlanFinding& finding) const;
    void carryOne(int round, const PlanFinding& finding, const std::string& planKey);

    FindingDesk desk_;
    std::filesystem::path dir_;
    const std::vector<PlanReviewRound>& rounds_;
    const std::string& brief_;
    const Plan* plan_ = nullptr;
    std::vector<std::string> modules_;
};

}  // namespace sub0squad::planning
