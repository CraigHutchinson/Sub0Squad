// The predicate language of a process (docs/architecture/process-design.md section 2, predicate.hpp). Pinned here: every name of the vocabulary and what it reads; the
// operators and their precedence; that `all` over no items is false; that everything wrong is refused when the text is PARSED, with the column (so evaluating
// never fails); that a stage can read only the stages it was given (the earlier ones); and `firstFalse`, the atom that explains why a stage waits.
#include "check.hpp"
#include "sub0squad/predicate.hpp"

using namespace sub0squad;

static const Vocabulary kVocabulary{{"plan", "build"}, {"planner", "integrator"}};

static bool eval(const char* text, const Snapshot& s)
{
    auto p = Predicate::parse(text, kVocabulary);
    if (!p) { std::fprintf(stderr, "does not parse: %s: %s\n", text, p.error().c_str()); ++gFailures; return false; }
    return p->eval(s);
}
static std::string errorOf(const char* text) { auto p = Predicate::parse(text, kVocabulary); return p ? std::string{"(parsed)"} : p.error(); }
static std::string why(const char* text, const Snapshot& s) { auto p = Predicate::parse(text, kVocabulary); return p ? p->firstFalse(s) : p.error(); }
static bool contains(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }
/// The vocabulary of a process-2 predicate: a node is in scope.
static const Vocabulary kNodeVocabulary{{"plan"}, {"planner"}, true};
static bool nodeEval(const char* text, const Snapshot& s)
{
    auto p = Predicate::parse(text, kNodeVocabulary);
    if (!p) { std::fprintf(stderr, "does not parse: %s: %s\n", text, p.error().c_str()); ++gFailures; return false; }
    return p->eval(s);
}
static std::string nodeErrorOf(const char* text) { auto p = Predicate::parse(text, kNodeVocabulary); return p ? std::string{"(parsed)"} : p.error(); }

int main()
{
    Snapshot empty;
    // Literals, and the names that read one fact each.
    CHECK(eval("always", empty) && eval("true", empty) && !eval("false", empty));
    {
        Snapshot s;
        CHECK(!eval("plan.present", s) && !eval("requests.openBlocking", s));
        CHECK(!eval("brief.present", s));
        { Snapshot b; b.briefPresent = true; CHECK(eval("brief.present", b) && eval("brief.present && !plan.present", b)); }
        s.planPresent = true; s.openBlocking = true;
        CHECK(eval("plan.present", s) && eval("requests.openBlocking", s));
    }
    {   // what a step produces is read from its terms, not from its text
        const auto one = Predicate::parse("plan.present", kVocabulary), both = Predicate::parse("plan.present && !requests.openBlocking", kVocabulary);
        CHECK(one && one->is("plan.present") && one->mentions("plan.present"));
        CHECK(both && !both->is("plan.present") && both->mentions("plan.present") && !both->mentions("brief.present"));
    }
    // Stages: done, active, failed; a stage the snapshot has no facts for reads as false (total).
    {
        Snapshot s;
        CHECK(!eval("stage.plan.done", s) && !eval("stage.plan.active", s) && !eval("stage.plan.failed", s));
        s.stages["plan"] = {true, false, false};
        s.stages["build"] = {false, true, true};
        CHECK(eval("stage.plan.done", s) && !eval("stage.plan.active", s));
        CHECK(!eval("stage.build.done", s) && eval("stage.build.active", s) && eval("stage.build.failed", s));
    }
    // Nodes: all, any, count; `all` over NO nodes is false (a stage whose items do not exist yet is not done).
    {
        Snapshot s;
        CHECK(!eval("nodes.all(accepted)", s) && !eval("nodes.any(accepted)", s) && eval("nodes.count() == 0", s) && eval("nodes.count(accepted) == 0", s));
        s.accepted = 2; s.pending = 1;
        CHECK(!eval("nodes.all(accepted)", s) && eval("nodes.any(accepted)", s) && eval("nodes.any(pending)", s) && !eval("nodes.any(failed)", s) && !eval("nodes.any(running)", s));
        CHECK(eval("nodes.count() == 3", s) && eval("nodes.count(accepted) >= 2", s) && eval("nodes.count(accepted) > 1", s) && !eval("nodes.count(accepted) > 2", s));
        CHECK(eval("nodes.count(pending) < 2", s) && eval("nodes.count(pending) <= 1", s) && eval("nodes.count(failed) != 1", s));
        s.pending = 0;
        CHECK(eval("nodes.all(accepted)", s));
        s.running = 1; s.failed = 1;
        CHECK(!eval("nodes.all(accepted)", s) && eval("nodes.any(running)", s) && eval("nodes.any(failed)", s));
    }
    // Jobs of a step: the latest one's outcome and how many there were; a step with no job is all false.
    {
        Snapshot s;
        CHECK(!eval("job(planner).succeeded", s) && !eval("job(planner).failed", s) && !eval("job(planner).active", s) && eval("job(planner).tries == 0", s));
        s.jobs["planner"] = {2, false, true, false};
        s.jobs["integrator"] = {1, true, false, false};
        CHECK(eval("job(planner).failed", s) && eval("job(planner).tries == 2", s) && !eval("job(planner).succeeded", s));
        CHECK(eval("job(integrator).succeeded", s) && !eval("job(integrator).active", s));
    }
    // Operators: ! binds tighter than &&, && tighter than ||; parentheses; == and != on conditions.
    {
        Snapshot s;
        s.planPresent = true;
        CHECK(eval("plan.present || false && false", s));               // && first: true || (false && false)
        CHECK(!eval("(plan.present || false) && false", s));
        CHECK(eval("!requests.openBlocking && plan.present", s));       // ! applies to the one atom
        CHECK(!eval("!(requests.openBlocking || plan.present)", s));
        CHECK(eval("!!plan.present", s));
        CHECK(eval("plan.present == true", s) && eval("plan.present != requests.openBlocking", s) && eval("1 < 2", s) && !eval("2 <= 1", s));
        CHECK(eval("  plan.present\t&&\n always ", s));                 // white space is free
    }
    // The standard process's own predicates, on the snapshots it meets.
    {
        Snapshot s;
        const char* integrateEntry = "stage.build.done && !requests.openBlocking";
        CHECK(!eval(integrateEntry, s));
        s.stages["build"] = {true, false, false};
        CHECK(eval(integrateEntry, s));
        s.openBlocking = true;
        CHECK(!eval(integrateEntry, s));
    }
    // Everything wrong is refused at parse time, and the message says where and what.
    {
        CHECK(contains(errorOf(""), "column 1: expected a condition"));
        CHECK(contains(errorOf("plan.present &&"), "expected a condition"));
        CHECK(contains(errorOf("nonsense"), "unknown name 'nonsense'"));
        CHECK(contains(errorOf("plan.absent"), "'plan' has only '.present'"));
        CHECK(contains(errorOf("requests.open"), "'requests' has only '.openBlocking'"));
        CHECK(contains(errorOf("stage.integrate.done"), "'integrate' is not an earlier stage") && contains(errorOf("stage.integrate.done"), "plan, build"));   // no cycles: only what came before
        CHECK(contains(errorOf("stage.plan.finished"), "a stage has '.done', '.active' and '.failed'"));
        CHECK(contains(errorOf("nodes.all(done)"), "'done' is not a node state"));
        CHECK(contains(errorOf("nodes.all()"), "expected a name inside '()'"));
        CHECK(contains(errorOf("nodes.most(accepted)"), "'nodes' has '.all(STATE)'"));
        CHECK(contains(errorOf("job(reviewer).succeeded"), "'reviewer' is not the step of a job stage") && contains(errorOf("job(reviewer).succeeded"), "planner, integrator"));
        CHECK(contains(errorOf("job(planner).exitCode"), "a job has '.succeeded'"));
        CHECK(contains(errorOf("nodes.count(accepted)"), "a predicate is a condition, not a number"));
        CHECK(contains(errorOf("nodes.count(accepted) && plan.present"), "'&&' joins two conditions"));
        CHECK(contains(errorOf("plan.present || 3"), "'||' joins two conditions"));
        CHECK(contains(errorOf("!3"), "'!' negates a condition"));
        CHECK(contains(errorOf("plan.present < 3"), "compares two numbers or two conditions"));
        CHECK(contains(errorOf("plan.present < always"), "conditions are compared with == or !="));
        CHECK(contains(errorOf("(plan.present"), "expected ')'"));
        CHECK(contains(errorOf("plan.present always"), "unexpected 'a'"));
        CHECK(contains(errorOf("plan.present; rm -rf"), "unexpected ';'"));
        CHECK(contains(errorOf("99999999999999999999 > 1"), "too large"));
        CHECK(contains(errorOf(std::string(401, ' ').c_str()), "at most 400 characters"));
        CHECK(contains(errorOf("stage.plan.done && job(planner).tries >"), "column"));
        CHECK(contains(Predicate::parse("stage.plan.done", Vocabulary{}).error(), "none"));                // the first stage has nothing to read
        CHECK(contains(Predicate::parse("job(planner).succeeded", Vocabulary{}).error(), "it has none"));
    }
    // firstFalse: the atom that keeps the predicate from holding, in reading order; "" when it holds.
    {
        Snapshot s;
        CHECK_EQ(why("always", s), std::string(""));
        CHECK_EQ(why("stage.build.done && !requests.openBlocking", s), std::string("stage.build.done"));
        s.stages["build"] = {true, false, false};
        s.openBlocking = true;
        CHECK_EQ(why("stage.build.done && !requests.openBlocking", s), std::string("!requests.openBlocking"));
        s.openBlocking = false;
        CHECK_EQ(why("stage.build.done && !requests.openBlocking", s), std::string(""));
        CHECK_EQ(why("nodes.all(accepted) || job(integrator).succeeded", s), std::string("nodes.all(accepted)"));
        CHECK_EQ(why("plan.present && nodes.count(accepted) >= 2", s), std::string("plan.present"));
        s.planPresent = true;
        CHECK_EQ(why("plan.present && nodes.count(accepted) >= 2", s), std::string("nodes.count(accepted) >= 2"));
        CHECK_EQ(why("!(nodes.count() == 0)", s), std::string("!(nodes.count() == 0)"));
    }
    // The facts of a NODE (loop-core.md section 5.2): each atom true and false, the numbers compared, the budgets by kind, the children by state.
    {
        Snapshot s;   // every fact at its default: not the root, no children, nothing open, all budgets full
        CHECK(!nodeEval("node.root", s) && !nodeEval("node.delegates", s) && !nodeEval("node.held", s) && !nodeEval("contract.stale", s) && !nodeEval("acceptance.met", s));
        CHECK(nodeEval("node.pass == 0 && node.depth == 0 && node.complexity == 1 && contract.rev == 1", s));
        CHECK(nodeEval("critique.now == 0 && critique.findings == 0 && evidence.unverified == 0", s));
        CHECK(nodeEval("budget.left(passes) == 100 && budget.left(tokens) == 100 && budget.left(costUnits) == 100 && budget.left(wallSeconds) == 100", s));
        CHECK(!nodeEval("children.all(accepted)", s) && !nodeEval("children.any(pending)", s) && nodeEval("children.count() == 0", s) && nodeEval("children.count(stale) == 0", s));   // `all` over no children is false
        s.node.root = s.node.delegates = s.node.held = s.node.stale = s.node.acceptanceMet = true;
        CHECK(nodeEval("node.root && node.delegates && node.held && contract.stale && acceptance.met", s));
        CHECK(!nodeEval("!node.root || !node.held", s));
        s.node.pass = 3; s.node.depth = 2; s.node.complexity = 4; s.node.contractRev = 2;
        s.node.critiqueNow = 2; s.node.critiqueFindings = 5; s.node.unverified = 1;
        CHECK(nodeEval("node.pass == 3 && node.depth >= 2 && node.complexity > 3 && node.complexity <= 4 && contract.rev != 1", s));
        CHECK(nodeEval("critique.findings > critique.now && node.depth < node.complexity", s));   // two facts compare with each other as well as with a literal
        CHECK(nodeEval("critique.now == 2 && critique.findings == 5 && evidence.unverified != 0", s));
        s.node.left[NodeFacts::passes] = 0; s.node.left[NodeFacts::tokens] = 25; s.node.left[NodeFacts::costUnits] = 60; s.node.left[NodeFacts::wallSeconds] = 100;
        CHECK(nodeEval("budget.left(passes) == 0 && budget.left(tokens) < 50 && budget.left(costUnits) >= 60 && budget.left(wallSeconds) == 100", s));
        CHECK(!nodeEval("budget.left(tokens) > 25", s) && nodeEval("budget.left(tokens) > 24", s));
        s.node.children = {5, 1, 1, 2, 1, 1, 2};   // total, pending, running, accepted, failed, held, stale: a child may be pending and held at once
        CHECK(nodeEval("children.count() == 5 && children.count(pending) == 1 && children.count(running) == 1 && children.count(accepted) == 2 && children.count(failed) == 1", s));
        CHECK(nodeEval("children.count(held) == 1 && children.count(stale) == 2 && children.any(stale) && children.any(failed) && !children.all(accepted)", s));
        s.node.children = {3, 0, 0, 3, 0, 0, 0};
        CHECK(nodeEval("children.all(accepted) && !children.any(pending) && !children.any(stale)", s));
        s.node.children.stale = 3;
        CHECK(nodeEval("children.all(stale) && children.all(accepted)", s));
        // The two vocabularies meet: nodes.* is the plan's, children.* the node's, and a stage and a node fact mix in one predicate.
        s.accepted = 2; s.stages["plan"] = {true, false, false};
        CHECK(nodeEval("stage.plan.done && nodes.count(accepted) == 2 && children.count() == 3 && node.pass == 3", s));
        // firstFalse names the node atom that keeps a predicate from holding.
        auto p = Predicate::parse("node.root && budget.left(tokens) > 50 && children.all(failed)", kNodeVocabulary);
        CHECK(p.has_value());
        if (p) {
            CHECK_EQ(p->firstFalse(s), std::string("budget.left(tokens) > 50"));
            s.node.left[NodeFacts::tokens] = 80;
            CHECK_EQ(p->firstFalse(s), std::string("children.all(failed)"));
        }
    }
    // Node facts are read where a node is in scope: a process-1 predicate (no node) refuses every one of them, naming it; and a typo says what exists.
    {
        for (const char* text : {"node.root", "contract.stale", "budget.left(tokens) > 1", "critique.now == 0", "acceptance.met", "evidence.unverified == 0", "children.count() == 0"})
            CHECK(contains(errorOf(text), "reads the facts of a node, and no node is in scope here"));
        CHECK(contains(errorOf("node.root"), "column 1: 'node' reads"));
        CHECK(contains(nodeErrorOf("node.depths"), "'node' has '.root', '.delegates', '.held', '.pass', '.depth' and '.complexity', not '.depths'"));
        CHECK(contains(nodeErrorOf("contract.state"), "'contract' has '.stale' and '.rev', not '.state'"));
        CHECK(contains(nodeErrorOf("critique.later"), "'critique' has '.now' and '.findings'"));
        CHECK(contains(nodeErrorOf("acceptance.all"), "'acceptance' has only '.met'"));
        CHECK(contains(nodeErrorOf("evidence.missing"), "'evidence' has only '.unverified'"));
        CHECK(contains(nodeErrorOf("budget.spent(tokens)"), "'budget' has only '.left(passes | tokens | costUnits | wallSeconds)'"));
        CHECK(contains(nodeErrorOf("budget.left(money) > 1"), "'money' is not a budget (passes, tokens, costUnits, wallSeconds)"));
        CHECK(contains(nodeErrorOf("budget.left() > 1"), "expected a name inside '()'"));
        CHECK(contains(nodeErrorOf("children.most(accepted)"), "'children' has '.all(STATE)', '.any(STATE)' and '.count(STATE)'"));
        CHECK(contains(nodeErrorOf("children.all(done)"), "'done' is not a child state (pending, running, accepted, failed, held, stale)"));
        CHECK(contains(nodeErrorOf("children.all()"), "expected a name inside '()'"));
        // the types: numbers compare with numbers, truth values join with && and ||, and a bare number is not a condition
        CHECK(contains(nodeErrorOf("node.pass"), "a predicate is a condition, not a number"));
        CHECK(contains(nodeErrorOf("node.pass && node.root"), "'&&' joins two conditions"));
        CHECK(contains(nodeErrorOf("!node.depth"), "'!' negates a condition"));
        CHECK(contains(nodeErrorOf("node.root == node.pass"), "compares two numbers or two conditions"));
        CHECK(contains(nodeErrorOf("node.root < true"), "conditions are compared with == or !="));
        CHECK(contains(nodeErrorOf("children.count(stale)"), "not a number"));
        // the old vocabulary is unchanged: a name outside both is still unknown, and a stage still reads only the stages before it
        CHECK(contains(nodeErrorOf("nonsense"), "unknown name 'nonsense'") && contains(nodeErrorOf("nonsense"), "node.*"));
        CHECK(contains(nodeErrorOf("stage.build.done"), "'build' is not an earlier stage"));
    }
    // A parsed predicate keeps its text and can be copied and evaluated again and again with the same answer (no state, no clock).
    {
        auto p = Predicate::parse("plan.present", kVocabulary);
        CHECK(p.has_value());
        if (p) {
            const Predicate copy = *p;
            Snapshot s;
            s.planPresent = true;
            CHECK(copy.text() == "plan.present" && copy.eval(s) && copy.eval(s) && p->eval(s));
        }
    }
    return finish();
}
