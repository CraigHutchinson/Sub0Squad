#pragma once
/// @file finding_reply.hpp
/// How a role answers a finding it was shown, by the finding's id. One reader for every role: who raised it says `PRIOR | <id> | resolved|withdrawn|open | <why>`, who
/// was asked to change the work says `DISPUTE | <id> | <why> [| <whose>]`. A new finding is stated in each role's own line. Pure. What a reply that was cut off may
/// settle is reply.hpp's to say.

#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// What a reviewer says of a finding that was open when it was asked. `resolved`: the work no longer has the defect; `withdrawn`: it was none, or asks for what
/// nobody may change.
struct FindingAnswer
{
    std::string id, state, why;
    [[nodiscard]] bool closes() const { return state != "open"; }
};
/// The answers of a `PRIOR` line, one for each id it names; none when it names no id or no state.
[[nodiscard]] std::vector<FindingAnswer> answersIn(std::string_view line);

/// Why who was asked says that a finding is wrong.
struct FindingDispute
{
    std::string id;      ///< empty when the line names none: it is then about `about`, in words
    std::string about;   ///< the first field as written
    std::string why;
    std::string whose;   ///< the item it says has to change instead (`dev-...`, `test-...`, `brief`); empty when it names none
};
/// The `DISPUTE` lines of a reply, one for each id a line names. One without a reason disputes nothing.
[[nodiscard]] std::vector<FindingDispute> disputesIn(std::string_view reply);

/// Takes the id a finding's text begins with (`F3: `, bold or quoted) out of it; empty when it begins with none: an earlier finding, said again.
[[nodiscard]] std::string takeFindingId(std::string& text);

/// Whether `line` is a standalone section header (`PRIOR`, `FINDINGS`, `FINDING`) or an explicit empty placeholder (`PRIOR | (none shown)`, `PRIOR | none`)
/// that should be ignored rather than recorded as a dropped finding line.
[[nodiscard]] bool isEmptyFindingHeader(std::string_view line);

}  // namespace sub0squad
