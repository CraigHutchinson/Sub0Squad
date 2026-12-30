#pragma once
// Shared fixtures of the workflow-engine tests (test_workflow, test_workflow_stages, test_workflow_mends, test_plan, test_policy): the engine driven as a pure
// function over a journal held in memory, the small plans the scenarios use, and the golden action logs.
#include "check.hpp"
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <algorithm>
#include <initializer_list>
#include <map>
#include <string>
#include <string_view>
#include <vector>
#include "sub0squad/work_findings.hpp"
#include "sub0squad/workflow_jobs.hpp"
#include "sub0squad/brief_amend.hpp"
#include "sub0squad/loop_process.hpp"
#include "sub0squad/division.hpp"
#include "sub0squad/referee.hpp"
#include "sub0squad/review.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/workflow.hpp"

using namespace sub0squad;

/// The process without the moves named (the rungs of the ladder a scenario turns off): `decide.moves` keeps the order of the rest.
inline LoopProcess withoutMoves(LoopProcess process, std::initializer_list<std::string_view> names)
{
    std::erase_if(process.decide.moves, [&](Move m) { return std::ranges::find(names, toString(m)) != names.end(); });
    return process;
}

// A scenario says how a failed gate ended by a number (kitGateCode's in kit_run.hpp); the job's record carries the verdict of that class.

/// The verdict class the number `code` stands for.
inline std::string classOfGateCode(int code)
{
    switch (code) {
    case 3: return "near_pass";
    case 5: return "same_failures";
    case 6: return "interface_gap";
    case 7: return "stuck_near_pass";
    case 8: return "unaccepted_section";
    default: return "test_failure";
    }
}

/// `exitJson` of a failed `kit-gate` job: the same record, with the verdict in its result.
inline std::string withVerdict(std::string exitJson)
{
    int code = 1;
    if (const auto at = exitJson.find("\"code\":"); at != std::string::npos) code = std::stoi(exitJson.substr(at + 7));
    if (exitJson.empty()) exitJson = "{\"code\":1}";
    const std::string verdict = "\"verdict\":{\"outcome\":\"fail\",\"class\":\"" + classOfGateCode(code) + "\"}";
    if (const auto at = exitJson.find("\"result\":{"); at != std::string::npos) {
        const bool empty = exitJson[at + 10] == '}';
        return exitJson.insert(at + 10, verdict + (empty ? "" : ","));
    }
    return exitJson.insert(exitJson.rfind('}'), ",\"result\":{" + verdict + "}");
}

// Golden action logs (docs/architecture/process-design.md section 1): every pass of the engine in a scenario is traced as one JSON line (the actions it returned and the
// state of every item), and the trace of each scenario is compared with tests/data/actions/<scenario>.ndjson. The engine must reproduce them byte
// for byte. SUB0SQUAD_WRITE_GOLDENS=1 rewrites them (a deliberate act: review the diff).
inline std::string gScenario = "unnamed";
inline std::map<std::string, std::vector<std::string>> gTrace;
#define SCENARIO(name) do { gScenario = (name); } while (0)

struct Sim
{
    JobStore jobs;
    WorkflowStore wfs;
    std::vector<JournalRecord> journal;
    std::uint64_t seq = 0;
    WorkflowSettings settings{.exe = "/bin/sub0squad"};
    bool rawGates = false;   ///< a failed gate keeps exactly what the test gave: a test of the gate's own records says its verdict (or none) itself
    ClarifyPlan questions;   ///< what the planning job "wrote" (questions.json), for a process with a stage that accepts a brief

    /// Submit a workflow as w-000001.
    void submit(const WorkflowSpec& spec) { feed("workflowSubmitted", wfbody::submitted("w-000001", spec)); }
    void feed(const char* type, const std::string& body)
    {
        JournalRecord r{++seq, 1000.0 + static_cast<double>(seq), type, body};
        jobs.apply(r);
        wfs.apply(r);
        journal.push_back(std::move(r));
    }
    Plan fragment;   // what the next decompose job "wrote"
    std::vector<WorkflowAction> step()
    {
        const WorkflowRecord& wf = *wfs.find("w-000001");
        const WorkStanding standing = tellWork(wf, journal);
        settings.work = &standing;
        auto acts = advance(wf, jobs, settings);
        settings.work = nullptr;
        std::string line = "{\"scenario\":\"" + gScenario + "\",\"pass\":" + std::to_string(gTrace[gScenario].size() + 1) + ",\"actions\":[";
        for (std::size_t i = 0; i < acts.size(); ++i) line += (i ? "," : "") + acts[i].toJson();
        line += "],\"items\":[";
        const auto items = itemStatuses(wf, jobs);
        for (std::size_t i = 0; i < items.size(); ++i) line += std::string{i ? "," : ""} + "{\"id\":\"" + items[i].id + "\",\"status\":\"" + items[i].status + "\",\"attempts\":" + std::to_string(items[i].attempts) + ",\"tier\":\"" + items[i].tier + "\"}";
        line += "],\"state\":\"" + std::string{toString(wf.state)} + "\"}";
        // A scenario that needs the kit snapshot runs in a real directory; the goldens name every run's directory "/sb".
        if (const std::string& dir = wf.spec.sandboxDir; dir != "/sb" && !dir.empty())
            for (auto at = line.find(dir); at != std::string::npos; at = line.find(dir, at + 3)) line.replace(at, dir.size(), "/sb");
        gTrace[gScenario].push_back(std::move(line));
        return acts;
    }
    // Apply actions the way the daemon does; returns ids of jobs started.
    std::vector<std::string> run(const std::vector<WorkflowAction>& acts)
    {
        std::vector<std::string> started;
        for (const auto& a : acts) {
            switch (a.kind) {
                case WorkflowAction::Kind::startJob: { const std::string id = jobs.nextId(); feed("jobSubmitted", journalbody::submitted(id, a.job)); started.push_back(id); break; }
                case WorkflowAction::Kind::recordDecision: feed("workflowDecision", wfbody::decision("w-000001", a.item, a.attempt, a.decisionAction, a.decisionTier, a.decisionJson)); break;
                case WorkflowAction::Kind::finish: feed("workflowFinished", wfbody::finished("w-000001", a.finalState, a.note)); break;
                case WorkflowAction::Kind::cancelJob: feed("jobCancelRequested", journalbody::cancelRequested(a.jobId, 1)); feed("jobFinished", journalbody::finished(a.jobId, 1, JobState::cancelled, "", "cancelled")); break;
                case WorkflowAction::Kind::loadPlan: break;
                case WorkflowAction::Kind::setStrategy: break;
                case WorkflowAction::Kind::reviseContract: {   // as the daemon does (without the kit snapshot check): the change the parent's job wrote
                    const WorkflowRecord& wf = *wfs.find("w-000001");
                    if (!wf.plan || !wf.plan->find(a.item)) break;
                    const auto change = contractChangeFromJson(readArtefact(wf.spec.sandboxDir, artefact::contract, {a.item, a.attempt}));
                    const auto refused = [&](const std::string& why) { feed("workflowAmendRejected", wfbody::amendRejected("w-000001", a.item, a.attempt, why)); };
                    if (!change || change->decision != "revised") { refused("declined"); break; }
                    const auto next = revisedPlan(*wf.plan, a.item, *change, ruledOnTests(wf.spec.sandboxDir, a.item, a.attempt, *change));
                    if (!next) { refused(next.error()); break; }
                    feed("workflowContractRevised", wfbody::contractRevised("w-000001", a.item, next->find(a.item)->rev, change->answer, "architect", *next));
                    break;
                }
                case WorkflowAction::Kind::settleBrief: {   // as the daemon does: ask once, or record the brief
                    const BriefStep step = nextBriefStep(*wfs.find("w-000001"), questions);
                    if (step.kind == BriefStep::Kind::ask) { RequestRecord r = step.request; r.id = "r-" + std::to_string(wfs.find("w-000001")->requests.size() + 1); feed("workflowRequestRaised", wfbody::requestRaised("w-000001", r)); }
                    else if (step.kind == BriefStep::Kind::brief) feed("workflowBriefed", wfbody::briefed("w-000001", step.brief.task, step.brief.executor, step.brief.toJson()));
                    else if (step.kind == BriefStep::Kind::error) feed("workflowFinished", wfbody::finished("w-000001", WorkflowState::failed, step.error));
                    break;
                }
                case WorkflowAction::Kind::raiseRequest: { RequestRecord r = a.request; r.id = "r-" + std::to_string(wfs.find("w-000001")->requests.size() + 1); feed("workflowRequestRaised", wfbody::requestRaised("w-000001", r)); break; }
                case WorkflowAction::Kind::answerRequest: feed("workflowRequestAnswered", wfbody::requestAnswered("w-000001", a.request.id, a.request.answer, "", "planner")); break;
                case WorkflowAction::Kind::sendDown: feed("workflowDecision", wfbody::decision("w-000001", "d2", 1, "disputed", "local", disputedDecision("d2", 1, "sent down", a.item))); break;  // the daemon picks the part; here always d2
                case WorkflowAction::Kind::addWaits: {   // as the daemon does
                    Plan next = *wfs.find("w-000001")->plan;
                    std::istringstream ids{a.note};
                    for (std::string dep; std::getline(ids, dep, ',');)
                        for (auto& item : next.items) if (item.id == a.item) item.deps.push_back(dep);
                    feed("workflowPlanWaits", wfbody::planAmended("w-000001", a.item, next));
                    break;
                }
                case WorkflowAction::Kind::setAside: (void)applySetAside(wfs.find("w-000001")->spec.sandboxDir, a.item, a.fromItem, a.attempt, a.note); break;
                case WorkflowAction::Kind::amendTests: (void)applyRulings(wfs.find("w-000001")->spec.sandboxDir, a.item, a.fromItem, a.attempt); break;
                case WorkflowAction::Kind::amendPlan: {
                    auto merged = Plan::amended(*wfs.find("w-000001")->plan, a.item, fragment);
                    if (merged) feed("workflowPlanAmended", wfbody::planAmended("w-000001", a.item, *merged));
                    else feed("workflowAmendRejected", wfbody::amendRejected("w-000001", a.item, a.attempt, merged.error()));
                    break;
                }
            }
        }
        return started;
    }
    void finishJob(const std::string& id, JobState s, const std::string& exitJson = "")
    {
        const JobRecord& job = *jobs.find(id);
        const bool failedKitGate = !rawGates && s == JobState::failed && job.spec.argv.size() > 1 && job.spec.argv[1] == "kit-gate";
        feed("jobFinished", journalbody::finished(id, job.run, s, failedKitGate ? withVerdict(exitJson) : exitJson, ""));
    }
    const JobRecord* job(const std::string& id) { return jobs.find(id); }
};

/// A plan for the rule engine's scenarios on the kit web/app@1: developers' items over files its fixture has references for, each judged by the engine
/// tests. Which kit it is does not matter to the rules; that every plan names one does.
inline Plan simPlan(std::vector<WorkItem> items)
{
    Plan p;
    p.task = "t";
    p.kit = "web/app@1";
    p.items = std::move(items);
    for (auto& it : p.items) { it.gate.tests = {"tests/eval.test.mjs"}; }
    return p;
}
inline Plan makePlan() { return simPlan({{"a", "A", "goal a", {"src/calc.js"}, {}, 1}, {"b", "B", "goal b", {"src/ui.js"}, {"a"}, 2}, {"c", "C", "goal c", {"style.css"}, {}, 1}}); }
inline Plan onePlan() { return simPlan({{"a", "A", "g", {"src/calc.js"}, {}, 1}}); }

inline Sim startSim(int maxLocal = 2, OffMachinePolicy fm = OffMachinePolicy::stub, bool ask = false, const LoopProcess& process = builtinProcess("standard"), bool llm = false)
{
    Sim s;
    s.settings.offMachine.policy = fm;
    WorkflowSpec spec;
    spec.task = "t";
    spec.sandboxDir = "/sb";
    spec.maxLocalAttempts = maxLocal;
    spec.ask = ask;
    spec.process = process;
    if (llm) { spec.agent = "llm"; spec.engines = {"e=http://127.0.0.1:9/v1"}; }
    s.submit(spec);
    return s;
}

/// Which test program owns a golden log, by the scenario's name: the stage scenarios (`process-*`, `stages-*`), the mend scenarios (`mend-*`), and the
/// engine's own (everything else). Every name has exactly one owner, so a stale log is always some program's failure.
inline std::string goldenOwner(const std::string& scenario)
{
    if (scenario.starts_with("loop-")) return "loop";
    if (scenario.starts_with("mend-")) return "mends";
    if (scenario.starts_with("process-") || scenario.starts_with("stages-")) return "stages";
    for (const std::string_view rules : {"happy-path", "ladder-small-item", "frontier-off", "divide-and-conquer", "cancel", "cancelled-job-keeps-its-attempt",
                                         "cancel-during-integration", "sections-on-cpp", "v-ascent", "requests", "governance-defer"})
        if (scenario == rules) return "rules";   // test_workflow.cpp; the exit-code scenarios of test_workflow_outcomes.cpp are "engine"
    return "engine";
}

/// The goldens: every scenario this program traced equals its recorded log line by line; no log owned by `owner` is stale; no scenario was traced under a
/// name another program owns.
inline void checkGoldens(const std::filesystem::path& dir, const std::string& owner)
{
    const bool write = std::getenv("SUB0SQUAD_WRITE_GOLDENS") != nullptr;
    if (write) std::filesystem::create_directories(dir);
    for (const auto& [name, lines] : gTrace) {
        if (goldenOwner(name) != owner) { std::fprintf(stderr, "scenario %s belongs to the '%s' program, not '%s'\n", name.c_str(), goldenOwner(name).c_str(), owner.c_str()); CHECK(false); continue; }
        const std::filesystem::path file = dir / (name + ".ndjson");
        if (write) { std::ofstream o(file, std::ios::trunc); for (const auto& l : lines) o << l << "\n"; continue; }
        std::ifstream in(file);
        CHECK(in.good());
        std::string line;
        std::size_t n = 0;
        for (; std::getline(in, line); ++n) {
            if (n >= lines.size() || line != lines[n]) { std::fprintf(stderr, "golden %s differs at pass %zu:\n  recorded: %s\n  now:      %s\n", name.c_str(), n + 1, line.c_str(), n < lines.size() ? lines[n].c_str() : "(no such pass)"); CHECK(false); break; }
        }
        if (in.eof() && n != lines.size()) { std::fprintf(stderr, "golden %s has %zu pass(es), the scenario now has %zu\n", name.c_str(), n, lines.size()); CHECK(false); }
    }
    if (!write && std::filesystem::exists(dir))
        for (const auto& e : std::filesystem::directory_iterator(dir)) {
            const std::string name = e.path().stem().string();
            if (goldenOwner(name) == owner && !gTrace.count(name)) { std::fprintf(stderr, "stale golden %s\n", e.path().filename().string().c_str()); CHECK(false); }
        }
}
