#pragma once
/// @file cmd_part.hpp
/// Operator-only local parts catalogue.
#include <string>
#include <vector>

namespace sub0squad {
/// The words after `sub0squad part`. Only explicit plan submission needs a daemon.
[[nodiscard]] int runPartCommand(const std::vector<std::string>& args);
} // namespace sub0squad
