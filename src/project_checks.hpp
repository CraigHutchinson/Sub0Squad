#pragma once
/// @file project_checks.hpp
/// The project checks a drive runs (`project-checks.json`, `project-checks-1`: the validator writes them), as a runner reads them; private to the runners.

#include <filesystem>
#include <string>
#include <vector>

namespace sub0squad {

/// One journey of them: what the harness itself reads of it, and all of it for the drive.
struct ProjectJourney
{
    std::string id;       ///< as the report and its picture name it: letters, digits, `_` and `-`
    std::string covers;   ///< the observables it names, `o1,o2`; empty when none
    bool fresh = true;    ///< it starts from the product as it opens; false: from where the journey before left it
    std::string text;     ///< its JSON
};

struct ProjectChecks
{
    std::string fault;    ///< why they cannot be read; empty when they can, and when there are none
    std::vector<ProjectJourney> journeys;
};

/// The checks in the workspace `root`, else beside it.
[[nodiscard]] ProjectChecks readProjectChecks(const std::filesystem::path& root);

}  // namespace sub0squad
