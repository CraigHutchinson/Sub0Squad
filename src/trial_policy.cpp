#include "sub0squad/trial_policy.hpp"

#include "sub0squad/policy_words.hpp"

namespace sub0squad {

namespace {

constexpr policy::PolicySetting<TrialPolicy> kSettings[] = {
    {"setup", &TrialPolicy::setup, {"own", "shared"}},
};

}  // namespace

std::expected<void, std::string> TrialPolicy::set(std::string_view name, std::string_view word) { return policy::set("trial", kSettings, *this, name, word); }
std::string TrialPolicy::problem() const { return policy::problem("trial", kSettings, *this); }
std::string TrialPolicy::toArg() const { return policy::toArg(kSettings, *this); }
std::expected<TrialPolicy, std::string> TrialPolicy::fromArg(std::string_view text) { return policy::fromArg<TrialPolicy>(text); }

}  // namespace sub0squad
