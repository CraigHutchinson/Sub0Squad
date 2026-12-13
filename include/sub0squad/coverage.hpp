#pragma once
/// @file coverage.hpp
/// `sub0squad run coverage DIR` (GW16, docs/sessions/unified-workflow.md 12.3): counts the model calls a saved run made and says how many a canvas
/// node reaches (`<wf>/store/` `control` layer items matching each recorded call or `calls.ndjson`). Returns 0 while none are unaccounted.

#include <filesystem>
#include <string>
#include <vector>

namespace sub0squad {

struct CoverageReport
{
    int calls = 0, reached = 0;
    int journalRecords = 0;           ///< lines in any `journal` file or directory under DIR: counted, not yet matched to a node
    int jobs = 0;                     ///< job records under DIR/jobs (or any `jobs` directory)
    std::vector<std::string> unaccounted;   ///< the calls no node reaches, as paths relative to DIR
};

[[nodiscard]] CoverageReport coverageOf(const std::filesystem::path& dir);
[[nodiscard]] std::string coverageText(const CoverageReport& r);
/// `run coverage DIR`: prints the report; returns 0 when every call is reached, 1 when any is not, 2 on a usage error.
[[nodiscard]] int runCoverageCommand(const std::vector<std::string>& args);

}  // namespace sub0squad
