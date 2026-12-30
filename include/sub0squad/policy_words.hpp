#pragma once
/// @file policy_words.hpp
/// The one reading of a process block whose settings each take a word of a few (`findings`, `context`): set by name, checked, and handed to a job as one argument.
/// A policy is a struct of words and a table of `PolicySetting`; the first word of each setting is its default.

#include <algorithm>
#include <expected>
#include <format>
#include <iterator>
#include <string>
#include <string_view>

namespace sub0squad::policy {

template <class Policy>
struct PolicySetting
{
    std::string_view name;
    std::string Policy::*value;
    std::string_view words[2];   ///< the default first
};

/// "" or why `word` is none of the setting's; `block` is the process block it stands in.
template <class Policy>
[[nodiscard]] std::string wrongWord(std::string_view block, const PolicySetting<Policy>& setting, std::string_view word)
{
    if (std::ranges::contains(setting.words, word)) return {};
    return std::format("{}.{} '{}' must be one of {}, {}", block, setting.name, word, setting.words[0], setting.words[1]);
}

template <class Policy, std::size_t N>
[[nodiscard]] std::expected<void, std::string> set(std::string_view block, const PolicySetting<Policy> (&settings)[N], Policy& policy, std::string_view name, std::string_view word)
{
    const auto setting = std::ranges::find(settings, name, &PolicySetting<Policy>::name);
    if (setting == std::end(settings)) {
        std::string known;
        for (const auto& one : settings) known += std::format("{}{}.{}", known.empty() ? "" : ", ", block, one.name);
        return std::unexpected(std::format("there is no setting '{}.{}' (there are: {})", block, name, known));
    }
    if (std::string wrong = wrongWord(block, *setting, word); !wrong.empty()) return std::unexpected(std::move(wrong));
    policy.*setting->value = word;
    return {};
}

template <class Policy, std::size_t N>
[[nodiscard]] std::string problem(std::string_view block, const PolicySetting<Policy> (&settings)[N], const Policy& policy)
{
    for (const auto& setting : settings)
        if (std::string wrong = wrongWord(block, setting, policy.*setting.value); !wrong.empty()) return wrong;
    return {};
}

template <class Policy, std::size_t N>
[[nodiscard]] std::string toArg(const PolicySetting<Policy> (&settings)[N], const Policy& policy)
{
    std::string out;
    for (const auto& setting : settings)
        if (const std::string& word = policy.*setting.value; word != setting.words[0]) out += (out.empty() ? "" : ",") + std::string{setting.name} + "=" + word;
    return out;
}

template <class Policy>
[[nodiscard]] std::expected<Policy, std::string> fromArg(std::string_view text)
{
    Policy out;
    while (!text.empty()) {
        const std::string_view one = text.substr(0, text.find(','));
        text.remove_prefix(std::min(one.size() + 1, text.size()));
        const auto equals = one.find('=');
        if (equals == std::string_view::npos) return std::unexpected(std::format("'{}' is not NAME=WORD", one));
        if (auto done = out.set(one.substr(0, equals), one.substr(equals + 1)); !done) return std::unexpected(std::move(done.error()));
    }
    return out;
}

}  // namespace sub0squad::policy
