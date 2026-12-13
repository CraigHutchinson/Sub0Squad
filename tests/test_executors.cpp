// The executors through the DAEMON (catalogue rows 37 to 52): a real daemon, the real CLI and real agent jobs (`llm-agent` on the canvas, `llm-fork`), the model
// replaced by a fake engine that answers from the reference deliverables. The calculator in Python is built end to end with the frontier OFF, so every item
// must be accepted on what the executor itself produced (a stub could rescue nothing), and the integrated project must run. This is the test that was missing:
// the executors had only been driven by the agents' own unit tests, never as a workflow's jobs.
#include "agent_bench.hpp"
#include "sub0squad/coverage.hpp"
#include "sub0squad/harness_registry.hpp"
#include "sub0squad/ledger.hpp"
#include "sub0squad/process.hpp"
#include "sub0squad/recall.hpp"
#include "sub0squad/run_store.hpp"
#include "e2e.hpp"

#include <sstream>
#include <thread>

using namespace e2e;
namespace fs = std::filesystem;

static std::string field(const std::string& s, const std::string& key)
{
    const std::string pat = "\"" + key + "\":";
    auto p = s.find(pat);
    if (p == std::string::npos) return {};
    p += pat.size();
    if (s[p] == '"') { auto e = s.find('"', p + 1); return s.substr(p + 1, e - p - 1); }
    return s.substr(p, s.find_first_of(",}", p) - p);
}
static std::string between(const std::string& s, const std::string& from, const std::string& to)
{
    const auto a = s.find(from);
    if (a == std::string::npos) return {};
    const auto b = s.find(to, a + from.size());
    return s.substr(a + from.size(), b == std::string::npos ? std::string::npos : b - a - from.size());
}
static std::vector<std::string> paths(const std::string& list)
{
    std::vector<std::string> v;
    std::size_t at = 0;
    while (at < list.size()) {
        const auto e = list.find(", ", at);
        v.push_back(list.substr(at, e == std::string::npos ? std::string::npos : e - at));
        if (e == std::string::npos) break;
        at = e + 2;
    }
    return v;
}

/// The fake model: answers a file request with the reference file, a skeleton request with the declared reference, a section request with that function.
struct Calculator
{
    struct File { std::string text, declared; std::map<std::string, std::string> functions; };
    std::map<std::string, File> files;
    const File& of(const std::string& path)
    {
        auto it = files.find(path);
        if (it != files.end()) return it->second;
        File f;
        f.text = sub0squad::findHarness("py-unittest")->mockFile(path, false);
        const auto names = bench::sectionNames(f.text);
        f.declared = names.empty() ? f.text : bench::skeletonOf(f.text, names, f.functions);
        return files.emplace(path, std::move(f)).first->second;
    }
    fake::Reply answer(const fake::Request& rq)
    {
        const std::string& ask = rq.last();
        const auto list = paths(between(ask, "Files to write: ", "\n"));
        if (ask.find("Declare the STRUCTURE") != std::string::npos) {
            std::string reply;
            for (const auto& p : list) reply += bench::skeletonBlock(p, of(p).declared);
            return {reply};
        }
        if (const auto own = ask.rfind("You own `"); own != std::string::npos) {
            const std::string name = ask.substr(own + 9, ask.find('`', own + 9) - own - 9);
            std::string file = ask.substr(ask.find(" in ", own) + 4);
            file = file.substr(0, file.find_first_of(" \n"));
            if (!file.empty() && file.back() == '.') file.pop_back();
            const auto& f = of(file);
            const auto it = f.functions.find(name);
            if (it == f.functions.end()) return {"I do not know that function."};
            return {"=== EDIT: " + file + " SYMBOL " + name + " ===\n" + it->second + "=== END EDIT ===\n"};
        }
        std::string reply;
        for (const auto& p : list) reply += "=== FILE: " + p + " UNTIL result ===\n" + of(p).text + "=== END FILE result ===\n";
        return {reply};
    }
};

static void runWorkflow(const std::string& exe, const char* executor, const char* tag)
{
    Squad sq(exe, tag);
    sq.startDaemon(4, {"--frontier", "off"});
    Calculator calc;
    std::mutex mu;
    fake::Engine engine([&](const fake::Request& rq, int) { std::lock_guard<std::mutex> l(mu); fake::Reply reply = calc.answer(rq); reply.predictedMs = 200; return reply; });
    const std::string profile = engine.profile(8192) + ",slots=4";
    const Result sub = sq.cli({"project", "submit", "--task", "calculator-py", "--agent", "llm", "--engine", profile, "--executor", executor, "--max-tokens", "3000", "--repair-turns", "2", "--size-budget", "0"});
    CHECK_EQ(sub.exitCode, 0);
    const std::string wf = sub.out.substr(0, sub.out.find('\n'));
    CHECK_EQ(wf, std::string("w-000001"));
    std::string status;
    for (int i = 0; i < 1500; ++i) {   // five minutes
        status = sq.cli({"project", "status", wf, "--json"}).out;
        const std::string state = field(status, "state");
        if (state != "running" && !state.empty()) break;
        sleepMs(200);
    }
    if (field(status, "state") != "succeeded") std::fprintf(stderr, "[%s] workflow ended %s: %s\n", executor, field(status, "state").c_str(), field(status, "note").c_str());
    CHECK_EQ(field(status, "state"), std::string("succeeded"));
    CHECK(status.find("\"status\":\"failed\"") == std::string::npos && status.find("frontier-stub") == std::string::npos);   // nothing was rescued by the stub tier
    const fs::path dir = sq.home() / "state" / "workflows" / wf;
    CHECK(fs::exists(dir / "report.md"));
    for (const char* item : {"test-engine", "test-app", "dev-engine", "dev-app"}) CHECK(fs::exists(dir / "items" / item / "accepted"));
    const fs::path project = dir / "project";
    CHECK_EQ(sq.cli({"submit", "--cwd", project.string(), "--wall", "30", "--", "python3", "-m", "calc", "2^3^2"}).exitCode, 0);
    // The executor really ran: what each leaves in the attempt directory.
    const fs::path dev = dir / "items" / "dev-engine" / "attempt-1";
    if (std::string(executor) == "fork") {
        const std::string stats = slurp(dev / "fork.json");
        CHECK(stats.find("\"passed\":true") != std::string::npos && stats.find("\"failure\":\"\"") != std::string::npos && stats.find("\"lostEdits\":0") != std::string::npos);
        CHECK(stats.find("\"skeletonTokens\":") != std::string::npos);
        CHECK(!fs::exists(dev / "conversation-skeleton.md"));
        {
            const auto loaded = sub0squad::loadRunStore(dir / "store");
            sub0canvas::Query cq; cq.layers.insert("control");
            bool hasPrimer = false;
            for (const auto* st : loaded.store.items(cq))
                if (st->item.kind == "transcript" && st->item.key.starts_with("call/dev-engine/a1/primer/")) hasPrimer = true;
            CHECK(hasPrimer);
        }
        // GW26 (2): the status carries the fork's counts (sections, committed, refused turns, concerns), so a run says how many sections it had.
        const std::string forkStatus = between(status, "\"id\":\"dev-engine\"", "\"deps\"");
        CHECK(forkStatus.find("\"fork\":{\"sections\":") != std::string::npos && forkStatus.find("\"passed\":true") != std::string::npos);
        CHECK(forkStatus.find("\"skeletonFinishes\":\"stop\"") != std::string::npos);
        CHECK(slurp(dev / "calls.ndjson").find("\"schema\":\"call-1\"") != std::string::npos);   // D3: a fork attempt records its engine calls too
        CHECK(sub0squad::coverageOf(dir).unaccounted.empty());
        // GW26 (8): the fork attempt's decode speed reaches the unified store ledger (it read 0 while a plain attempt's was read).
        {
            CHECK(!fs::exists(sq.home() / "state" / "ledger.ndjson"));
            const auto records = sub0squad::readStoreLedger(dir / "store");
            double forkDecode = 0;
            bool sawLocalOffMachine = false;
            for (const auto& lr : records) {
                if (lr.item == "dev-engine") forkDecode = std::max(forkDecode, lr.decodeTps);
                if (!lr.offMachine) sawLocalOffMachine = true;
            }
            CHECK(forkDecode > 0);
            CHECK(sawLocalOffMachine);   // GW8: a loopback engine is recorded as staying on the machine
        }
        CHECK(slurp(dev / "canvas" / "calc%2Fengine.py.r1").find("not implemented:") != std::string::npos);   // revision 1 is the skeleton the harness completed
        CHECK(fs::exists(dir / "items" / "test-engine" / "attempt-1" / "canvas.json"));                  // a tester's item runs on the canvas, not as a fork
        CHECK(!fs::exists(dir / "items" / "test-engine" / "attempt-1" / "fork.json"));
    } else {
        CHECK(fs::exists(dev / "canvas.json") && !fs::exists(dev / "fork.json"));
        CHECK(!fs::exists(dev / "conversation.md"));
        CHECK(sub0squad::recallLastConversation(dir, "dev-engine", 200000).find("FOLDED to `...(B5@5lines)...`") != std::string::npos);
        CHECK(sub0squad::coverageOf(dir).unaccounted.empty());
        CHECK(slurp(dev / "canvas.json").find("\"calc/engine.py\":2") != std::string::npos);            // the stub is revision 1; written whole once: revision 2
    }
    CHECK_GE(engine.requestCount(), static_cast<std::size_t>(4));
}

/// The two-way loop through the daemon (docs/sessions/unified-workflow.md 3.9), with the switch on: a tester asks and cannot go on; the request crosses the
/// journal to the planner's job; its answer is recorded on the request and is in the tester's next prompt; the workflow then builds as usual.
static void runTwoWay(const std::string& exe)
{
    Squad sq(exe, "two-way");
    sq.startDaemon(4, {"--frontier", "off"});
    sub0squad::Process process = sub0squad::standardProcess();
    process.name = "two-way";
    for (auto& stage : process.stages) if (stage.kind == sub0squad::StageKind::items) stage.leaf.allowRequests = true;
    bench::put(sq.home() / "state" / "processes" / "two-way.json", process.toJson() + "\n");
    Calculator calc;
    std::mutex mu;
    std::string plannerSaw, testerSaw;
    int asks = 0;
    fake::Engine engine([&](const fake::Request& rq, int) -> fake::Reply {
        std::lock_guard<std::mutex> l(mu);
        const std::string all = rq.all();
        if (all.find("You are the planner of a small software squad") != std::string::npos) {
            plannerSaw = all;
            return {"{\"decision\":\"declined\",\"answer\":\"Test only what the contract states: the rule you asked about is not part of it.\"}"};
        }
        if (all.find("Files to write: tests/eval_test.py") != std::string::npos) {
            if (all.find("The planner's answer to a request") == std::string::npos)
                return {++asks == 1 ? "=== CONCERN: missing ===\nThe contract does not say what an empty expression gives.\n=== END CONCERN ===\n" : "I cannot go on."};
            testerSaw = all;
        }
        return calc.answer(rq);
    });
    const Result sub = sq.cli({"project", "submit", "--task", "calculator-py", "--agent", "llm", "--engine", engine.profile(8192) + ",slots=4", "--executor", "canvas",
                               "--process", "two-way", "--max-tokens", "3000", "--repair-turns", "1", "--size-budget", "0"}, true);
    CHECK_EQ(sub.exitCode, 0);
    if (sub.exitCode != 0) {
        std::fprintf(stderr, "[two-way] submit: %s\n", sub.out.c_str());
        return;
    }
    const std::string wf = sub.out.substr(0, sub.out.find('\n'));
    std::string status;
    for (int i = 0; i < 1500; ++i) {
        status = sq.cli({"project", "status", wf, "--json"}).out;
        const std::string state = field(status, "state");
        if (state != "running" && !state.empty()) break;
        sleepMs(200);
    }
    if (field(status, "state") != "succeeded") std::fprintf(stderr, "[two-way] workflow ended %s: %s\n%s\n", field(status, "state").c_str(), field(status, "note").c_str(), status.c_str());
    CHECK_EQ(field(status, "state"), std::string("succeeded"));
    CHECK(status.find("unanswered") == std::string::npos);
    std::lock_guard<std::mutex> l(mu);
    CHECK(plannerSaw.find("what an empty expression gives") != std::string::npos);
    CHECK(testerSaw.find("declined: Test only what the contract states") != std::string::npos);
    CHECK(status.find("\"answeredBy\":\"planner\"") != std::string::npos);
}

int main(int, char** argv)
{
    sub0squad::registerBuiltinHarnesses();   // the registry starts empty: this program is its own composition root
    const std::string exe = argv[1];
    runTwoWay(exe);
    sub0platform::setEnvironment("SUB0SQUAD_FOLDS", "compact-count");
    runWorkflow(exe, "canvas", "exec-canvas");
    sub0platform::unsetEnvironment("SUB0SQUAD_FOLDS");
    runWorkflow(exe, "fork", "exec-fork");
    return finish();
}
