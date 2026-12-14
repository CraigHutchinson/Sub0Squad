#pragma once
/// @file runner_check.hpp
/// How a runner turns the end of a checking program into findings; private to the runner sources.

#include "sub0squad/runner.hpp"

#include <string>
#include <utility>

namespace sub0squad {

/// The finding for a check that could not say what is wrong in the code: the tool is missing (`toolMissing`), there was no time left to start it
/// (`harnessDefect`), or it did not finish. `tool` is a hostTool name.
[[nodiscard]] inline std::optional<Diagnostic> unsaidFinding(const ProcResult& proc, std::string_view tool, const std::string& file)
{
    if (proc.exitCode == 127)
        if (const auto found = hostTool(tool); !found) return found.error();
    if (!proc.timedOut) return std::nullopt;
    Diagnostic d;
    d.file = file;
    d.cls = proc.took.count() == 0 ? FailureClass::harnessDefect : FailureClass::compileError;
    d.message = proc.took.count() == 0 ? "no time was left to check the file" : "the check did not finish in time";
    return d;
}

}  // namespace sub0squad
