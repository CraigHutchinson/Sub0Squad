// process-2, the node loop as data (docs/architecture/loop-core.md sections 5.1, 8 and 9), step 1: pure. Pinned here: the seven built-in files (embedded,
// parsed once, round-tripping byte for byte), that each of today's six equals the conversion of its process-1 code, that the converter handles every shape of
// process the stage tests build and refuses the two it has no form for, every key rule of the format (unknown keys, step order, moves, predicates that read a
// later step or no node, taken names, ranges, cross rules), `set`, `removeStep` and `parameterPaths` (all or nothing), the registry of user files, and the
// ladder as an ordered list of moves (names, switches, lacks). That the ladder decides as `RulePolicy` does is in test_policy; nothing calls this code but tests.
#include "check.hpp"
#include "sub0squad/loop_process.hpp"
#include "sub0squad/moves.hpp"
#include "sub0squad/registry_files.hpp"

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
    for (const LoopProcess& p : builtinLoopProcesses()) if (p.name == name) return p;
    std::fprintf(stderr, "no built-in process '%s'\n", name);
    std::exit(2);
}
static LoopProcess standard() { return builtin("standard"); }
static std::string standardJson() { return standard().toJson(); }

static void builtins()
{
    // Seven, in registry order, valid, distinct, and each round-trips through its own JSON.
    std::vector<std::string> names;
    for (const LoopProcess& p : builtinLoopProcesses()) names.push_back(p.name);
    CHECK_EQ(names, (std::vector<std::string>{"standard", "sections", "reviewed", "planned", "clarified", "designed", "iterative"}));
    for (const LoopProcess& p : builtinLoopProcesses()) {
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
    // Today's six ARE their process-1 code, converted: a file edited without the code (or the code without the file) fails here, until step 9 deletes the code.
    for (const Process* old : builtinProcesses()) {
        auto converted = fromProcess1(*old);
        CHECK(converted.has_value());
        if (!converted) { std::fprintf(stderr, "%s: %s\n", old->name.c_str(), converted.error().c_str()); continue; }
        CHECK(*converted == builtin(old->name.c_str()));
        CHECK_EQ(converted->toJson() + "\n", slurp(fs::path{SUB0SQUAD_REGISTRY_DIR} / "processes" / (old->name + "@2.json")));
    }
    // What the standard process means, spelled out (the goldens hold the engine to it from step 6).
    const LoopProcess s = standard();
    CHECK(s.root.size() == 2 && s.delegate.has_value() && s.producesPlan());
    CHECK(s.root[0].name == "plan" && s.root[0].stage == LoopStage::shape && s.root[0].when == "always" && s.root[0].done == "plan.present" && s.root[0].job.tool == "mock-planner");
    CHECK(s.root[1].name == "integrate" && s.root[1].stage == LoopStage::integrate && s.root[1].when == "stage.build.done && !requests.openBlocking" && s.root[1].job.tool == "kit:integrate");
    CHECK(s.delegate->name == "build" && s.delegate->when == "stage.plan.done" && s.delegate->done == "items.all(accepted)" && s.delegate->maxDepth == 2);
    CHECK(s.decide.moves == allMoves() && s.decide.strategies == (std::vector<std::string>{"think", "engine"}) && !s.decide.requests && !s.decide.arbitrator);
    CHECK(s.budget.leafPasses == 10 && s.budget.branchPasses == 4 && s.budget.rootPasses == 1 && s.budget.ceiling == 0 && s.budget.tokens == 0 && s.budget.costUnits == 0);
    CHECK(s.critique.reviewer == "none" && s.critique.scope == "off" && s.acceptance.statements == "off" && s.acceptance.reviewer == "none" && s.acceptance.testRule == "kit");
    CHECK(s.stop.converged == 0 && s.stop.oscillation == 0 && !s.stop.diminishing && s.lostJob == "attempt");
    CHECK(s.wall.agentLlm == 10800 && s.wall.gate == 120 && s.wall.reviewLlm == 1800);
    CHECK(s.mayNarrow == (std::vector<std::string>{"budget", "critique", "delegate", "kit"}));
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
        planned.acceptance = {"required", "not-author", "intent"};
        planned.lostJob = "rerun";
        CHECK(planned == it);
        CHECK(it.decide.moves == allMoves() && it.budget.branchPasses == 4 && it.budget.reservePercent == 20 && it.critique.panel == 1);
    }
}

static void converter()
{
    // Custom parameters: the switches become the moves, the strategies and requests carry over, the rounds become the branch's passes, the walls the walls.
    {
        Process p = standardProcess();
        p.name = "mine"; p.version = 3;
        CHECK(p.set("build.leaf.allow.escalate", "false").has_value() && p.set("build.leaf.allow.rearchitect", "false").has_value() && p.set("build.leaf.allow.nearPassRepair", "false").has_value());
        CHECK(p.set("build.leaf.allow.strategies", "false").has_value() && p.set("build.leaf.allow.requests", "true").has_value() && p.set("build.ascent.maxRoundTrips", "5").has_value());
        CHECK(p.set("build.leaf.wallSeconds.gate", "45").has_value() && p.set("build.leaf.executor.developer", "canvas").has_value() && p.set("build.leaf.thrashControl", "false").has_value());
        CHECK(p.set("plan.job.wallSeconds", "33").has_value() && p.set("integrate.job.wallSeconds", "77").has_value());
        auto l = fromProcess1(p);
        CHECK(l.has_value());
        if (l) {
            CHECK(l->name == "mine" && l->version == 4 && l->decide.strategies.empty() && l->decide.requests && l->budget.branchPasses == 6 && l->wall.gate == 45 && l->author.codeExecutor == "canvas" && !l->author.thrashControl);
            CHECK(std::find(l->decide.moves.begin(), l->decide.moves.end(), Move::escalate) == l->decide.moves.end() && std::find(l->decide.moves.begin(), l->decide.moves.end(), Move::nearPassRetry) == l->decide.moves.end());
            CHECK(l->root[0].job.wallSeconds == 33 && l->root[1].job.wallSeconds == 77);
            CHECK(lacksOf(l->decide.moves) == (std::vector<std::string>{"rearchitect", "escalate"}));
            auto again = LoopProcess::fromJson(l->toJson());
            CHECK(again.has_value() && *again == *l);
        }
    }
    // No integration: the items are the result.
    {
        Process p = standardProcess();
        CHECK(p.removeStage("integrate").has_value());
        auto l = fromProcess1(p);
        CHECK(l.has_value() && l->root.size() == 1 && l->delegate.has_value());
    }
    // Jobs only: no plan, no items, no delegate; a stage waiting for the one before it keeps its predicate.
    {
        auto p = Process::fromJson("{\"schema\":\"process-1\",\"name\":\"two-jobs\",\"stages\":["
                                   "{\"name\":\"first\",\"kind\":\"job\",\"job\":{\"step\":\"lint\",\"label\":\"the lint\",\"tool\":\"plan-lint\",\"args\":[\"/sb/a.json\"],\"retries\":2,\"wallSeconds\":30}},"
                                   "{\"name\":\"second\",\"kind\":\"job\",\"entry\":\"stage.first.done && job(lint).tries >= 2\",\"job\":{\"step\":\"scan\",\"tool\":\"qa\",\"args\":[\"/sb\"]}}]}");
        CHECK(p.has_value());
        auto l = p ? fromProcess1(*p) : std::unexpected(std::string{"no process"});
        CHECK(l.has_value());
        if (l) {
            CHECK(!l->delegate && l->root.size() == 2 && l->root[0].stage == LoopStage::shape && l->root[1].stage == LoopStage::shape && !l->producesPlan());
            CHECK(l->root[1].when == "stage.first.done && job(lint).tries >= 2" && l->root[1].done == "job(scan).succeeded" && l->root[0].job.label == "the lint");
        }
    }
    // Integration with no plan at all: the tool needs a plan, but nothing builds one, so there is no delegate to precede it.
    {
        auto p = Process::fromJson("{\"schema\":\"process-1\",\"name\":\"early\",\"stages\":[{\"name\":\"integrate\",\"kind\":\"job\",\"job\":{\"step\":\"integrator\",\"tool\":\"kit:integrate\"}}]}");
        auto l = p ? fromProcess1(*p) : std::unexpected(std::string{"no process"});
        CHECK(l.has_value() && l->root.size() == 1 && l->root[0].stage == LoopStage::shape);
    }
    // A single planner stage (the lease test's process), and the clarify stage's frame.
    {
        auto p = Process::fromJson("{\"schema\":\"process-1\",\"name\":\"lease-plan\",\"stages\":[{\"name\":\"plan\",\"kind\":\"job\",\"job\":{\"step\":\"planner\",\"tool\":\"llm-planner\",\"args\":[\"--engine\",\"${engine}\"]}}]}");
        auto l = p ? fromProcess1(*p) : std::unexpected(std::string{"no process"});
        CHECK(l.has_value() && l->root.size() == 1 && l->root[0].stage == LoopStage::shape);
    }
    // The two shapes with no loop form are refused, naming the stage.
    {
        Process late = standardProcess();
        late.name = "late-plan";
        late.stages.push_back(standardProcess().stages[0]);
        late.stages.back().name = "replan"; late.stages.back().job.step = "replanner";
        const auto bad = fromProcess1(late);
        CHECK(!bad.has_value() && contains(bad.error(), "stage 'replan' accepts the plan after the stage that builds it"));
        Process early = standardProcess();
        early.name = "early-integrate";
        early.stages.insert(early.stages.begin(), standardProcess().stages[2]);
        early.stages[0].name = "premature"; early.stages[0].job.step = "first-integrator"; early.stages[0].entry = "always";
        const auto bad2 = fromProcess1(early);
        CHECK(!bad2.has_value() && contains(bad2.error(), "stage 'premature' runs tool 'kit:integrate', which needs the plan, before the stage that builds it"));
        Process order = clarifiedProcess();   // a frame step after a shape step cannot be written in a loop
        std::swap(order.stages[0], order.stages[1]);
        order.stages[0].entry = "always"; order.stages[1].entry = "always";
        const auto bad3 = fromProcess1(order);
        CHECK(!bad3.has_value() && contains(bad3.error(), "has no loop form") && contains(bad3.error(), "frame"));
    }
}

static void formatRules()
{
    const std::string base = standardJson();
    CHECK_EQ(errorOf(base), std::string("(parsed)"));
    // The file as a whole.
    CHECK(contains(errorOf("not json"), "bad process"));
    CHECK(contains(errorOf("{\"name\":\"x\"}"), "needs \"schema\": \"process-2\""));
    CHECK(contains(errorOf("{\"schema\":\"process-1\"}"), "unsupported process schema 'process-1' (process-2 is the only one)"));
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
        p.root.resize(13);
        CHECK(contains(p.validate(), "at most 12 root steps"));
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
        p.delegate->done = "items.all(finished)";
        CHECK(contains(p.validate(), "delegate: done \"items.all(finished)\": column 11: 'finished' is not an item state"));
        p = standard();
        p.root[1].when = "job(reviewer).succeeded";
        CHECK(contains(p.validate(), "'reviewer' is not the step of a job stage"));
        p = standard();
        p.root[0].done = "node.root && node.pass == 0 && budget.left(tokens) > 10 && children.all(accepted)";   // node facts are in scope in a root step
        CHECK_EQ(p.validate(), std::string(""));
        p.root[0].done = "node.nothing";
        CHECK(contains(p.validate(), "'node' has '.root', '.delegates', '.held', '.pass', '.depth' and '.complexity'"));
        p = standard();
        p.delegate->maxDepth = 9;
        CHECK(contains(p.validate(), "delegate: maxDepth must be 1..8, not 9"));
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
        bad([](LoopProcess& p) { p.budget.leafPasses = 0; }, "budget.passes.leaf must be 1..20, not 0");
        bad([](LoopProcess& p) { p.budget.leafPasses = 21; }, "budget.passes.leaf must be 1..20, not 21");
        bad([](LoopProcess& p) { p.budget.branchPasses = 12; }, "budget.passes.branch must be 1..11, not 12");
        bad([](LoopProcess& p) { p.budget.rootPasses = 2; }, "budget.passes.root must be 1..1, not 2");
        bad([](LoopProcess& p) { p.budget.ceiling = 21; }, "budget.passes.ceiling must be 0..20, not 21");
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
        bad([](LoopProcess& p) { p.acceptance.testRule = "share-70"; }, "acceptance.testRule 'share-70' must be one of kit, intent");
        bad([](LoopProcess& p) { p.lostJob = "forget"; }, "resume.lostJob 'forget' must be one of attempt, rerun");
        bad([](LoopProcess& p) { p.mayNarrow = {"process"}; }, "child.mayNarrow: 'process' is not one of budget, critique, delegate, kit");
        // the rules between settings: a review that cannot happen is refused, not silently skipped
        bad([](LoopProcess& p) { p.critique.reviewer = "independent"; }, "critique.reviewer 'independent' needs critique.fallback");
        bad([](LoopProcess& p) { p.critique.scope = "reviewed"; }, "critique.scope 'reviewed' needs critique.reviewer 'independent'");
        bad([](LoopProcess& p) { p.acceptance.reviewer = "not-author"; }, "acceptance.reviewer 'not-author' needs critique.reviewer 'independent'");
        bad([](LoopProcess& p) { p.critique.panel = 2; }, "critique.panel 2 needs critique.reviewer 'independent'");
        bad([](LoopProcess& p) { p = builtin("iterative"); p.critique.panel = 2; p.decide.arbitrator = false; }, "critique.panel 2 needs decide.arbitrator");
        bad([](LoopProcess& p) { p = builtin("iterative"); p.critique.trivialWhen = "node.complexity <="; }, "critique.trivialWhen");
        { LoopProcess p = builtin("iterative"); p.critique.panel = 2; CHECK_EQ(p.validate(), std::string("")); }
    }
    // A process-1 predicate has no node: the atoms are refused there, with the reason.
    {
        Process old = standardProcess();
        CHECK(contains(old.set("integrate.entry", "node.root").error(), "'node' reads the facts of a node, and no node is in scope here"));
    }
}

static void editing()
{
    // set(): `STEP.PARAMETER`, typed, lists as comma-separated text, all or nothing.
    LoopProcess p = standard();
    CHECK(p.set("plan.job.retries", "0").has_value() && p.step("plan")->job.retries == 0);
    CHECK(p.set("integrate.when", "stage.build.done").has_value() && p.step("integrate")->when == "stage.build.done");
    CHECK(p.set("delegate.maxDepth", "4").has_value() && p.delegate->maxDepth == 4);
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
    CHECK(p.set("child.mayNarrow", "budget").has_value() && p.mayNarrow == (std::vector<std::string>{"budget"}));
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
    CHECK(contains(p.set("budget.passes.leaf", "99").error(), "must be 1..20"));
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
    // parameterPaths: every settable parameter in file order, steps first; none is a list that holds commas or a constant.
    {
        const auto paths = standard().parameterPaths();
        CHECK(paths.front() == "plan.when" && paths.back() == "child.mayNarrow");
        CHECK(std::find(paths.begin(), paths.end(), "plan.job.args") == paths.end() && std::find(paths.begin(), paths.end(), "child.process") == paths.end());
        for (const char* path : {"plan.job.wallSeconds", "integrate.done", "delegate.maxDepth", "author.executor.code", "critique.reviewer", "critique.trivialWhen", "decide.moves", "budget.passes.leaf",
                                 "budget.tokens", "budget.costUnits", "stop.converged", "acceptance.testRule", "wallSeconds.gate", "resume.lostJob"})
            CHECK(std::find(paths.begin(), paths.end(), path) != paths.end());
        const std::string json = standardJson();
        for (const auto& path : paths) CHECK(contains(json, ("\"" + path.substr(path.rfind('.') + 1) + "\":").c_str()));   // every parameter is written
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
    CHECK(findLoopProcess("standard", dir).has_value() && findLoopProcess("iterative", {}).has_value() && findLoopProcess("reviewed", {}).has_value());
    LoopProcess mine = standard();
    mine.name = "mine";
    CHECK(mine.set("author.thrashControl", "false").has_value());
    { std::ofstream(dir / "mine.json") << mine.toJson() << "\n"; }
    auto found = findLoopProcess("mine", dir);
    CHECK(found.has_value() && *found == mine);
    { std::ofstream(dir / "liar.json") << mine.toJson() << "\n"; }
    CHECK(contains(findLoopProcess("liar", dir).error(), "holds a process named 'mine', not 'liar'"));
    { std::ofstream(dir / "broken.json") << with(mine.toJson(), "\"critique\":{", "\"critic\":{\"x\":1,"); }
    CHECK(contains(findLoopProcess("broken", dir).error(), "unknown key") && contains(findLoopProcess("broken", dir).error(), "broken.json"));
    { std::ofstream(dir / "old.json") << "{\"schema\":\"process-1\",\"name\":\"old\",\"stages\":[]}"; }
    CHECK(contains(findLoopProcess("old", dir).error(), "unsupported process schema 'process-1'"));
    const auto none = findLoopProcess("ghost", dir);
    CHECK(!none.has_value() && contains(none.error(), "no process named 'ghost'") && contains(none.error(), "standard, sections, reviewed, planned, clarified, designed, iterative"));
    CHECK(!findLoopProcess("../etc/passwd", dir).has_value());   // a name is never a path
    const auto names = loopProcessNames(dir);
    CHECK(names.size() == 11 && names[0] == "standard" && names[6] == "iterative");   // built-ins first, then the user's, sorted
    if (names.size() == 11) CHECK(names[7] == "broken" && names[8] == "liar" && names[9] == "mine" && names[10] == "old");
    removeTree(dir);
    // The files are embedded: nothing else under processes/ is (the process-1 files wait for step 9 on disk only).
    int embedded = 0;
    for (const EmbeddedFile& f : embeddedRegistryFiles()) if (std::string_view{f.path}.starts_with("processes/")) { ++embedded; CHECK(std::string_view{f.path}.ends_with("@2.json")); }
    CHECK_EQ(embedded, 7);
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
    CHECK(moveNames().starts_with("pause-harness, failover-provider, budget-spent, think-if-stuck,") && moveNames().ends_with("rearchitect, escalate"));
    // The switches: each removes its moves and no others; all on is the whole ladder; the four always-present moves never go.
    CHECK(movesOf({}) == allMoves());
    const auto without = [](const MoveAllows& a) {
        const std::vector<Move> kept = movesOf(a);
        std::vector<std::string> gone;
        for (const Move m : allMoves()) if (std::find(kept.begin(), kept.end(), m) == kept.end()) gone.emplace_back(toString(m));
        return gone;
    };
    CHECK(without({.decompose = false}) == (std::vector<std::string>{"divide-if-oversize", "divide"}));
    CHECK(without({.sections = false}) == (std::vector<std::string>{"sections-if-oversize", "sections"}));
    CHECK(without({.reviseTests = false}) == (std::vector<std::string>{"tests-disputed", "tests-repeat", "revise-tests"}));
    CHECK(without({.rearchitect = false}) == (std::vector<std::string>{"interface-gap", "rearchitect"}));
    CHECK(without({.escalate = false}) == (std::vector<std::string>{"escalate"}));
    CHECK(without({.thinkFirst = false}) == (std::vector<std::string>{"think-if-stuck", "resume-section"}));
    CHECK(without({.nearPassRepair = false}) == (std::vector<std::string>{"near-pass-retry"}));
    const auto none = movesOf({false, false, false, false, false, false, false});
    CHECK(none == (std::vector<Move>{Move::pauseHarness, Move::failoverProvider, Move::budgetSpent, Move::retry}));
    // lacksOf names the rungs a list does without, in the order a decision writes `processLacks`; a rung is lacking only when ALL its moves are.
    CHECK(lacksOf(allMoves()).empty());
    CHECK(lacksOf(none) == (std::vector<std::string>{"decompose", "sections", "reviseTests", "rearchitect", "escalate", "thinkFirst"}));
    CHECK(lacksOf(movesOf({.decompose = false, .thinkFirst = false, .nearPassRepair = false})) == (std::vector<std::string>{"decompose", "thinkFirst"}));
    {
        std::vector<Move> partial = allMoves();
        partial.erase(std::find(partial.begin(), partial.end(), Move::divide));   // `divide` alone gone: the rung is still there (through `divide-if-oversize`)
        CHECK(lacksOf(partial).empty());
    }
    // chooseMove and MovePolicy: a decision over a list, with the list's own `fail` reasons.
    DecisionContext c;
    c.workflow = "w"; c.item = "x"; c.attempt = 1; c.failedRole = "gate"; c.localAttempts = 2; c.totalAttempts = 2; c.frontier = OffMachinePolicy::stub;
    const auto retryOnly = std::vector<Move>{Move::pauseHarness, Move::failoverProvider, Move::budgetSpent, Move::retry};
    Decision d = chooseMove(c, retryOnly);
    CHECK(d.action == Action::fail && d.tier.empty() && d.reasons.size() == 3);
    CHECK(d.reasons[0] == "item 'x' attempt 1 failed in its gate" && d.reasons[1] == "local attempts exhausted (2)" && d.reasons[2] == "this process has no escalation rung");
    d = chooseMove(c, allMoves());
    CHECK(d.action == Action::decompose || d.action == Action::rearchitect || d.action == Action::escalate || d.action == Action::reviseTests);
    c.localAttempts = 0;
    CHECK(chooseMove(c, retryOnly).action == Action::retry && MovePolicy{retryOnly}.decide(c).action == Action::retry && std::string{MovePolicy{retryOnly}.name()} == "moves-1");
    c.totalAttempts = 10;
    CHECK(chooseMove(c, retryOnly).action == Action::fail && chooseMove(c, retryOnly).reasons.back().starts_with("attempt budget exhausted (10 attempts"));
    c.totalAttempts = 0; c.failureClass = FailureClass::engineUnavailable;
    CHECK(chooseMove(c, retryOnly).action == Action::pause);   // no sibling engine: pause, even at attempt 0
}

int main()
{
    builtins();
    converter();
    formatRules();
    editing();
    registry();
    moves();
    return finish();
}
