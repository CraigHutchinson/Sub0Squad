#pragma once
/// @file ledger.hpp
/// `ledger-1`: an append-only record of every resource use a workflow job made (who, what, tier, tokens, notional cost), so local
/// versus frontier share is measurable and accountable (DESIGN.md sections 15 (archived: docs/archive.md), 16). Costs are NOTIONAL units, never money. A job
/// whose engine profile says its prompts leave this machine is recorded with tier `hosted`, `offMachine` and not `stub`, whatever tier it was scheduled on.

#include <filesystem>
#include <map>
#include <set>
#include <string_view>
#include <utility>
#include <string>
#include <vector>

namespace sub0squad {

struct LedgerRecord
{
    double ts = 0;
    std::string workflow, item, role, job, tier, outcome;
    int attempt = 0, run = 1;
    bool stub = false;       ///< false only for a `hosted` record: every other tier is a local or stand-in one
    double durationSec = 0;
    double tokensIn = 0, tokensOut = 0;
    double costUnits = 0;    ///< notional (`notionalCost`): not a provider's price
    std::string engine;      ///< engine profile name for llm attempts, empty otherwise
    double tokensSystem = 0, tokensCard = 0, tokensFeedback = 0;  ///< where the prompt tokens went (SQUAD_UX_AND_HARNESS.md section 5 (archived: docs/archive.md))
    double tokensWork = 0;   ///< completion tokens that were deliverable file content
    double harnessBytes = 0; ///< bytes the harness supplied itself
    double decodeTps = 0;
    bool offMachine = false;   ///< the attempt's engine sent its prompts off this machine (GW8)
    bool voided = false;       ///< infrastructure failure: retain spend, exclude from work attempts
    // What the job's model calls used (call_usage.hpp): the same for every engine, so runs on different models compare.
    double tokensCached = 0, tokensCacheWrite = 0;   ///< prompt tokens read from and written to a prompt cache (both part of tokensIn)
    double costUsd = 0;        ///< what the provider charged, where it said (0 for a local engine)
    double calls = 0, cutOff = 0, refused = 0, replayed = 0;
};

/// Notional price: local tiers cost nothing in units (their cost is time, recorded separately); `hosted` and frontier-stub tokens are priced
/// at one notional rate so the share and budgets can be exercised.
[[nodiscard]] double notionalCost(const std::string& tier, double tokensIn, double tokensOut);

[[nodiscard]] std::string toJson(const LedgerRecord& r);
/// Append one line (O_APPEND, one write). Returns false on failure.
[[nodiscard]] bool appendLedger(const std::filesystem::path& file, const LedgerRecord& r);
[[nodiscard]] std::vector<LedgerRecord> readLedger(const std::filesystem::path& file);
/// Reads `ledger-1` records stored as `bench` items inside `<workflowDir>/store/`.
[[nodiscard]] std::vector<LedgerRecord> readStoreLedger(const std::filesystem::path& storeDir);

struct TierTotals { int attempts = 0, voidedAttempts = 0; double tokensIn = 0, tokensOut = 0, costUnits = 0, durationSec = 0; };
/// Per engine: attempts, tokensIn, tokensOut and decode speed over worker attempts; the cache, cost and call counts over every job of the engine.
struct EngineTotals
{
    int attempts = 0, voidedAttempts = 0;
    double tokensIn = 0, tokensOut = 0, tokensCached = 0, tokensCacheWrite = 0, costUsd = 0, calls = 0, cutOff = 0, refused = 0, decodeTpsSum = 0;
    int decodeSamples = 0;
    bool offMachine = false;
};
struct LedgerSummary
{
    std::map<std::string, TierTotals> byTier;
    std::map<std::string, EngineTotals> byEngine;
    double frontierTokenShare = 0;  ///< `hosted` and frontier-stub tokens over all tokens, 0 when nothing was recorded
    // Work versus harness and overhead, over agent attempts (an attempt counts as accepted when its gate passed).
    double totalTokens = 0;         ///< prompt and completion tokens of every agent attempt
    double acceptedWorkTokens = 0;  ///< deliverable tokens of accepted attempts
    double reworkTokens = 0;        ///< deliverable tokens of attempts that were not accepted
    double promptOverheadTokens = 0;///< system and feedback tokens (not the card, which is the item's own context)
    double harnessBytes = 0;        ///< the most the harness supplied to one workspace
    double workRatio = 0;           ///< acceptedWorkTokens / totalTokens
};
/// The journal can identify voided jobs in records created before the ledger carried that field.
[[nodiscard]] LedgerSummary summarise(const std::vector<LedgerRecord>& records, const std::string& workflow,
                                      const std::set<std::pair<std::string_view, int>>& historicalVoids = {});

}  // namespace sub0squad
