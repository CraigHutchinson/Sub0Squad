// The loop core through a real daemon (docs/architecture/loop-core.md 12.7, 12.11 and B1): scripted tools only, no model call. A workflow runs under `iterative` with
// `calculator-py`'s plan (the mock planner) and a loop script of reviews; the daemon is killed between the stages of a pass and started again, a job is lost, the ledger
// is lost and rebuilt, and each time the workflow must reach what an undisturbed one reaches: the same jobs, the same decisions, none twice, spend equal to the ledger's.
// argv[1] is the program.
#include "e2e.hpp"

#include "sub0platform/file.hpp"
#include "sub0squad/ledger.hpp"
#include "sub0squad/loop_process.hpp"
#include "sub0squad/run_store.hpp"

#include <simdjson.h>

#include <algorithm>
#include <functional>
#include <set>

using namespace e2e;
namespace fs = std::filesystem;
using namespace sub0squad;

namespace {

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

std::string text(simdjson::dom::element e, const char* key)
{
    std::string_view v;
    return e[key].get(v) == simdjson::SUCCESS ? std::string{v} : std::string{};
}
std::int64_t number(simdjson::dom::element e, const char* key)
{
    std::int64_t v = 0;
    return e[key].get(v) == simdjson::SUCCESS ? v : 0;
}
double real(simdjson::dom::element e, const char* key)
{
    double v = 0;
    return e[key].get(v) == simdjson::SUCCESS ? v : 0.0;
}

std::vector<JobLine> jobsOf(Squad& sq, const std::string& wf)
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

Status statusOf(Squad& sq, const std::string& wf)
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
std::vector<std::string> signatureOf(const std::vector<JobLine>& jobs, const Status& s)
{
    std::vector<std::string> out;
    for (const auto& j : jobs) if (j.state == "succeeded" || j.state == "failed") out.push_back("job " + j.item + "/" + j.role + "/" + std::to_string(j.attempt) + " " + j.state);
    for (const auto& d : s.decisions) out.push_back("decision " + d.node + "/" + std::to_string(d.pass) + " " + d.action);
    std::ranges::sort(out);
    return out;
}

/// The loop process the cases run: `iterative` with the standard process's planner, so the mock planner reads the fixture and no model is asked for a plan.
void installProcess(Squad& sq, const std::function<void(LoopProcess&)>& tweak = {})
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

fs::path writeScript(Squad& sq, const std::string& json)
{
    const fs::path file = sq.home() / "loop-script.json";
    std::ofstream{file, std::ios::binary} << json << "\n";
    return file;
}

/// Pass 1 of `dev-engine` is reviewed with one finding to take now (a `wrong` one: the guard takes it whatever the budget says); every other review accepts.
const char* kReviseOnce =
    "{\"schema\":\"loop-script-1\",\"reviews\":{\"dev-engine\":{\"1\":{\"verdict\":\"revise\",\"independence\":\"other-engine\","
    "\"findings\":[{\"id\":\"f1\",\"question\":\"wrong\",\"text\":\"the exponent is evaluated left to right\",\"trace\":\"contract\",\"value\":3,\"cost\":\"S\",\"proposed\":\"now\"}]}}}}";

std::string submit(Squad& sq, const fs::path& script, std::vector<std::string> extra = {})
{
    std::vector<std::string> a{"project", "submit", "--task", "calculator-py", "--loop-core", "1", "--process", "iterative-scripted", "--loop-script", script.string()};
    for (auto& e : extra) a.push_back(std::move(e));
    const Result r = sq.cli(a, true);
    CHECK_EQ(r.exitCode, 0);
    return r.out.substr(0, 8);
}

bool waitFor(Squad& sq, const std::string& wf, const std::function<bool(const std::vector<JobLine>&)>& ready, int ms = 60000)
{
    for (int i = 0; i < ms / 5; ++i) {
        if (ready(jobsOf(sq, wf))) return true;
        sleepMs(5);
    }
    return false;
}

bool waitState(Squad& sq, const std::string& wf, const std::string& want, int ms = 150000)
{
    for (int i = 0; i < ms / 100; ++i) {
        const std::string state = statusOf(sq, wf).state;
        if (state == want) return true;
        if (state != "running" && !state.empty()) return false;
        sleepMs(100);
    }
    return false;
}

bool has(const std::vector<JobLine>& jobs, const std::string& role, const std::string& item, const std::string& state = {}, int attempt = 0)
{
    return std::ranges::any_of(jobs, [&](const JobLine& j) { return j.role == role && j.item == item && (state.empty() || j.state == state) && (attempt == 0 || j.attempt == attempt); });
}

/// Every finished job that ran has exactly one ledger record, and the root's spend in the status is what the ledger holds.
void checkLedger(Squad& sq, const std::string& wf, const std::vector<JobLine>& jobs, const Status& s)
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
std::vector<sub0platform::ProcessId> agentsOn(const std::string& item)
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
bool loseAuthor(Squad& sq, const std::string& wf, const std::string& item)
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

}  // namespace

int main(int, char** argv)
{
    const std::string exe = argv[1];
    std::vector<std::string> undisturbed;   // what the first workflow did: the others must do the same

    {   // A workflow under `iterative` with scripted reviews: the node tree, one revision of one node, and no model.
        Squad sq(exe, "loop-clean");
        installProcess(sq);
        sq.startDaemon(4);
        const std::string wf = submit(sq, writeScript(sq, kReviseOnce));
        CHECK(waitState(sq, wf, "succeeded"));
        const Status s = statusOf(sq, wf);
        const auto jobs = jobsOf(sq, wf);
        CHECK_EQ(s.nodes.size(), static_cast<std::size_t>(5));   // the root and the four nodes of the plan
        for (const auto& n : s.nodes) { CHECK_EQ(n.state, std::string{"accepted"}); CHECK(!n.stale); CHECK_EQ(n.stage, std::string{"done"}); CHECK_EQ(n.rev, 1); }
        const NodeLine* dev = s.node("dev-engine");
        CHECK(dev && dev->pass == 2 && dev->passBudget == 3);
        CHECK(s.node("test-engine") && s.node("test-engine")->pass == 1);
        CHECK(s.node("") && s.node("")->passBudget == 1);
        CHECK(s.find("dev-engine", 1, "revise") && s.find("dev-engine", 2, "accept") && s.count("dev-engine", "revise") == 1);
        CHECK(has(jobs, "agent", "dev-engine", "succeeded", 2) && has(jobs, "review", "dev-engine", "succeeded", 2) && has(jobs, "review", "test-engine", "succeeded", 1));
        CHECK(std::ranges::none_of(jobs, [](const JobLine& j) { return j.tool.starts_with("llm"); }));   // no model was asked anything
        checkLedger(sq, wf, jobs, s);
        const std::string detail = sq.cli({"project", "status", wf, "--detail"}).out;   // the node tree is part of the owner's view
        CHECK(detail.find("nodes:") != std::string::npos && detail.find("(root)") != std::string::npos && detail.find("pass 2/3") != std::string::npos);
        undisturbed = signatureOf(jobs, s);
        CHECK(!undisturbed.empty());
    }

    {   // 12.7: the daemon dies after the author job of a pass and before its review, and starts again: the same jobs, the same decisions, none twice, the same spend.
        Squad sq(exe, "loop-crash");
        installProcess(sq);
        sq.startDaemon(4);
        const std::string wf = submit(sq, writeScript(sq, kReviseOnce));
        CHECK(waitFor(sq, wf, [](const std::vector<JobLine>& jobs) { return has(jobs, "agent", "dev-engine", "succeeded", 1) && !has(jobs, "review", "dev-engine"); }));
        sq.killDaemon();
        sq.startDaemon(4);
        CHECK(waitState(sq, wf, "succeeded"));
        const Status s = statusOf(sq, wf);
        const auto jobs = jobsOf(sq, wf);
        CHECK(signatureOf(jobs, s) == undisturbed);
        CHECK_EQ(s.count("dev-engine", "accept"), 1);
        CHECK_EQ(s.count("dev-engine", "revise"), 1);
        CHECK_EQ(static_cast<int>(std::ranges::count_if(jobs, [](const JobLine& j) { return j.role == "review" && j.item == "dev-engine" && j.attempt == 1 && j.state == "succeeded"; })), 1);
        checkLedger(sq, wf, jobs, s);
    }

    {   // B1: a budget is read from the ledger, so it survives a restart, and a ledger that was lost with the daemon is rebuilt from the jobs that finished. The node's
        // share of 1,000 tokens is spent by its first pass; its review wants one more, and the budget says no: accepted at pass 1 with `budget-spent`, the finding registered.
        Squad sq(exe, "loop-budget");
        installProcess(sq, [](LoopProcess& p) { p.budget.estimateFactor = 0; p.stop.diminishing = false; });
        sq.startDaemon(4);
        const std::string wf = submit(sq, writeScript(sq, kReviseOnce), {"--budget-tokens", "1000"});
        CHECK(waitFor(sq, wf, [](const std::vector<JobLine>& jobs) { return has(jobs, "agent", "dev-engine", "succeeded", 1) && !has(jobs, "review", "dev-engine"); }));
        sq.killDaemon();
        const fs::path ledger = fs::path{sq.home()} / "state" / "workflows" / wf / "store";
        std::error_code ec;
        fs::remove(RunStoreWriter::segmentPath(ledger, "ledger"), ec);   // the records the daemon wrote are gone: the next one must rebuild them
        CHECK(readStoreLedger(ledger).empty());
        sq.startDaemon(4);
        CHECK(waitState(sq, wf, "succeeded"));
        const Status s = statusOf(sq, wf);
        const auto jobs = jobsOf(sq, wf);
        const DecisionLine* accepted = s.find("dev-engine", 1, "accept");
        CHECK(accepted && accepted->json.find("budget-spent") != std::string::npos && accepted->json.find("accepted-with-deficiencies") != std::string::npos);
        CHECK(!has(jobs, "agent", "dev-engine", {}, 2));
        const NodeLine* dev = s.node("dev-engine");
        CHECK(dev && dev->pass == 1 && std::ranges::find(dev->deficiencies, std::string{"budget-spent"}) != dev->deficiencies.end() && dev->tokens > 0);
        checkLedger(sq, wf, jobs, s);
    }

    {   // 12.11: a lost author job runs again at the same pass and spends nothing: no retry, no failure, the pass number stays 1.
        Squad sq(exe, "loop-lost");
        installProcess(sq);
        sq.startDaemon(4);
        const std::string wf = submit(sq, writeScript(sq, kReviseOnce));
        CHECK(loseAuthor(sq, wf, "test-engine"));
        CHECK(waitState(sq, wf, "succeeded"));
        const Status s = statusOf(sq, wf);
        const auto jobs = jobsOf(sq, wf);
        CHECK_EQ(static_cast<int>(std::ranges::count_if(jobs, [](const JobLine& j) { return j.role == "agent" && j.item == "test-engine" && j.state == "lost"; })), 1);
        CHECK(has(jobs, "agent", "test-engine", "succeeded", 1) && !has(jobs, "agent", "test-engine", {}, 2));
        CHECK_EQ(s.count("test-engine", "retry"), 0);
        CHECK_EQ(s.count("test-engine", "fail"), 0);
        CHECK(s.node("test-engine") && s.node("test-engine")->pass == 1 && s.node("test-engine")->state == "accepted");
        CHECK(s.count("dev-engine", "revise") == 1);   // the rest of the workflow went as it does undisturbed
    }

    {   // 12.11: lost twice at the same pass: nothing more is run on its own, a blocking request from the harness asks the owner, and the workflow waits for the answer.
        Squad sq(exe, "loop-lost-twice");
        installProcess(sq);
        sq.startDaemon(4);
        const std::string wf = submit(sq, writeScript(sq, kReviseOnce));
        CHECK(loseAuthor(sq, wf, "test-engine"));
        CHECK(waitFor(sq, wf, [](const std::vector<JobLine>& jobs) { return std::ranges::count_if(jobs, [](const JobLine& j) { return j.role == "agent" && j.item == "test-engine"; }) >= 2; }));
        CHECK(loseAuthor(sq, wf, "test-engine"));
        bool asked = false;
        for (int i = 0; i < 400 && !asked; ++i) {
            const Status s = statusOf(sq, wf);
            asked = std::ranges::any_of(s.requests, [](const RequestLine& r) { return r.kind == "blocker" && r.from == "harness" && r.status == "open" && r.blocking; });
            if (!asked) sleepMs(50);
        }
        CHECK(asked);
        const Status held = statusOf(sq, wf);
        CHECK_EQ(held.state, std::string{"running"});   // it waits; it does not fail
        CHECK(held.node("test-engine") && held.node("test-engine")->pass == 1);
        CHECK_EQ(held.count("test-engine", "fail"), 0);
        CHECK_EQ(sq.cli({"project", "cancel", wf}).exitCode, 0);
        CHECK(waitState(sq, wf, "cancelled"));
        for (const auto id : agentsOn("test-engine")) (void)sub0platform::killProcess(id);
    }
    return finish();
}
