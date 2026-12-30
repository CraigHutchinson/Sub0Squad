#pragma once
/// @file finding_policy.hpp
/// How a run treats what its reviews find: the `findings` block of a process (docs/architecture/findings-desk.md section 6). One struct and one table of words, so
/// that the process file, the job that is passed it and `replay plan` cannot read a setting differently. The first word of each setting is its default.

#include <expected>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

struct FindingPolicy
{
    std::string revise = "cards";   ///< how an author revises its cards: `cards`, a card field written again whole; `edits`, `REPLACE` lines over the words that change
    std::string carry = "none";     ///< `localised`: a plan may be accepted with a blocking finding that one module can put right, which its author and tester are then shown
    std::string review = "whole";   ///< what a review after the first reads: the `whole` plan, or what `changed` since, with one whole review before the plan is accepted
    std::string parts = "full";     ///< of a plan read in parts: each as `full` as fits, or `small`, twice as many over the full cards, so that each card is read more closely
    std::string showIds = "off";    ///< `on`: whoever is sent work back is told each matter's id, and may say by it that one is not its own

    [[nodiscard]] bool edits() const { return revise == "edits"; }
    [[nodiscard]] bool carries() const { return carry == "localised"; }
    [[nodiscard]] bool changedOnly() const { return review == "changed"; }
    [[nodiscard]] bool showsIds() const { return showIds == "on"; }
    [[nodiscard]] bool smallParts() const { return parts == "small"; }

    /// Sets one setting by its name (`carry`); the error names the words it takes, or the settings there are.
    [[nodiscard]] std::expected<void, std::string> set(std::string_view name, std::string_view word);
    /// "" or the first setting whose word is none of its own.
    [[nodiscard]] std::string problem() const;
    /// The settings that are not at their default, as a job is passed them: `revise=edits,carry=localised`; "" when all are.
    [[nodiscard]] std::string toArg() const;
    [[nodiscard]] static std::expected<FindingPolicy, std::string> fromArg(std::string_view text);

    bool operator==(const FindingPolicy&) const = default;
};

}  // namespace sub0squad
