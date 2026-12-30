// process-2, the node loop as data (docs/architecture/loop-core.md sections 5.1, 8 and 9). Pinned here: the seven built-in files (embedded, parsed once,
// round-tripping byte for byte), every shape of process the stage tests build, every key rule of the format (unknown keys, step order, moves, predicates that read a
// later step, taken names, ranges, cross rules), `set`, `removeStep` and `parameterPaths` (all or nothing), the registry of user files (a file of an earlier schema is
// refused), and the ladder as an ordered list of moves (names, switches, lacks). How the ladder decides is in test_policy.
#include "check.hpp"
#include "sub0squad/loop_process.hpp"
#include "sub0squad/moves.hpp"
#include "sub0squad/registry_files.hpp"
#include "sub0squad/workflow_jobs.hpp"

#include <algorithm>
#include <fstream>
#include <functional>
#include <sstream>

using namespace sub0squad;
namespace fs = std::filesystem;

static std::string slurp(const fs::path& p) { std::ifstream in(p, std::ios::binary); std::stringstream ss; ss << in.rdbuf(); return ss.str(); }
static bool contains(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }
static std::string errorOf(const std::string& json) { auto p = LoopProcess::fromJson(json); return p ? std::string{"(parsed)"} : p.error(); }
/// `text` with the first `from` replaced; the replacement must exist, or the test would pass for the wrong reason.
static std::string with(std::string text, const std::string& from, const std::string& to)
{
    const auto at = text.find(from);
    CHECK(at != std::string::npos);
    if (at != std::string::npos) text.replace(at, from.size(), to);
    return text;
}
static const LoopProcess& builtin(const char* name)
{
    for (const LoopProcess& p : builtinProcesses()) if (p.name == name) return p;
    std::fprintf(stderr, "no built-in process '%s'\n", name);
    std::exit(2);
}
static LoopProcess standard() { return builtin("standard"); }
static std::string standardJson() { return standard().toJson(); }

static void builtins()
{
    // Seven, in registry order, valid, distinct, and each round-trips through its own JSON.
    std::vector<std::string> names;
    for (const LoopProcess& p : builtinProcesses()) names.push_back(p.name);
    CHECK_EQ(names, (std::vector<std::string>{"standard", "sections", "reviewed", "planned", "clarified", "designed", "iterative", "adaptive", "full-polish"}));
    for (const LoopProcess& p : builtinProcesses()) {
        CHECK_EQ(p.validate(), std::string(""));
        CHECK_EQ(p.version, 2);
        auto back = LoopProcess::fromJson(p.toJson());
        CHECK(back.has_value() && *back == p);
        if (back) CHECK_EQ(back->toJson(), p.toJson());
        // The embedded file is the file in the repository, which is the process written out again.
        const fs::path path = fs::path{SUB0SQUAD_REGISTRY_DIR} / "processes" / (p.name + "@2.json");
        CHECK(fs::exists(path));
        CHECK_EQ(slurp(path), p.toJson() + "\n");
        CHECK(!contains(slurp(path), "\r"));
    }
    // What the standard process means, spelled out (the goldens hold the engine to it from step 6).
    const LoopProcess s = standard();
    CHECK(s.root.size() == 2 && s.delegate.has_value() && s.producesPlan());
    CHECK(s.root[0].name == "plan" && s.root[0].stage == LoopStage::shape && s.root[0].when == "always" && s.root[0].done == "plan.present" && s.root[0].job.tool == "mock-planner");
    CHECK(s.root[1].name == "integrate" && s.root[1].stage == LoopStage::integrate && s.root[1].when == "stage.build.done && !requests.openBlocking" && s.root[1].job.tool == "kit:integrate");
    CHECK(s.delegate->name == "build" && s.delegate->when == "stage.plan.done" && s.delegate->done == "nodes.all(accepted)" && s.delegate->maxDepth == 2);
    CHECK(s.decide.moves == allMoves() && s.decide.strategies == (std::vector<std::string>{"think", "engine"}) && !s.decide.requests && !s.decide.arbitrator);
    CHECK(s.budget.leafPasses == 10 && s.budget.branchPasses == 4 && s.budget.rootPasses == 1 && s.budget.ceiling == 0 && s.budget.tokens == 0 && s.budget.costUnits == 0);
    CHECK(s.critique.reviewer == "none" && s.critique.scope == "off" && s.acceptance.statements == "off" && s.acceptance.reviewer == "none");
    CHECK(s.stop.converged == 0 && s.stop.oscillation == 0 && !s.stop.diminishing && s.lostJob == "rerun");
    CHECK(s.wall.agentLlm == 10800 && s.wall.gate == 120 && s.wall.reviewLlm == 1800);
    CHECK(s.mayNarrow == (std::vector<std::string>{"budget"}));
    // The others are the standard process and a difference each.
    const LoopProcess& sections = builtin("sections");
    CHECK(sections.author.codeExecutor == "fork" && sections.author.testsExecutor == "canvas" && std::find(sections.decide.moves.begin(), sections.decide.moves.end(), Move::divide) == sections.decide.moves.end());
    CHECK(lacksOf(sections.decide.moves) == (std::vector<std::string>{"decompose"}));
    CHECK(builtin("reviewed").root.size() == 3 && builtin("reviewed").root[2].name == "review" && builtin("reviewed").root[2].job.tool == "qa" && builtin("reviewed").root[2].job.step == "qa");
    const LoopProcess& clarified = builtin("clarified");
    CHECK(clarified.root.size() == 3 && clarified.root[0].stage == LoopStage::frame && clarified.root[0].job.accept == "brief" && clarified.root[0].done == "brief.present" && clarified.root[1].when == "stage.clarify.done");
    CHECK(builtin("planned").root[0].job.tool == "llm-planner" && builtin("planned").root[0].job.tier == "local" && builtin("planned").root[0].job.retries == 2);
    const LoopProcess& designed = builtin("designed");
    CHECK(designed.root.size() == 3 && designed.root[0].name == "design" && designed.root[1].when == "stage.design.done" && designed.root[1].job.args.back() == "--design");
    // `iterative` is `planned` with the loop's settings switched on (section 8 of the design) and nothing else.
    {
        LoopProcess planned = builtin("planned");
        const LoopProcess& it = builtin("iterative");
        planned.name = it.name; planned.description = it.description;
        planned.delegate->maxDepth = 4;
        planned.decide.requests = planned.decide.arbitrator = true;
        planned.critique = {"independent", {"other-engine", "fresh-context", "mechanical"}, "node.complexity <= 1 && !node.delegates", "echo", 1};
        planned.budget.leafPasses = 3; planned.budget.ceiling = 5; planned.budget.estimateFactor = 6;
        planned.stop = {2, 2, true};
        planned.acceptance = {"required", "not-author"};
        CHECK(planned == it);
        CHECK(it.decide.moves == allMoves() && it.budget.branchPasses == 4 && it.budget.reservePercent == 20 && it.critique.panel == 1);
    }
}

static void shapes()
{
    // Custom parameters: the switches are the moves, the strategies and requests are the lists and flags, the rounds the branch's passes, the walls the walls.
    {
        LoopProcess p = standard();
        p.name = "mine"; p.version = 3;
        p.decide.moves.erase(std::remove_if(p.decide.moves.begin(), p.decide.moves.end(), [](Move m) { return m == Move::escalate || m == Move::rearchitect || m == Move::interfaceGap || m == Move::nearPassRetry; }), p.decide.moves.end());
        p.decide.strategies.clear();
        CHECK(p.set("decide.requests", "true").has_value() && p.set("budget.passes.branch", "6").has_value());
        CHECK(p.set("wallSeconds.gate", "45").has_value() && p.set("author.executor.code", "canvas").has_value() && p.set("author.thrashControl", "false").has_value());
        CHECK(p.set("plan.job.wallSeconds", "33").has_value() && p.set("integrate.job.wallSeconds", "77").has_value());
        CHECK_EQ(p.validate(), std::string(""));
        CHECK(p.decide.strategies.empty() && p.decide.requests && p.budget.branchPasses == 6 && p.wall.gate == 45 && p.author.codeExecutor == "canvas" && !p.author.thrashControl);
        CHECK(p.root[0].job.wallSeconds == 33 && p.root[1].job.wallSeconds == 77);
        CHECK(lacksOf(p.decide.moves) == (std::vector<std::string>{"rearchitect", "escalate"}));
        auto again = LoopProcess::fromJson(p.toJson());
        CHECK(again.has_value() && *again == p);
    }
    // No integration: the nodes are the result.
    {
        LoopProcess p = standard();
        CHECK(p.removeStep("integrate").has_value());
        CHECK(p.root.size() == 1 && p.delegate.has_value() && p.validate().empty());
    }
    // Jobs only: no plan, no delegate; a step waiting for the one before it keeps its predicate.
    {
        auto p = LoopProcess::fromJson("{\"schema\":\"process-2\",\"name\":\"two-jobs\",\"root\":["
                                       "{\"name\":\"first\",\"stage\":\"frame\",\"job\":{\"step\":\"lint\",\"label\":\"the lint\",\"tool\":\"plan-lint\",\"args\":[\"/sb/a.json\"],\"retries\":2,\"wallSeconds\":30}},"
                                       "{\"name\":\"second\",\"stage\":\"shape\",\"when\":\"stage.first.done && job(lint).tries >= 2\",\"job\":{\"step\":\"scan\",\"tool\":\"qa\",\"args\":[\"/sb\"]}}]}");
        CHECK(p.has_value());
        if (p) {
            CHECK(!p->delegate && p->root.size() == 2 && p->root[0].stage == LoopStage::frame && p->root[1].stage == LoopStage::shape && !p->producesPlan());
            CHECK(p->root[1].when == "stage.first.done && job(lint).tries >= 2" && p->root[1].done == "job(scan).succeeded" && p->root[0].job.label == "the lint");
        }
    }
    // Integration with no plan at all: the tool needs a plan, but nothing builds one, so there is no delegate to precede it.
    {
        auto p = LoopProcess::fromJson("{\"schema\":\"process-2\",\"name\":\"early\",\"root\":[{\"name\":\"integrate\",\"stage\":\"integrate\",\"job\":{\"step\":\"integrator\",\"tool\":\"kit:integrate\"}}]}");
        CHECK(p.has_value() && p->root.size() == 1 && p->root[0].stage == LoopStage::integrate && !p->delegate);
    }
    // A single planner step (the lease test's process).
    {
        auto p = LoopProcess::fromJson("{\"schema\":\"process-2\",\"name\":\"lease-plan\",\"root\":[{\"name\":\"plan\",\"stage\":\"shape\",\"job\":{\"step\":\"planner\",\"tool\":\"llm-planner\"}}]}");
        CHECK(p.has_value() && p->root.size() == 1 && p->root[0].stage == LoopStage::shape);
    }
    // A step that reads one that comes after it is refused, naming it.
    {
        LoopProcess order = builtin("clarified");   // the frame step after the shape step that waits for it
        std::swap(order.root[0], order.root[1]);
        CHECK(contains(order.validate(), "clarify"));
    }
}

static void formatRules()
{
    const std::string base = standardJson();
    CHECK_EQ(errorOf(base), std::string("(parsed)"));
    // The file as a whole.
    CHECK(contains(errorOf("not json"), "bad process"));
    CHECK(contains(errorOf("{\"name\":\"x\"}"), "needs \"schema\": \"process-2\""));
    CHECK(contains(errorOf("{\"schema\":\"process-1\"}"), "process-1 is retired: write process-2"));
    CHECK(contains(errorOf("{\"schema\":\"process-2\",\"name\":\"x\"}"), "needs at least one root step or a delegate block"));
    CHECK(contains(errorOf(with(base, "\"name\":\"standard\"", "\"name\":\"Bad Name\"")), "must be 1 to 40 characters"));
    CHECK(contains(errorOf(with(base, "\"version\":2", "\"version\":0")), "version must be 1..1000"));
    // An unknown key is named, whatever its depth, and an empty block that is not one of the format's is too.
    CHECK(contains(errorOf(with(base, "\"schema\"", "\"bogus\":1,\"schema\"")), "unknown key 'bogus' (a process has: schema, name, version, description, root, delegate,"));
    CHECK(contains(errorOf(with(base, "\"critique\":{\"reviewer\"", "\"critique\":{\"reviewr\"")), "unknown key 'critique.reviewr' (critique has:"));
    CHECK(contains(errorOf(with(base, "\"maxDepth\"", "\"maxDeph\"")), "unknown key 'delegate.maxDeph'"));
    CHECK(contains(errorOf(with(base, "\"stop\":{", "\"leaf\":{},\"stop\":{")), "unknown key 'leaf'"));
    CHECK(contains(errorOf(with(base, "\"step\":\"planner\"", "\"stp\":\"planner\"")), "step 'plan': unknown key 'job.stp' (a root step has: name, stage, when, done, job.step,"));
    CHECK(contains(errorOf(with(base, "\"stage\":\"shape\"", "\"stage\":\"critique\"")), "step 'plan': stage 'critique' must be frame, shape or integrate"));
    CHECK(contains(errorOf(with(base, "\"retries\":1", "\"retries\":\"one\"")), "step 'plan': 'job.retries' must be a number"));
    CHECK(contains(errorOf(with(base, "\"retries\":1", "\"retries\":1.5")), "'job.retries' must be a whole number"));
    CHECK(contains(errorOf(with(base, "\"requests\":false", "\"requests\":1")), "'decide.requests' must be true or false"));
    CHECK(contains(errorOf(with(base, "\"reviewer\":\"none\",\"fallback\"", "\"reviewer\":3,\"fallback\"")), "'critique.reviewer' must be a string"));
    CHECK(contains(errorOf(with(base, "\"fallback\":[]", "\"fallback\":\"mechanical\"")), "'critique.fallback' must be a list of strings"));
    CHECK(contains(errorOf(with(base, "\"fallback\":[]", "\"fallback\":[1]")), "'critique.fallback' must be a list of strings"));
    CHECK(contains(errorOf(with(base, "\"process\":\"inherit\"", "\"process\":\"own\"")), "'child.process' must be \"inherit\""));
    CHECK(contains(errorOf(with(base, "\"costUnits\":0", "\"costUnits\":-1")), "budget.costUnits must be"));
    // A file may leave out what it does not change; a step's label and done follow its job.
    {
        auto minimal = LoopProcess::fromJson("{\"schema\":\"process-2\",\"name\":\"min\",\"root\":[{\"name\":\"plan\",\"stage\":\"shape\",\"job\":{\"step\":\"planner\",\"tool\":\"mock-planner\",\"accept\":\"plan\"}},"
                                             "{\"name\":\"ask\",\"stage\":\"frame\",\"job\":{\"step\":\"asker\",\"tool\":\"plan-questions\",\"accept\":\"brief\"}}],\"delegate\":{}}");
        CHECK(!minimal.has_value() && contains(minimal.error(), "comes after a step of stage 'shape'"));
        auto ok = LoopProcess::fromJson("{\"schema\":\"process-2\",\"name\":\"min\",\"root\":[{\"name\":\"ask\",\"stage\":\"frame\",\"job\":{\"step\":\"asker\",\"tool\":\"plan-questions\",\"accept\":\"brief\"}},"
                                        "{\"name\":\"plan\",\"stage\":\"shape\",\"job\":{\"step\":\"planner\",\"tool\":\"mock-planner\",\"accept\":\"plan\"}},"
                                        "{\"name\":\"scan\",\"stage\":\"integrate\",\"job\":{\"step\":\"scanner\",\"tool\":\"qa\"}}],\"delegate\":{}}");
        CHECK(ok.has_value());
        if (ok) {
            CHECK(ok->root[0].done == "brief.present" && ok->root[1].done == "plan.present" && ok->root[2].done == "job(scanner).succeeded" && ok->root[2].job.label == "scanner" && ok->root[2].when == "always");
            CHECK(ok->delegate.has_value() && ok->delegate->name == "build" && ok->delegate->maxDepth == 2 && ok->decide.moves == allMoves() && ok->budget.leafPasses == 10 && ok->producesPlan());
        }
    }
    // The steps: order, names, predicates, jobs.
    {
        LoopProcess p = standard();
        p.root[1].stage = LoopStage::frame;
        CHECK(contains(p.validate(), "step 'integrate': stage 'frame' comes after a step of stage 'shape': the steps are ordered frame, shape, integrate"));
        p = standard();
        p.root[0].stage = LoopStage::decide;
        CHECK(contains(p.validate(), "step 'plan': stage 'decide' must be frame, shape or integrate (the others are the engine's)"));
        p = standard();
        p.root[1].name = "plan";
        CHECK(contains(p.validate(), "step 'plan': the name is used twice"));
        p = standard();
        p.root[1].job.step = "planner";
        CHECK(contains(p.validate(), "step 'integrate': job.step 'planner' is also the step of 'plan'"));
        p = standard();
        p.root[0].name = "author";
        CHECK(contains(p.validate(), "the name 'author' must be 1 to 40 characters of a-z, 0-9 and '-', and not a key of the file"));
        p = standard();
        p.delegate->name = "plan";
        CHECK(contains(p.validate(), "delegate: the name 'plan' is also the name of a root step"));
        for (const char* taken : {"agent", "gate", "decompose", "rearchitect", "answer", "review", "arbitrate", "revise", "regate"}) {
            p = standard();
            p.root[1].job.step = taken;
            CHECK(contains(p.validate(), "pick another name"));
        }
        p = standard();
        p.root[0].job.tool = "rm";
        CHECK(contains(p.validate(), "job.tool 'rm' is not a registered stage tool"));
        p = standard();
        p.root[0].job.args.push_back("${home}/x");
        CHECK(contains(p.validate(), "'${home}' is not a placeholder"));
        p = standard();
        p.root[0].job.tier = "frontier";
        CHECK(contains(p.validate(), "job.tier 'frontier' must be stub or local"));
        p = standard();
        p.root.clear();
        p.root.resize(65);
        CHECK(contains(p.validate(), "at most 64 root steps"));
        p = standard();
        p.root[0].when = "stage.integrate.done";                               // a step reads only the steps before it: no cycles
        CHECK(contains(p.validate(), "step 'plan': when \"stage.integrate.done\": column 7: 'integrate' is not an earlier stage"));
        p = standard();
        p.root[1].when = "stage.build.done && stage.plan.done";                 // the delegate block and every step before it may be read
        CHECK_EQ(p.validate(), std::string(""));
        p = standard();
        p.root[0].when = "stage.build.done";                                    // ... but the delegate block comes after the frame and shape steps
        CHECK(contains(p.validate(), "'build' is not an earlier stage"));
        p = standard();
        p.delegate->when = "stage.integrate.done";
        CHECK(contains(p.validate(), "delegate: when \"stage.integrate.done\""));
        p = standard();
        p.delegate->done = "nodes.all(finished)";
        CHECK(contains(p.validate(), "delegate: done \"nodes.all(finished)\": column 11: 'finished' is not a node state"));
        p = standard();
        p.root[1].when = "job(reviewer).succeeded";
        CHECK(contains(p.validate(), "'reviewer' is not the step of a job stage"));
        p = standard();
        p.root[0].done = "node.root && node.pass == 0 && budget.left(tokens) > 10 && children.all(accepted)";   // node facts are in scope in a root step
        CHECK_EQ(p.validate(), std::string(""));
        p.root[0].done = "node.nothing";
        CHECK(contains(p.validate(), "'node' has '.root', '.delegates', '.held', '.pass', '.depth' and '.complexity'"));
        p = standard();
        p.delegate->maxDepth = 65;
        CHECK(contains(p.validate(), "delegate: maxDepth must be 1..64, not 65"));
        p.delegate.reset();                                                      // a process of jobs only (it still needs its steps to read no delegate)
        CHECK(contains(p.validate(), "'build' is not an earlier stage"));
        p.root.pop_back();
        CHECK_EQ(p.validate(), std::string(""));
    }
    // trivialWhen is a predicate over node facts alone.
    {
        LoopProcess p = standard();
        p.critique.trivialWhen = "node.complexity <= 1 && !node.delegates && contract.rev == 1 && critique.now == 0";
        CHECK_EQ(p.validate(), std::string(""));
        p.critique.trivialWhen = "stage.plan.done";
        CHECK(contains(p.validate(), "critique.trivialWhen \"stage.plan.done\": column 7: 'plan' is not an earlier stage"));
        p.critique.trivialWhen = "node.complexity";
        CHECK(contains(p.validate(), "a predicate is a condition, not a number"));
    }
    // The moves.
    {
        LoopProcess p = standard();
        CHECK(contains(errorOf(with(base, "\"pause-harness\"", "\"pause-everything\"")), "'decide.moves': 'pause-everything' is not a move (the moves are: pause-harness, failover-provider, budget-spent,"));
        p.decide.moves.erase(p.decide.moves.begin());
        CHECK(contains(p.validate(), "decide.moves must start with pause-harness, failover-provider, budget-spent, in that order"));
        p = standard();
        std::swap(p.decide.moves[1], p.decide.moves[2]);
        CHECK(contains(p.validate(), "decide.moves must start with"));
        p = standard();
        p.decide.moves.push_back(Move::escalate);
        CHECK(contains(p.validate(), "decide.moves: 'escalate' is listed twice"));
        p = standard();
        p.decide.moves.erase(std::find(p.decide.moves.begin(), p.decide.moves.end(), Move::retry));
        CHECK(contains(p.validate(), "decide.moves must hold retry"));
        p = standard();
        p.decide.moves = {Move::pauseHarness, Move::failoverProvider, Move::budgetSpent, Move::retry};   // a ladder of one rung is a process too
        CHECK_EQ(p.validate(), std::string(""));
        p.decide.strategies = {"think", "think"};
        CHECK(contains(p.validate(), "decide.strategies: 'think' is listed twice"));
        p.decide.strategies = {"pray"};
        CHECK(contains(p.validate(), "decide.strategies: 'pray' is not one of think, engine"));
    }
    // Budgets and the other numbers.
    {
        const auto bad = [](const std::function<void(LoopProcess&)>& edit, const char* why) {
            LoopProcess p = standard();
            edit(p);
            const std::string problem = p.validate();
            if (!contains(problem, why)) std::fprintf(stderr, "expected '%s', got '%s'\n", why, problem.c_str());
            CHECK(contains(problem, why));
        };
        bad([](LoopProcess& p) { p.budget.leafPasses = 0; }, "budget.passes.leaf must be 1..100, not 0");
        bad([](LoopProcess& p) { p.budget.leafPasses = 101; }, "budget.passes.leaf must be 1..100, not 101");
        bad([](LoopProcess& p) { p.budget.branchPasses = 101; }, "budget.passes.branch must be 1..100, not 101");
        bad([](LoopProcess& p) { p.budget.rootPasses = 21; }, "budget.passes.root must be 1..20, not 21");
        bad([](LoopProcess& p) { p.budget.ceiling = 101; }, "budget.passes.ceiling must be 0..100, not 101");
        bad([](LoopProcess& p) { p.budget.ceiling = 10; }, "budget.passes.ceiling must be 0 (none) or more than budget.passes.leaf, not 10");
        bad([](LoopProcess& p) { p.budget.tokens = -1; }, "budget.tokens must be 0..");
        bad([](LoopProcess& p) { p.budget.costUnits = -0.5; }, "budget.costUnits must be");
        bad([](LoopProcess& p) { p.budget.wallSeconds = -1; }, "budget.wallSeconds must be 0..");
        bad([](LoopProcess& p) { p.budget.reservePercent = 51; }, "budget.reservePercent must be 0..50, not 51");
        bad([](LoopProcess& p) { p.budget.estimateFactor = 21; }, "budget.estimateFactor must be 0..20, not 21");
        bad([](LoopProcess& p) { p.stop.converged = 6; }, "stop.converged must be 0..5, not 6");
        bad([](LoopProcess& p) { p.stop.oscillation = -1; }, "stop.oscillation must be 0..5, not -1");
        bad([](LoopProcess& p) { p.wall.gate = 5; }, "wallSeconds.gate must be 10..3600, not 5");
        bad([](LoopProcess& p) { p.wall.reviewLlm = 59; }, "wallSeconds.reviewLlm must be 60..86400, not 59");
        bad([](LoopProcess& p) { p.author.codeExecutor = "swarm"; }, "author.executor.code 'swarm' must be session, canvas or fork");
        bad([](LoopProcess& p) { p.author.testsExecutor = "fork"; }, "a test file has no sections to fork");
        bad([](LoopProcess& p) { p.author.mendsDisabled = {"Bad Name"}; }, "is not a mend name");
        bad([](LoopProcess& p) { p.critique.reviewer = "loud"; }, "critique.reviewer 'loud' must be one of none, independent");
        bad([](LoopProcess& p) { p.critique.scope = "everything"; }, "critique.scope 'everything' must be one of off, echo, reviewed");
        bad([](LoopProcess& p) { p.critique.panel = 3; }, "critique.panel must be 1..2, not 3");
        bad([](LoopProcess& p) { p.critique.fallback = {"telepathy"}; }, "critique.fallback: 'telepathy' is not one of other-engine, fresh-context, mechanical");
        bad([](LoopProcess& p) { p.acceptance.statements = "maybe"; }, "acceptance.statements 'maybe' must be one of off, required");
        bad([](LoopProcess& p) { p.lostJob = "forget"; }, "resume.lostJob 'forget' must be one of attempt, rerun");
        bad([](LoopProcess& p) { p.mayNarrow = {"process"}; }, "child.mayNarrow: 'process' is not one of budget");
        // the rules between settings: a review that cannot happen is refused, not silently skipped
        bad([](LoopProcess& p) { p.critique.reviewer = "independent"; }, "critique.reviewer 'independent' needs critique.fallback");
        bad([](LoopProcess& p) { p.critique.scope = "reviewed"; }, "critique.scope 'reviewed' needs critique.reviewer 'independent'");
        bad([](LoopProcess& p) { p.acceptance.reviewer = "not-author"; }, "acceptance.reviewer 'not-author' needs critique.reviewer 'independent'");
        bad([](LoopProcess& p) { p.critique.panel = 2; }, "critique.panel 2 needs critique.reviewer 'independent'");
        bad([](LoopProcess& p) { p = builtin("iterative"); p.critique.panel = 2; p.decide.arbitrator = false; }, "critique.panel 2 needs decide.arbitrator");
        bad([](LoopProcess& p) { p = builtin("iterative"); p.critique.trivialWhen = "node.complexity <="; }, "critique.trivialWhen");
        { LoopProcess p = builtin("iterative"); p.critique.panel = 2; CHECK_EQ(p.validate(), std::string("")); }
    }
}

static void editing()
{
    // set(): `STEP.PARAMETER`, typed, lists as comma-separated text, all or nothing.
    LoopProcess p = standard();
    CHECK(p.set("plan.job.retries", "0").has_value() && p.step("plan")->job.retries == 0);
    CHECK(p.set("integrate.when", "stage.build.done").has_value() && p.step("integrate")->when == "stage.build.done");
    CHECK(p.set("delegate.maxDepth", "4").has_value() && p.delegate->maxDepth == 4);
    CHECK(!p.toJson().contains("flexibleDivision"));
    CHECK(p.set("delegate.flexibleDivision", "true").has_value() && p.delegate->flexibleDivision);
    const auto flexible = LoopProcess::fromJson(p.toJson());
    CHECK(flexible && flexible->delegate && flexible->delegate->flexibleDivision);
    WorkflowRecord wf;
    wf.id = "w"; wf.spec.process = p;
    WorkflowSettings settings{.exe = "/bin/sub0squad"};
    WorkItem part; part.id = "part";
    const auto job = architectJob(wf, settings, part, 2, "decompose", p.wall);
    CHECK(job && std::ranges::find(job->argv, "--flexible-division") != job->argv.end());
    CHECK(!p.set("delegate.flexibleDivision", "perhaps").has_value());
    CHECK(p.set("delegate.flexibleDivision", "false").has_value() && !p.toJson().contains("flexibleDivision"));
    wf.spec.process = p;
    const auto ordinary = architectJob(wf, settings, part, 2, "decompose", p.wall);
    CHECK(ordinary && std::ranges::find(ordinary->argv, "--flexible-division") == ordinary->argv.end());
    CHECK(p.set("author.executor.code", "fork").has_value() && p.author.codeExecutor == "fork");
    CHECK(p.set("author.thrashControl", "false").has_value() && !p.author.thrashControl);
    CHECK(p.set("critique.reviewer", "independent").error().find("needs critique.fallback") != std::string::npos);
    CHECK(p.set("critique.fallback", "other-engine, fresh-context").has_value() && p.critique.fallback == (std::vector<std::string>{"other-engine", "fresh-context"}));
    CHECK(p.set("critique.reviewer", "independent").has_value() && p.critique.reviewer == "independent");
    CHECK(p.set("critique.trivialWhen", "node.complexity <= 2").has_value());
    CHECK(p.set("budget.passes.leaf", "3").has_value() && p.budget.leafPasses == 3);
    CHECK(p.set("budget.tokens", "200000").has_value() && p.budget.tokens == 200000);
    CHECK(p.set("budget.costUnits", "1.5").has_value() && p.budget.costUnits == 1.5);
    CHECK(p.set("stop.diminishing", "true").has_value() && p.stop.diminishing);
    CHECK(p.set("wallSeconds.gate", "45").has_value() && p.wall.gate == 45);
    CHECK(p.set("decide.moves", "pause-harness,failover-provider,budget-spent,retry,rearchitect").has_value() && p.decide.moves.size() == 5 && p.decide.moves[4] == Move::rearchitect);
    CHECK(p.set("child.mayNarrow", "").has_value() && p.mayNarrow.empty());
    CHECK(p.set("description", "my words").has_value() && p.description == "my words");
    auto roundTrip = LoopProcess::fromJson(p.toJson());
    CHECK(roundTrip.has_value() && *roundTrip == p);   // 1.5 cost units and the five moves survive a file
    const LoopProcess before = p;
    CHECK(contains(p.set("nothing.here", "1").error(), "no parameter 'nothing.here' (this process has: plan.when,"));
    CHECK(contains(p.set("review.job.retries", "1").error(), "no parameter"));                // no such step
    CHECK(contains(p.set("plan.job.args", "x").error(), "no parameter"));                     // arguments are edited in the file
    CHECK(contains(p.set("child.process", "own").error(), "no parameter"));                   // a constant of the format
    CHECK(contains(p.set("plan.stage", "frame").error(), "no parameter"));                    // so is a step's place
    CHECK(contains(p.set("stop.diminishing", "maybe").error(), "must be true or false, not 'maybe'"));
    CHECK(contains(p.set("budget.passes.leaf", "many").error(), "must be a number, not 'many'"));
    CHECK(contains(p.set("budget.passes.leaf", "2.5").error(), "must be a whole number, not '2.5'"));
    CHECK(contains(p.set("budget.passes.leaf", "101").error(), "must be 1..100"));
    CHECK(contains(p.set("decide.moves", "retry,teleport").error(), "'teleport' is not a move"));
    CHECK(contains(p.set("decide.moves", "").error(), "decide.moves must start with"));
    CHECK(contains(p.set("integrate.when", "stage.review.done").error(), "'review' is not an earlier stage"));
    CHECK(contains(p.set("integrate.job.step", "planner").error(), "is also the step of 'plan'"));
    CHECK(contains(p.set("critique.reviewer", "loud").error(), "must be one of none, independent"));
    CHECK(p == before);   // none of the refused sets changed anything
    LoopProcess jobsOnly = standard();
    jobsOnly.delegate.reset();
    jobsOnly.root.pop_back();
    CHECK(contains(jobsOnly.set("delegate.maxDepth", "3").error(), "no parameter"));
    {   // the `findings` block: unwritten at its defaults, one of the words it takes, read back as written, and handed on as one argument
        LoopProcess f = standard();
        const std::string plain = f.toJson();
        CHECK(!contains(plain, "\"findings\"") && f.findings.toArg().empty());
        CHECK(contains(f.set("findings.carry", "always").error(), "must be one of none, localised") && f == standard());
        CHECK(f.set("findings.carry", "localised") && f.set("findings.revise", "edits") && f.findings.carries() && f.findings.edits() && !f.findings.changedOnly());
        const auto back = LoopProcess::fromJson(f.toJson());
        CHECK(back && *back == f && contains(f.toJson(), "\"findings\":{\"revise\":\"edits\",\"carry\":\"localised\"}"));
        const auto arg = FindingPolicy::fromArg(f.findings.toArg());
        CHECK(f.findings.toArg() == "revise=edits,carry=localised" && arg && *arg == f.findings);
        CHECK(!FindingPolicy::fromArg("carry") && !FindingPolicy::fromArg("carried=none") && !FindingPolicy::fromArg("review=half") && *FindingPolicy::fromArg("") == FindingPolicy{});
        CHECK(f.set("findings.carry", "none") && f.set("findings.revise", "cards") && f.toJson() == plain);
        CHECK(!f.findings.showsIds() && f.set("findings.showIds", "on") && f.findings.showsIds() && f.findings.toArg() == "showIds=on" && f.set("findings.showIds", "off") && f.toJson() == plain);
        CHECK(contains(f.set("context.ask", "some").error(), "must be one of current, all") && contains(f.set("context.index", "all").error(), "context.index") && f == standard());   // the `context` block, the same
        CHECK(f.set("context.ask", "all") && f.context.everyRoleAsks() && f.context.toArg() == "ask=all" && contains(f.toJson(), "\"context\":{\"ask\":\"all\"}"));
        const auto asks = LoopProcess::fromJson(f.toJson());
        CHECK(asks && *asks == f && *ContextPolicy::fromArg("ask=all") == f.context && !ContextPolicy::fromArg("ask=none") && *ContextPolicy::fromArg("") == ContextPolicy{});
        CHECK(f.set("context.ask", "current") && f.toJson() == plain);
        CHECK(contains(f.set("trial.setup", "all").error(), "must be one of own, shared") && f.set("trial.setup", "shared") && f.trial.mayShare() && contains(f.toJson(), "\"trial\":{\"setup\":\"shared\"}"));   // the `trial` block, the same
        CHECK(LoopProcess::fromJson(f.toJson()) == f && *TrialPolicy::fromArg("setup=shared") == f.trial && !TrialPolicy::fromArg("setup=none") && *TrialPolicy::fromArg("") == TrialPolicy{});
        CHECK(f.set("trial.setup", "own") && f.toJson() == plain);
    }
    // parameterPaths: every settable parameter in file order, steps first; none is a list that holds commas or a constant.
    {
        const auto paths = standard().parameterPaths();
        CHECK(paths.front() == "plan.when" && paths.back() == "child.mayNarrow");
        CHECK(std::find(paths.begin(), paths.end(), "plan.job.args") == paths.end() && std::find(paths.begin(), paths.end(), "child.process") == paths.end());
        for (const char* path : {"plan.job.wallSeconds", "integrate.done", "delegate.maxDepth", "author.executor.code", "critique.reviewer", "critique.trivialWhen", "decide.moves", "budget.passes.leaf",
                                 "budget.tokens", "budget.costUnits", "stop.converged", "wallSeconds.gate", "resume.lostJob"})
            CHECK(std::find(paths.begin(), paths.end(), path) != paths.end());
        const std::string json = standardJson();
        for (const auto& path : paths) {
            const bool written = contains(json, ("\"" + path.substr(path.rfind('.') + 1) + "\":").c_str());
            CHECK((path == "delegate.flexibleDivision" || path.starts_with("findings.") || path.starts_with("context.") || path.starts_with("trial.") || path == "wallSeconds.gateBudget" || path == "wallSeconds.gateMax") ? !written : written);   // an optional disabled capability keeps the original default bytes
        }
    }
    // removeStep(): a step nothing reads can go; one a later predicate reads cannot (the error is the reader's); the delegate block goes by its name.
    {
        LoopProcess r = standard();
        const LoopProcess keep = r;
        CHECK(contains(r.removeStep("plan").error(), "without step 'plan': delegate: when \"stage.plan.done\""));
        CHECK(contains(r.removeStep("build").error(), "without step 'build': step 'integrate': when"));
        CHECK(contains(r.removeStep("nowhere").error(), "no step 'nowhere'"));
        CHECK(r == keep);
        CHECK(r.removeStep("integrate").has_value() && r.root.size() == 1);
        LoopProcess rev = builtin("reviewed");
        CHECK(rev.removeStep("review").has_value());
        rev.name = "standard"; rev.description = keep.description;
        CHECK(rev == keep);
    }
}

static void registry()
{
    const fs::path dir = makeTempDir("loop-process-registry");
    CHECK(findProcess("standard", dir).has_value() && findProcess("iterative", {}).has_value() && findProcess("reviewed", {}).has_value());
    LoopProcess mine = standard();
    mine.name = "mine";
    CHECK(mine.set("author.thrashControl", "false").has_value());
    { std::ofstream(dir / "mine.json") << mine.toJson() << "\n"; }
    auto found = findProcess("mine", dir);
    CHECK(found.has_value() && *found == mine);
    { std::ofstream(dir / "liar.json") << mine.toJson() << "\n"; }
    CHECK(contains(findProcess("liar", dir).error(), "holds a process named 'mine', not 'liar'"));
    { std::ofstream(dir / "broken.json") << with(mine.toJson(), "\"critique\":{", "\"critic\":{\"x\":1,"); }
    CHECK(contains(findProcess("broken", dir).error(), "unknown key") && contains(findProcess("broken", dir).error(), "broken.json"));
    { std::ofstream(dir / "old.json") << "{\"schema\":\"process-1\",\"name\":\"old\",\"stages\":[]}"; }
    CHECK(contains(findProcess("old", dir).error(), "process-1 is retired: write process-2"));
    const auto none = findProcess("ghost", dir);
    CHECK(!none.has_value() && contains(none.error(), "no process named 'ghost'") && contains(none.error(), "standard, sections, reviewed, planned, clarified, designed, iterative"));
    CHECK(!findProcess("../etc/passwd", dir).has_value());   // a name is never a path
    const auto names = processNames(dir);
    CHECK(names.size() == 13 && names[0] == "standard" && names[6] == "iterative" && names[7] == "adaptive" && names[8] == "full-polish");   // built-ins first, then the user's, sorted
    if (names.size() == 13) CHECK(names[9] == "broken" && names[10] == "liar" && names[11] == "mine" && names[12] == "old");
    removeTree(dir);
    // The files are embedded, and nothing else is under processes/.
    int embedded = 0;
    for (const EmbeddedFile& f : embeddedRegistryFiles()) if (std::string_view{f.path}.starts_with("processes/")) { ++embedded; CHECK(std::string_view{f.path}.ends_with("@2.json")); }
    CHECK_EQ(embedded, 9);
}

static void moves()
{
    // Names: seventeen, in today's order, each parsed back; the table is in the order of the enum.
    CHECK_EQ(allMoves().size(), static_cast<std::size_t>(17));
    for (std::size_t k = 0; k < allMoves().size(); ++k) {
        CHECK(static_cast<std::size_t>(allMoves()[k]) == k);
        CHECK(parseMove(toString(allMoves()[k])) == allMoves()[k]);
    }
    CHECK(parseMove("nothing") == std::nullopt && parseMove("") == std::nullopt && parseMove("Retry") == std::nullopt);
    CHECK(toString(Move::pauseHarness) == "pause-harness" && toString(Move::nearPassRetry) == "near-pass-retry" && toString(Move::escalate) == "escalate");
    CHECK(moveNames().starts_with("pause-harness, failover-provider, budget-spent, think-if-stuck,") && moveNames().ends_with("escalate, repair-near-pass, accept-near-pass, adaptive-repair"));
    // The rungs: a list without a rung's moves lacks that rung and no other; the four moves no rung owns are never lacking.
    const auto minus = [](std::initializer_list<std::string_view> names) {
        std::vector<Move> kept;
        for (const Move m : allMoves()) if (std::find(names.begin(), names.end(), toString(m)) == names.end()) kept.push_back(m);
        return kept;
    };
    CHECK(lacksOf(minus({"divide-if-oversize", "divide"})) == (std::vector<std::string>{"decompose"}));
    CHECK(lacksOf(minus({"sections-if-oversize", "sections"})) == (std::vector<std::string>{"sections"}));
    CHECK(lacksOf(minus({"tests-disputed", "tests-repeat", "revise-tests"})) == (std::vector<std::string>{"reviseTests"}));
    CHECK(lacksOf(minus({"interface-gap", "rearchitect"})) == (std::vector<std::string>{"rearchitect"}));
    CHECK(lacksOf(minus({"escalate"})) == (std::vector<std::string>{"escalate"}));
    CHECK(lacksOf(minus({"think-if-stuck", "resume-section"})) == (std::vector<std::string>{"thinkFirst"}));
    CHECK(lacksOf(minus({"near-pass-retry"})).empty());   // the near-pass allowance is no rung: nothing is named lacking
    const std::vector<Move> none = {Move::pauseHarness, Move::failoverProvider, Move::budgetSpent, Move::retry};
    // lacksOf names the rungs a list does without, in the order a decision writes `processLacks`; a rung is lacking only when ALL its moves are.
    CHECK(lacksOf(allMoves()).empty());
    CHECK(lacksOf(none) == (std::vector<std::string>{"decompose", "sections", "reviseTests", "rearchitect", "escalate", "thinkFirst"}));
    CHECK(lacksOf(minus({"divide-if-oversize", "divide", "think-if-stuck", "resume-section", "near-pass-retry"})) == (std::vector<std::string>{"decompose", "thinkFirst"}));
    {
        std::vector<Move> partial = allMoves();
        partial.erase(std::find(partial.begin(), partial.end(), Move::divide));   // `divide` alone gone: the rung is still there (through `divide-if-oversize`)
        CHECK(lacksOf(partial).empty());
    }
    // chooseMove: a decision over a list, with the list's own `fail` reasons.
    DecisionContext c;
    c.workflow = "w"; c.item = "x"; c.attempt = 1; c.failedRole = "gate"; c.localAttempts = 2; c.totalAttempts = 2; c.frontier = OffMachinePolicy::stub;
    const auto retryOnly = std::vector<Move>{Move::pauseHarness, Move::failoverProvider, Move::budgetSpent, Move::retry};
    Decision d = chooseMove(c, retryOnly);
    CHECK(d.action == Action::fail && d.tier.empty() && d.reasons.size() == 3);
    CHECK(d.reasons[0] == "item 'x' attempt 1 failed in its gate" && d.reasons[1] == "local attempts exhausted (2)" && d.reasons[2] == "this process has no escalation rung");
    d = chooseMove(c, allMoves());
    CHECK(d.action == Action::decompose || d.action == Action::rearchitect || d.action == Action::escalate || d.action == Action::reviseTests);
    c.localAttempts = 0;
    CHECK(chooseMove(c, retryOnly).action == Action::retry);
    c.totalAttempts = 10;
    CHECK(chooseMove(c, retryOnly).action == Action::fail && chooseMove(c, retryOnly).reasons.back().starts_with("attempt budget exhausted (10 attempts"));
    c.totalAttempts = 0; c.failureClass = FailureClass::engineUnavailable;
    CHECK(chooseMove(c, retryOnly).action == Action::pause);   // no sibling engine: pause, even at attempt 0

    // D2: wallSeconds.gateBudget defaults to "fixed" (omitted from default JSON) and validates "scaled" + gateMax.
    LoopProcess p = builtinProcess("standard");
    CHECK(!p.toJson().contains("gateBudget") && !p.toJson().contains("gateMax"));
    CHECK(p.set("wallSeconds.gateBudget", "scaled").has_value());
    CHECK(p.set("wallSeconds.gateMax", "420").has_value());
    CHECK(p.toJson().contains("\"gateBudget\":\"scaled\"") && p.toJson().contains("\"gateMax\":420"));
    const auto roundTrip = LoopProcess::fromJson(p.toJson());
    CHECK(roundTrip && roundTrip->wall.gateBudget == "scaled" && roundTrip->wall.gateMax == 420);
    CHECK(!p.set("wallSeconds.gateBudget", "auto").has_value());
}

int main()
{
    builtins();
    shapes();
    formatRules();
    editing();
    registry();
    moves();
    return finish();
}
