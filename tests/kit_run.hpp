#pragma once
// Which gate a test that drives a workflow directory itself runs: the project harness's, or in a kit core run (check.hpp) `kit-gate` over a snapshot of the
// built-in kits. The assertions are the same on both paths.
#include "check.hpp"

#include "sub0platform/file.hpp"
#include "sub0squad/kit.hpp"
#include "sub0squad/kit_gate.hpp"
#include "sub0squad/verdict.hpp"

#include <filesystem>
#include <string>
#include <vector>

/// Make `dir` a workflow of the path under test (a kit core one holds the kit snapshot; nothing else differs).
inline void adoptPath(const std::filesystem::path& dir)
{
    if (kitCoreRun()) CHECK(sub0squad::snapshotKits(sub0squad::builtinKits(), dir).has_value());
}

/// `kit-gate` over `args`, answered as the project harnesses answer: 0 pass, 3 near pass, 5 same failures, 6 interface gap, 7 stuck near pass, 8
/// unaccepted section, 1 anything else.
inline int kitGateCode(const std::vector<std::string>& args)
{
    if (sub0squad::runKitGate(args) == 0) return 0;
    const auto value = [&](const std::string& key) {
        for (std::size_t i = 0; i + 1 < args.size(); ++i)
            if (args[i] == key) return args[i + 1];
        return std::string{};
    };
    const auto file = std::filesystem::path{value("--workflow-dir")} / "items" / value("--item") / ("attempt-" + value("--attempt")) / "verdict.json";
    const auto verdict = sub0squad::verdictFromJson(sub0platform::readFileText(file));
    CHECK(verdict.has_value());
    if (!verdict) return 1;
    using sub0squad::FailureClass;
    switch (verdict->cls) {
    case FailureClass::nearPass: return 3;
    case FailureClass::sameFailures: return 5;
    case FailureClass::interfaceGap: return 6;
    case FailureClass::stuckNearPass: return 7;
    case FailureClass::unacceptedSection: return 8;
    default: return 1;
    }
}

/// The gate of the path under test over `args` (kitGateCode's answers on both).
inline int pathGate(int (*harness)(const std::vector<std::string>&), const std::vector<std::string>& args)
{
    return kitCoreRun() ? kitGateCode(args) : harness(args);
}
