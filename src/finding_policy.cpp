#include "sub0squad/finding_policy.hpp"

#include <algorithm>
#include <format>
#include <iterator>

namespace sub0squad {

namespace {

struct Setting
{
    std::string_view name;
    std::string FindingPolicy::*value;
    std::string_view words[2];   ///< the default first
};
constexpr Setting kSettings[] = {
    {"revise", &FindingPolicy::revise, {"cards", "edits"}},
    {"carry", &FindingPolicy::carry, {"none", "localised"}},
    {"review", &FindingPolicy::review, {"whole", "changed"}},
    {"parts", &FindingPolicy::parts, {"full", "small"}},
};

std::string wrongWord(const Setting& setting, std::string_view word)
{
    if (std::ranges::contains(setting.words, word)) return {};
    return std::format("findings.{} '{}' must be one of {}, {}", setting.name, word, setting.words[0], setting.words[1]);
}

}  // namespace

std::expected<void, std::string> FindingPolicy::set(std::string_view name, std::string_view word)
{
    const auto setting = std::ranges::find(kSettings, name, &Setting::name);
    if (setting == std::end(kSettings)) {
        std::string known;
        for (const Setting& one : kSettings) known += (known.empty() ? "findings." : ", findings.") + std::string{one.name};
        return std::unexpected(std::format("there is no setting 'findings.{}' (there are: {})", name, known));
    }
    if (std::string wrong = wrongWord(*setting, word); !wrong.empty()) return std::unexpected(std::move(wrong));
    this->*setting->value = word;
    return {};
}

std::string FindingPolicy::problem() const
{
    for (const Setting& setting : kSettings)
        if (std::string wrong = wrongWord(setting, this->*setting.value); !wrong.empty()) return wrong;
    return {};
}

std::string FindingPolicy::toArg() const
{
    std::string out;
    for (const Setting& setting : kSettings)
        if (const std::string& word = this->*setting.value; word != setting.words[0]) out += (out.empty() ? "" : ",") + std::string{setting.name} + "=" + word;
    return out;
}

std::expected<FindingPolicy, std::string> FindingPolicy::fromArg(std::string_view text)
{
    FindingPolicy out;
    while (!text.empty()) {
        const std::string_view one = text.substr(0, text.find(','));
        text.remove_prefix(std::min(one.size() + 1, text.size()));
        const auto equals = one.find('=');
        if (equals == std::string_view::npos) return std::unexpected(std::format("'{}' is not NAME=WORD", one));
        if (auto set = out.set(one.substr(0, equals), one.substr(equals + 1)); !set) return std::unexpected(std::move(set.error()));
    }
    return out;
}

}  // namespace sub0squad
