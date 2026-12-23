#pragma once
/// @file referee.hpp
/// The blind check of a disputed test value. A tester's arithmetic slip holds back correct code for good: the tester, asked again, reads its own value and
/// keeps it. So a fresh architect job is asked what the value must be from the contract and the inputs alone, seeing neither the test's answer nor the code's.
/// When it says what the code says, the test is set aside.

#include "sub0squad/kit.hpp"
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace sub0squad {

/// One failed assertion the gate reported with both its values.
struct DisputedValue
{
    std::string name, file;   ///< the test's name, and its file in the project
    int line = 0;
    std::string expected, actual, message;
};

/// The two values are the same number to one part in a thousand million and written differently, and the assertion compared numbers (its message quotes no
/// text): a test that asks for more digits than arithmetic gives is wrong whatever the code, and needs nobody to say so.
[[nodiscard]] bool onlyRounding(const DisputedValue& value);

/// The failures of a gate's `verdict.json` that a blind check can settle: those with both values and in one of `testFiles`, of a run of five tests or more
/// with at most two failing. Empty otherwise: a part that is mostly wrong is not a disputed value.
[[nodiscard]] std::vector<DisputedValue> disputedValues(std::string_view verdictJson, const std::vector<std::string>& testFiles);

/// Every failing test a gate's `verdict.json` names, as (file, name).
[[nodiscard]] std::vector<std::pair<std::string, std::string>> failingTestsIn(std::string_view verdictJson);

/// Whether a gate's `verdict.json` is a near pass under `rules` (`JudgeRules::nearPass`): code that is repaired, not divided.
[[nodiscard]] bool mostlyPassing(std::string_view verdictJson, const JudgeRules& rules = {});

/// The test of `value` as a reader who must not see its answer gets it: the file's setup and that one test, its title and comments gone and the expected
/// value replaced by `__VALUE__`. Empty when the value cannot be hidden.
[[nodiscard]] std::string blindCase(std::string_view source, const DisputedValue& value);

/// The same value, as a number or as text, quotes apart.
[[nodiscard]] bool sameValue(std::string_view a, std::string_view b);

/// `source` with the test called `name` marked `.skip`; unchanged when there is none.
[[nodiscard]] std::string skipTest(std::string source, std::string_view name);

/// `referee.json`: the tests to set aside, as (file, name).
[[nodiscard]] std::string setAsideJson(const std::vector<std::pair<std::string, std::string>>& tests);
[[nodiscard]] std::vector<std::pair<std::string, std::string>> setAsideIn(std::string_view json);

}  // namespace sub0squad
