#pragma once
/// @file agent_impl.hpp
/// Private to the agents layer (llm_agent, canvas_agent, fork_agent, agent_card): what every model-driven worker shares. Not a public header.

#include "sub0squad/engine.hpp"
#include "sub0squad/canvas.hpp"
#include "sub0squad/item_checks.hpp"
#include "sub0squad/outline.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0squad/node.hpp"

#include "view.hpp"

#include <chrono>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace sub0squad {
class AttemptLog;
}

namespace sub0squad::agent {

[[nodiscard]] std::string slurp(const std::filesystem::path& p);
bool writeFile(const std::filesystem::path& p, const std::string& text);
[[nodiscard]] std::string clip(const std::string& s, std::size_t n);
/// The attempt's useful output, for the ledger's work ratio (`tokens.work`): the files it handed on (`out`), in the engine's tokens, at most `tokensOut`.
/// The session agent measures the share of its last reply that was file content; the canvas and the fork have no single reply, so they count what stands.
[[nodiscard]] double deliverableTokens(const EngineProfile& engine, const std::filesystem::path& out, double tokensOut);

/// Why the work of a pass was sent back (`artefact::dispute`: a disputed test, a send-down, the manager's note).
struct SentBack
{
    std::string text;   ///< as the pass is told it; "" when nothing was sent back
    bool now = false;   ///< it is this pass that was sent back for it, not one before
};
/// What pass `attempt` is told of it. A waiting note is consumed once: the pass keeps it as its own (`artefact::disputeGiven`), so the same pass run again is
/// told the same. With none, the last one an earlier pass was given (`standingDispute`).
[[nodiscard]] SentBack takeDispute(const std::filesystem::path& dir, const std::string& itemId, int attempt);
/// The last note a pass up to `attempt` was given, with the pass it was given to; "" when none was. Who judges or changes that work later has to know why it
/// is as it is: a right change may depart from a contract line that cannot hold, and would be taken back.
[[nodiscard]] std::string standingDispute(const std::filesystem::path& dir, const std::string& itemId, int attempt);
/// What the last review of the node found, as the next pass is told it (`findingsGuidance`): from the nearest earlier pass that was reviewed; "" when none was.
[[nodiscard]] std::string reviewFindingsFor(const std::filesystem::path& dir, const std::string& itemId, int attempt);
/// The files pass `pass` of the item left in its `out/`, by path.
[[nodiscard]] std::map<std::string, std::string> passFiles(const std::filesystem::path& dir, const std::string& itemId, int pass);
/// The review a pass of `itemId` hands to the next: as the decision settled it, else (none was made yet, or the run is from before) as its reviewer proposed.
[[nodiscard]] std::optional<Review> findingsOf(const RunArtefacts& record, const std::string& itemId, int pass);
/// The latest review before `attempt` (`findingsOf`), and the files it reviewed (that pass's `out/`); nullopt when none has.
[[nodiscard]] std::optional<std::pair<Review, std::map<std::string, std::string>>> latestFindings(const std::filesystem::path& dir, const std::string& itemId, int attempt);

/// The files of an item as its earlier passes left them at their best, and what the gate said of them.
struct EarlierDraft
{
    std::map<std::string, std::string> files;   ///< path to text; empty when no pass left any
    GateVerdict verdict;                        ///< its `pass` is 0 when the gate judged none of them
    std::string origin;                         ///< the item they were drafted for when that is one `itemId` was divided from, else ""
};
/// Progress is never thrown away: for each file of `item`, the version that passed, else the one closest to passing, the latest of equals; for a part that has none
/// yet, that of the item it was divided from. A draft cut off or not compiling still counts: a fix to it is smaller than a rewrite.
[[nodiscard]] EarlierDraft earlierDraft(const std::filesystem::path& dir, const WorkItem& item, const std::string& itemId, int attempt);

/// Where an attempt starts from an earlier draft: what the gate says of it under the tests as they are now (last_verdict.hpp), and whether that ends the attempt.
struct DraftStart
{
    GateVerdict verdict;
    /// The draft failed only under tests that have since changed and nobody asked for anything else: it stands in `pass-N/out` as the attempt's work.
    bool handsOn = false;
};
/// `said`, the verdict on `draft`, brought up to date for pass `attempt` (`ItemChecks::judgedNow`). `guided`: a dispute or a note asks for a change whatever the
/// tests say; so do a reviewer's findings, which are looked up here. Unless the draft is handed on, `pass-N/out` is left empty.
[[nodiscard]] DraftStart startFrom(const ItemChecks& checks, const std::filesystem::path& dir, const std::string& itemId, const GateVerdict& said,
                                   const std::map<std::string, std::string>& draft, int attempt, bool guided);

/// Ends an attempt whose draft is handed on (`DraftStart::handsOn`): its `agent.json` says who built that draft, in pass `from`, and where the prompts for it
/// went (the report's provenance reads the accepted pass), and that no model was asked here.
void handOn(const std::filesystem::path& dir, const std::string& itemId, int from, int attempt);

/// The system block: work-neutral text first (shared by the server's prompt cache), the stance and the work kind last (`stance`: baseline | specialist | closed).
[[nodiscard]] std::string systemBlock(Work work, const std::string& brief, const std::string& stance = "baseline");
/// Names of the tests a test file defines, one `- name` line each.
[[nodiscard]] std::string testNames(const std::string& source);

/// Prompt text for the common whole-file reply framing.
[[nodiscard]] const std::string& fileSyntax();
/// How an edit-style reply is written (the text the repair prompts end with).
[[nodiscard]] const std::string& editSyntax();
/// The work card as the worker reads it. Counts the tests it showed. An included file is given whole when it fits `includeRoom` characters, else folded with
/// every line numbered so it can be read: never cut.
[[nodiscard]] std::string buildCard(const std::filesystem::path& dir, const Plan& plan, const WorkItem& item, const std::string& itemId, const std::string& treatment, long& testCount,
                                    std::size_t includeRoom, std::map<std::string, std::string>* folded = nullptr);   ///< `folded`: the provided files shown folded, whole

/// Everything an attempt's turn loop needs, prepared once by `runLlmAgent` (the card, the best earlier draft and its failure, the guidance).
struct AttemptContext
{
    std::filesystem::path dir;
    std::string itemId, tier, treatment, stance = "baseline";
    int attempt = 1, maxTokens = 3000, timeoutSec = 1700, repairTurns = 0;
    EngineProfile engine;
    const Plan* plan = nullptr;
    const WorkItem* item = nullptr;
    std::string card;                                  ///< the work card text
    std::string guidance;                              ///< a dispute, a send-down or the manager's note for this attempt ("" when none)
    std::map<std::string, std::string> baselineFiles;  ///< the best earlier draft of each file (empty on a first attempt)
    GateVerdict draftVerdict;                          ///< what the gate says of that draft (last_verdict.hpp)
    std::string draftOrigin;                           ///< the ancestor it came from when it predates a division
    std::chrono::steady_clock::time_point began;
};

/// The canvas turn loop (docs/architecture/canvas.md slice 0; canvas_agent.cpp): replies are transactions against a revisioned document, the harness precheck gates
/// each commit, the conversation is rebuilt each turn from the card and a folded view of the current revision. Same exit codes as the classic loop.
[[nodiscard]] int runCanvasAttempt(const AttemptContext& a);
/// The item's cheapest check over the canvas's current files: "" when they pass (or there is nothing to check them with).
/// `partial`: the file is still being written in sections (stubs leave helpers and parameters unused), so only what is wrong regardless is reported.
[[nodiscard]] std::string precheckCanvas(const Canvas& canvas, const ItemChecks& checks, int attempt, const std::filesystem::path& attemptDir, bool partial = false);
/// Write `canvas.json` (who changed what) into the attempt directory and log every new revision (run_record.hpp).
void persistCanvas(const Canvas& canvas, const std::filesystem::path& attemptDir, AttemptLog& log);
/// The fixed system block of a canvas worker (transaction forms, a worked SEARCH/REPLACE example, the read rule), stance and work kind last.
[[nodiscard]] std::string canvasSystemBlock(Work work, const std::string& brief, const std::string& stance = "baseline");
/// A seed derived from the run's base seed and a label (item, attempt, turn), so retries differ and a rerun replays; -1 stays -1.
[[nodiscard]] long long turnSeed(long long base, const std::string& label);

/// One model turn recorded into the unified run store (`control` transcript + `bench` metrics + `activity.touch@1`).
struct TurnRecord
{
    std::string document, part, section, session, actorRole = "agent";
    int attempt = 1, turn = 0;
    EngineProfile engine;
    long long seed = -1;
    std::string promptText;
    ChatResult reply;
    std::string status = "ok", reason;
};
void recordTurnInStore(RunStoreWriter* writer, const std::filesystem::path& storeDir, const TurnRecord& tr);
void recordVerdictInStore(RunStoreWriter* writer, const std::filesystem::path& storeDir,
                          const std::string& part, const std::string& section,
                          int attempt, int turn, const std::string& verdict);
void recordActivityTouch(RunStoreWriter* writer, const std::string& actorKind, const std::string& actorId,
                         const std::string& actorRole, const std::string& part, const std::string& section,
                         int attempt, const std::string& callKey, const std::string& verb,
                         const std::string& outcome, const std::string& targetPath = {},
                         const std::string& revision = {}, int from = 0, int to = 0,
                         const std::string& targetItem = {}, const std::string& reason = {});
[[nodiscard]] DeltaSink combineDeltaSinks(DeltaSink a, DeltaSink b);
[[nodiscard]] std::string formatMessagesForStore(const std::vector<ChatMessage>& messages);

}  // namespace sub0squad::agent
