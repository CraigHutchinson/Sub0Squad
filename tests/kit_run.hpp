#pragma once
// What a test that drives a workflow directory itself needs: the kit snapshot the gate reads, and the gate's answer as one number.
#include "check.hpp"

#include "sub0platform/file.hpp"
#include "sub0squad/kit.hpp"
#include "sub0squad/kit_gate.hpp"
#include "sub0squad/verdict.hpp"

#include <filesystem>
#include <string>
#include <vector>

/// Make `dir` a workflow directory: it holds the snapshot of the built-in kits.
inline void adoptKits(const std::filesystem::path& dir) { CHECK(sub0squad::snapshotKits(sub0squad::builtinKits(), dir).has_value()); }

/// `kit-gate` over `args`, answered as a number: 0 pass, 3 near pass, 5 same failures, 6 interface gap, 7 stuck near pass, 8 unaccepted section, 1
/// anything else.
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
