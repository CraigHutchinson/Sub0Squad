// The safety net of the kit core (docs/architecture/kit-core.md sections 13 step 5 and 14): every scripted scenario that runs a gate (those of
// test_scenarios, test_e2e's and test_readme's, and the planted defects of each platform) is run twice, with the project harnesses and under `kitCore`, and
// each item's gates must end the same way, run by run. A pass, a near pass, the same failures, an interface gap, a stuck near pass and an unaccepted section
// are told apart by both paths and compared as such; the harness gates have one exit code for every other failure, so those compare as "fail".
// argv[1] is the program, argv[2] the README.
#include "e2e.hpp"
#include "ladder_fixture.hpp"
#include "readme_commands.hpp"

#include "sub0squad/harness_registry.hpp"
#include "sub0squad/journal.hpp"
#include "sub0squad/scenario.hpp"
#include "sub0squad/workflow.hpp"

#include <map>

using namespace e2e;
using namespace sub0squad;
namespace fs = std::filesystem;

namespace {

/// How a gate ended, in words both paths share: `said` is a harness gate's exit code, or "pass" or a verdict's class.
std::string bucket(const std::string& said)
{
    if (said == "0" || said == "pass") return "pass";
    if (said == "3" || said == "near_pass") return "near_pass";
    if (said == "5" || said == "same_failures") return "same_failures";
    if (said == "6" || said == "interface_gap") return "interface_gap";
    if (said == "7" || said == "stuck_near_pass") return "stuck_near_pass";
    if (said == "8" || said == "unaccepted_section") return "unaccepted_section";
    if (said == "1" || said == "test_failure" || said == "compile_error" || said == "format_error" || said == "scope_violation") return "fail";
    return "not judged: " + said;
}

/// Per scenario or item, how its gates ended, in order.
using Sequences = std::map<std::string, std::vector<std::string>>;

void compare(const char* what, const Sequences& harness, const Sequences& kit)
{
    const auto joined = [](const std::vector<std::string>& v) {
        std::string s;
        for (const auto& x : v) s += (s.empty() ? "" : ", ") + x;
        return s;
    };
    std::size_t gates = 0;
    std::map<std::string, int> ended;   // how often each way of ending was compared, so the log says what the comparison covered
    for (const auto& [key, run] : harness) {
        gates += run.size();
        for (const auto& said : run) ++ended[said];
        const auto it = kit.find(key);
        if (it != kit.end() && it->second == run) continue;
        std::fprintf(stderr, "%s: %s differs: the harness gates said [%s], the kit core [%s]\n", what, key.c_str(), joined(run).c_str(),
                     it == kit.end() ? "nothing" : joined(it->second).c_str());
        CHECK(false);
    }
    CHECK_EQ(harness.size(), kit.size());
    CHECK(!harness.empty());
    std::string counts;
    for (const auto& [said, n] : ended) counts += " " + said + "=" + std::to_string(n);
    std::fprintf(stderr, "%s: %zu sequence(s), %zu entries compared:%s\n", what, harness.size(), gates, counts.c_str());
}

Sequences scenarios(const std::string& exe, bool kitCore)
{
    std::vector<std::string> record;
    sub0platform::unsetEnvironment("SUB0SQUAD_SCENARIO_ACTIVE");   // this program runs the self-test twice itself: neither is nested in the other
    for (const auto& problem : scenarioSelfTest({}, exe, {kitCore, &record})) {
        std::fprintf(stderr, "%s: %s\n", kitCore ? "kit core" : "harness gates", problem.c_str());
        CHECK(false);
    }
    Sequences out;
    for (const auto& line : record) {   // "platform/element item attempt said"
        const auto last = line.rfind(' ');
        out[line.substr(0, last)].push_back(bucket(line.substr(last + 1)));
    }
    return out;
}

/// What the journal of `home` says every item's gates, every integration and every workflow came to; checks that the path asked for is the one that ran.
void addSequences(Sequences& out, const std::string& label, const fs::path& home, bool kitCore)
{
    const auto replay = Journal::replay(home / "state" / "journal");
    CHECK(replay.has_value());
    if (!replay) return;
    JobStore jobs;
    WorkflowStore workflows;
    for (const auto& record : replay->records) {
        jobs.apply(record);
        workflows.apply(record);
    }
    const auto after = [](const std::string& text, const std::string& key) {
        const auto at = text.find(key);
        if (at == std::string::npos) return std::string{};
        const auto begin = at + key.size();
        return text.substr(begin, text.find_first_of("\",}", begin) - begin);
    };
    for (const auto& job : jobs.jobs()) {
        if (job.spec.workflow.empty()) continue;
        const std::string wf = label + " " + job.spec.workflow;
        if (job.spec.role == "gate") {
            CHECK_EQ(job.spec.tool == "kit-gate", kitCore);
            std::string said = after(job.exitJson, "\"code\":");
            if (kitCore) {
                const std::string verdict = job.exitJson.substr(std::min(job.exitJson.size(), job.exitJson.find("\"verdict\":")));
                const std::string outcome = after(verdict, "\"outcome\":\"");
                said = outcome == "pass" ? outcome : after(verdict, "\"class\":\"");
            }
            out[wf + " " + job.spec.item].push_back(bucket(said));
        } else if (job.spec.item.empty() && job.spec.tool.find("integrate") != std::string::npos) {
            CHECK_EQ(job.spec.tool == "kit-integrate", kitCore);
            out[wf + " (integrate)"].push_back(job.state == JobState::succeeded ? "pass" : "fail");
        }
    }
    for (const auto& wf : workflows.workflows()) out[label + " " + wf.id + " (workflow)"] = {toString(wf.state)};
}

std::vector<std::string> with(std::vector<std::string> args, bool kitCore)
{
    if (kitCore) args.push_back("--kit-core");
    return args;
}

/// The planted defect of each platform, once or twice: the workflow repairs it.
Sequences defects(const std::string& exe, bool kitCore)
{
    Squad sq(exe, "parity-defects");
    sq.startDaemon(2);
    const std::vector<std::vector<std::string>> submits = {
        {"project", "submit", "--task", "calculator-web", "--inject", "dev-engine"},
        {"project", "submit", "--task", "calculator-py", "--inject", "dev-engine:2", "--inject", "dev-app"},
        {"project", "submit", "--task", "calculator-cpp", "--inject", "dev-engine"},
    };
    int n = 0;
    for (const auto& submit : submits) {
        CHECK_EQ(sq.cli(with(submit, kitCore), true).exitCode, 0);
        const std::string id = "w-00000" + std::to_string(++n);
        CHECK_EQ(sq.cli({"project", "wait", id, "--timeout", "500"}).exitCode, 0);
    }
    sq.stopDaemon();
    Sequences out;
    addSequences(out, "defects", sq.home(), kitCore);
    return out;
}

/// test_e2e's "cli-ladder": a provider fault, a failover to a second engine, then the gates.
Sequences ladder([[maybe_unused]] const std::string& exe, [[maybe_unused]] bool kitCore)
{
    Sequences out;
#ifndef _WIN32
    Squad sq(exe, "parity-ladder");
    const LadderFixture fixture = writeLadderFixture(sq);
    std::ofstream(sq.home() / "release-adapter") << "release\n";
    const auto profile = fixture.adapter.string() + ",kind=cli-adapter";
    sq.startDaemon(1, {"--frontier", "off"});
    CHECK_EQ(sq.cli(with({"project", "submit", "--task", "calculator-py", "--agent", "llm", "--max-local", "1", "--engine", "empty=" + profile,
                          "--engine", "ready=" + profile, "--ladder", fixture.ladder.string()},
                         kitCore), true).exitCode, 0);
    CHECK_EQ(sq.cli({"project", "wait", "w-000001", "--timeout", "90"}).exitCode, 0);
    sq.stopDaemon();
    addSequences(out, "ladder", sq.home(), kitCore);
#endif
    return out;
}

/// test_readme's commands, `do` with the path asked for.
Sequences readme(const std::string& exe, const std::string& text, bool kitCore)
{
    Squad sq(exe, "parity-readme");
    sub0platform::setEnvironment("SUB0SQUAD_PORTAL_PORT", "0");   // as test_readme: never a real portal's port
    const auto commands = firstUseCommands(text, exe);
    CHECK(commands.size() >= 11);
    for (const auto& command : commands) {
        std::vector<std::string> args(command.begin() + 1, command.end());
        const Result r = sq.cli(with(args, kitCore && args.front() == "do"), true);
        if (r.exitCode != 0) std::fprintf(stderr, "README command failed: %s\n%s\n", args.front().c_str(), r.out.c_str());
        CHECK_EQ(r.exitCode, 0);
    }
    (void)sq.cli({"down"});
    CHECK(sq.cli({"ping"}).exitCode != 0);
    Sequences out;
    addSequences(out, "readme", sq.home(), kitCore);
    return out;
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc < 3) { std::fprintf(stderr, "usage: test_kit_parity <sub0squad> <README.md>\n"); return 2; }
    registerBuiltinHarnesses();
    const std::string exe = fs::absolute(argv[1]).string();
    const std::string text = slurp(argv[2]);
    compare("scenarios", scenarios(exe, false), scenarios(exe, true));
    compare("planted defects", defects(exe, false), defects(exe, true));
#ifndef _WIN32
    compare("cli-ladder", ladder(exe, false), ladder(exe, true));
#endif
    compare("readme", readme(exe, text, false), readme(exe, text, true));
    return finish();
}
