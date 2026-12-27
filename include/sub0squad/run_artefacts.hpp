#pragma once
/// @file run_artefacts.hpp
/// The run's record of what its roles hand each other: every artefact a role decides on,
/// or that someone may review, is an ITEM of the run store, by layer and kind of content, its text a stored body (`.bodies/<content id>`). A revision is a
/// new item that `revises` the last, never an overwrite, so the history of a plan, a gate's text or a ruling is the store's. A file of the same name in the
/// workflow directory is a working copy written from the item (for a compiler, a browser or a person with an editor).
///
/// Keys, so that anything (a requirement, a finding, a person) can link to an artefact by a name that does not change:
///   `<layer>/<kind>@r<n>`                    an artefact of the workflow (`planning/plan@r3`)
///   `<layer>/<node>/<kind>@r<n>`             an artefact of a node (`guidance/dev-app/strategy@r1`; the root node is `root`)
///   `<layer>/<node>/p<pass>/<kind>@r<n>`     an artefact of one pass (`gate/dev-app/p2/gate-text@r1`)
/// Data: `{"kind","node","pass","revision","path","bodyId","bytes"}`, `path` the working copy relative to the workflow directory (never a machine path).
/// A text that names this machine's directories is tagged `private/machine-path`, which every store reader hides unless asked for it by name.
///
/// Each writer publishes through its own segment, `record-<actor>-<node>` (one process writes one node's artefacts as one actor at a time), and the
/// reader replays only the `record-` segments: the record of a run is cheap to read whatever its attempt logs hold.
///
/// What stays a plain file: what a compiler, a test runner or a browser needs in a folder (`out/`, `ws/`, `product/`) and binary evidence; the records of
/// a process, read across a crash or by the job that wrote them (`result.json`, `failure.json`, `agent.json`, `fork.json`, `mend.json`, `mends.json`);
/// raw captures, which may hold headers or tokens and are never published; and what the owner is handed (`report.md`, `deliverables.json`).

#include "sub0squad/run_store.hpp"

#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// What an artefact belongs to.
enum class ArtefactScope { workflow, node, pass };

/// One kind of artefact: its layer, its kind, the name of its working copy, and what it belongs to.
struct ArtefactKind
{
    std::string_view layer, kind, file;
    ArtefactScope scope = ArtefactScope::pass;
    bool lasting = false;   ///< a node's that a retry of the node leaves in force
};

/// Every kind of artefact the record holds, the one table of them: a writer and a reader name one of these, never a file.
namespace artefact {
// What was planned, and what the planning was reviewed and checked by.
inline constexpr ArtefactKind ideation{"planning", "ideation", "designer/ideation.md", ArtefactScope::workflow};   ///< a revision a round
inline constexpr ArtefactKind designVision{"planning", "design-vision", "design-vision.md", ArtefactScope::workflow};
inline constexpr ArtefactKind designBrief{"planning", "design-brief", "design-brief.md", ArtefactScope::workflow};
inline constexpr ArtefactKind design{"planning", "design", "design.md", ArtefactScope::workflow};
inline constexpr ArtefactKind designReview{"planning", "design-review", "design-review.md", ArtefactScope::workflow};
inline constexpr ArtefactKind planCandidate{"planning", "plan-candidate", "plan.candidate.json", ArtefactScope::workflow};   ///< the best plan reviewed, where none could stand
inline constexpr ArtefactKind planReview{"planning", "plan-review", "plan-review.json", ArtefactScope::workflow};
inline constexpr ArtefactKind projectChecks{"planning", "project-checks", "project-checks.json", ArtefactScope::workflow};
inline constexpr ArtefactKind validationReport{"planning", "validation-report", "validation-report.md", ArtefactScope::workflow};
inline constexpr ArtefactKind plan{"planning", "plan", "plan.json", ArtefactScope::workflow};
inline constexpr ArtefactKind questions{"planning", "questions", "questions.json", ArtefactScope::workflow};   ///< what the request leaves open (clarify.hpp)
inline constexpr ArtefactKind brief{"planning", "brief", "brief.json", ArtefactScope::workflow};               ///< the questions settled
inline constexpr ArtefactKind designDeficiencies{"planning", "design-deficiencies", "design-deficiencies.txt", ArtefactScope::workflow};
inline constexpr ArtefactKind fragment{"planning", "fragment", "fragment.json"};                               ///< the division of a node, proposed
inline constexpr ArtefactKind divisionEvidence{"planning", "division-evidence", "division-evidence.json"};     ///< the accepted tests a flexible division pins
// What the harness found of a pass.
inline constexpr ArtefactKind gateText{"gate", "gate-text", "gate.txt"};          ///< the gate's text for the worker
inline constexpr ArtefactKind verdict{"gate", "verdict", "verdict.json"};
inline constexpr ArtefactKind failures{"gate", "failures", "failures.txt"};       ///< every failing test, where some failed
inline constexpr ArtefactKind refusals{"gate", "refusals", "refusals.json"};      ///< the refusing rules, of a tester's pass
inline constexpr ArtefactKind acceptance{"gate", "acceptance", "accepted.json", ArtefactScope::node};   ///< which pass was accepted, by what gate and with what tests
inline constexpr ArtefactKind observation{"gate", "observation", "observation.json"};   ///< what the runner saw, before it was judged
inline constexpr ArtefactKind gaps{"gate", "gaps", "gaps.json"};                         ///< the failing tests a near pass was taken with
// Who objected to what, and what was ruled.
inline constexpr ArtefactKind review{"review", "review", "review.json"};
inline constexpr ArtefactKind secondReview{"review", "review-2", "review-2.json"};
inline constexpr ArtefactKind settledReview{"review", "review-settled", "review-settled.json"};   ///< the review with the findings the decision took, for the next pass (review.hpp)
inline constexpr ArtefactKind concerns{"review", "concerns", "concerns.md"};       ///< what the pass's workers objected to, each as it was raised (stance.hpp)
inline constexpr ArtefactKind arbitration{"review", "arbitration", "arbitration.json"};
inline constexpr ArtefactKind referee{"review", "referee", "referee.json"};
inline constexpr ArtefactKind scope{"review", "scope", "scope.json"};                    ///< each statement as its author read it
inline constexpr ArtefactKind contract{"review", "contract", "contract.json"};           ///< what was decided of a node's contract or card
inline constexpr ArtefactKind enhancement{"review", "enhancement", "enhancement.json", ArtefactScope::workflow};   ///< the findings kept for later, and which were taken up
// What a worker is handed beside its card.
inline constexpr ArtefactKind dispute{"guidance", "dispute", "dispute.txt", ArtefactScope::node};   ///< waiting for the node's next pass
inline constexpr ArtefactKind disputeGiven{"guidance", "dispute-given", "dispute.txt"};             ///< the one a pass was given
inline constexpr ArtefactKind repairGuidance{"guidance", "repair-guidance", "repair-guidance.txt"};
inline constexpr ArtefactKind strategy{"guidance", "strategy", "strategy.json", ArtefactScope::node, true};
inline constexpr ArtefactKind ownerRequirements{"guidance", "owner-requirements", "owner-requirements.txt", ArtefactScope::node, true};
// What running the product showed.
inline constexpr ArtefactKind drive{"evidence", "drive", "drive.txt", ArtefactScope::workflow};
inline constexpr ArtefactKind passDrive{"evidence", "pass-drive", "drive.txt"};
/// The table, for code that goes over every kind (the record check, a node begun again).
inline constexpr ArtefactKind all[] = {ideation, designVision, designBrief, design, designReview, planCandidate, planReview, plan, questions, brief, designDeficiencies, fragment,
                                       divisionEvidence, projectChecks, validationReport, drive, passDrive, gateText, verdict, failures, refusals, acceptance, observation, gaps,
                                       review, secondReview, settledReview, concerns, arbitration, referee, scope, contract, enhancement, dispute, disputeGiven, repairGuidance, strategy,
                                       ownerRequirements};
}  // namespace artefact

/// Where an artefact belongs: the node ("" is the root node) and the pass, as its kind's scope needs.
struct ArtefactPlace
{
    std::string node;
    int pass = 0;
};

/// The tag of an artefact whose text names a directory of this machine: hidden from every reader that does not ask for it.
inline constexpr const char* kMachinePathTag = "private/machine-path";

/// The key of revision `revision` of an artefact.
[[nodiscard]] std::string artefactKey(const ArtefactKind& kind, const ArtefactPlace& place, int revision);
/// The working copy of an artefact, relative to the workflow directory (generic separators).
[[nodiscard]] std::string artefactPath(const ArtefactKind& kind, const ArtefactPlace& place);

/// One revision of an artefact as the record holds it.
struct ArtefactRevision
{
    std::string key, text;
    int revision = 0;
    std::string writer;   ///< who put it (the event's writer name)
    ArtefactPlace place;
    bool withdrawn = false;   ///< not a text: from here on the artefact is no longer in force
};

/// Publishes `text` as the next revision of an artefact (`revises` the last; `derivedFrom`, when given, linked `derived-from`) and returns its key. A text
/// equal to the latest revision's publishes nothing and returns that revision's key. Nothing is written but the store.
[[nodiscard]] std::expected<std::string, std::string> publishArtefact(const std::filesystem::path& workflowDir, const ArtefactKind& kind, const ArtefactPlace& place,
                                                                     std::string_view text, const std::string& actor, const std::string& derivedFrom = {});
/// Writes the working copy, then publishes `text` as `publishArtefact` does: what every writer of an artefact calls. A copy that cannot be written is
/// not published, so the record never names an artefact its readers could not find.
[[nodiscard]] std::expected<std::string, std::string> writeArtefact(const std::filesystem::path& workflowDir, const ArtefactKind& kind, const ArtefactPlace& place,
                                                                   std::string_view text, const std::string& actor, const std::string& derivedFrom = {});

/// `writeArtefact` for a writer that goes on without it: what could not be recorded is said on standard error, and false returned.
bool keepArtefact(const std::filesystem::path& workflowDir, const ArtefactKind& kind, const ArtefactPlace& place, std::string_view text, const std::string& actor,
                  const std::string& derivedFrom = {});
/// The key of the latest revision of a workflow's artefact, "" when there is none: what another is `derivedFrom`.
[[nodiscard]] std::string latestKey(const std::filesystem::path& workflowDir, const ArtefactKind& kind);
/// Why the run in `workflowDir` cannot be read, naming it: it is from before a run's artefacts were recorded (something in it was judged or accepted, and
/// nothing is recorded). Empty for a run with a record and for one that has judged nothing yet.
[[nodiscard]] std::string checkRecorded(const std::filesystem::path& workflowDir);
/// `text` as it may leave the machine: paths inside the workflow directory relative to it, the user's home as `~`.
[[nodiscard]] std::string withoutMachinePaths(std::string text, const std::filesystem::path& workflowDir);
/// Adds `text` to the end of an artefact: a revision that holds all said before it. Threads of one job may add to the same one.
[[nodiscard]] std::expected<std::string, std::string> appendArtefact(const std::filesystem::path& workflowDir, const ArtefactKind& kind, const ArtefactPlace& place,
                                                                    std::string_view text, const std::string& actor);
/// Takes an artefact back (a stale verdict before the pass is judged again, a dispute once a pass was given it): the next revision says it is withdrawn and
/// why, its state `dropped`, the working copy goes, and `latest` finds none. What it said stays in its history. Nothing to take back is no error.
std::expected<void, std::string> withdrawArtefact(const std::filesystem::path& workflowDir, const ArtefactKind& kind, const ArtefactPlace& place, const std::string& actor,
                                                  const std::string& reason);
/// Takes back every artefact of `node` in force, its passes' too, but the `lasting` ones: the node is begun again.
std::expected<void, std::string> withdrawNode(const std::filesystem::path& workflowDir, const std::string& node, const std::string& actor, const std::string& reason);

/// The latest text of one artefact, "" when there is none in force: `RunArtefacts::text` for a reader that asks once.
[[nodiscard]] std::string readArtefact(const std::filesystem::path& workflowDir, const ArtefactKind& kind, const ArtefactPlace& place);

/// The one reader of the record: loaded once (the `record-` segments only), asked many times. A working copy with nothing recorded of it is not read.
class RunArtefacts
{
public:
    /// The record of the run in `workflowDir` (empty when it has none).
    [[nodiscard]] static RunArtefacts load(const std::filesystem::path& workflowDir);
    /// The same for one node's artefacts only, which is less to replay.
    [[nodiscard]] static RunArtefacts load(const std::filesystem::path& workflowDir, std::string_view node);

    /// The latest revision of an artefact; nullopt when it has none, or it was withdrawn.
    [[nodiscard]] std::optional<ArtefactRevision> latest(const ArtefactKind& kind, const ArtefactPlace& place) const;
    /// The latest revision's text, "" when there is none: for the readers that treat a missing artefact as an empty one.
    [[nodiscard]] std::string text(const ArtefactKind& kind, const ArtefactPlace& place) const;
    /// Every revision of an artefact, oldest first.
    [[nodiscard]] std::vector<ArtefactRevision> history(const ArtefactKind& kind, const ArtefactPlace& place) const;
    /// Every text of `kind` the run has held, of any node or pass, in the order of their keys: also what was since revised or taken back, so nothing raised is lost.
    [[nodiscard]] std::vector<ArtefactRevision> everything(const ArtefactKind& kind) const;
    /// The passes of `node` that hold an artefact of `kind`, in order.
    [[nodiscard]] std::vector<int> passes(const ArtefactKind& kind, std::string_view node) const;
    /// The store the record was read into, for a query of its own (`project items`).
    [[nodiscard]] const sub0canvas::Store& store() const { return loaded_.store; }

private:
    friend std::expected<std::string, std::string> publishRevision(const std::filesystem::path&, const ArtefactKind&, const ArtefactPlace&, std::string_view,
                                                                   const std::string&, const std::string&, bool);
    [[nodiscard]] static RunArtefacts loadSegments(const std::filesystem::path& workflowDir, const std::vector<std::filesystem::path>& segments);
    /// The last revision, withdrawn or not.
    [[nodiscard]] std::optional<ArtefactRevision> last(const ArtefactKind& kind, const ArtefactPlace& place) const;
    [[nodiscard]] ArtefactRevision revisionOfItem(const sub0canvas::StoredItem& item, int revision) const;

    std::filesystem::path storeDir_;
    LoadedRunStore loaded_;
};

}  // namespace sub0squad
