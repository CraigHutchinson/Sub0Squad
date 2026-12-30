#include "sub0squad/plan_scaffold.hpp"

#include "sub0squad/kit_gate.hpp"
#include "sub0squad/plan_checks.hpp"
#include "sub0squad/runner.hpp"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <vector>

namespace sub0squad {

namespace {

namespace fs = std::filesystem;

/// A workspace as an item would start from it, under `dir`, and the request a check of it takes.
[[nodiscard]] RunRequest scaffoldWorkspace(const KitManifest& kit, const Plan& plan, const fs::path& dir)
{
    for (const auto& [path, content] : startingFiles(kit, plan)) {
        std::error_code ec;
        fs::create_directories((dir / "ws" / path).parent_path(), ec);
        std::ofstream(dir / "ws" / path, std::ios::binary | std::ios::trunc) << content;
    }
    RunRequest req;
    req.kit = &kit;
    req.ws = {dir / "ws", dir / "tmp"};
    return req;
}

/// `text` with the files under `workspace` named from it: the scratch path is this machine's and new for each check, so a request that held it was never the
/// same twice, and told its reader nothing.
[[nodiscard]] std::string namedFrom(const fs::path& workspace, std::string text)
{
    const std::string root = workspace.string() + "/";
    for (std::size_t at = text.find(root); at != std::string::npos; at = text.find(root, at)) text.erase(at, root.size());
    return text;
}

/// The stubs of `plan` that `fault` names: whoever writes one of them puts it right.
[[nodiscard]] std::vector<std::string> filesIn(const Plan& plan, std::string_view fault)
{
    std::vector<std::string> out;
    for (const PlanFile& f : plan.scaffold)
        if (fault.contains(f.path) || fault.contains(fs::path{f.path}.filename().string())) out.push_back(f.path);
    return out;
}

[[nodiscard]] PlanProblems checkCppInterface(const KitManifest& kit, const Plan& plan, const IRunner& runner)
{
    const CheckDirectory scratch;
    RunRequest req = scaffoldWorkspace(kit, plan, scratch.path());
    req.perCheck = std::chrono::seconds(60);
    const ScratchDir temporary{req.ws};
    std::vector<std::string> units;
    for (const auto& f : plan.scaffold)
        if (fs::path(f.path).extension() == ".cpp") units.push_back(f.path);
    PlanProblems bad;
    for (const CheckFault& f : runner.check(req, units, false))
        bad.push_back({"stub-compile", {}, {f.file}, "the scaffold file '" + f.file + "' does not compile (a stub ignores its parameters: leave them unnamed, for example `double evaluate(const std::string&)`, and never use a name the stub does not read):\n" +
                                                         namedFrom(req.ws.root, f.excerpt)});
    // The stubs must LINK as the build links them (every src/*.cpp with src/main.cpp): a function the headers declare that no stub defines would fail every
    // tester's build with an undefined reference, and nobody could pass (the first supplied-plan run: `calc::run` was declared and called, never defined).
    const bool hasMain = std::any_of(plan.scaffold.begin(), plan.scaffold.end(), [](const PlanFile& f) { return f.path == "src/main.cpp"; });
    if (bad.empty() && hasMain)
        if (const std::string fault = namedFrom(req.ws.root, runner.linkFault(req, units)); !fault.empty()) {
            std::vector<std::string> named = filesIn(plan, fault);
            if (named.empty()) named.emplace_back("src/main.cpp");
            bad.push_back({"stubs-link", {}, std::move(named), "the scaffold stubs do not link together (as src/main.cpp with the other src files): every function a header declares and a stub or main calls needs a stub body in some src file (main.cpp itself defines only main):\n" + fault});
        }
    return bad;
}

[[nodiscard]] PlanProblems checkWebScaffold(const KitManifest& kit, const Plan& plan, const IRunner& runner)
{
    if (PlanProblems missing = checkWebModules(plan); !missing.empty() || plan.scaffold.empty()) return missing;
    const CheckDirectory scratch;
    RunRequest req = scaffoldWorkspace(kit, plan, scratch.path());
    req.ws.scratch.clear();
    req.perCheck = std::chrono::seconds(15);
    std::vector<std::string> stubs;
    for (const auto& f : plan.scaffold)
        if (f.path.ends_with(".js") || f.path.ends_with(".mjs")) stubs.push_back(f.path);
    PlanProblems broken;
    for (const CheckFault& f : runner.check(req, stubs, false))
        broken.push_back({"stub-parse", {}, {f.file}, "the stub '" + f.file + "' does not parse:\n" + namedFrom(req.ws.root, f.output).substr(0, 400)});
    return broken;
}

}  // namespace

PlanProblems checkPlanScaffold(const KitManifest& kit, const Plan& plan)
{
    if (kit.planRules.empty()) return {};
    registerBuiltinRunners();
    const IRunner* runner = findRunner(kit.runner);
    if (!runner) return {{"kit-missing", {}, {kit.runner}, "no runner is called '" + kit.runner + "': the plan's scaffold cannot be checked"}};
    if (!runner->probe(kit).empty()) return {};   // a tool this host lacks is no fault of the plan's: `doctor` names it, and so does the first gate
    return kit.planRules == "cpp-interface" ? checkCppInterface(kit, plan, *runner) : checkWebScaffold(kit, plan, *runner);
}

std::expected<void, PlanProblems> canRun(const Plan& plan, const KitCatalogue& kits)
{
    if (auto ok = plan.validate(); !ok) return std::unexpected(PlanProblems{std::move(ok.error())});
    if (auto ok = plan.validateKits(kits); !ok) return std::unexpected(PlanProblems{std::move(ok.error())});
    const KitManifest* kit = kits.find(plan.kit);
    if (PlanProblems bad = kit ? checkPlanScaffold(*kit, plan) : PlanProblems{}; !bad.empty()) return std::unexpected(std::move(bad));
    return {};
}

}  // namespace sub0squad
