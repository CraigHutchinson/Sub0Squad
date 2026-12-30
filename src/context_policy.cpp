#include "sub0squad/context_policy.hpp"

#include "sub0squad/policy_words.hpp"

namespace sub0squad {

namespace {

constexpr policy::PolicySetting<ContextPolicy> kSettings[] = {
    {"ask", &ContextPolicy::ask, {"current", "all"}},
};

}  // namespace

std::expected<void, std::string> ContextPolicy::set(std::string_view name, std::string_view word) { return policy::set("context", kSettings, *this, name, word); }
std::string ContextPolicy::problem() const { return policy::problem("context", kSettings, *this); }
std::string ContextPolicy::toArg() const { return policy::toArg(kSettings, *this); }
std::expected<ContextPolicy, std::string> ContextPolicy::fromArg(std::string_view text) { return policy::fromArg<ContextPolicy>(text); }

}  // namespace sub0squad
