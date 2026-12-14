#include "sub0squad/harness_registry.hpp"

#include "sub0squad/harness.hpp"
#include "sub0squad/harness_cpp.hpp"
#include "sub0squad/harness_py.hpp"
#include "sub0squad/harness_web.hpp"
#include "sub0squad/kit.hpp"
#include "sub0squad/runner.hpp"

namespace sub0squad {

namespace {

template <const std::vector<HarnessFile>& (*Scaffold)()>
std::string fileOf(const std::string& path) { for (const auto& f : Scaffold()) if (f.path == path) return f.content; return {}; }
template <const std::vector<HarnessFile>& (*Scaffold)()>
std::vector<std::string> pathsOf() { std::vector<std::string> v; for (const auto& f : Scaffold()) v.push_back(f.path); return v; }

/// The kit a harness runs: what the registry says of its tests and code is read from it, not repeated here.
const KitManifest& webKit() { return builtinKit("web/app@1"); }
const KitManifest& cppKit() { return builtinKit("cpp/app@1"); }
const KitManifest& pyKit() { return builtinKit("py/app@1"); }

}  // namespace

void registerBuiltinHarnesses()
{
    registerBuiltinRunners();
    static const Harness web = {
        "web-static", "harness-gate", "harness-integrate",
        &webHarnessBrief, &webHarnessFacts, &webScaffoldBytes, &runHarnessGate, &webMockFile, &webMockBugTarget,
        webKit().runner.c_str(), webKit().testSuffix.c_str(), webKit().deliverableStyle.c_str(), &blueprintJson, nullptr, &runWebPrecheck, webKit().divideBySections,
        &fileOf<&webScaffold>, &pathsOf<&webScaffold>, &checkWebPlanScaffold,
    };
    static const Harness cpp = {
        "cpp-cmake", "cpp-gate", "cpp-integrate",
        &cppHarnessBrief, &cppHarnessFacts, &cppScaffoldBytes, &runCppGate, &cppMockFile, &cppMockBugTarget,
        cppKit().runner.c_str(), cppKit().testSuffix.c_str(), cppKit().deliverableStyle.c_str(), &cppBlueprintJson, &cppClaimsTask, &runCppPrecheck, cppKit().divideBySections,
        &fileOf<&cppScaffold>, &pathsOf<&cppScaffold>, &cppCheckPlanScaffold, &cppOwnScaffoldBrief,
    };
    static const Harness py = {
        "py-unittest", "py-gate", "py-integrate",
        &pyHarnessBrief, &pyHarnessFacts, &pyScaffoldBytes, &runPyGate, &pyMockFile, &pyMockBugTarget,
        pyKit().runner.c_str(), pyKit().testSuffix.c_str(), pyKit().deliverableStyle.c_str(), &pyBlueprintJson, &pyClaimsTask, &runPyPrecheck, pyKit().divideBySections,
        &fileOf<&pyScaffold>, &pathsOf<&pyScaffold>,
    };
    registerHarness(web);
    registerHarness(cpp);
    registerHarness(py);
}

}  // namespace sub0squad
