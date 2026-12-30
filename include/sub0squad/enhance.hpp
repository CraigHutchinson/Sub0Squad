#pragma once
/// @file enhance.hpp
/// The enhancement stage (`enhance`): after the whole is validated, what reviewers proposed to keep for later (`register`) is taken up. The tool picks the
/// findings not yet taken, one guidance text per accepted node, records the finding lifecycle on the findings desk (`kEnhanceDesk`), and writes only the
/// round control state to `<sandbox>/enhancement.json` (`enhancement-2`); the daemon re-opens those nodes with that guidance, which also re-runs integration
/// and validation. No model is called here.
///
/// The rounds end by themselves. Each finding is taken once, and only when it was raised on the pass that was accepted: what an earlier pass said was
/// answered by those after it, and a pass that was not taken speaks of work that is not there. Nor is a worker's concern taken up when every file it names
/// has been repaired by the validation since: that is not the work it was said of (calc-haiku-full-10: a page nothing started, repaired, and asked for again
/// of two nodes). What a round took up and did not land (the node was put back
/// to the version it had) is not asked of that node again in other words: such a matter is known by the node and the files it names (calc-haiku-full-6:
/// three rounds re-opened one node for one untestable check, worded anew each time). A round that was taken back, or whose every node was put back, ends
/// the stage.

#include "sub0squad/plan.hpp"
#include "sub0squad/run_record.hpp"

#include <cstddef>
#include <expected>
#include <filesystem>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace sub0squad {

/// A finding a reviewer registered, with the node that is to act on it: the node it was found on, or the owner of the files it needs (`findingOwner`), the
/// node it was found on then in `from`. `node` is empty when no node owns those files: it is reported, and no round takes it.
struct RegisteredFinding
{
    std::string node, key, text, anchor;
    int value = 1;
    std::string from{};
    std::set<std::string> files{};   ///< the plan's files it names: with the node, what the matter is
    bool elsewhere = false;          ///< raised on work that is not the accepted one (a pass replaced or never taken, files repaired since): reported, never taken up
    std::string mode{};              ///< optional craft disposition: "tweak" or "rebuild"
    std::string screenshot{};        ///< optional rendered frame filename this finding cites
    bool joins = false;              ///< may join a round that other findings open, and opens none (missing test evidence on a test item)
    std::string recordOnly{};        ///< why it is on record and never work, empty when it may be work
};

/// Parsed output of a fresh-context craft critique (`enhancer/critique-system`).
struct CraftCritique
{
    int score = 0;                   ///< 1..10 overall craft score, 0 when omitted
    bool judged = false;             ///< true when a POLISH_VERDICT line was parsed
    bool converged = false;          ///< true when POLISH_VERDICT: converged
    std::vector<RegisteredFinding> findings;
    std::vector<std::string> stillWeak;
    std::vector<std::pair<int, std::string>> stillThere;   ///< the number of a targeted finding and the words of the product as it is that show it (`STILL_THERE`)
};

/// The findings desk writer for the enhancement stage (`findings-enhance.ndjson`).
inline constexpr std::string_view kEnhanceDesk = "enhance";

/// Thin summary view of the enhancement stage: round control metadata (`round`, `pending`, `reopened`, `craftScores`, `stillWeak`, `ended`) is persisted in
/// `enhancement.json`, while the finding lifecycle (`registered`, `taken`, `latest`, `rolledBack`, `unlanded`) lives exclusively on the findings desk
/// (`kEnhanceDesk`) — never duplicated as JSON lists on disk.
struct Enhancement
{
    int round = 0;
    std::vector<RegisteredFinding> registered;
    std::set<std::string> taken;
    std::map<std::string, std::string> pending;   ///< node id to guidance
    std::set<std::string> latest;                 ///< the keys the latest round took
    std::set<std::string> rolledBack;             ///< taken keys whose round was taken back: not tried again, and reported as that
    std::map<std::string, int> reopened;          ///< the nodes the latest round re-opened, each with the pass it had accepted then
    std::map<std::string, std::set<std::string>> unlanded;   ///< by node, the files named by what was taken up for it and did not land
    std::vector<int> craftScores;                 ///< round-by-round 1..10 scores from fresh expert critique
    std::vector<std::string> stillWeak;           ///< honest remaining weaknesses or unchecked areas reported by the latest critique
    bool ended = false;                           ///< no more rounds: converged, diminishing returns, taken back, or none of its nodes was improved

    /// Serializes only the thin round control metadata (`round`, `pending`, `reopened`, `craftScores`, `stillWeak`, `ended`). Finding lists live on `kEnhanceDesk`.
    [[nodiscard]] std::string toJson() const;
    /// Reads the thin round control metadata; an empty record when `text` is not one.
    [[nodiscard]] static Enhancement fromJson(const std::string& text);
};

/// Loads the full enhancement view of `sandbox`: round control metadata from `enhancement.json` plus finding lifecycle from the findings desk (`kEnhanceDesk`).
[[nodiscard]] Enhancement loadEnhancement(const std::filesystem::path& sandbox);

/// Persists `record` in `sandbox`: idempotent finding lifecycle entries onto `FindingDesk` (`kEnhanceDesk`) and thin round control metadata to `enhancement.json`.
[[nodiscard]] std::expected<void, std::string> saveEnhancement(const std::filesystem::path& sandbox, const Enhancement& record, const std::string& actor = "enhance");

/// The findings reviewers registered on the accepted nodes under `<sandbox>/nodes`, each once, the most valuable first; with the plan (`<sandbox>/plan.json`),
/// also each finding another node's files are needed for, whatever its reviewer proposed, registered for that node; and each concern a worker raised on an
/// accepted node (its passes' `concerns.md`), for the node whose file it names, else for the node it was raised on. So nothing a worker said is lost once its
/// node is accepted: the report lists it, and an enhancement round (none at scope `asked`) gives it to that node, one guidance line of at most half its room.
/// Each says whether it was raised on work that is not the accepted one (`elsewhere`), and the plan's files it names.
[[nodiscard]] std::vector<RegisteredFinding> registeredFindings(const std::filesystem::path& sandbox);

/// `record` once its latest round is over: `acceptedPass` gives the pass a node has accepted now (0: not known). A node still at the pass it was re-opened
/// with was put back, so what the round took up for it did not land; when that is every node, the stage ends.
[[nodiscard]] Enhancement settledRound(Enhancement record, const std::function<int(const std::string&)>& acceptedPass);

/// Who the daemon says sent a node back for an enhancement round.
inline constexpr std::string_view kEnhancementRequest = "The harness's enhancement request";
/// The reason recorded with a decision that voids what `node` had accepted: `source` changed what it must deliver.
[[nodiscard]] std::string redoneReason(std::string_view source, std::string_view node);
/// Whether `reason` is `redoneReason` of an enhancement round.
[[nodiscard]] bool redoneForEnhancement(std::string_view reason);

/// The files of `plan`'s items that `text` names, by path or name.
[[nodiscard]] std::set<std::string> filesNamed(const Plan* plan, std::string_view text);

/// What each item has accepted, by its id.
using AcceptedWork = std::map<std::string, ProjectTexts>;

/// Parses the structured reply of `enhancer/critique-system` (`CRAFT_SCORE`, `POLISH_VERDICT`, `CRAFT_FINDING`, `STILL_THERE`, `STILL_WEAK`). Each finding goes to the
/// `fixOwner` of what it describes, whatever node the critic named.
[[nodiscard]] CraftCritique parseCraftCritique(std::string_view text, const Plan* plan = nullptr, const AcceptedWork& accepted = {});

/// What `record` took up and landed: the nodes were changed for it since. A critic is shown these, numbered from 1, with those nodes' source as it is now.
[[nodiscard]] std::vector<RegisteredFinding> targetedFindings(const Enhancement& record);
/// Marks each finding of `critique` that says again what one of `targeted` said (much the same words, of the same node) as on record only, unless a
/// `STILL_THERE` of that one quotes `now`, the product's source and measurements: a critic that is told what was targeted repeats it, whatever became of it.
void checkRepeats(CraftCritique& critique, const std::vector<RegisteredFinding>& targeted, std::string_view now);

/// Records a fresh critique's score and remaining weaknesses into `record`, applying progress-based stopping (converged or non-improving score across rounds).
void applyCritique(Enhancement& record, const CraftCritique& critique);

/// The next round after `previous` (settled): guidance per node for the findings of accepted passes not yet taken whose value is at least `minValue`, but
/// those whose matter did not land before; nothing once `rounds` have been taken or the stage has ended. A node's guidance stays within `limit` characters
/// (the retry guidance limit); when `maxNodes > 0`, at most `maxNodes` highest-value nodes are re-opened per round; what does not fit waits for a later round.
[[nodiscard]] Enhancement nextRound(const Enhancement& previous, const std::vector<RegisteredFinding>& found, int rounds, int minValue, std::size_t limit = 4000,
                                    std::size_t maxNodes = 0, bool allowRebuild = false);

/// The report's section on enhancements: every registered finding and whether it was taken up. Replaces an earlier section of the same report.
[[nodiscard]] std::string withEnhancementSection(const std::string& report, const Enhancement& record);

/// The latest round was taken back (it did not integrate or validate): records that, ends the stage and says so in the report.
void noteEnhancementRolledBack(const std::filesystem::path& sandbox);

/// `sub0squad enhance --workflow-dir DIR [--rounds N] [--min-value N]`: exit 0 with `enhancement.json` written, 64 on usage error.
[[nodiscard]] int runEnhance(const std::vector<std::string>& args);

}  // namespace sub0squad
