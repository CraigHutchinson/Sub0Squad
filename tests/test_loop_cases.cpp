// The loop core through a real daemon (docs/architecture/loop-core.md 12.7, 12.11 and B1): scripted tools only, no model call. A workflow runs under `iterative` with
// `calculator-py`'s plan (the mock planner) and a loop script of reviews; the daemon is killed between the stages of a pass and started again, a job is lost, the ledger
// is lost and rebuilt, and each time the workflow must reach what an undisturbed one reaches: the same jobs, the same decisions, none twice, spend equal to the ledger's.
// argv[1] is the program.
#include "daemon_cases.hpp"
#include "sub0platform/proc.hpp"
#include "sub0squad/review.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/work_findings.hpp"

#include <fstream>

using namespace looprun;

namespace {
/// Keeps scripted authors waiting (`SUB0SQUAD_TEST_AUTHOR_HOLD`, sandbox.cpp) until released; declared before the daemon that is to inherit it.
struct AuthorHold
{
    fs::path file;
    explicit AuthorHold(const std::string& name) : file(fs::temp_directory_path() / ("s0q-hold-" + name + "-" + std::to_string(sub0platform::currentProcess())))
    {
        std::ofstream{file} << "hold";
        sub0platform::setEnvironment("SUB0SQUAD_TEST_AUTHOR_HOLD", file.string());
    }
    AuthorHold(const AuthorHold&) = delete;
    AuthorHold& operator=(const AuthorHold&) = delete;
    void release() const { std::error_code ec; fs::remove(file, ec); }
    ~AuthorHold() { release(); sub0platform::unsetEnvironment("SUB0SQUAD_TEST_AUTHOR_HOLD"); }
};
}  // namespace

int main(int, char** argv)
{
    const std::string exe = argv[1];
    std::vector<std::string> undisturbed;   // what the first workflow did: the others must do the same

    {   // A workflow under `iterative` with scripted reviews: the node tree, one revision of one node, and no model.
        Squad sq(exe, "loop-clean");
        installProcess(sq);
        sq.startDaemon(4);
        const std::string wf = submit(sq, writeScript(sq, scriptOf("revise-once")));
        CHECK(waitState(sq, wf, "succeeded"));
        const Status s = statusOf(sq, wf);
        const auto jobs = jobsOf(sq, wf);
        CHECK_EQ(s.nodes.size(), static_cast<std::size_t>(7));   // root, root.plan, root.integrate, and the four nodes of the plan
        CHECK(s.node("root.plan") && s.node("root.integrate"));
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
        const std::string wf = submit(sq, writeScript(sq, scriptOf("revise-once")));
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
        const std::string wf = submit(sq, writeScript(sq, scriptOf("revise-once")), {"--budget-tokens", "1000"});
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
        AuthorHold hold("loop-lost");   // the author is still running when it is killed, however fast the machine
        Squad sq(exe, "loop-lost");
        installProcess(sq);
        sq.startDaemon(4);
        const std::string wf = submit(sq, writeScript(sq, scriptOf("revise-once")));
        CHECK(loseAuthor(sq, wf, "test-engine"));
        hold.release();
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
        AuthorHold hold("loop-lost-twice");
        Squad sq(exe, "loop-lost-twice");
        installProcess(sq);
        sq.startDaemon(4);
        const std::string wf = submit(sq, writeScript(sq, scriptOf("revise-once")));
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
        CHECK(held.node("test-engine") && held.node("test-engine")->pass == 0);   // attempts lost to the infrastructure spend no pass
        CHECK_EQ(held.count("test-engine", "fail"), 0);
        CHECK_EQ(sq.cli({"project", "cancel", wf}).exitCode, 0);
        CHECK(waitState(sq, wf, "cancelled"));
        for (const auto id : agentsOn("test-engine")) (void)sub0platform::killProcess(id);
    }
    for (const bool revised : {true, false}) {   // 12.4: a finding the node cannot afford (cost L, nothing left) is asked of the parent: it revises the contract, or declines and says so
        Squad sq(exe, revised ? "loop-contract-revised" : "loop-contract-declined");
        installProcess(sq, [](LoopProcess& p) { p.budget.estimateFactor = 0; p.stop.diminishing = false; });
        sq.startDaemon(4);
        const std::string wf = submit(sq, writeScript(sq, scriptOf(revised ? "contract-revised" : "contract-declined")), {"--budget-tokens", "1000"});
        CHECK(waitState(sq, wf, "succeeded"));
        const Status s = statusOf(sq, wf);
        const auto jobs = jobsOf(sq, wf);
        CHECK(s.find("dev-engine", 1, "askParent") != nullptr);
        CHECK(has(jobs, "revise", "dev-engine", "succeeded"));
        CHECK(std::ranges::none_of(jobs, [](const JobLine& j) { return j.tool.starts_with("llm"); }));
        const NodeLine* dev = s.node("dev-engine");
        CHECK(dev != nullptr);
        if (dev) {
            if (revised) CHECK_EQ(dev->rev, 2);
            else {
                CHECK_EQ(dev->rev, 1);
                CHECK(std::ranges::any_of(dev->deficiencies, [](const std::string& d) { return d.starts_with("contract-request-declined:"); }));
            }
        }
        checkLedger(sq, wf, jobs, s);
    }

    {   // L4 (loop-core.md 10): a web page under `iterative`: the engine node is revised once on two findings it must take, the page node is accepted at its first pass.
        Squad sq(exe, "loop-l4");
        installProcess(sq);
        sq.startDaemon(4);
        const std::string wf = submit(sq, writeScript(sq, scriptOf("l4-calculator-web")), {}, "calculator-web");
        CHECK(waitState(sq, wf, "succeeded", 240000));
        const Status s = statusOf(sq, wf);
        const auto jobs = jobsOf(sq, wf);
        const DecisionLine* revise = s.find("dev-engine", 1, "revise");
        CHECK(revise != nullptr);
        if (revise) CHECK(revise->json.find("\"take\":[\"f1\",\"f2\"]") != std::string::npos);
        const fs::path wfDir = sq.home() / "state" / "workflows" / wf;
        const auto settled = sub0squad::settledReviewOf(wfDir, "dev-engine", 1);   // on the findings desk, never review-settled.json
        CHECK(settled && settled->findings.size() == 2);
        CHECK(!fs::exists(wfDir / "nodes" / "dev-engine" / "pass-1" / "review-settled.json"));
        CHECK(s.find("dev-engine", 2, "accept") != nullptr);
        CHECK(s.node("dev-ui") && s.node("dev-ui")->pass == 1 && s.node("dev-ui")->state == "accepted");
        CHECK(std::ranges::none_of(jobs, [](const JobLine& j) { return j.tool.starts_with("llm"); }));
        checkLedger(sq, wf, jobs, s);
    }

    {   // L5 (loop-core.md 10): a three-level desktop (shell, window manager, apps, one app) under `iterative`. A finding that traces to a clause of the root is taken in the next
        // pass; two extras are registered, not taken; the page is delivered as one file.
        Squad sq(exe, "loop-l5");
        installProcess(sq);
        sq.startDaemon(4);
        const std::string wf = submit(sq, writeScript(sq, scriptOf("l5-os-mini-web")), {}, "os-mini-web");
        CHECK(waitState(sq, wf, "succeeded", 300000));
        const Status s = statusOf(sq, wf);
        const auto jobs = jobsOf(sq, wf);
        CHECK(s.node("wm.apps.clock") && s.node("wm.apps") && s.node("wm") && s.node("shell"));   // depth 3: a node with two dots in its id
        for (const char* id : {"wm.apps.clock", "wm.apps", "wm", "wm.model", "shell"}) CHECK(s.node(id) && s.node(id)->state == "accepted");
        const DecisionLine* revise = s.find("wm.apps.clock", 1, "revise");
        CHECK(revise != nullptr);
        if (revise) {
            CHECK(revise->json.find("\"take\":[\"f1\"]") != std::string::npos);
            CHECK(revise->json.find("\"f2\"") != std::string::npos && revise->json.find("\"f3\"") != std::string::npos);   // registered, with their reasons
        }
        const DecisionLine* accepted = s.find("wm.apps.clock", 2, "accept");
        CHECK(accepted && accepted->json.find("\"registered\":[") != std::string::npos);
        CHECK(fs::exists(sq.home() / "state" / "workflows" / wf / "product" / "standalone.html"));   // one file that opens from disk
        CHECK(std::ranges::none_of(jobs, [](const JobLine& j) { return j.tool.starts_with("llm"); }));
        checkLedger(sq, wf, jobs, s);
    }

    return finish();
}
