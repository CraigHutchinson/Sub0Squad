// Nodes, contracts, budgets, termination and the role records of the loop (docs/architecture/loop-core.md sections 5.3, 5.5, 5.6, 5.8, 5.9 and 5.10), step 2: pure.
// Pinned here: the tree helpers and the work derived from files; contract revisions and staleness (own, dependency, ancestor); every way a revision or a narrowing
// could widen; the envelope divided down a tree and the spend read from synthetic ledger and job records; every termination rule and its boundary; the scope guard,
// the echo check and the acceptance floor; and `review-1`, `scope-1`, `arbitration-1` and `loop-script-1` (parse, refuse, round trip). Nothing calls this code
// but tests.
#include "check.hpp"
#include "sub0squad/budget.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/review.hpp"
#include "sub0squad/termination.hpp"

#include <algorithm>
#include <cmath>
#include <functional>

using namespace sub0squad;
using Strings = std::vector<std::string>;

static bool has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }
static bool listed(const Strings& list, const char* s) { return std::ranges::find(list, s) != list.end(); }

static WorkItem item(const std::string& id, Strings files, Strings deps = {}, int complexity = 1)
{
    WorkItem it;
    it.id = id;
    it.title = id;
    it.goal = "goal of " + id;
    it.files = std::move(files);
    it.deps = std::move(deps);
    it.complexity = complexity;
    it.gate.tests = {"tests/" + id + ".test.mjs"};
    it.card.acceptance = {"statement one of " + id, "statement two of " + id};
    return it;
}

/// game (code), spec (tests), mixed, and a branch `wm` of a code part `wm.core` and a branch `wm.apps` of one part `wm.apps.clock`.
static Plan tree()
{
    Plan p;
    p.task = "t";
    p.kit = "web/app@1";
    p.acceptance = {"the page opens", "five apps"};
    p.constraints = {"no network"};
    p.items = {item("game", {"src/game.js"}, {}, 3), item("spec", {"tests/spec.test.mjs"}), item("mixed", {"src/m.js", "tests/m.test.mjs"}),
               item("wm.core", {"src/core.js"}), item("wm.apps.clock", {"src/clock.js"}), item("wm.apps", {}, {"wm.apps.clock"}),
               item("wm", {}, {"wm.core", "wm.apps"})};
    return p;
}

static LoopProcess process()
{
    auto p = findProcess("iterative", {});
    if (!p) { std::fprintf(stderr, "no iterative process: %s\n", p.error().c_str()); std::exit(2); }
    return *p;
}

static void helpers()
{
    CHECK_EQ(parentOf(""), std::string(""));
    CHECK_EQ(parentOf("a"), std::string(""));
    CHECK_EQ(parentOf("a.b"), std::string("a"));
    CHECK_EQ(parentOf("a.b.c"), std::string("a.b"));
    CHECK_EQ(depthOf(""), 0);
    CHECK_EQ(depthOf("a"), 1);
    CHECK_EQ(depthOf("a.b.c"), 3);
    CHECK_EQ(ancestorsOf("a.b.c"), (Strings{"a.b", "a", ""}));
    CHECK_EQ(ancestorsOf("a"), (Strings{""}));
    CHECK_EQ(ancestorsOf(""), Strings{});

    const Plan p = tree();
    const auto ids = [](const std::vector<const WorkItem*>& v) { Strings out; for (const auto* i : v) out.push_back(i->id); return out; };
    CHECK_EQ(ids(childrenOf(p, "")), (Strings{"game", "spec", "mixed", "wm"}));   // the coordinator `wm` is a child of the root and the parent of its parts
    CHECK_EQ(ids(childrenOf(p, "wm")), (Strings{"wm.core", "wm.apps"}));
    CHECK_EQ(ids(childrenOf(p, "wm.apps")), (Strings{"wm.apps.clock"}));
    CHECK(childrenOf(p, "game").empty());
    CHECK(childrenOf(p, "nothing").empty());

    CHECK(workOf(*p.find("game")) == Work::code);
    CHECK(workOf(*p.find("spec")) == Work::tests);
    CHECK(workOf(*p.find("mixed")) == Work::mixed);
    CHECK(workOf(*p.find("wm")) == Work::compose);
    CHECK_EQ(std::string(toString(Work::mixed)), std::string("mixed"));

    CHECK_EQ(statementIds(*p.find("game")), (Strings{"a1", "a2"}));
    CHECK_EQ(rootClauseIds(p), (Strings{"R1", "R2"}));
    CHECK(statementIds(WorkItem{}).empty());

    // constraints: the plan's, each ancestor's from the outermost, then the node's own, without repeats
    Plan c = tree();
    for (auto& it : c.items) {
        if (it.id == "wm") it.constraints = {"one script file"};
        if (it.id == "wm.apps") it.constraints = {"no images"};
        if (it.id == "wm.apps.clock") it.constraints = {"no network", "24 hour clock"};
    }
    CHECK_EQ(constraintsOf(c, ""), (Strings{"no network"}));
    CHECK_EQ(constraintsOf(c, "game"), (Strings{"no network"}));
    CHECK_EQ(constraintsOf(c, "wm.apps.clock"), (Strings{"no network", "one script file", "no images", "24 hour clock"}));
}

static void revisions()
{
    const std::vector<ContractRevision> log = {{"game", 2, "r", "a", 10}, {"game", 3, "r", "a", 20}, {"wm", 2, "r", "a", 15}, {"", 2, "root", "owner", 30}};
    CHECK_EQ(revisionAt(log, "game", 5), 1);
    CHECK_EQ(revisionAt(log, "game", 10), 2);   // a revision is in force from its own sequence
    CHECK_EQ(revisionAt(log, "game", 19), 2);
    CHECK_EQ(revisionAt(log, "game", 20), 3);
    CHECK_EQ(revisionAt(log, "spec", 99), 1);
    CHECK_EQ(revisionAt(log, "", 29), 1);
    CHECK_EQ(revisionAt(log, "", 30), 2);
    const std::vector<ContractRevision> shuffled = {log[1], log[0]};
    CHECK_EQ(revisionAt(shuffled, "game", 25), 3);   // the order of the list does not matter

    const Plan p = tree();
    const std::vector<ContractRevision> nodes = {log[0], log[1], log[2]};
    // own contract: reopen; only after the accepting job's submission counts
    CHECK(stalenessOf(p, nodes, "game", 25) == Staleness::fresh);     // both revisions came before
    CHECK(stalenessOf(p, nodes, "game", 15) == Staleness::reopen);    // revision 3 came after
    CHECK(stalenessOf(p, nodes, "game", 20) == Staleness::fresh);     // a revision at the submission's own sequence was consumed by it
    CHECK(stalenessOf(p, nodes, "spec", 1) == Staleness::fresh);
    // an ancestor's revision (a branch's, the root's): stale
    CHECK(stalenessOf(p, nodes, "wm.core", 10) == Staleness::stale);          // wm revised at 15
    CHECK(stalenessOf(p, nodes, "wm.apps.clock", 10) == Staleness::stale);    // two generations up
    CHECK(stalenessOf(p, nodes, "wm.core", 15) == Staleness::fresh);
    CHECK(stalenessOf(p, nodes, "game", 1) == Staleness::reopen);
    CHECK(stalenessOf(p, nodes, "spec", 1) == Staleness::fresh);              // a sibling's revision is nothing it consumed
    CHECK(stalenessOf(p, log, "spec", 29) == Staleness::stale);               // the root's contract (revised at 30) is every node's
    CHECK(stalenessOf(p, log, "spec", 30) == Staleness::fresh);
    // a dependency's revision: stale; a dependant's own revision outranks it
    Plan d = tree();
    for (auto& it : d.items) if (it.id == "spec") it.deps = {"game"};
    CHECK(stalenessOf(d, nodes, "spec", 12) == Staleness::stale);
    CHECK(stalenessOf(d, nodes, "spec", 20) == Staleness::fresh);
    const std::vector<ContractRevision> both = {{"game", 2, "r", "a", 20}, {"spec", 2, "r", "a", 21}};
    CHECK(stalenessOf(d, both, "spec", 10) == Staleness::reopen);
    // the root itself is never stale
    CHECK(stalenessOf(p, log, "", 0) == Staleness::fresh);
}

static WorkItem revisionOf(const WorkItem& before) { WorkItem r = before; r.rev = before.rev + 1; return r; }

static void narrowing()
{
    // keys and values
    CHECK_EQ(narrowKeyProblem("critique.reviewer", "none"), std::string(""));
    CHECK_EQ(narrowKeyProblem("critique.reviewer", "independent"), std::string(""));
    CHECK(has(narrowKeyProblem("critique.reviewer", "maybe"), "none or independent"));
    CHECK_EQ(narrowKeyProblem("critique.panel", "1"), std::string(""));
    CHECK(!narrowKeyProblem("critique.panel", "3").empty());
    CHECK_EQ(narrowKeyProblem("critique.scope", "echo"), std::string(""));
    CHECK(!narrowKeyProblem("critique.scope", "always").empty());
    CHECK_EQ(narrowKeyProblem("delegate.maxDepth", "8"), std::string(""));
    CHECK(!narrowKeyProblem("delegate.maxDepth", "65").empty());
    CHECK(!narrowKeyProblem("delegate.maxDepth", "0").empty());
    CHECK(!narrowKeyProblem("delegate.maxDepth", "two").empty());
    CHECK(has(narrowKeyProblem("budget.passes.leaf", "2"), "budget.passes.leaf"));   // names the key
    CHECK(has(narrowKeyProblem("kit.testRule", "kit"), "not a parameter a node may narrow"));

    const std::vector<std::string> may = {"budget", "critique", "delegate", "kit"};
    WorkItem before = item("game", {"src/game.js"});
    before.constraints = {"no network"};
    before.budget.passes = 4;
    before.budget.tokens = 1000;
    before.narrow = {{"critique.scope", "echo"}};
    const auto problem = [&](const std::function<void(WorkItem&)>& edit, const std::vector<std::string>& allowed = {"budget", "critique", "delegate", "kit"}) {
        WorkItem r = revisionOf(before);
        edit(r);
        return narrowingProblem(before, r, allowed);
    };
    CHECK_EQ(problem([](WorkItem&) {}), std::string(""));                                                    // a plain revision of the card
    CHECK_EQ(problem([](WorkItem& r) { r.card.contract = "new"; r.constraints.push_back("one file"); r.budget.passes = 3; r.narrow["critique.scope"] = "off"; }), std::string(""));
    CHECK(has(problem([](WorkItem& r) { r.rev = 5; }), "the revision after 1 is 2"));
    CHECK(has(problem([](WorkItem& r) { r.rev = 1; }), "the revision after 1 is 2"));
    CHECK(has(problem([](WorkItem& r) { r.id = "other"; }), "keeps the id"));
    CHECK(has(problem([](WorkItem& r) { r.files.push_back("src/x.js"); }), "not the files"));
    CHECK(has(problem([](WorkItem& r) { r.deps = {"spec"}; }), "not the dependencies"));
    CHECK(has(problem([](WorkItem& r) { r.kit = "web/library@1"; }), "kit or the region"));
    CHECK(has(problem([](WorkItem& r) { r.region = "a.b"; }), "kit or the region"));
    CHECK(has(problem([](WorkItem& r) { r.constraints.clear(); }), "never remove one ('no network')"));
    CHECK(has(problem([](WorkItem& r) { r.budget.passes = 5; }), "never widen"));
    CHECK(has(problem([](WorkItem& r) { r.budget.passes = 0; }), "never widen"));          // 0 is no limit of its own: wider than 4
    CHECK(has(problem([](WorkItem& r) { r.budget.tokens = 1001; }), "never widen"));
    CHECK(has(problem([](WorkItem& r) { r.budget.tokens = 0; }), "never widen"));
    CHECK_EQ(problem([](WorkItem& r) { r.budget.costUnits = 5; r.budget.wallSeconds = 9; }), std::string(""));   // a limit the item had none of
    CHECK(has(problem([](WorkItem& r) { r.narrow.clear(); }), "give up the narrowing of 'critique.scope'"));
    CHECK(has(problem([](WorkItem& r) { r.narrow["critique.scope"] = "reviewed"; }), "never widen it ('echo' to 'reviewed')"));
    CHECK(has(problem([](WorkItem& r) { r.narrow["critique.panel"] = "9"; }), "narrow"));
    CHECK(has(problem([](WorkItem& r) { r.narrow["nothing"] = "1"; }), "'nothing' is not a parameter"));
    CHECK(has(problem([](WorkItem&) {}, {"budget", "delegate"}), "'critique.scope' (child.mayNarrow lacks 'critique')"));
    CHECK(has(problem([](WorkItem&) {}, {"critique"}), "narrow its budget"));

    // a whole plan against its process: the key's block, the value against the nearest ancestor that narrows it (else the process), a delegate that exists
    LoopProcess proc = process();   // iterative: reviewer independent, scope echo, panel 1, delegate maxDepth 4
    Plan p = tree();
    CHECK_EQ(planNarrowingProblem(p, proc), std::string(""));
    for (auto& it : p.items) if (it.id == "wm") it.narrow = {{"delegate.maxDepth", "3"}, {"critique.reviewer", "none"}};
    CHECK_EQ(planNarrowingProblem(p, proc), std::string(""));
    for (auto& it : p.items) if (it.id == "wm.apps") it.narrow = {{"delegate.maxDepth", "3"}};    // equal to its parent's: allowed
    CHECK_EQ(planNarrowingProblem(p, proc), std::string(""));
    for (auto& it : p.items) if (it.id == "wm.apps") it.narrow = {{"delegate.maxDepth", "4"}};    // wider than 'wm' allows
    CHECK(has(planNarrowingProblem(p, proc), "wider than 'wm' allows ('3')"));
    for (auto& it : p.items) if (it.id == "wm.apps") it.narrow = {{"critique.reviewer", "independent"}};
    CHECK(has(planNarrowingProblem(p, proc), "wider than 'wm' allows ('none')"));
    for (auto& it : p.items) if (it.id == "wm.apps") it.narrow.clear();
    for (auto& it : p.items) if (it.id == "game") it.narrow = {{"critique.panel", "2"}};          // the process's panel is 1
    CHECK(has(planNarrowingProblem(p, proc), "wider than the process allows ('1')"));
    for (auto& it : p.items) if (it.id == "game") it.narrow.clear();
    LoopProcess closed = proc;
    closed.mayNarrow = {"budget"};
    for (auto& it : p.items) if (it.id == "game") it.narrow = {{"critique.scope", "off"}};
    CHECK(has(planNarrowingProblem(p, closed), "does not let a node narrow 'critique.scope'"));
    for (auto& it : p.items) if (it.id == "game") it.narrow.clear();
    for (auto& it : p.items) if (it.id == "wm") it.narrow.clear();
    for (auto& it : p.items) if (it.id == "game") it.budget.tokens = 10;
    CHECK_EQ(planNarrowingProblem(p, closed), std::string(""));
    closed.mayNarrow = {"critique"};
    CHECK(has(planNarrowingProblem(p, closed), "does not let a node narrow its budget"));
    LoopProcess jobsOnly = proc;
    jobsOnly.delegate.reset();
    for (auto& it : p.items) if (it.id == "game") { it.budget = {}; it.narrow = {{"delegate.maxDepth", "2"}}; }
    CHECK(has(planNarrowingProblem(p, jobsOnly), "has no delegate to narrow"));
}

static void revising()
{
    const WorkItem before = item("game", {"src/game.js"});
    std::map<std::string, FieldChange> changes;
    changes["card.acceptance"] = {{"first", "second", "third"}, true};
    changes["complexity"] = {{"4"}, false};
    changes["title"] = {{"Game"}, false};
    changes["constraints"] = {{"one file"}, true};
    const auto r = revisedItem(before, changes);
    CHECK(r.has_value());
    if (r) {
        CHECK_EQ(r->rev, 2);
        CHECK_EQ(r->card.acceptance, (Strings{"first", "second", "third"}));
        CHECK_EQ(r->complexity, 4);
        CHECK_EQ(r->title, std::string("Game"));
        CHECK_EQ(r->constraints, Strings{"one file"});
        CHECK_EQ(r->files, before.files);
        CHECK_EQ(narrowingProblem(before, *r, {"budget"}), std::string(""));   // what it produces is always a revision narrowingProblem accepts
        const auto again = revisedItem(*r, {{"constraints", {{"one file", "no cdn"}, true}}});
        CHECK(again && again->constraints == (Strings{"one file", "no cdn"}) && again->rev == 3);   // constraints are added to, never replaced
    }
    CHECK(has(revisedItem(before, {{"files", {{"x"}, true}}}).error_or(""), "'files' is not a field a revision may change"));
    CHECK(has(revisedItem(before, {{"card.acceptance", {{"x"}, false}}}).error_or(""), "takes a list"));
    CHECK(has(revisedItem(before, {{"title", {{"a", "b"}, true}}}).error_or(""), "takes one text"));
    CHECK(has(revisedItem(before, {{"complexity", {{"9"}, false}}}).error_or(""), "from 1 to 5"));
    CHECK(has(revisedItem(before, {{"complexity", {{"x"}, false}}}).error_or(""), "from 1 to 5"));
    CHECK_EQ(before.rev, 1);
    CHECK(listed(revisablePaths(), "card.contract") && !listed(revisablePaths(), "files"));
    CHECK_EQ(std::string(revisableKind("gate.minTests")), std::string("number"));
    CHECK_EQ(std::string(revisableKind("goal")), std::string("text"));
    CHECK_EQ(std::string(revisableKind("deps")), std::string(""));
}

static LedgerRecord ledger(const std::string& item, double in, double out, double cost = 0)
{
    LedgerRecord r;
    r.workflow = "w-000001";
    r.item = item;
    r.tokensIn = in;
    r.tokensOut = out;
    r.costUnits = cost;
    return r;
}

static void budgets()
{
    LoopProcess proc = process();
    proc.budget.reservePercent = 20;
    proc.budget.tokens = 0;
    Envelope flags;

    // unlimited stays unlimited all the way down; passes by kind
    Plan p;
    p.kit = "web/app@1";
    p.items = {item("a", {"src/a.js"}, {}, 1), item("b", {}, {"b.x", "b.y"}, 3), item("b.x", {"src/bx.js"}), item("b.y", {"src/by.js"}, {}, 1)};
    const Envelope none = envelopeOf(proc, p, "b.x", flags);
    CHECK(none.tokens == 0 && none.costUnits == 0 && none.wallSeconds == 0);
    CHECK_EQ(none.passes, proc.budget.leafPasses);
    CHECK_EQ(none.ceiling, proc.budget.ceiling);   // iterative: leaf 3, ceiling 5
    CHECK_EQ(envelopeOf(proc, p, "b", flags).passes, proc.budget.branchPasses);
    CHECK_EQ(envelopeOf(proc, p, "b", flags).ceiling, 0);   // a branch has no ceiling
    CHECK_EQ(envelopeOf(proc, p, "", flags).passes, 1);
    CHECK_EQ(envelopeOf(proc, p, "nothing", flags).passes, proc.budget.leafPasses);

    // division: the root keeps 20 %, children share the rest by complexity (a 1, b 3), b keeps 20 % for its integration
    flags.tokens = 10000;
    flags.costUnits = 1.0;
    flags.wallSeconds = 1000;
    CHECK(envelopeOf(proc, p, "", flags).tokens == 10000);
    const Envelope a = envelopeOf(proc, p, "a", flags), b = envelopeOf(proc, p, "b", flags), bx = envelopeOf(proc, p, "b.x", flags), by = envelopeOf(proc, p, "b.y", flags);
    CHECK(std::abs(a.tokens - 2000) < 1e-9 && std::abs(b.tokens - 6000) < 1e-9);
    CHECK(std::abs(bx.tokens - 2400) < 1e-9 && std::abs(by.tokens - 2400) < 1e-9);
    CHECK(std::abs(a.costUnits - 0.2) < 1e-9 && std::abs(bx.costUnits - 0.24) < 1e-9);
    CHECK(std::abs(a.wallSeconds - 200) < 1e-9 && std::abs(bx.wallSeconds - 240) < 1e-9);
    CHECK(a.tokens + b.tokens <= 10000 * 0.8 + 1e-9);   // never more than the root hands out

    // the process's own envelope is the base; the run's flags override it
    LoopProcess withBase = proc;
    withBase.budget.tokens = 5000;
    CHECK(envelopeOf(withBase, p, "", {}).tokens == 5000);
    CHECK(envelopeOf(withBase, p, "", flags).tokens == 10000);
    CHECK(std::abs(envelopeOf(withBase, p, "a", {}).tokens - 1000) < 1e-9);

    // a node's own budget narrows its share and never widens it; it can limit itself under an unlimited parent
    Plan n = p;
    for (auto& it : n.items) if (it.id == "a") it.budget = {2, 500, 0.05, 30};
    const Envelope an = envelopeOf(proc, n, "a", flags);
    CHECK(an.tokens == 500 && std::abs(an.costUnits - 0.05) < 1e-9 && an.wallSeconds == 30 && an.passes == 2);
    CHECK_EQ(an.ceiling, 0);                        // it narrowed its passes itself: no extension by an arbitrator
    for (auto& it : n.items) if (it.id == "a") it.budget = {99, 99999, 9, 9999};
    const Envelope aw = envelopeOf(proc, n, "a", flags);
    CHECK(aw.tokens == 2000 && std::abs(aw.costUnits - 0.2) < 1e-9 && aw.wallSeconds == 200 && aw.passes == proc.budget.leafPasses);   // the share holds
    CHECK(has(budgetProblem(proc, n, flags), "item 'a': its token budget of 99999 is over its share of 2000"));
    for (auto& it : n.items) if (it.id == "a") it.budget = {0, 0, 0, 5000};
    CHECK(has(budgetProblem(proc, n, flags), "wall-time budget"));
    for (auto& it : n.items) if (it.id == "a") it.budget = {1, 2000, 0.2, 200};   // exactly the share is fine
    CHECK_EQ(budgetProblem(proc, n, flags), std::string(""));
    CHECK_EQ(budgetProblem(proc, n, {}), std::string(""));   // unlimited parent: any limit is narrower
    for (auto& it : n.items) if (it.id == "a") it.budget = {0, 7, 0, 0};
    const Envelope unlimitedParent = envelopeOf(proc, n, "a", {});
    CHECK(unlimitedParent.tokens == 7 && unlimitedParent.costUnits == 0);

    // passes below a branch that narrowed its own do not change, and a leaf ceiling needs a ceiling above the passes
    LoopProcess noCeiling = proc;
    noCeiling.budget.ceiling = 0;
    CHECK_EQ(envelopeOf(noCeiling, p, "a", flags).ceiling, 0);

    // spend over synthetic ledger and job records: the node's subtree, the root everything
    const std::vector<LedgerRecord> records = {ledger("a", 100, 50, 0.01), ledger("b", 10, 5), ledger("b.x", 200, 100, 0.02), ledger("b.x", 1, 1), ledger("b.y", 7, 3),
                                               ledger("ab", 1000, 1000), ledger("", 4, 4)};
    JobRecord j1, j2, j3, j4, j5;
    j1.spec.item = "b.x"; j1.startedAt = 100; j1.finishedAt = 130;
    j2.spec.item = "b"; j2.startedAt = 200; j2.finishedAt = 210.5;
    j3.spec.item = "a"; j3.startedAt = 50; j3.finishedAt = 60;
    j4.spec.item = "b.y"; j4.startedAt = 300; j4.finishedAt = 0;   // still running: no wall time yet
    j5.spec.item = "ab"; j5.startedAt = 1; j5.finishedAt = 1000;
    const std::vector<const JobRecord*> jobs = {&j1, &j2, &j3, &j4, &j5, nullptr};
    const Spend sb = spendOf("b", records, jobs, 2);
    CHECK(sb.tokens == 10 + 5 + 300 + 2 + 10 && sb.passes == 2);   // b, b.x (twice), b.y; not "ab"
    CHECK(std::abs(sb.costUnits - 0.02) < 1e-9);
    CHECK(std::abs(sb.wallSeconds - 40.5) < 1e-9);
    CHECK(envelopeOf(proc, p, "a", flags).lifetime >= kLifetimeBriefs * proc.budget.leafPasses && spendOf("b", records, jobs, 2, 9).lifetime == 9);
    const Spend sx = spendOf("b.x", records, jobs, 1);
    CHECK(sx.tokens == 302 && sx.wallSeconds == 30);
    const Spend sr = spendOf("", records, jobs, 4);
    CHECK(sr.tokens == 150 + 15 + 302 + 10 + 2000 + 8);
    CHECK(sr.wallSeconds == 30 + 10.5 + 10 + 999);
    CHECK(spendOf("zzz", records, jobs, 0).tokens == 0);

    // percent left: unlimited is 100, rounded down, never below 0
    Envelope e;
    e.passes = 3; e.tokens = 1000; e.costUnits = 2; e.wallSeconds = 100;
    CHECK_EQ(leftPercent(e, {}, NodeFacts::passes), 100);
    CHECK_EQ(leftPercent(e, {1, 0, 0, 0}, NodeFacts::passes), 66);
    CHECK_EQ(leftPercent(e, {3, 0, 0, 0}, NodeFacts::passes), 0);
    CHECK_EQ(leftPercent(e, {5, 0, 0, 0}, NodeFacts::passes), 0);
    CHECK_EQ(leftPercent(e, {0, 100, 0, 0}, NodeFacts::tokens), 90);
    CHECK_EQ(leftPercent(e, {0, 1000, 0, 0}, NodeFacts::tokens), 0);
    CHECK_EQ(leftPercent(e, {0, 0, 0.5, 0}, "costUnits"), 75);
    CHECK_EQ(leftPercent(e, {0, 0, 0, 99.5}, "wallSeconds"), 0);
    CHECK_EQ(leftPercent(e, {0, 0, 0, 7}, "wallSeconds"), 93);
    CHECK_EQ(leftPercent(Envelope{}, {9, 9, 9, 9}, "tokens"), 100);
    CHECK_EQ(leftPercent(e, {}, "passes"), 100);
    CHECK_EQ(leftPercent(e, {}, "colour"), -1);
}

static PassRecord pass(int n, int met, int nowOpen, int resolved = 0, int maxValue = 0)
{
    PassRecord r;
    r.pass = n;
    r.gatePassed = true;
    r.statementsMet = met;
    r.nowOpen = nowOpen;
    r.nowResolved = resolved;
    r.maxResolvedValue = maxValue;
    return r;
}

static StopVerdict ruled(const std::vector<PassRecord>& h, const StopParams& stop, const Envelope& env = {}, const Spend& spent = {}, bool held = false, bool floorMet = false,
                         bool continueUsed = false, bool ceilingGranted = false)
{
    StopInput in;
    in.history = h;
    in.stop = stop;
    in.envelope = env;
    in.spent = spent;
    in.held = held;
    in.floorMet = floorMet;
    in.continueUsed = continueUsed;
    in.ceilingGranted = ceilingGranted;
    return stopRule(in);
}

static void termination()
{
    StopParams all;
    all.converged = 2;
    all.oscillation = 2;
    all.diminishing = true;
    const StopParams off;
    Envelope env;
    env.passes = 3;
    env.ceiling = 5;
    env.tokens = 1000;

    // nothing holds: another pass
    CHECK(ruled({pass(1, 1, 2)}, all, env, {1, 100, 0, 0}).kind == StopKind::none);
    CHECK(ruled({}, all, env).kind == StopKind::none);

    // held first: nothing is decided while a blocking request is open, not even done
    CHECK(ruled({pass(1, 2, 0)}, all, env, {}, true, true).kind == StopKind::held);
    CHECK(actionOf(ruled({pass(1, 2, 0)}, all, env, {}, true, true), true) == StopAction::wait);

    // rule 1: done needs the floor AND no now finding
    CHECK(ruled({pass(1, 2, 0)}, all, env, {1, 0, 0, 0}, false, true).kind == StopKind::done);
    CHECK(ruled({pass(1, 2, 1)}, all, env, {1, 0, 0, 0}, false, true).kind == StopKind::none);
    CHECK(ruled({pass(1, 2, 0)}, all, env, {1, 0, 0, 0}, false, false).kind == StopKind::none);
    CHECK(ruled({pass(3, 2, 0)}, all, env, {3, 0, 0, 0}, false, true).kind == StopKind::done);   // done outranks a spent budget

    // rule 2: passes (the envelope's, then the ceiling once granted), tokens, cost and wall time at 100 %
    CHECK(ruled({pass(2, 1, 1)}, off, env, {2, 0, 0, 0}).kind == StopKind::none);
    CHECK(ruled({pass(3, 1, 1)}, off, env, {3, 0, 0, 0}).kind == StopKind::budget);
    CHECK(has(ruled({pass(3, 1, 1)}, off, env, {3, 0, 0, 0}).reasons.at(0), "passes 3 of 3"));
    CHECK(ruled({pass(4, 1, 1)}, off, env, {4, 0, 0, 0}, false, false, false, true).kind == StopKind::none);     // an arbitrator's continue: up to the ceiling
    CHECK(ruled({pass(5, 1, 1)}, off, env, {5, 0, 0, 0}, false, false, false, true).kind == StopKind::budget);
    Envelope noCeiling = env;
    noCeiling.ceiling = 0;
    CHECK(ruled({pass(4, 1, 1)}, off, noCeiling, {4, 0, 0, 0}, false, false, false, true).kind == StopKind::budget);   // a grant with nothing to reach
    CHECK(ruled({pass(1, 1, 1)}, off, env, {1, 999, 0, 0}).kind == StopKind::none);
    CHECK(ruled({pass(1, 1, 1)}, off, env, {1, 1000, 0, 0}).kind == StopKind::budget);
    CHECK(has(ruled({pass(1, 1, 1)}, off, env, {1, 1200, 0, 0}).reasons.at(0), "tokens 1200 of 1000"));
    Envelope money;
    money.costUnits = 0.5;
    money.wallSeconds = 60;
    CHECK(ruled({pass(1, 1, 1)}, off, money, {1, 0, 0.49, 59}).kind == StopKind::none);
    CHECK(ruled({pass(1, 1, 1)}, off, money, {1, 0, 0.5, 0}).kind == StopKind::budget);
    CHECK(ruled({pass(1, 1, 1)}, off, money, {1, 0, 0, 60}).kind == StopKind::budget);
    CHECK(ruled({pass(1, 1, 1)}, off, Envelope{}, {99, 1e9, 1e9, 1e9}).kind == StopKind::none);   // unlimited
    CHECK(actionOf(ruled({pass(3, 1, 1)}, off, env, {3, 0, 0, 0}), true) == StopAction::accept);
    CHECK_EQ(std::string(deficiencyOf(StopKind::budget)), std::string("budget-spent"));

    // rule 3: converged, N passes in a row with the same met count and no now finding resolved
    CHECK(ruled({pass(1, 1, 2), pass(2, 1, 2)}, all, {}).kind == StopKind::converged);
    CHECK(ruled({pass(1, 1, 2), pass(2, 1, 2)}, off, {}).kind == StopKind::none);                       // off
    CHECK(ruled({pass(1, 1, 2), pass(2, 2, 1)}, all, {}).kind == StopKind::none);                       // one more met
    CHECK(ruled({pass(1, 1, 2), pass(2, 1, 1, 1, 1)}, all, {}).kind == StopKind::none);                 // a finding was resolved
    CHECK(ruled({pass(1, 1, 2)}, all, {}).kind == StopKind::none);                                      // not enough passes
    CHECK(ruled({pass(1, 0, 2), pass(2, 1, 2), pass(3, 1, 2)}, all, {}).kind == StopKind::converged);   // only the last two count
    StopParams three = all;
    three.converged = 3;
    CHECK(ruled({pass(1, 1, 2), pass(2, 1, 2)}, three, {}).kind == StopKind::none);
    CHECK(ruled({pass(1, 1, 2), pass(2, 1, 2), pass(3, 1, 2)}, three, {}).kind == StopKind::converged);
    CHECK(actionOf(ruled({pass(1, 1, 2), pass(2, 1, 2)}, all, {}), true) == StopAction::arbitrate);
    CHECK(actionOf(ruled({pass(1, 1, 2), pass(2, 1, 2)}, all, {}), false) == StopAction::acceptWithDeficiency);
    CHECK_EQ(std::string(deficiencyOf(StopKind::converged)), std::string("converged"));

    {   // converged: the pass handed back what the pass before was reviewed on, so new findings do not buy another
        PassRecord same1 = pass(1, 1, 1), same2 = pass(2, 1, 1, 1, 2);
        same1.artefact = same2.artefact = "tree-9";
        CHECK(ruled({same1, same2}, all, {}).kind == StopKind::converged);
        CHECK(ruled({same1, same2}, off, {}).kind == StopKind::none);
        PassRecord asksNothing = pass(2, 1, 0, 1, 2);   // it resolved what was open, so the count rule does not end it either
        asksNothing.artefact = "tree-9";
        CHECK(ruled({same1, asksNothing}, all, {}).kind != StopKind::converged);   // nothing is open: there is no other pass to refuse, the node is accepted
        same2.artefact = "tree-10";
        CHECK(ruled({same1, same2}, all, {}).kind == StopKind::none);
    }

    // rule 4: oscillation by fingerprint (resolved at pass k, raised again by pass k + window) and by output
    PassRecord p1 = pass(1, 1, 1), p2 = pass(2, 1, 1, 1, 2), p3 = pass(3, 2, 1);
    p1.raised = {"f3"};
    p2.resolved = {"f3"};
    p2.raised = {"g"};
    p3.raised = {"f3"};
    StopParams osc;
    osc.oscillation = 2;
    CHECK(ruled({p1, p2, p3}, osc, {}).kind == StopKind::oscillation);
    CHECK(has(ruled({p1, p2, p3}, osc, {}).reasons.at(0), "finding f3 was resolved at pass 2 and raised again at pass 3"));
    StopParams osc1 = osc;
    osc1.oscillation = 1;
    CHECK(ruled({p1, p2, p3}, osc1, {}).kind == StopKind::oscillation);                      // within one pass
    PassRecord p4 = pass(4, 2, 1);
    p4.raised = {"f3"};
    CHECK(ruled({p1, p2, pass(3, 2, 1), p4}, osc1, {}).kind == StopKind::none);              // resolved at 2, raised at 4: outside a window of 1
    CHECK(ruled({p1, p2, pass(3, 2, 1), p4}, osc, {}).kind == StopKind::oscillation);        // inside a window of 2
    CHECK(ruled({p1, p2, p3}, off, {}).kind == StopKind::none);
    PassRecord a1 = pass(1, 1, 1), a2 = pass(2, 1, 1, 1, 2), a3 = pass(3, 1, 1, 1, 2);
    a1.artefact = "x"; a2.artefact = "y"; a3.artefact = "x";                                 // ok, bug, ok
    CHECK(ruled({a1, a2, a3}, osc, {}).kind == StopKind::oscillation);
    CHECK(has(ruled({a1, a2, a3}, osc, {}).reasons.at(0), "the output of pass 3 is the output of pass 1"));
    a1.artefact = "y"; a2.artefact = "x"; a3.artefact = "x";                                 // the pass before: a pass that changed nothing is converged's
    CHECK(ruled({a1, a2, a3}, osc, {}).kind == StopKind::none);
    a1.artefact = ""; a3.artefact = "";
    CHECK(ruled({a1, a2, a3}, osc, {}).kind == StopKind::none);                              // an unknown artefact is not a repeat
    CHECK(actionOf(ruled({p1, p2, p3}, osc, {}), true) == StopAction::arbitrate);
    CHECK(actionOf(ruled({p1, p2, p3}, osc, {}), false) == StopAction::acceptWithDeficiency);
    CHECK_EQ(std::string(deficiencyOf(StopKind::oscillation)), std::string("oscillating"));
    CHECK_EQ(std::string(deficiencyOf(StopKind::done)), std::string(""));

    // rule 5: diminishing returns, and the one `continue` the review may ask for
    StopParams dim;
    dim.diminishing = true;
    PassRecord d1 = pass(1, 1, 3), d2 = pass(2, 1, 1, 2, 1);
    d1.resolved = {};
    d2.resolved = {"f1", "f2"};
    CHECK(ruled({d1, d2}, dim, {}).kind == StopKind::diminishing);                           // resolved only value-1 findings
    CHECK(ruled({d1, d2}, off, {}).kind == StopKind::none);
    d2.maxResolvedValue = 2;
    CHECK(ruled({d1, d2}, dim, {}).kind == StopKind::none);                                  // one was worth 2
    d2.resolved.clear();
    d2.maxResolvedValue = 0;
    CHECK(ruled({d1, d2}, dim, {}).kind == StopKind::none);                                  // nothing resolved is not "small": that is converged's
    PassRecord t1 = pass(1, 1, 3, 0, 0), t2 = pass(2, 1, 2, 2, 3), t3 = pass(3, 1, 2, 1, 3);
    t1.tokens = 100; t2.tokens = 100; t3.tokens = 250;
    t2.resolved = {"a", "b"};
    t3.resolved = {"c"};
    CHECK(ruled({t1, t2, t3}, dim, {}).kind == StopKind::diminishing);                       // more than twice the tokens for fewer findings
    t3.tokens = 200;
    CHECK(ruled({t1, t2, t3}, dim, {}).kind == StopKind::none);                              // exactly twice is not more
    t3.tokens = 250;
    t3.resolved = {"c", "d"};
    CHECK(ruled({t1, t2, t3}, dim, {}).kind == StopKind::none);                              // the same number resolved
    d2.resolved = {"f1"};
    d2.maxResolvedValue = 1;
    d2.continueAsked = true;
    const auto granted = ruled({d1, d2}, dim, {});
    CHECK(granted.kind == StopKind::none && granted.continued && actionOf(granted, true) == StopAction::proceed);
    CHECK(ruled({d1, d2}, dim, {}, {}, false, false, true).kind == StopKind::diminishing);   // one continue per node
    CHECK(actionOf(ruled({d1, d2}, dim, {}, {}, false, false, true), false) == StopAction::accept);

    // the order: done, then budget, then 3, 4, 5
    CHECK(ruled({pass(1, 1, 2), pass(2, 1, 2)}, all, env, {3, 0, 0, 0}).kind == StopKind::budget);
    CHECK_EQ(std::string(toString(StopKind::held)), std::string("held"));
}

static Finding finding(const std::string& id, Question q, const std::string& trace, char cost = 'S', int value = 1, Disposition proposed = Disposition::now)
{
    Finding f;
    f.id = id;
    f.question = q;
    f.text = "text of " + id;
    f.anchor = "tests/game.test.mjs:" + id.substr(1);
    f.trace = trace;
    f.cost = cost;
    f.value = value;
    f.proposed = proposed;
    f.fingerprint = fingerprintOf(f.text, f.anchor);
    return f;
}

static void guardAndScope()
{
    // constraint and wrong are now, whatever they cost and whatever is left, unless nothing asked for them: then the reviewer's proposal stands (calc-haiku-qt-3)
    CHECK(guardDisposition(finding("f1", Question::constraint, "contract", 'L'), 0, false, false) == Disposition::now);
    CHECK(guardDisposition(finding("f1", Question::wrong, "a1", 'L', 1, Disposition::declined), 0, true, true) == Disposition::now);
    for (const Disposition proposed : {Disposition::now, Disposition::registered, Disposition::declined})
        CHECK(guardDisposition(finding("f1", Question::wrong, "extra", 'S', 1, proposed), 100, false, false) == proposed);
    // What an accepting review only registers against the contract is the parent's to settle (calc-haiku-full-22); worth 1 it stays polish.
    const Finding settle = finding("f1", Question::wrong, "contract", 'S', 2, Disposition::registered);
    CHECK(guardDisposition(settle, 100, false, false, {.reviewAccepted = true}) == Disposition::askParent);
    CHECK(guardDisposition(settle, 100, false, false) == Disposition::now);
    CHECK(guardDisposition(finding("f1", Question::wrong, "a1", 'S', 2, Disposition::registered), 100, false, false, {.reviewAccepted = true}) == Disposition::now);
    // traced findings: now when the cost fits what is left of the tokens (S 10, M 25, L 50), else ask the parent
    for (const char* trace : {"a3", "R1", "contract"}) {
        CHECK(guardDisposition(finding("f2", Question::gap, trace, 'S'), 10, false, false) == Disposition::now);
        CHECK(guardDisposition(finding("f2", Question::gap, trace, 'S'), 9, false, false) == Disposition::askParent);
        CHECK(guardDisposition(finding("f2", Question::depth, trace, 'M'), 25, false, false) == Disposition::now);
        CHECK(guardDisposition(finding("f2", Question::more, trace, 'M'), 24, false, false) == Disposition::askParent);
        CHECK(guardDisposition(finding("f2", Question::evidence, trace, 'L'), 50, false, false) == Disposition::now);
        CHECK(guardDisposition(finding("f2", Question::gap, trace, 'L'), 49, false, false) == Disposition::askParent);
        CHECK(guardDisposition(finding("f2", Question::gap, trace, 'S', 1, Disposition::registered), 100, false, false) == Disposition::now);   // the reviewer cannot demote a requirement
    }
    // extra: registered, except one per pass that is cheap, worth 3, with more than half the budget left and no other contract touched
    const Finding good = finding("f3", Question::more, "extra", 'S', 3);
    CHECK(guardDisposition(good, 51, false, false) == Disposition::now);
    CHECK(guardDisposition(good, 50, false, false) == Disposition::registered);   // exactly half is not more than half
    CHECK(guardDisposition(good, 51, true, false) == Disposition::registered);    // one per pass
    CHECK(guardDisposition(good, 51, false, true) == Disposition::registered);    // another node's contract
    CHECK(guardDisposition(finding("f3", Question::more, "extra", 'M', 3), 100, false, false) == Disposition::registered);
    CHECK(guardDisposition(finding("f3", Question::more, "extra", 'S', 2), 100, false, false) == Disposition::registered);
    CHECK(guardDisposition(finding("f3", Question::more, "extra", 'S', 1, Disposition::declined), 100, false, false) == Disposition::declined);
    CHECK(guardDisposition(finding("f3", Question::more, "nonsense"), 100, false, false) == Disposition::registered);   // a trace that names nothing is not in scope
    // An accepted review stays accepted: a finding worth 1 that it did not ask for now is registered, whatever it is traced to or called.
    for (const Question q : {Question::gap, Question::wrong}) {
        const Finding polish = finding("f4", q, "contract", 'S', 1, Disposition::registered);
        CHECK(guardDisposition(polish, 100, false, false, {.reviewAccepted = true}) == Disposition::registered);
        CHECK(guardDisposition(polish, 100, false, false) == Disposition::now);
    }
    CHECK(guardDisposition(finding("f4", Question::gap, "a1", 'S', 2, Disposition::registered), 100, false, false, {true, true, true}) == Disposition::now);   // worth more than polish
    CHECK(guardDisposition(finding("f4", Question::gap, "contract"), 100, false, false, {.reviewAccepted = true}) == Disposition::now);         // accepted, yet asked for now
    // Worth 1 is registered even when asked now, once every statement is met or an earlier pass registered it (calc-haiku-full-15: an unused import).
    const Finding asked = finding("f4", Question::wrong, "contract");
    CHECK(guardDisposition(asked, 100, false, false, {.statementsMet = true}) == Disposition::registered);
    CHECK(guardDisposition(asked, 100, false, false, {.registeredBefore = true}) == Disposition::registered);
    CHECK(guardDisposition(asked, 100, false, false) == Disposition::now);
    CHECK_EQ(std::string(toString(Disposition::askParent)), std::string("ask-parent"));
    CHECK_EQ(std::string(toString(Question::evidence)), std::string("evidence"));

    {   // whose files a finding needs: a developer is never sent back for a test only its tester can write (calc-haiku-3), nor for another's file
        Plan plan;
        WorkItem tests, code;
        tests.id = "test-parse"; tests.files = {"tests/parse.test.mjs"}; tests.gate.tests = {"tests/parse.test.mjs"};
        code.id = "dev-parse"; code.files = {"src/parse.js"}; code.gate.tests = {"tests/parse.test.mjs"};
        plan.items = {tests, code};
        plan.scaffold = {{"src/types.js", "export {};\n"}};
        Finding f = finding("f1", Question::evidence, "a2");
        f.anchor = "src/parse.js:1";
        CHECK(findingOwner(plan, code, f) == std::optional<std::string>{"test-parse"});   // asks for a test the developer may not write
        CHECK(!fileOwner(plan, code, code.files.front()) && fileOwner(plan, tests, code.files.front()) == std::optional<std::string>{code.id} && !fileOwner(plan, code, "no/such.file"));
        CHECK(findingOwner(plan, tests, f) == std::optional<std::string>{"dev-parse"});   // anchored in the developer's file
        f.anchor = "tests/parse.test.mjs:9";
        CHECK(!findingOwner(plan, tests, f).has_value());                               // the tester writes it
        f.anchor = "src/parse.js:1";
        f.question = Question::wrong;
        CHECK(!findingOwner(plan, code, f).has_value());                                // the developer's own code
        f.anchor = "tests/parse.test.mjs:4";
        CHECK(findingOwner(plan, code, f) == std::optional<std::string>{"test-parse"});   // another's file
        f.anchor = "src/types.js:1";
        CHECK(findingOwner(plan, code, f) == std::optional<std::string>{""});           // supplied: no node owns it
        f.anchor = "parseNumber";
        CHECK(!findingOwner(plan, code, f).has_value());                                // not a file of the plan
        // About a test, with no anchor in a file: its author's too (calc-haiku-full-23: a test's no-op assertion was sent to the author of the code).
        const std::vector<std::string> passing{"Escape after a result, from an operator button, clears", "adds two"};
        const auto ownerOf = [&](const char* text, const char* anchor = "") { f.text = text; f.anchor = anchor; return findingOwner(plan, code, f, passing); };
        for (const char* text : {"The \"Escape after a result, from an operator button\" test has a no-op assertion", "Test `adds two` asserts nothing", "tests/parse.test.mjs never presses a key",
                                 "In parse.test.mjs the second case checks nothing", "No test checks that the field is cleared", "No unit test covers R2"})
            CHECK(ownerOf(text) == std::optional<std::string>{"test-parse"});
        for (const char* text : {"parse() drops the sign, which the \"adds two\" test does not see", "The \"adds two\" button does nothing", "The \"Speed\" test shows no unit",
                                 "No error is shown when the test value is empty", "The parser throws in tests/parse.test.mjs"})
            CHECK(!ownerOf(text).has_value());
        CHECK(!ownerOf("The \"adds two\" test passes by accident: the sum is a constant", "src/parse.js:3").has_value());   // anchored in the code
    }

    // duplicates merge into the first, counted
    std::vector<Finding> flood;
    for (int i = 0; i < 20; ++i) {
        Finding f = finding("f" + std::to_string(i), Question::more, "extra");
        f.text = "idea " + std::string(static_cast<std::size_t>(i) + 1, 'z');   // digits do not tell findings apart, so the words do
        f.fingerprint = fingerprintOf(f.text, f.anchor);
        flood.push_back(f);
    }
    for (int i = 0; i < 10; ++i) { Finding dup = flood[static_cast<std::size_t>(i)]; dup.id = "d" + std::to_string(i); flood.push_back(dup); }
    const auto merged = mergeFindings(flood);
    CHECK_EQ(merged.findings.size(), std::size_t{20});
    CHECK_EQ(merged.duplicates, 10);
    CHECK_EQ(merged.findings.front().id, std::string("f0"));
    CHECK(mergeFindings({}).findings.empty());

    // fingerprints: line numbers, case and spacing do not matter, any other number does; the anchor's file does, its line does not
    CHECK_EQ(fingerprintOf("Test asserts  colours === 0 on line 32", "a.js:3"), fingerprintOf("test asserts colours === 0 on line 9", "a.js:99"));
    CHECK_EQ(fingerprintOf("see a.js:32 and lines 3-5", ""), fingerprintOf("see a.js:7 and lines 41-44", ""));
    CHECK(fingerprintOf("R1 is not met", "a.js:3") != fingerprintOf("R2 is not met", "a.js:3"));
    CHECK(fingerprintOf("1e400 shows Infinity", "") != fingerprintOf("1e4 shows Infinity", ""));
    CHECK(fingerprintOf("one", "a.js:3") != fingerprintOf("two", "a.js:3"));
    CHECK(fingerprintOf("one", "a.js:3") != fingerprintOf("one", "b.js:3"));
    CHECK_EQ(fingerprintOf("one", "a.js:3").size(), std::size_t{16});
    CHECK_EQ(fingerprintOf("x", "noline"), fingerprintOf("x", "noline"));

    // the echo check
    WorkItem it = item("game", {"src/game.js"});
    it.card.acceptance = {"WASD moves the car", "police respond to the wanted level"};
    Scope s;
    s.node = "game";
    s.statements = {{"a1", "pressing W accelerates the car"}, {"a2", "more police when wanted"}};
    CHECK(scopeProblems(s, it).empty());
    Scope missing = s;
    missing.statements.pop_back();
    CHECK(has(scopeProblems(missing, it).at(0), "does not say what a2 asks for"));
    Scope empty = s;
    empty.statements[0].second = "  ";
    CHECK(has(scopeProblems(empty, it).at(0), "own words for a1 are empty"));
    Scope twice = s;
    twice.statements.push_back({"a1", "again"});
    CHECK(has(scopeProblems(twice, it).at(0), "a1 twice"));
    Scope unknown = s;
    unknown.statements.push_back({"a9", "x"});
    CHECK(has(scopeProblems(unknown, it).at(0), "'a9', which is not a statement"));
    Scope excl = s;
    excl.exclusions = {"will not do: wasd  MOVES the car, ever", "a day and night cycle"};
    const auto exclProblems = scopeProblems(excl, it);
    CHECK_EQ(exclProblems.size(), std::size_t{1});
    CHECK(has(exclProblems.at(0), "repeats the words of a1"));
    it.rev = 2;
    CHECK(has(scopeProblems(s, it).at(0), "revision 1 of the contract, which is at revision 2"));
    s.contractRev = 2;
    CHECK(scopeProblems(s, it).empty());
}

static FloorInput baseFloor()
{
    FloorInput in;
    in.acceptance.statements = "required";
    in.acceptance.reviewer = "not-author";
    in.statements = {"a1", "a2", "a3"};
    in.coveredByTests = {"a1"};
    in.passingTests = {"WASD moves the car", "police respond"};
    in.harnessArtefacts = {"verdict:j-000007"};
    in.gatePassed = true;
    in.authorActor = "author:qwen3-6";
    Review r;
    r.node = "game";
    r.reviewer = "reviewer:other";
    r.independence = "other-engine";
    r.statements = {{"a2", true, "test:police respond", ""}, {"a3", true, "verdict:j-000007", ""}};
    in.review = r;
    return in;
}

static void floors()
{
    // everything holds: met, nothing recorded, who vouches for each statement
    Floor f = floorOf(baseFloor());
    CHECK(f.met && !f.holds && f.deficiencies.empty() && f.marks.empty() && f.unverified == 0);
    CHECK_EQ(f.statements.size(), std::size_t{3});
    CHECK(f.statements[0].met && f.statements[0].by == "harness:kit-gate");
    CHECK(f.statements[1].met && f.statements[1].evidence == "test:police respond");
    CHECK(f.statements[2].met && f.statements[2].evidence == "verdict:j-000007");

    // points 1 and 2: unevidenced, and unverified (a claim with nothing from the harness behind it)
    FloorInput in = baseFloor();
    in.review->statements = {{"a2", true, "I read the test", ""}};
    f = floorOf(in);
    CHECK(!f.met && !f.holds);
    CHECK_EQ(f.deficiencies, (Strings{"unverified:a2", "unevidenced:a3"}));
    CHECK_EQ(f.unverified, 1);
    CHECK(!f.statements[1].met && f.statements[1].by == "reviewer");
    in = baseFloor();
    in.review->statements = {{"a2", true, "test:a test that failed", ""}, {"a3", false, "", ""}};
    CHECK_EQ(floorOf(in).deficiencies, (Strings{"unverified:a2", "unevidenced:a3"}));
    in = baseFloor();
    in.review.reset();
    CHECK(has(floorOf(in).deficiencies.at(0), "unevidenced:a2"));
    in.acceptance.statements = "off";                                   // the process does not ask for statements
    CHECK(floorOf(in).statements.empty());
    in.acceptance.reviewer = "none";
    CHECK(floorOf(in).met);

    // point 3: the gate must have passed
    in = baseFloor();
    in.gatePassed = false;
    CHECK(floorOf(in).holds && !floorOf(in).met);

    // point 4: the reviewer
    in = baseFloor();
    in.review->independence = "fresh-context";
    f = floorOf(in);
    CHECK(f.met && f.marks == (Strings{"fresh-context"}));            // marked, not a deficiency
    in.review->scripted = true;
    CHECK_EQ(floorOf(in).marks, (Strings{"fresh-context", "scripted"}));
    in = baseFloor();
    in.review->independence = "mechanical";
    CHECK_EQ(floorOf(in).deficiencies, Strings{"unreviewed"});         // a non-trivial node judged by its gate alone
    in.trivial = true;
    f = floorOf(in);
    CHECK(f.met && f.marks == (Strings{"mechanical"}));               // a trivial one is not
    in = baseFloor();
    in.review.reset();
    in.statements.clear();
    CHECK_EQ(floorOf(in).deficiencies, Strings{"unreviewed"});
    in.trivial = true;
    CHECK(floorOf(in).met && floorOf(in).marks == (Strings{"mechanical"}));
    in = baseFloor();
    in.review->reviewer = in.authorActor;                              // the author reviewing itself is no review
    CHECK_EQ(floorOf(in).deficiencies, Strings{"unreviewed"});
    in = baseFloor();
    in.acceptance.reviewer = "none";
    in.review.reset();
    in.statements.clear();
    CHECK(floorOf(in).met && floorOf(in).marks.empty());               // a process that asks for no reviewer

    // point 5: requests
    in = baseFloor();
    in.openBlocking = true;
    CHECK(floorOf(in).holds);
    in = baseFloor();
    in.openNonBlocking = true;
    f = floorOf(in);
    CHECK(!f.holds && !f.met && f.deficiencies == (Strings{"open-requests"}));

    // point 6: a branch is accepted only after its last integration round passed with every child accepted
    in = baseFloor();
    in.branch = true;
    CHECK(floorOf(in).holds);
    in.integrationPassed = true;
    CHECK(floorOf(in).holds);
    in.childrenAccepted = true;
    CHECK(floorOf(in).met);

    // the extras, in order
    in = baseFloor();
    in.budgetSpent = true;
    CHECK(floorOf(in).met);                                            // spent with nothing open is no deficiency
    in.nowOpen = 2;
    in.declinedRequests = {"r-4"};
    in.restored = true;
    in.openNonBlocking = true;
    CHECK_EQ(floorOf(in).deficiencies, (Strings{"open-requests", "budget-spent", "contract-request-declined:r-4", "restored"}));
}

static std::string reviewText()
{
    return R"({"schema":"review-1","node":"game","pass":2,"reviewer":"reviewer:qwen3-6","independence":"fresh-context","scripted":false,"contractRev":1,"artefact":"c1d2","verdict":"revise",)"
           R"("statements":[{"id":"a1","met":true,"evidence":"test:WASD moves the car"},{"id":"a2","met":false,"evidence":""}],"scope":[{"id":"a1","sameMeaning":true}],)"
           R"("findings":[{"id":"f1","question":"wrong","text":"test asserts colours === 0 for a non-blank scene","anchor":"tests/game.test.mjs:32","trace":"a3","value":3,"cost":"S","proposed":"now","fingerprint":"9c1e000000000000"}]})";
}

static std::string errorOf(const std::expected<Review, std::string>& r) { return r ? "(parsed)" : r.error(); }
static std::string replaced(std::string text, const std::string& from, const std::string& to)
{
    const auto at = text.find(from);
    CHECK(at != std::string::npos);
    if (at != std::string::npos) text.replace(at, from.size(), to);
    return text;
}

static void records()
{
    // review-1: round trip byte for byte, then every refusal
    const auto r = reviewFromJson(reviewText());
    CHECK(r.has_value());
    if (r) {
        CHECK_EQ(toJson(*r), reviewText());
        CHECK_EQ(r->findings.at(0).question, Question::wrong);
        CHECK_EQ(r->findings.at(0).fingerprint, std::string("9c1e000000000000"));
        CHECK(reviewFromJson(toJson(*r)).value() == *r);
    }
    const std::string noFingerprint = replaced(reviewText(), R"(,"fingerprint":"9c1e000000000000")", "");
    const auto defaulted = reviewFromJson(noFingerprint);
    CHECK(defaulted && defaulted->findings.at(0).fingerprint == fingerprintOf("test asserts colours === 0 for a non-blank scene", "tests/game.test.mjs:32"));
    CHECK(has(errorOf(reviewFromJson(replaced(reviewText(), R"("pass":2,)", R"("pass":2,"colour":1,)"))), "no key 'colour'"));
    CHECK(has(errorOf(reviewFromJson(replaced(reviewText(), R"("trace":"a3")", R"("trace":"somewhere")"))), "names nothing"));
    CHECK(has(errorOf(reviewFromJson(replaced(reviewText(), R"("question":"wrong")", R"("question":"vibes")"))), "not one of gap, depth"));
    CHECK(has(errorOf(reviewFromJson(replaced(reviewText(), R"("verdict":"revise")", R"("verdict":"maybe")"))), "not one of accept, revise"));
    CHECK(has(errorOf(reviewFromJson(replaced(reviewText(), R"("independence":"fresh-context")", R"("independence":"telepathy")"))), "independence"));
    CHECK(has(errorOf(reviewFromJson(replaced(reviewText(), R"("value":3)", R"("value":4)"))), "4 is not from 1 to 3"));
    CHECK(has(errorOf(reviewFromJson(replaced(reviewText(), R"("cost":"S")", R"("cost":"XL")"))), "not one of S, M, L"));
    CHECK(has(errorOf(reviewFromJson(replaced(reviewText(), R"("proposed":"now")", R"("proposed":"ignore")"))), "not one of now, register, decline"));
    CHECK(has(errorOf(reviewFromJson(replaced(reviewText(), R"("schema":"review-1")", R"("schema":"review-2")"))), "must be review-1"));
    CHECK(has(errorOf(reviewFromJson(replaced(reviewText(), R"("schema":"review-1",)", ""))), "needs \"schema\""));
    CHECK(has(errorOf(reviewFromJson(replaced(reviewText(), R"("node":"game",)", ""))), "needs a node"));
    CHECK(has(errorOf(reviewFromJson(replaced(reviewText(), R"("pass":2)", R"("pass":"two")"))), "must be a whole number"));
    CHECK(has(errorOf(reviewFromJson(replaced(reviewText(), R"({"id":"a2","met":false,"evidence":""})", R"({"id":"b2","met":false,"evidence":""})"))), "needs a statement id"));
    CHECK(has(errorOf(reviewFromJson(replaced(reviewText(), R"("met":true)", R"("met":"yes")"))), "true or false"));
    CHECK(has(errorOf(reviewFromJson("[]")), "must be an object"));
    CHECK(!reviewFromJson("not json").has_value());
    CHECK(has(errorOf(reviewFromJson(replaced(reviewText(), R"("id":"f1")", R"("idd":"f1")"))), "no key 'idd'"));
    // limits: 20 findings, and a finding id once
    if (r) {
        Review many = *r;
        many.findings.clear();
        for (int i = 0; i < 20; ++i) many.findings.push_back(finding("f" + std::to_string(i), Question::more, "extra"));
        CHECK(reviewFromJson(toJson(many)).has_value());
        many.findings.push_back(finding("f99", Question::more, "extra"));
        CHECK(has(errorOf(reviewFromJson(toJson(many))), "more than 20 entries"));
        many.findings.resize(2);
        many.findings[1].id = many.findings[0].id;
        CHECK(has(errorOf(reviewFromJson(toJson(many))), "used twice"));
        Review wordy = *r;
        wordy.findings[0].text = std::string(1001, 'x');
        CHECK(has(errorOf(reviewFromJson(toJson(wordy))), "longer than 1000 bytes"));
    }

    // scope-1
    const std::string scopeText = R"({"schema":"scope-1","node":"game","contractRev":2,"statements":[{"id":"a1","own":"pressing W accelerates the car"}],"assumptions":["a keyboard"],"exclusions":[],"questions":["is there a gamepad?"]})";
    const auto sc = scopeFromJson(scopeText);
    CHECK(sc.has_value());
    if (sc) {
        CHECK_EQ(toJson(*sc), scopeText);
        CHECK_EQ(sc->contractRev, 2);
        CHECK_EQ(sc->questions, Strings{"is there a gamepad?"});
    }
    CHECK(has(scopeFromJson(replaced(scopeText, R"("assumptions")", R"("hunches")")).error_or(""), "no key 'hunches'"));
    CHECK(has(scopeFromJson(replaced(scopeText, R"("id":"a1")", R"("id":"x1")")).error_or(""), "needs a statement id"));
    CHECK(has(scopeFromJson(replaced(scopeText, R"("schema":"scope-1",)", "")).error_or(""), "needs \"schema\""));
    CHECK(has(scopeFromJson(replaced(scopeText, R"("own":"pressing)", R"("owner":"pressing)")).error_or(""), "no key 'owner'"));
    CHECK(has(scopeFromJson(replaced(scopeText, R"("exclusions":[])", R"("exclusions":"nothing")")).error_or(""), "must be a list"));

    // arbitration-1
    const std::string arbText = R"({"schema":"arbitration-1","node":"game","pass":3,"question":"converged","decision":"accept-with-deficiencies","intent":false,"reasons":["met count unchanged"],"findings":{"f2":"uphold","f5":"overturn"}})";
    const auto ar = arbitrationFromJson(arbText);
    CHECK(ar.has_value());
    if (ar) {
        CHECK_EQ(toJson(*ar), arbText);
        CHECK_EQ(ar->findings.at("f5"), std::string("overturn"));
    }
    CHECK(has(arbitrationFromJson(replaced(arbText, R"("decision":"accept-with-deficiencies")", R"("decision":"shrug")")).error_or(""), "not one of uphold"));
    CHECK(has(arbitrationFromJson(replaced(arbText, R"("question":"converged")", R"("question":"mood")")).error_or(""), "not one of conflict"));
    CHECK(has(arbitrationFromJson(replaced(arbText, R"("f5":"overturn")", R"("f5":"maybe")")).error_or(""), "not one of uphold, overturn"));
    CHECK(has(arbitrationFromJson(replaced(arbText, R"("intent":false)", R"("intent":"yes")")).error_or(""), "true or false"));
    CHECK(has(arbitrationFromJson(replaced(arbText, R"("reasons")", R"("because")")).error_or(""), "no key 'because'"));
    CHECK(has(arbitrationFromJson(replaced(arbText, R"("question":"converged",)", "")).error_or(""), "needs a question"));
    CHECK(has(arbitrationFromJson(replaced(arbText, R"("decision":"accept-with-deficiencies",)", "")).error_or(""), "needs a decision"));

    // loop-script-1: every section; a pass that is not a number, a review with an identity, an unknown field
    const std::string scriptText =
        R"({"schema":"loop-script-1","authors":{"game":{"2":"bug","3":"ok"},"hud":{"1":"same"}},)"
        R"("concerns":{"game":{"2":[{"kind":"wrong","text":"finding f1 is wrong: the scene is not blank"}]}},)"
        R"("reviews":{"game":{"1":{"verdict":"revise","independence":"other-engine","statements":[],"scope":[],"findings":[)"
        R"({"id":"f1","question":"gap","text":"no test for the wanted level","anchor":"","trace":"a2","value":2,"cost":"M","proposed":"now","fingerprint":"0123456789abcdef"}]},)"
        R"("2":{"verdict":"accept","independence":"mechanical","statements":[],"scope":[],"findings":[]}}},)"
        R"("panel2":{"game":{"1":{"verdict":"accept","independence":"fresh-context","statements":[],"scope":[],"findings":[]}}},)"
        R"("arbitrations":{"game":{"3":{"decision":"accept-with-deficiencies","intent":true,"reasons":["x"],"findings":{}}}},)"
        R"("revisions":{"game":{"2":{"card.acceptance":["one","two"],"complexity":4,"title":"Game"}}},)"
        R"("rulings":{"game":{"1":{"rulings":[{"case":1,"ruling":"product","quote":"q","why":"w"}]}}}})";
    const auto script = loopScriptFromJson(scriptText);
    CHECK(script.has_value());
    if (script) {
        CHECK_EQ(toJson(*script), scriptText);
        CHECK(script->author("game", 2) && *script->author("game", 2) == "bug");
        CHECK(script->author("game", 1) == nullptr && script->author("nobody", 1) == nullptr);
        CHECK(script->concern("game", 2) && script->concern("game", 2)->at(0).kind == "wrong");
        CHECK(script->review("game", 1) && script->review("game", 1)->findings.size() == 1 && script->review("game", 1)->node.empty());
        CHECK(script->review("game", 3) == nullptr);
        CHECK(script->secondReview("game", 1) && script->secondReview("game", 1)->independence == "fresh-context");
        CHECK(script->arbitration("game", 3) && script->arbitration("game", 3)->intent);
        CHECK(script->revision("game", 2) && script->revision("game", 2)->at("complexity").values == Strings{"4"});
        CHECK(script->revision("game", 2)->at("card.acceptance").list);
        CHECK(script->ruling("game", 1) && script->ruling("game", 1)->contains("\"ruling\":\"product\"") && !script->ruling("game", 2));
        CHECK(loopScriptFromJson(toJson(*script)).value() == *script);
    }
    CHECK(has(loopScriptFromJson(replaced(scriptText, R"("authors")", R"("writers")")).error_or(""), "no key 'writers'"));
    CHECK(has(loopScriptFromJson(replaced(scriptText, R"("2":"bug")", R"("two":"bug")")).error_or(""), "'two' is not a pass number"));
    CHECK(has(loopScriptFromJson(replaced(scriptText, R"("2":"bug")", R"("0":"bug")")).error_or(""), "'0' is not a pass number"));
    CHECK(has(loopScriptFromJson(replaced(scriptText, R"("2":"bug")", R"("2":"clever")")).error_or(""), "not one of ok, bug, same"));
    CHECK(has(loopScriptFromJson(replaced(scriptText, R"({"verdict":"revise",)", R"({"node":"game","verdict":"revise",)")).error_or(""), "is not written in a script"));
    CHECK(has(loopScriptFromJson(replaced(scriptText, R"("decision":"accept-with-deficiencies",)", R"("decision":"accept-with-deficiencies","pass":3,)")).error_or(""), "is not written in a script"));
    CHECK(has(loopScriptFromJson(replaced(scriptText, R"("card.acceptance")", R"("files")")).error_or(""), "'files' is not a field a revision may change"));
    CHECK(has(loopScriptFromJson(replaced(scriptText, R"("complexity":4)", R"("complexity":"four")")).error_or(""), "must be a whole number"));
    CHECK(has(loopScriptFromJson(replaced(scriptText, R"("card.acceptance":["one","two"])", R"("card.acceptance":"one")")).error_or(""), "must be a list"));
    CHECK(has(loopScriptFromJson(replaced(scriptText, R"("kind":"wrong",)", "")).error_or(""), "needs a kind and a text"));
    CHECK(has(loopScriptFromJson(replaced(scriptText, R"("schema":"loop-script-1",)", "")).error_or(""), "needs \"schema\""));
    // a script review's defaults: accept by another engine
    const auto bare = loopScriptFromJson(R"({"schema":"loop-script-1","reviews":{"game":{"1":{}}}})");
    CHECK(bare && bare->review("game", 1)->verdict == "accept" && bare->review("game", 1)->independence == "other-engine");
    CHECK(loopScriptFromJson(R"({"schema":"loop-script-1"})").has_value());
}

int main()
{
    helpers();
    revisions();
    narrowing();
    revising();
    budgets();
    termination();
    guardAndScope();
    floors();
    records();
    return finish();
}
