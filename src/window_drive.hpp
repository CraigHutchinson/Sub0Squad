#pragma once
/// @file window_drive.hpp
/// The drive of a delivered window program: the page drive's report (drive_report.hpp) for a program with windows. Private to the runners.

#include "sub0squad/runner.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace sub0squad {

/// Run the journeys of the project checks (project_checks.hpp; none: its buttons are clicked and some keys pressed) in `program`, each in a process of its own
/// unless it goes on from the one before, and return the report. Each program started is added to `record`; the pictures
/// (`drive.png`, `drive-<journey>.png`) are left in the workspace. What kept the program from being driven is `drive: not checked: ...`; a program that ends,
/// crashes or stops answering while it is driven fails the journey it was in.
[[nodiscard]] std::string driveWindow(const RunRequest& req, const std::filesystem::path& scratch, const std::filesystem::path& program,
                                      std::vector<Program>& record);

}  // namespace sub0squad
