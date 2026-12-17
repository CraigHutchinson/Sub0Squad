#include "sub0squad/runner.hpp"

#include "file_util.hpp"
#include "json_util.hpp"

#include <array>
#include <format>
#include <sstream>

namespace sub0squad {

namespace {

namespace fs = std::filesystem;

constexpr auto kDriver = "tests/helpers/mesh/run.py";
constexpr auto kRecipe = "src/asset.mesh.json";
constexpr auto kManifest = "artefacts.json";

/// Only the owner-installed kit can supply executable code. Every worker-editable input is a recipe or contract.
[[nodiscard]] bool hasInstruments(const KitManifest& kit, const fs::path& root)
{
    for (const auto* name : {kDriver, "tests/helpers/mesh/author.py", "tests/helpers/mesh/consumer.py", "tests/helpers/mesh/preview.html"}) {
        const KitFile* file = kit.file(name);
        if (!file || file->role != KitFile::Role::instrument || files::slurp(root / name) != file->content) return false;
    }
    return true;
}

[[nodiscard]] Diagnostic meshProblem(FailureClass cls, std::string message, std::string_view file)
{
    Diagnostic problem;
    problem.cls = cls;
    problem.file = file;
    problem.message = std::move(message);
    return problem;
}

[[nodiscard]] std::optional<Diagnostic> checkHost(const RunRequest& req)
{
    if (!req.kit || !hasInstruments(*req.kit, req.ws.root))
        return meshProblem(FailureClass::harnessDefect, "The mesh kit is missing a protected driver instrument or its contents changed.", kDriver);
    for (const auto* tool : {"blender", "chrome", "python3"})
        if (const auto path = hostTool(tool); !path) return path.error();
    const std::vector<std::string> probe{programFor("python3", "python3"), "-B", "-c", "import numpy, PIL"};
    if (runTree(probe, req.ws.root, within(req, req.perCheck)).exitCode != 0)
        return meshProblem(FailureClass::toolMissing, "The selected Python could not import NumPy and Pillow.", kDriver);
    return std::nullopt;
}

[[nodiscard]] Program testMesh(const RunRequest& req, const std::string& contract, const fs::path& output)
{
    Program test;
    test.name = contract;
    test.file = contract;
    const std::vector<std::string> argv{
        programFor("python3", "python3"), "-B", kDriver,
        "--blender", programFor("blender", "blender"), "--chrome", programFor("chrome", "chrome"),
        "--recipe", kRecipe, "--contract", contract, "--output", fs::absolute(output).string()};
    test.proc = runTree(argv, req.ws.root, within(req, req.perStep));
    if (!test.proc.timedOut) {
        // Preserve child output as TAP diagnostics so an application line cannot be misread as a harness result.
        std::istringstream log{std::move(test.proc.output)};
        const bool passed = test.proc.exitCode == 0 && fs::is_regular_file(output / kManifest);
        test.proc.output = passed ? "ok 1 - mesh import and placement\n" : "not ok 1 - mesh import and placement\n";
        if (!passed) {
            std::string detail = "The mesh proof did not produce an acceptance manifest.";
            for (std::string line; std::getline(log, line);)
                if (!line.empty()) detail = line.substr(0, 400);
            json::Writer message;
            message.str(detail);
            test.proc.output += "  ---\n  message: " + message.take() + "\n  ...\n";
        }
        test.proc.output += "1..1\n";
    }
    return test;
}

class MeshRunner final : public IRunner
{
public:
    [[nodiscard]] std::string_view id() const override { return "blender-mesh"; }
    [[nodiscard]] bool reusesObservations() const override { return false; }
    [[nodiscard]] std::span<const std::string_view> tools() const override
    {
        static constexpr std::array<std::string_view, 3> needed{"blender", "python3", "chrome"};
        return needed;
    }

    [[nodiscard]] std::vector<CheckFault> check(const RunRequest&, std::span<const std::string>, bool) const override { return {}; }
    [[nodiscard]] std::string faultText(std::span<const CheckFault>) const override { return {}; }
    [[nodiscard]] std::string_view faultSummary() const override { return {}; }

    [[nodiscard]] Execution execute(const RunRequest& req) const override
    {
        Execution done;
        done.infra = checkHost(req);
        if (done.infra) return done;
        const ScratchDir scratch{req.ws};
        for (const std::string& file : req.tests) {
            done.programs.push_back(testMesh(req, file, scratch.path() / std::format("mesh-{}", done.programs.size())));
        }
        return done;
    }

    [[nodiscard]] Delivery deliver(const RunRequest& req) const override
    {
        Delivery done;
        if (auto problem = checkHost(req)) {
            done.failed = "probe";
            done.problems.push_back(std::move(*problem));
            return done;
        }
        if (req.tests.empty()) {
            done.failed = "test";
            done.problems.push_back(meshProblem(FailureClass::formatError, "No mesh contract was supplied.", {}));
            return done;
        }
        if (req.onPhase) req.onPhase("test");
        const ScratchDir scratch{req.ws};
        for (const auto& file : req.tests) {
            const fs::path output = done.programs.empty() ? req.ws.root / "mesh"
                : scratch.path() / std::format("mesh-{}", done.programs.size());
            done.programs.push_back(testMesh(req, file, output));
            const RunReport report = parseTap(done.programs.back().proc.output);
            if (done.programs.back().proc.exitCode != 0 || report.leafCount() != 1 || report.leafFailed() != 0) {
                done.failed = file;
                done.problems.push_back(meshProblem(FailureClass::testFailure,
                    "The Blender export or one of its consumers rejected the delivered mesh.", file));
                return done;
            }
            ++done.passed;
        }
        done.ok = true;
        done.evidencePath = "mesh/artefacts.json";
        done.verification = "Blender reopened its editable source. The independent consumer and Chrome accepted the same GLB.";
        done.runIt = "Open the editable source in Blender or import the GLB in a compatible consumer.";
        done.items = {
            {"mesh-source", "blender", "Editable Blender source", "product/mesh/revised.blend", "file", {}},
            {"mesh-glb", "glb", "Accepted GLB", "product/mesh/revised.glb", "file", {}},
            {"mesh-preview", "screen-capture", "Chrome WebGL2 preview", "product/mesh/browser-preview.png", "file", {}},
            {"mesh-report", "report", "Interchange evidence", "product/mesh/artefacts.json", "file", {}},
        };
        return done;
    }
};

} // namespace

std::unique_ptr<IRunner> makeMeshRunner() { return std::make_unique<MeshRunner>(); }

} // namespace sub0squad
