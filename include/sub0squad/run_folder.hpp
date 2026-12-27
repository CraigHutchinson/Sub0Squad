#pragma once
/// @file run_folder.hpp
/// Which directory a run is in: the one answer for every command that is given a run by name.

#include "sub0squad/paths.hpp"

#include <expected>
#include <filesystem>
#include <string>

namespace sub0squad {

/// The directory of the run `target` names: a directory as it is given (a recorded run), else the sandbox `home`'s journal recorded for the workflow of that
/// id, wherever `--sandbox` put it. Never another home's run of the same id.
/// A run this build cannot read (another layout, or from before the record) is refused by name. The error says where it looked. Reads only; no daemon is asked.
[[nodiscard]] std::expected<std::filesystem::path, std::string> runFolder(const RuntimePaths& home, const std::string& target);

}  // namespace sub0squad
