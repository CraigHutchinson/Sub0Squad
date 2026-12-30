#pragma once
/// @file machine_paths.hpp
/// What may be said of where this machine keeps things. A path under the run's own directory is told relative to it, one under the user's home from `~`:
/// the reader still knows which file is meant, and learns neither the user's name nor how the disk is laid out.

#include <filesystem>
#include <string>

namespace sub0squad {

/// `text` as it may leave the machine: paths inside `workflowDir` relative to it, the user's home as `~`. Only whole directory names are replaced.
[[nodiscard]] std::string withoutMachinePaths(std::string text, const std::filesystem::path& workflowDir);

/// `withoutMachinePaths` for a job, which always runs in its workflow's directory: what every prompt passes on its way to an engine that leaves the machine
/// (`chatCompleteMessages`, `countTokens`, `runCliAgent`). The run's own roles read a gate's text as it was written, so it is only here that a compiler's
/// absolute paths are taken out (calc-haiku-qt-2: eight hosted requests told where the run was kept).
[[nodiscard]] std::string promptLeavingMachine(std::string text);

}  // namespace sub0squad
