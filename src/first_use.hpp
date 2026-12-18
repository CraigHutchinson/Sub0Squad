#pragma once
/// @file first_use.hpp
/// The first-use path (README "First use"): `up` starts the daemon and the portal in the background, `down` stops them, `doctor` checks what a first
/// run needs and says what to fix. Presentation layer. `up` starts other processes of this binary, so the
/// binary's path is passed in by main and verified, and a nested `up` is refused (docs/proving/interventions.md row 32).

#include <string>
#include <utility>
#include <vector>

namespace sub0squad {

/// The path of this program from `argv[0]` (made absolute, or found on PATH); empty when it cannot be found. Never /proc/self/exe.
[[nodiscard]] std::string resolveProgram(const char* argv0);
/// `up [--max-jobs N] [--frontier off|stub] [--portal-port N] [--portal-host ADDR | --portal-lan] [--no-portal]`: start the daemon and the portal if they are not running; print what to do next.
[[nodiscard]] int runUp(const std::vector<std::string>& args, const std::string& exe);
/// `down`: stop the daemon and the portal that `up` started.
[[nodiscard]] int runDown(const std::vector<std::string>& args);
/// One check of a first run. `id` says what it is about (binary, state, daemon, memory, disk, harness, ports, engine); `level` is ok | note | fix.
struct DoctorCheck { std::string id, level, text; };
/// The checks `doctor` prints, as data: the wizard's checklist is made from the same list (wizard.hpp). Arguments as for `doctor`.
[[nodiscard]] std::vector<DoctorCheck> doctorChecks(const std::vector<std::string>& args, const std::string& exe, const std::string& version);
/// `doctor [--engine URL]`: the checks of a first run, one line each (`ok`, `note` or `FIX`); exit 1 when something must be fixed.
[[nodiscard]] int runDoctor(const std::vector<std::string>& args, const std::string& exe, const std::string& version);

/// The (id, state) of every object in a top-level array of a status reply (`status` lists jobs, `workflowStatus` workflows), read as JSON in order of appearance;
/// empty when the text is not JSON. (Decision D5 of the backbone review: this replaced text searches over the reply.)
[[nodiscard]] std::vector<std::pair<std::string, std::string>> statusEntries(const std::string& statusReply);

/// `preflight [--engine NAME=URL] [--wait SEC]`: `doctor`, then whether the machine is free for a run (this build's daemon, nothing running, an idle engine slot); exit 1 when something holds it.
[[nodiscard]] int runPreflight(const std::vector<std::string>& args, const std::string& exe, const std::string& version);

}  // namespace sub0squad
