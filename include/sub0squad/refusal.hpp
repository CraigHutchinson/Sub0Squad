#pragma once
/// @file refusal.hpp
/// A refusal by one of the gate's static rules, as a claim with evidence (docs/sessions/harness-resilience-2026-12-24.md, M1): the rule, the file, the line
/// and what the rule read there. The worker is shown the line and can dispute the rule by its id. A disputed rule that refuses the same thing again in work
/// that has changed is put on trial: the refusal stands, and the owner judges it (`ruleOnTrial`, workflow_jobs.cpp) before another attempt is spent. Only an
/// answer that the rule was wrong voids the attempts it refused (calc-haiku-4: nine identical refusals of a correct test, row 213); an answer that it is
/// right keeps them charged and the ladder goes on.

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// One refusal by a static rule.
struct Refusal
{
    std::string rule;      ///< the rule's id, which a worker names to dispute it: `supplied-uses`, `page-copy`, `page-later`
    std::string path;      ///< the refused file
    int line = 0;          ///< 1-based line of what was read; 0: the file as a whole
    std::string match;     ///< what the rule read there (`page.js`); rule, path and match make two refusals the same
    std::string excerpt;   ///< that line, trimmed
    std::string message;   ///< why, in a sentence that starts with the path
    bool operator==(const Refusal&) const = default;
};

/// A refusal of `path` whose evidence is at byte `offset` of `source`: its line number and the line itself are taken from there.
[[nodiscard]] Refusal refusalAt(std::string rule, std::string path, std::string_view source, std::size_t offset, std::string match, std::string message);

/// What the worker and the operator read: the message, then the line it refers to and the rule's id.
[[nodiscard]] std::string describe(const Refusal& refusal);

/// What a gate's static rules refused in one pass, kept as `refusals.json` in the pass directory (`refusals-1`), so a later pass can see a repeat.
struct RefusedPass
{
    int attempt = 0;
    std::string filesId;                ///< content id over the refused files: unchanged work is the worker's own repeat
    std::vector<Refusal> refusals;      ///< empty: the rules refused nothing in this pass
    std::vector<std::string> disputed;  ///< rule ids this pass's worker disputed in a concern
};

[[nodiscard]] std::string toJson(const RefusedPass& pass);
/// nullopt when `text` is not a `refusals-1` record.
[[nodiscard]] std::optional<RefusedPass> refusedPassFromJson(std::string_view text);

/// Whether a worker's concerns (`concerns.md`: `## CONCERN: <kind> ...` blocks) dispute `rule`: a concern of kind `wrong` or `contradictory` that names the
/// rule's id as a word.
[[nodiscard]] bool disputes(std::string_view concerns, std::string_view rule);

/// A rule put on trial: what a gate's verdict carries for the owner to judge.
struct RuleOnTrial
{
    std::string rule;           ///< the rule's id
    std::vector<int> attempts;  ///< the earlier attempts of the run of refusals, oldest first: voided only if the owner finds the rule wrong
    bool operator==(const RuleOnTrial&) const = default;
};

/// `{"rule": ..., "attempts": [...]}`, as a verdict and a gate's result carry it under `onTrial`.
[[nodiscard]] std::string toJson(const RuleOnTrial& trial);
/// nullopt when `text` is not that object.
[[nodiscard]] std::optional<RuleOnTrial> ruleOnTrialFromJson(std::string_view text);

/// The refusal of `now` that puts its rule on trial, and the attempts it refused, oldest first and this one last: this pass's worker disputed the rule, and
/// the same rule, file and match refused the pass before (`before`, in any order; passes the gate did not run are absent), whose files were different. A
/// pass that resent the same files ends the run: that repeat is the worker's. An undisputed repeat is the worker's as well: it was told how to dispute.
/// nullopt when nothing is on trial.
struct SuspectRefusal
{
    Refusal refusal;            ///< as this pass's rule said it
    std::vector<int> attempts;  ///< every attempt of the run of refusals, oldest first, this one last
};
[[nodiscard]] std::optional<SuspectRefusal> suspectRefusal(const RefusedPass& now, const std::vector<RefusedPass>& before);

}  // namespace sub0squad
