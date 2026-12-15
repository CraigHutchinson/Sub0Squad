#pragma once
// What the daemon-driven loop tests share (test_loop_cases, test_ladder): a workflow's jobs, nodes, decisions and requests as `status --json` and `project status --json` say
// them, the scripted process every case runs, and the loop scripts under tests/data/loop/<case>/script.json. Scripted tools only: nothing here asks a model anything.
#include "e2e.hpp"

#include "sub0platform/file.hpp"
#include "sub0squad/ledger.hpp"
#include "sub0squad/loop_process.hpp"
#include "sub0squad/run_store.hpp"

#include <simdjson.h>

#include <algorithm>
#include <functional>
#include <set>

namespace looprun {

using namespace e2e;
namespace fs = std::filesystem;
using namespace sub0squad;

struct JobLine
{
    std::string id, tool, role, item, state;
    int attempt = 0, run = 1;
    double startedAt = 0;
    sub0platform::ProcessId shim = 0;
    [[nodiscard]] bool finished() const { return state == "succeeded" || state == "failed" || state == "cancelled" || state == "lost"; }
};

struct NodeLine
{
    std::string id, state, outcome, stage;
    int pass = 0, passBudget = 0, rev = 1;
    double tokens = 0;
    bool stale = false;
    std::vector<std::string> deficiencies;
};

struct DecisionLine { std::string action, node, json; int pass = 0; };
struct RequestLine { std::string kind, from, status; bool blocking = false; };

struct Status
{
    std::string state, note;
    std::vector<DecisionLine> decisions;
    std::vector<NodeLine> nodes;
    std::vector<RequestLine> requests;
    [[nodiscard]] const NodeLine* node(const std::string& id) const { for (const auto& n : nodes) if (n.id == id) return &n; return nullptr; }
    [[nodiscard]] int count(const std::string& node, const std::string& action) const
    {
        return static_cast<int>(std::ranges::count_if(decisions, [&](const DecisionLine& d) { return d.node == node && d.action == action; }));
    }
    [[nodiscard]] const DecisionLine* find(const std::string& node, int pass, const std::string& action) const
    {
        for (const auto& d : decisions) if (d.node == node && d.pass == pass && d.action == action) return &d;
        return nullptr;
    }
};

inline std::string text(simdjson::dom::element e, const char* key)
{
    std::string_view v;
    return e[key].get(v) == simdjson::SUCCESS ? std::string{v} : std::string{};
}
inline std::int64_t number(simdjson::dom::element e, const char* key)
{
    std::int64_t v = 0;
    return e[key].get(v) == simdjson::SUCCESS ? v : 0;
}
inline double real(simdjson::dom::element e, const char* key)
{
    double v = 0;
    return e[key].get(v) == simdjson::SUCCESS ? v : 0.0;
}

inline std::vector<JobLine> jobsOf(Squad& sq, const std::string& wf)
{
    std::vector<JobLine> out;
    const std::string body = sq.cli({"status", "--json"}).out;
    simdjson::dom::parser parser;
    simdjson::dom::element root;
    simdjson::dom::array jobs;
    if (parser.parse(body).get(root) || root["jobs"].get(jobs)) return out;
    for (auto j : jobs) {
        if (text(j, "workflow") != wf) continue;
        JobLine l;
        l.id = text(j, "id"); l.tool = text(j, "tool"); l.role = text(j, "role"); l.item = text(j, "item"); l.state = text(j, "state");
        l.attempt = static_cast<int>(number(j, "attempt")); l.run = static_cast<int>(number(j, "run")); l.startedAt = real(j, "startedAt");
        l.shim = static_cast<sub0platform::ProcessId>(number(j, "shimPid"));
        out.push_back(std::move(l));
    }
    return out;
}

inline Status statusOf(Squad& sq, const std::string& wf)
{
    Status s;
    const std::string body = sq.cli({"project", "status", wf, "--json"}).out;
    simdjson::dom::parser parser;
    simdjson::dom::element root;
    simdjson::dom::array workflows;
    if (parser.parse(body).get(root) || root["workflows"].get(workflows)) return s;
    for (auto w : workflows) {
        if (text(w, "id") != wf) continue;
        s.state = text(w, "state");
        s.note = text(w, "note");
        simdjson::dom::array list;
        if (!w["decisions"].get(list))
            for (auto d : list) s.decisions.push_back({text(d, "action"), text(d, "node"), simdjson::minify(d), static_cast<int>(number(d, "pass"))});
        if (!w["nodes"].get(list))
            for (auto n : list) {
                NodeLine l;
                l.id = text(n, "id"); l.state = text(n, "state"); l.outcome = text(n, "outcome"); l.stage = text(n, "stage");
                l.pass = static_cast<int>(number(n, "pass")); l.passBudget = static_cast<int>(number(n, "passBudget")); l.rev = static_cast<int>(number(n, "rev"));
                l.tokens = real(n, "tokens");
                bool stale = false;
                if (n["stale"].get(stale) == simdjson::SUCCESS) l.stale = stale;
                simdjson::dom::array gaps;
                if (!n["deficiencies"].get(gaps)) for (auto g : gaps) { std::string_view v; if (g.get(v) == simdjson::SUCCESS) l.deficiencies.emplace_back(v); }
                s.nodes.push_back(std::move(l));
            }
        if (!w["requests"].get(list))
            for (auto r : list) {
                RequestLine l;
                l.kind = text(r, "kind"); l.from = text(r, "from"); l.status = text(r, "status");
                bool blocking = false;
                if (r["blocking"].get(blocking) == simdjson::SUCCESS) l.blocking = blocking;
                s.requests.push_back(std::move(l));
            }
    }
    return s;
}

/// What a workflow did, as a list that does not depend on timing: every job that ended normally by item, role and pass, and every decision by node, pass and action.
inline std::vector<std::string> signatureOf(const std::vector<JobLine>& jobs, const Status& s)
{
    std::vector<std::string> out;
    for (const auto& j : jobs) if (j.state == "succeeded" || j.state == "failed") out.push_back("job " + j.item + "/" + j.role + "/" + std::to_string(j.attempt) + " " + j.state);
    for (const auto& d : s.decisions) out.push_back("decision " + d.node + "/" + std::to_string(d.pass) + " " + d.action);
    std::ranges::sort(out);
    return out;
}

/// The loop process the cases run: `iterative` with the standard process's planner, so the mock planner reads the fixture and no model is asked for a plan.
inline void installProcess(Squad& sq, const std::function<void(LoopProcess&)>& tweak = {})
{
    const auto base = findLoopProcess("iterative", {});
    const auto standard = findLoopProcess("standard", {});
    CHECK(base.has_value() && standard.has_value());
    if (!base || !standard) return;
    LoopProcess p = *base;
    p.name = "iterative-scripted";
    p.root[0] = standard->root[0];
    if (tweak) tweak(p);
    CHECK_EQ(p.validate(), std::string{});
    fs::create_directories(sq.home() / "state" / "processes");
    std::ofstream{sq.home() / "state" / "processes" / "iterative-scripted.json", std::ios::binary} << p.toJson() << "\n";
}

inline fs::path writeScript(Squad& sq, const std::string& json)
{
    const fs::path file = sq.home() / "loop-script.json";
    std::ofstream{file, std::ios::binary} << json << "\n";
    return file;
}

/// The loop script of a case: `tests/data/loop/<name>/script.json`.
inline std::string scriptOf(const std::string& name)
{
    const std::string text = slurp(fs::path{SUB0SQUAD_TEST_DATA} / "loop" / name / "script.json");
    CHECK(!text.empty());
    return text;
}

/// Submit `task` (a fixture's name: the mock planner and the mock agents read it) under the scripted process and the loop script `script`; the workflow's id.
inline std::string submit(Squad& sq, const fs::path& script, std::vector<std::string> extra = {}, const std::string& task = "calculator-py")
{
    std::vector<std::string> a{"project", "submit", "--task", task, "--loop-core", "1", "--process", "iterative-scripted", "--loop-script", script.string()};
    for (auto& e : extra) a.push_back(std::move(e));
    const Result r = sq.cli(a, true);
    CHECK_EQ(r.exitCode, 0);
    return r.out.substr(0, 8);
}

inline bool waitFor(Squad& sq, const std::string& wf, const std::function<bool(const std::vector<JobLine>&)>& ready, int ms = 60000)
{
    for (int i = 0; i < ms / 5; ++i) {
        if (ready(jobsOf(sq, wf))) return true;
        sleepMs(5);
    }
    return false;
}

inline bool waitState(Squad& sq, const std::string& wf, const std::string& want, int ms = 150000)
{
    for (int i = 0; i < ms / 100; ++i) {
        const std::string state = statusOf(sq, wf).state;
        if (state == want) return true;
        if (state != "running" && !state.empty()) return false;
        sleepMs(100);
    }
    return false;
}

inline bool has(const std::vector<JobLine>& jobs, const std::string& role, const std::string& item, const std::string& state = {}, int attempt = 0)
{
    return std::ranges::any_of(jobs, [&](const JobLine& j) { return j.role == role && j.item == item && (state.empty() || j.state == state) && (attempt == 0 || j.attempt == attempt); });
}

/// Every finished job that ran has exactly one ledger record, and the root's spend in the status is what the ledger holds.
inline void checkLedger(Squad& sq, const std::string& wf, const std::vector<JobLine>& jobs, const Status& s)
{
    const auto records = readStoreLedger(sq.home() / "state" / "workflows" / wf / "store");
    std::set<std::string> seen;
    double tokens = 0;
    for (const auto& r : records) {
        CHECK(seen.insert(r.job + "#" + std::to_string(r.run)).second);
        tokens += r.tokensIn + r.tokensOut;
    }
    for (const auto& j : jobs)
        if (j.finished() && j.startedAt > 0) CHECK(seen.contains(j.id + "#" + std::to_string(j.run)));
    CHECK(tokens > 0);
    const NodeLine* root = s.node("");
    CHECK(root && std::abs(root->tokens - tokens) < 1e-6);
}

/// The processes of the mock agent that work on `item`.
inline std::vector<sub0platform::ProcessId> agentsOn(const std::string& item)
{
    std::vector<sub0platform::ProcessId> out;
    for (const auto id : sub0platform::allProcesses()) {
        const auto argv = sub0platform::commandLine(id);
        if (!argv) continue;
        const bool agent = std::ranges::find(*argv, std::string{"mock-agent"}) != argv->end();
        const auto at = std::ranges::find(*argv, std::string{"--item"});
        if (agent && at != argv->end() && at + 1 != argv->end() && *(at + 1) == item) out.push_back(id);
    }
    return out;
}

/// The supervisor of the running author job of `item` dies without an exit record, and so does its tool: the job is `lost`.
inline bool loseAuthor(Squad& sq, const std::string& wf, const std::string& item)
{
    sub0platform::ProcessId shim = 0;
    const bool up = waitFor(sq, wf, [&](const std::vector<JobLine>& jobs) {
        for (const auto& j : jobs) if (j.role == "agent" && j.item == item && j.state == "running" && j.shim > 0) { shim = j.shim; return true; }
        return false;
    });
    if (!up) return false;
    const auto tools = agentsOn(item);
    const bool killed = sub0platform::killProcess(shim);
    for (const auto id : tools) (void)sub0platform::killProcess(id);
    return killed;
}


}  // namespace looprun
