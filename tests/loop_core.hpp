#pragma once
// The switch of the `<name>_loop` test programs (docs/architecture/loop-core.md 11.1 and 11.3): built with SUB0SQUAD_TEST_LOOP_CORE=1, a program runs every workflow it
// submits under the loop core and must reach the same outcomes with the same assertions. Deleted with the old engine (step 9).
#include <string>
#include <vector>

#ifdef SUB0SQUAD_TEST_LOOP_CORE
inline constexpr bool kLoopCore = true;
#else
inline constexpr bool kLoopCore = false;
#endif

/// The command line of a CLI call as the program means it: under the loop core `do` and `project submit` (the two commands that start a workflow) gain `--loop-core 1`.
/// Anything else, and a call that already says, is returned as it is.
inline std::vector<std::string> withLoopCore(std::vector<std::string> args)
{
    if (!kLoopCore || args.empty()) return args;
    const bool submits = args[0] == "do" || (args[0] == "project" && args.size() > 1 && args[1] == "submit");
    if (!submits) return args;
    for (const auto& a : args) if (a == "--loop-core") return args;
    args.push_back("--loop-core");
    args.push_back("1");
    return args;
}
