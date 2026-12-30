#pragma once
/// @file context_policy.hpp
/// Who may ask for more of the run than it was given: the `context` block of a process (docs/architecture/context-access.md). Read as `FindingPolicy` is
/// (policy_words.hpp); the first word of each setting is its default.

#include <expected>
#include <string>
#include <string_view>

namespace sub0squad {

struct ContextPolicy
{
    /// `current`: the workers, the reviewer of a node, the planner of a document and the validator. `all`: also the plan's reviewer and the authors of its cards,
    /// the architect, the referee, the arbitrator and the workers of forked sections; and a command-line worker finds all it may see laid in its workspace.
    std::string ask = "current";

    [[nodiscard]] bool everyRoleAsks() const { return ask == "all"; }

    /// Sets one setting by its name (`ask`); the error names the words it takes, or the settings there are.
    [[nodiscard]] std::expected<void, std::string> set(std::string_view name, std::string_view word);
    /// "" or the first setting whose word is none of its own.
    [[nodiscard]] std::string problem() const;
    /// The settings that are not at their default, as a job is passed them: `ask=all`; "" when all are.
    [[nodiscard]] std::string toArg() const;
    [[nodiscard]] static std::expected<ContextPolicy, std::string> fromArg(std::string_view text);

    bool operator==(const ContextPolicy&) const = default;
};

}  // namespace sub0squad
