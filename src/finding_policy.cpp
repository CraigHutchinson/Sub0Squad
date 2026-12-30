#include "sub0squad/finding_policy.hpp"

#include "sub0squad/policy_words.hpp"

namespace sub0squad {

namespace {

constexpr policy::PolicySetting<FindingPolicy> kSettings[] = {
    {"revise", &FindingPolicy::revise, {"cards", "edits"}},
    {"carry", &FindingPolicy::carry, {"none", "localised"}},
    {"review", &FindingPolicy::review, {"whole", "changed"}},
    {"parts", &FindingPolicy::parts, {"full", "small"}},
    {"showIds", &FindingPolicy::showIds, {"off", "on"}},
};

}  // namespace

std::expected<void, std::string> FindingPolicy::set(std::string_view name, std::string_view word) { return policy::set("findings", kSettings, *this, name, word); }
std::string FindingPolicy::problem() const { return policy::problem("findings", kSettings, *this); }
std::string FindingPolicy::toArg() const { return policy::toArg(kSettings, *this); }
std::expected<FindingPolicy, std::string> FindingPolicy::fromArg(std::string_view text) { return policy::fromArg<FindingPolicy>(text); }

}  // namespace sub0squad
