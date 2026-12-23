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

#include <chrono>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace sub0squad::agent {

[[nodiscard]] std::string slurp(const std::filesystem::path& p);
bool writeFile(const std::filesystem::path& p, const std::string& text);
/// The value after `--key` in a job's arguments, or `d`.
[[nodiscard]] std::string arg(const std::vector<std::string>& a, const std::string& key, const std::string& d = {});
[[nodiscard]] std::string clip(const std::string& s, std::size_t n);
/// The attempt's useful output, for the ledger's work ratio (`tokens.work`): the files it handed on (`out`), in the engine's tokens, at most `tokensOut`.
/// The session agent measures the share of its last reply that was file content; the canvas and the fork have no single reply, so they count what stands.
[[nodiscard]] double deliverableTokens(const EngineProfile& engine, const std::filesystem::path& out, double tokensOut);

/// A file of the project as any worker may READ it: the `starting` files (the platform's, the plan's stubs and given tests) with each item's accepted files over
/// them. `origin` says whose text it is. What a worker may WRITE is unchanged: its item's own files.
struct ProjectFile { std::string text, origin; };
[[nodiscard]] std::map<std::string, ProjectFile> projectFiles(const std::map<std::string, std::string>& starting, const Plan& plan, const std::filesystem::path& dir);
/// The characters one project read may show whole: what a model with this window and reply budget can take in, and never under 6,000.
[[nodiscard]] std::size_t projectReadRoom(int contextTokens, int maxTokens);
/// The answer to a read of a file that is not the worker's own: the project's text, marked read only (whole when it fits `room`, else folded), or the list of the
/// project's files when there is no such file. `found` says which of the two it is.
[[nodiscard]] std::string answerProjectRead(const ReadRequest& request, const std::map<std::string, ProjectFile>& project, std::size_t room, bool& found);

/// The guidance note for this attempt (a disputed test, a send-down, the manager's): `nodes/<id>/dispute.txt`, clipped, consumed once (renamed `dispute-used-N.txt`).
[[nodiscard]] std::string takeDispute(const std::filesystem::path& dir, const std::string& itemId, int attempt);
/// What the last review of the node found, as the next pass is told it (`findingsGuidance`): from the nearest earlier pass that has a `review.json`; "" when none does.
[[nodiscard]] std::string reviewFindingsFor(const std::filesystem::path& dir, const std::string& itemId, int attempt);

/// The system block: work-neutral text first (shared by the server's prompt cache), the stance and the work kind last (`stance`: baseline | specialist | closed).
[[nodiscard]] std::string systemBlock(Work work, const std::string& brief, const std::string& stance = "baseline");
/// An earlier draft as the worker sees it: numbered, whole when it fits `budget`, else folded with the regions the gate named left open.
[[nodiscard]] std::string draftView(const std::string& path, const std::string& text, const std::string& gate, std::size_t budget, sub0canvas::FoldEchoes* echoes = nullptr);
/// Names of the tests a test file defines, one `- name` line each.
[[nodiscard]] std::string testNames(const std::string& source);

/// Prompt text for the common whole-file reply framing.
[[nodiscard]] const std::string& fileSyntax();
/// How an edit-style reply is written (the text the repair prompts end with).
[[nodiscard]] const std::string& editSyntax();
/// The work card as the worker reads it. Counts the tests it showed.
[[nodiscard]] std::string buildCard(const std::filesystem::path& dir, const Plan& plan, const WorkItem& item, const std::string& itemId, const std::string& treatment, long& testCount);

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
    std::string draftGate, draftOrigin;                ///< that draft's failure text, and the ancestor it came from when it predates a division
    std::chrono::steady_clock::time_point began;
};

/// The canvas turn loop (docs/architecture/canvas.md slice 0; canvas_agent.cpp): replies are transactions against a revisioned document, the harness precheck gates
/// each commit, the conversation is rebuilt each turn from the card and a folded view of the current revision. Same exit codes as the classic loop.
[[nodiscard]] int runCanvasAttempt(const AttemptContext& a);
/// The item's cheapest check over the canvas's current files: "" when they pass (or there is nothing to check them with).
/// `partial`: the file is still being written in sections (stubs leave helpers and parameters unused), so only what is wrong regardless is reported.
[[nodiscard]] std::string precheckCanvas(const Canvas& canvas, const ItemChecks& checks, int attempt, const std::filesystem::path& attemptDir, bool partial = false);
/// Write `canvas.json` (the log) and every file's current revision under `canvas/` in the attempt directory.
void persistCanvas(const Canvas& canvas, const std::filesystem::path& attemptDir);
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
void recordRefusalInStore(RunStoreWriter* writer, const std::filesystem::path& storeDir,
                          const std::string& document, const std::string& part, const std::string& section,
                          int attempt, int turn, const std::string& kind, const std::string& reason,
                          const std::string& attemptedText, const std::string& path = {});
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
