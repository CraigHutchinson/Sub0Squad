#pragma once
/// @file attempt_failure.hpp
/// The record of why one attempt of a work item failed, kept in the attempt's own directory (catalogue row 72). Plain file helpers with no dependency on
/// harnesses or agents, so the status (domain layer), the gates, the agents and the daemon all use the same record.

#include "sub0squad/failure_class.hpp"

#include <filesystem>
#include <string>

namespace sub0squad {

/// WHY an attempt failed (catalogue row 72: a tester failed five attempts and nothing in its directory said why). `pass-N/failure.json` is written by
/// whoever knows: the agent on a failing exit (`role` "agent") or the gate job (`role` "gate"), each with the failure class that names the cause (`kind` is
/// `toString(FailureClass)`, so the moves ladder and the engine health read it back with `parseFailureClass`), and, when a job ended without either, the
/// daemon (`recordAttemptExit`: `kind` "exit", with the exit record's note). `reason` is the evidence in a few lines. The status shows the latest attempt's
/// record as the item's `lastFailure`.
void recordAttemptFailure(const std::filesystem::path& attemptDir, const std::string& role, FailureClass kind, const std::string& reason);
/// The daemon's record of a job that ended without writing one of its own (killed at its wall, lost, a tool that records nothing): `kind` "exit".
void recordAttemptExit(const std::filesystem::path& attemptDir, const std::string& role, const std::string& reason);
/// Remove the record (the attempt went on to pass).
void clearAttemptFailure(const std::filesystem::path& attemptDir);
/// The record as JSON text, "" when the attempt has none.
[[nodiscard]] std::string attemptFailureJson(const std::filesystem::path& attemptDir);
/// The `reason` of the record, "" when the attempt has none.
[[nodiscard]] std::string attemptFailureReason(const std::filesystem::path& attemptDir);

}  // namespace sub0squad
