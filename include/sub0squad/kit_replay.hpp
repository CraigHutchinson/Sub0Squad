#pragma once
/// @file kit_replay.hpp
/// Judge recorded gate attempts again (docs/architecture/kit-core.md section 7.4): how a tester rule, a runner or a helper would have answered runs
/// that already happened. A replay reads the recorded workflow directories and writes nothing in them.
///
/// Recorded mode builds each observation from the test output the run store kept (pure: nothing is started). Observe mode runs today's runner and
/// instruments over a COPY of the kept `attempt-N/ws/`, in a scratch directory of its own, and times it.

#include "sub0squad/verdict.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace sub0squad {

struct ReplayOptions
{
    std::vector<std::filesystem::path> dirs;  ///< workflow directories, or directories that hold them
    std::vector<std::string> rules;           ///< tester rules to judge under; empty: every one of kTesterRules
    bool observe = false;
};

/// One recorded attempt, judged again.
struct ReplayRow
{
    std::string run;                  ///< the workflow directory, as found under the directory given
    std::string item;
    int attempt = 1;
    Role role = Role::developer;
    std::string recorded;             ///< the first line of the run's gate.txt
    bool recordedPass = false;
    bool judged = false;              ///< an observation could be built; else `note` says why not
    std::string note;
    std::vector<Verdict> verdicts;    ///< one per rule, in the order of ReplayReport::rules
    bool passesOnStub = false;        ///< a tester's suite in which tests ran and none failed
    bool developerAccepted = false;   ///< tester: a developer was later accepted against exactly this suite
    bool revised = false;             ///< tester: the suite passed its gate and a later attempt replaced it
    std::int64_t ms = 0;              ///< observe mode: what building, checking and running took
};

struct ReplayReport
{
    std::vector<std::string> rules;
    bool observed = false;
    std::vector<ReplayRow> rows;
    int workflows = 0;
    int ungated = 0;    ///< attempt directories without a gate.txt (no verdict to compare with)
    int unplanned = 0;  ///< attempts of an item the workflow's plan no longer holds
};

/// Every attempt under `options.dirs`, judged under every rule. An unreadable directory contributes no rows.
[[nodiscard]] ReplayReport replayRuns(const ReplayOptions& options);

/// The rows as a table, then per rule what it accepted and refused and, in observe mode, the time each role's gates took.
[[nodiscard]] std::string replayText(const ReplayReport& report);
[[nodiscard]] std::string replayJson(const ReplayReport& report);

/// `kit replay <dir>... [--rules R[,R]] [--observe] [--json]` (`args`: what follows `replay`). Exit 1 when nothing was found.
int runKitReplay(const std::vector<std::string>& args);

}  // namespace sub0squad
