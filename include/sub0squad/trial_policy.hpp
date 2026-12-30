#pragma once
/// @file trial_policy.hpp
/// What the judge of a test on trial may change: the `trial` block of a process (referee.hpp). Read as `FindingPolicy` is (policy_words.hpp); the first word of
/// each setting is its default.

#include <expected>
#include <string>
#include <string_view>

namespace sub0squad {

struct TrialPolicy
{
    /// What a corrected test may change of its file's imports, helpers and hooks. `own`: what is new, or what only tests on trial run with; `shared`: also what other
    /// tests run with, which keep their checks and are judged again.
    std::string setup = "own";

    [[nodiscard]] bool mayShare() const { return setup == "shared"; }

    /// Sets one setting by its name (`setup`); the error names the words it takes, or the settings there are.
    [[nodiscard]] std::expected<void, std::string> set(std::string_view name, std::string_view word);
    /// "" or the first setting whose word is none of its own.
    [[nodiscard]] std::string problem() const;
    /// The settings that are not at their default, as a job is passed them: `setup=shared`; "" when all are.
    [[nodiscard]] std::string toArg() const;
    [[nodiscard]] static std::expected<TrialPolicy, std::string> fromArg(std::string_view text);

    bool operator==(const TrialPolicy&) const = default;
};

}  // namespace sub0squad
