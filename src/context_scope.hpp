#pragma once
/// @file context_scope.hpp
/// What a role may see of the run (docs/architecture/context-access.md): the one table of what can be read and under which path (the mounts), the one table of
/// what a role is not shown and why, and the one answer to a READ. A path that no mount answers is still answered: by the item that will write it, or by saying
/// that nobody has recorded it and how this role asks for what it needs. Nothing here is a path of this machine: only the run's own record is opened.

#include "sub0squad/kit.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/outline.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/run_record.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad::agent {

/// Who asks: the roles that may ask today. A role is added here with its line in `kAskers` and what it is not shown in `kContextRules`.
enum class ContextRole { author, tester, reviewer, planner, validator, planReviewer, cardAuthor, architect, referee, arbitrator, checkJudge, testAuditor, visualReviewer, craftCritic, designer };
/// The role of the worker of a node.
[[nodiscard]] ContextRole workerRole(Work work);

/// How a role says that its work needs what it was not given.
struct Asker { ContextRole role; std::string_view name, route; };
inline constexpr Asker kAskers[] = {
    {ContextRole::author, "author", "say so in a === CONCERN === block"},
    {ContextRole::tester, "tester", "say so in a === CONCERN === block"},
    {ContextRole::reviewer, "reviewer", "say so in a FINDING line of your review"},
    {ContextRole::planner, "planner", "decide it in the plan you return"},
    {ContextRole::validator, "validator", "settle it from the Request and the Design Brief"},
    {ContextRole::planReviewer, "plan reviewer", "say so in a FINDING line of your review, on the item that needs it"},
    {ContextRole::cardAuthor, "card author", "ask its owner on a line of its own beside your cards, `MISSING | <module id> | <name, meaning and unit>`, and go on under that name"},
    {ContextRole::architect, "architect", "decide it in the answer you give, and say there what you decided"},
    {ContextRole::referee, "referee", "say so in the \"why\" of your ruling"},
    {ContextRole::arbitrator, "arbitrator", "say so in your reasons"},
    {ContextRole::checkJudge, "check judge", "settle it from the Request and the Design Brief"},
    {ContextRole::testAuditor, "test auditor", "note it in your audit or test suite"},
    {ContextRole::visualReviewer, "visual reviewer", "note it in a VISUAL_FINDING line of your review"},
    {ContextRole::craftCritic, "craft critic", "note it in a CRAFT_FINDING or STILL_WEAK line of your critique"},
    {ContextRole::designer, "designer", "decide it in the design you write"},
};
[[nodiscard]] const Asker& askerOf(ContextRole role);

/// Who asks, and about which node and pass ("" and 0: about the workflow).
struct ContextReader
{
    ContextRole role = ContextRole::author;
    std::string item = {};
    int pass = 0;
    bool vision = true;   ///< false when the engine cannot see pictures (`vision=0`)
};

/// What a path names: a row of `kMounts`.
enum class Mount { starting, accepted, plan, decisions, gate, findings, brief, design, checks, drive, shots, kit, catalogue, drafts, passGate, passFindings, passConcerns };

/// One mount: where it is read, which kinds of artefact it is made of, and what a reader is told of it.
struct ContextMount
{
    Mount mount;
    std::string_view path;        ///< the prefix of its paths; "" for the project's own files
    std::string_view what;
    bool inView = false;          ///< part of the view a canvas worker is given; else it is only answered when asked for
    std::array<std::string_view, 6> kinds{};
};
inline constexpr ContextMount kMounts[] = {
    {Mount::starting, "", "the files the project starts with", true},
    {Mount::accepted, "", "accepted work", true, {artefact::standalone.kind}},
    {Mount::plan, "@plan/", "each item's card", true, {artefact::plan.kind}},
    {Mount::decisions, "@decisions/", "what settled disagreements", true, {artefact::arbitration.kind, artefact::referee.kind, artefact::gaps.kind}},
    {Mount::gate, "@gate/", "what the harness last found", true, {artefact::gateText.kind, artefact::verdict.kind}},
    {Mount::findings, "@findings/", "the last review's findings", true, {artefact::review.kind, artefact::secondReview.kind}},
    {Mount::brief, "@brief/", "the request, the vision, the design brief, its obligations with their ids, the owner's answers", false,
     {artefact::designVision.kind, artefact::designBrief.kind, artefact::brief.kind, artefact::ownerRequirements.kind}},
    {Mount::design, "@design/", "the module design, a file a module", false, {artefact::design.kind}},
    {Mount::checks, "@checks/", "the checks of the whole product, and the last validation's report", false, {artefact::projectChecks.kind, artefact::validationReport.kind}},
    {Mount::drive, "@drive/", "what driving the product showed", false, {artefact::drive.kind}},
    {Mount::shots, "@shots/", "rendered screenshots of the product", false, {artefact::shots.kind}},
    {Mount::kit, "@kit/", "the files the project type supplies, whole", false},
    {Mount::catalogue, "kit-catalogue", "the project types there are", false},
    // One prefix, told apart because a role may be shown one and not another.
    {Mount::drafts, "@passes/", "each pass, `@passes/<item>/p<n>/`: its files under `out/`, `gate.txt`, `failures.txt`, `drive.txt`, `findings.md`, `concerns.md`", false},
    {Mount::passGate, "@passes/", "", false, {artefact::failures.kind, artefact::passDrive.kind}},
    {Mount::passFindings, "@passes/", "", false},
    {Mount::passConcerns, "@passes/", "", false, {artefact::concerns.kind}},
};
[[nodiscard]] constexpr const ContextMount& mountOf(Mount mount)
{
    for (const ContextMount& row : kMounts)
        if (row.mount == mount) return row;
    return kMounts[0];
}

/// The artefacts no role can ask for, each with the reason. With `kMounts` it names every kind in `artefact::all`: nothing is out of reach by accident.
struct NotMounted { std::string_view kind, reason; };
inline constexpr NotMounted kNotMounted[] = {
    {artefact::ideation.kind, "superseded by the design vision made from it"},
    {artefact::designReview.kind, "settled in the design it reviewed"},
    {artefact::designDeficiencies.kind, "goes whole to the designer, who alone can put them right"},
    {artefact::planCandidate.kind, "a plan that could not stand"},
    {artefact::planReview.kind, "its findings reach the authors of the cards through the findings desk"},
    {artefact::questions.kind, "superseded by the owner's answers"},
    {artefact::fragment.kind, "a division proposed; the plan holds it once it is taken"},
    {artefact::divisionEvidence.kind, "the harness's own pins"},
    {artefact::refusals.kind, "the harness's own form of what the gate's text says"},
    {artefact::acceptance.kind, "the harness's own bookkeeping"},
    {artefact::observation.kind, "a raw capture; what was judged of it is in the gate's text"},
    {artefact::scope.kind, "given to a reviewer by the process's scope setting, which a read would go round"},
    {artefact::contract.kind, "what was decided is in the card"},
    {artefact::enhancement.kind, "kept for later: no part of the work in hand"},
    {artefact::repairGuidance.kind, "given whole to the pass it is for"},
    {artefact::strategy.kind, "how the harness goes on with a node, not what the node must do"},
};

/// Whose work a rule is about: anyone's, that of the items whose code the reader's tests judge, or that of items the reader is not built with.
enum class Whose { any, judged, notBuiltWith };
/// What a role is not shown. `names`: of these mounts only what the files declare; else nothing of them. The first rule that fits holds; with none, everything is
/// shown whole.
struct ContextRule
{
    ContextRole role;
    Whose whose;
    std::span<const Mount> mounts;
    bool names;
    std::string_view reason;   ///< `{}` stands for the item
};
inline constexpr Mount kWorkFiles[] = {Mount::accepted, Mount::drafts};
inline constexpr Mount kGateFiles[] = {Mount::gate, Mount::passGate};
inline constexpr Mount kPassRecords[] = {Mount::passGate, Mount::passFindings, Mount::passConcerns};   // each may quote the code
inline constexpr Mount kReviews[] = {Mount::findings, Mount::passFindings};
inline constexpr Mount kConcerns[] = {Mount::passConcerns};
inline constexpr std::string_view kTestsWouldRepeat = "your tests judge '{}', and tests written from its code repeat its faults.";
inline constexpr std::string_view kNotBuiltWith = "'{}' is not part of your build, so only its function names are yours to use.";
inline constexpr std::string_view kPlanFirst = "a plan is judged on its cards, and '{}' was written to an earlier one.";
inline constexpr std::string_view kVisualJudgesSeen = "a visual review judges what is seen in the screenshots, not the source code or unit test results.";
inline constexpr ContextRule kContextRules[] = {
    {ContextRole::tester, Whose::judged, kWorkFiles, true, kTestsWouldRepeat},
    {ContextRole::tester, Whose::judged, kPassRecords, false, kTestsWouldRepeat},
    {ContextRole::tester, Whose::notBuiltWith, kWorkFiles, true, kNotBuiltWith},
    {ContextRole::tester, Whose::notBuiltWith, kPassRecords, false, kNotBuiltWith},
    {ContextRole::author, Whose::notBuiltWith, kWorkFiles, true, kNotBuiltWith},
    {ContextRole::author, Whose::notBuiltWith, kPassRecords, false, kNotBuiltWith},
    {ContextRole::reviewer, Whose::any, kReviews, false, "a review judges the work afresh, so earlier findings are not shown to it."},
    {ContextRole::reviewer, Whose::any, kConcerns, false, "a review judges the work, not what its author says of it."},
    {ContextRole::planReviewer, Whose::any, kWorkFiles, true, kPlanFirst},
    {ContextRole::planReviewer, Whose::any, kPassRecords, false, kPlanFirst},
    {ContextRole::visualReviewer, Whose::any, kWorkFiles, false, kVisualJudgesSeen},
    {ContextRole::visualReviewer, Whose::any, kGateFiles, false, kVisualJudgesSeen},
};

/// How a request was answered.
enum class Answered { text, names, denied, planned, unrecorded, noRoom };   ///< `noRoom`: by the desk, when the turn cannot hold it
inline constexpr Answered kAnswered[] = {Answered::text, Answered::names, Answered::denied, Answered::planned, Answered::unrecorded, Answered::noRoom};
[[nodiscard]] std::string_view toString(Answered how);

/// The answer to one READ.
struct Found
{
    std::string text;
    int from = 0, to = 0;   ///< the numbered lines shown (0: an outline, a file whole or folded, or a notice)
    Answered how = Answered::text;
    std::string image = {};        ///< data URI (`data:image/png;base64,...`) when a screenshot was read
    std::string imageBodyId = {};  ///< run store body id of the raw image bytes (persisted in `context` desk entries)
    [[nodiscard]] bool found() const { return how == Answered::text || how == Answered::names || how == Answered::denied; }
};

/// What one reader may see of a run, as it stood when the job opened it. A pass is read from its own place in the record when it is asked for: what a judged pass
/// left does not change.
class ContextScope
{
public:
    /// `plan` may be null: a role that works before there is one reads only what belongs to the workflow. When `plan` is null and `reader.role` is
    /// `ContextRole::designer`, `request` (if given) and `design-brief.md` resolve the kit so `@kit/` mounts work before `plan.json` exists.
    [[nodiscard]] static ContextScope open(const std::filesystem::path& workflowDir, const Plan* plan, ContextReader reader, const std::string& request = {});

    /// The same snapshot for another reader of the workflow (one with no item of the plan).
    [[nodiscard]] ContextScope as(ContextReader reader) const { ContextScope out = *this; out.reader_ = std::move(reader); return out; }

    /// Also answers `kit-catalogue`, for a planner that is offered the catalogue. `kits` outlives the scope.
    void offerCatalogue(const KitCatalogue& kits) { kits_ = &kits; }
    /// Offer only frozen contracts and metadata, through the normal read budget.
    void offerParts(const std::filesystem::path& dir, std::string_view id);
    /// True for a path of the catalogue.
    [[nodiscard]] static bool isCatalogue(std::string_view path);

    /// The one answer to a READ. A file the reader works on (`own`) answers with its current lines; any other as read only, whole when it fits `room` characters
    /// and else folded.
    [[nodiscard]] Found find(const ReadRequest& request, const ProjectTexts& own, std::size_t room) const;
    /// What a canvas worker's view of the project is made of (`ContextMount::inView`), as this reader may see it. `starting`: with the files the project starts with.
    [[nodiscard]] ProjectTexts view(bool starting = true) const;
    /// Every path this reader may be shown, whichever mount it is in, as `find` would show it whole: for a worker that opens files and is not answered. What a rule
    /// keeps from it is left out; the catalogue is not files.
    [[nodiscard]] ProjectTexts everything() const;
    /// One line for each mount that holds something and is not in the view: what may be asked for beside the project's files.
    /// `all`: the mounts of the view too, for a role that is given no view.
    [[nodiscard]] std::string index(bool all = false) const;
    [[nodiscard]] const ContextReader& reader() const { return reader_; }

private:
    /// One path: whose work it is ("" the workflow's), its text, and whose text a reader is told it is.
    struct Entry { Mount mount; std::string path, item, text, origin; };
    /// One screenshot recorded in `shots.json`, with its raw PNG body id in the run store.
    struct Shot { std::string file, bodyId, moment; std::int64_t bytes = 0; };

    void put(Mount mount, const std::string& name, std::string text, std::string origin, std::string item = {});
    /// The rule that holds for an entry; null when it is shown whole.
    [[nodiscard]] const ContextRule* ruleFor(const Entry& entry) const;
    /// The path `asked` means: itself where there is such a file, else the only file of the project that ends in it; "" when there is none, or two.
    [[nodiscard]] std::string pathOf(const std::string& asked, const ProjectTexts& own) const;
    /// Answers a `@shots/` or `@shots/<file>` read from `shots_`, if `asked` names one.
    [[nodiscard]] std::optional<Found> answerShot(std::string_view path) const;
    /// What a judged pass left, by its paths under `@passes/<item>/p<n>/`; nothing of one that is still being written.
    [[nodiscard]] std::vector<Entry> passEntries(const std::string& item, int pass) const;
    [[nodiscard]] std::optional<Entry> ofPass(std::string_view path) const;
    /// Adds what the reader may see of an entry whole, if anything.
    void shownIn(ProjectTexts& out, const Entry& entry) const;
    [[nodiscard]] Found answer(ReadRequest asked, const Entry& entry, std::size_t room) const;
    [[nodiscard]] Found missing(const ReadRequest& asked, const ProjectTexts& own) const;

    std::filesystem::path dir_;
    ContextReader reader_;
    std::vector<WorkItem> items_;
    std::set<std::string> built_, judged_;   ///< the items the reader is built with, and those whose code its tests judge
    std::map<std::string, Entry> entries_;
    std::map<std::string, Shot> shots_;      ///< `@shots/<file>` to recorded screenshot metadata
    const KitCatalogue* kits_ = nullptr;
};

/// The characters one project read may show whole: what a model with this window and reply budget can take in, and never under 6,000.
[[nodiscard]] std::size_t projectReadRoom(int contextTokens, int maxTokens);

}  // namespace sub0squad::agent
