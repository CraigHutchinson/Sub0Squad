#include "job_args.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/loop_engine.hpp"

#include "json_util.hpp"

#include "sub0squad/budget.hpp"
#include "sub0squad/finding_desk.hpp"
#include "sub0squad/moves.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/predicate.hpp"
#include "sub0squad/referee.hpp"
#include "sub0squad/review.hpp"
#include "sub0squad/termination.hpp"
#include "sub0squad/verdict.hpp"
#include "sub0squad/workflow_jobs.hpp"

#include <algorithm>
#include <format>
#include <map>
#include <set>
#include <sstream>

namespace sub0squad {

namespace {

// ---- the root's steps ------------------------------------------------------------------------------------------------------

/// One step of the root's pass in the order it runs: the frame and shape steps, the delegate block, the integrate steps.
struct Step
{
    const std::string* name = nullptr;
    const RootStep* job = nullptr;          ///< nullptr: the delegate block
    const std::string* when = nullptr;
    const std::string* done = nullptr;
};

std::vector<Step> stepsOf(const LoopProcess& p)
{
    std::vector<Step> steps;
    const auto add = [&](const RootStep& s) { steps.push_back({&s.name, &s, &s.when, &s.done}); };
    for (const RootStep& s : p.root) if (s.stage != LoopStage::integrate) add(s);
    if (p.delegate) steps.push_back({&p.delegate->name, nullptr, &p.delegate->when, &p.delegate->done});
    for (const RootStep& s : p.root) if (s.stage == LoopStage::integrate) add(s);
    return steps;
}

struct StepView
{
    Step step;
    bool entered = false, done = false, failed = false, skipped = false;
    std::string waitingOn;   ///< the first atom that keeps it from being entered, or from being done
};

struct Derived
{
    Snapshot snapshot;
    std::vector<StepView> steps;
};

// ---- what a process asks of a node ------------------------------------------------------------------------------------------

/// Whether the process asks for any stage beyond today's: a reviewer, acceptance statements or a reviewer other than the author, a termination rule. When it does not
/// (today's six processes, converted) a passing gate is the whole of a node's acceptance and no record is written that the old engine does not write.
bool asksCritique(const LoopProcess& p)
{
    return p.critique.reviewer != "none" || p.acceptance.statements != "off" || p.acceptance.reviewer != "none" || p.stop.converged > 0 || p.stop.oscillation > 0 || p.stop.diminishing;
}

bool hasAction(const WorkflowRecord& wf, const std::string& node, int pass, std::string_view action)
{
    return std::ranges::any_of(wf.decisions, [&](const DecisionRecord& d) { return d.item == node && d.attempt == pass && d.action == action; });
}

/// The latest decision of the loop's own kinds at a node's pass (a pass can hold several: `arbitrate`, then what the arbitrator decided).
const DecisionRecord* lastLoopDecision(const WorkflowRecord& wf, const std::string& node, int pass)
{
    const DecisionRecord* last = nullptr;
    for (const auto& d : wf.decisions)
        if (d.item == node && d.attempt == pass && (d.action == "accept" || d.action == "revise" || d.action == "continue" || d.action == "arbitrate" || d.action == "decompose-by-arbitrator" || d.action == "fail")) last = &d;
    return last;
}

/// The `retest` decision that holds pass `pass` of `node`: none once the node has been disputed since.
const DecisionRecord* retestOf(const WorkflowRecord& wf, const std::string& node, int pass)
{
    const DecisionRecord* held = nullptr;
    for (const auto& d : wf.decisions) {
        if (d.item != node) continue;
        if (d.action == "retest") held = &d;
        else if (d.action == "disputed") held = nullptr;
    }
    return held && held->attempt == pass ? held : nullptr;
}

// ---- nodes as the loop sees them ------------------------------------------------------------------------------------------

/// A node and what only the loop reads of it: which pass counts, whether the pass is settled, whether a revision of a contract reopens or stales it.
struct LoopNode
{
    NodeView view;                           ///< `accepted` is the loop's: the process's critique and the contracts included
    int passed = 0;                          ///< the pass whose gate passed and is the node's latest (0: none)
    const JobRecord* author = nullptr;       ///< the author job of that pass
    bool reopen = false;                     ///< its own contract was revised since it was accepted
    bool stale = false;                      ///< a contract it consumed was revised since it was accepted, and its accepted output has not been re-gated
    std::uint64_t staleSeq = 0;              ///< the journal sequence of the latest such revision
    const JobRecord* regate = nullptr;       ///< the latest `regate` job submitted since
    bool retest = false;                     ///< stale because the tests it is built against were rewritten: it is disputed only if it fails them
};

/// The latest revision (by journal sequence) after `since` of a contract `node` consumed: its own, every ancestor's and its direct dependencies'.
std::uint64_t latestRevisionAfter(const WorkflowRecord& wf, const WorkItem& item, std::uint64_t since)
{
    std::set<std::string> read{item.id};
    for (const auto& a : ancestorsOf(item.id)) read.insert(a);
    for (const auto& d : item.deps) read.insert(d);
    std::uint64_t latest = 0;
    for (const auto& r : wf.revisions) if (r.seq > since && read.contains(r.node)) latest = std::max(latest, r.seq);
    return latest;
}

std::vector<LoopNode> nodesOf(const WorkflowRecord& wf, const Mine& mine, bool asks)
{
    std::vector<LoopNode> nodes;
    if (!wf.plan) return nodes;
    const bool strict = asks || !wf.revisions.empty();   // a node is accepted by its latest pass, not by any gate that ever passed
    for (const auto& it : wf.plan->items) {
        LoopNode n;
        n.view = viewOf(it, mine, wf);
        NodeView& v = n.view;
        if (strict && workOf(it) != Work::compose) {
            const auto [disputedAt, restored] = disputedOf(wf, it.id);
            const int latest = v.maxAttempt;
            const JobRecord* gate = nullptr;
            for (const JobRecord* g : v.gates) if (g->spec.attempt == latest) gate = g;
            const bool passed = latest > disputedAt && gate && gate->state == JobState::succeeded;
            if (passed) {
                n.passed = latest;
                for (const JobRecord* a : v.attempts) if (a->spec.role == "agent" && a->spec.attempt == latest) n.author = a;
            }
            v.accepted = restored || (passed && (!asks || hasAction(wf, it.id, latest, "accept")));
            if (v.accepted && passed && !restored && !wf.revisions.empty()) {
                // A draft judged again after a ruling (`onTrial`) was judged by the cards and tests as ruled: a revision the ruling made asks nothing more of it.
                const bool ruled = v.referee && v.referee->spec.attempt == latest && v.referee->submittedSeq < gate->submittedSeq;
                const std::uint64_t since = ruled ? gate->submittedSeq : n.author ? n.author->submittedSeq : 0;
                switch (stalenessOf(*wf.plan, wf.revisions, it.id, since)) {
                    case Staleness::fresh: break;
                    case Staleness::reopen: v.accepted = false; n.reopen = true; break;
                    case Staleness::stale: {
                        n.staleSeq = latestRevisionAfter(wf, it, since);
                        for (const JobRecord* j : mine.of(it.id)) if (j->spec.role == "regate" && j->submittedSeq > n.staleSeq) n.regate = j;
                        if (!(n.regate && n.regate->state == JobState::succeeded)) { v.accepted = false; n.stale = true; }
                        break;
                    }
                }
            }
        }
        // Accepted work that has to face rewritten tests (`applyEnhancement`) is accepted again when its gate passes, with no author.
        if (const DecisionRecord* retest = v.accepted ? retestOf(wf, it.id, v.maxAttempt) : nullptr) {
            const JobRecord* regate = nullptr;
            for (const JobRecord* j : mine.of(it.id)) if (j->spec.role == "regate" && j->submittedSeq > retest->seq) regate = j;
            if (!(regate && regate->state == JobState::succeeded)) {
                v.accepted = false;
                n.stale = n.retest = true;
                n.passed = retest->attempt;
                n.regate = regate;
            }
        }
        nodes.push_back(std::move(n));
    }
    return nodes;
}

/// A node's state as the status output reads it. Under a process that asks for more than a gate, a node whose last decision is `fail` is failed whatever else was decided at its pass.
std::string nodeState(const LoopNode& n, const WorkflowRecord& wf, bool strict)
{
    if (!strict || workOf(*n.view.item) == Work::compose) return stateOf(n.view, wf);
    if (n.view.accepted) return "accepted";
    if (n.view.active) return "running";
    if (n.stale) return "stale";
    const DecisionRecord* d = n.view.maxAttempt ? lastLoopDecision(wf, n.view.item->id, n.view.maxAttempt) : nullptr;
    if (hasAction(wf, n.view.item->id, n.view.maxAttempt, "fail") || (d && d->action == "fail")) return "failed";
    return stateOf(n.view, wf);
}

// ---- the root's step derivation -------------------------------------------------------------------------------------------

/// The facts of the root as a node: what a root step's predicates may read beside the stages and jobs.
NodeFacts rootFacts(const WorkflowRecord& wf, const std::vector<LoopNode>& nodes, const std::string& rootState, bool strict, const Snapshot& snap)
{
    (void)rootState;
    NodeFacts f;
    f.root = true;
    f.delegates = wf.plan && !wf.plan->items.empty();
    f.held = snap.openBlocking;
    f.depth = 0;
    int complexity = 1;
    for (const LoopNode& n : nodes) {
        if (!parentOf(n.view.item->id).empty()) continue;   // the direct children of the root
        complexity = std::max(complexity, n.view.item->complexity);
        const std::string state = nodeState(n, wf, strict);
        ++f.children.total;
        ++(state == "accepted" ? f.children.accepted : state == "running" ? f.children.running : state == "failed" ? f.children.failed : f.children.pending);
        if (n.stale) ++f.children.stale;
        if (blockedByRequest(wf, n.view.item->id)) ++f.children.held;
    }
    f.complexity = complexity;
    return f;
}

/// The steps as derived this pass. Nothing here is stored: it is a function of the workflow record and its jobs, so a dispute that voids an accepted node re-opens
/// the step it belongs to and closes the ones that waited for it, with no bookkeeping to repair.
Derived derive(const WorkflowRecord& wf, const Mine& mine, const std::vector<LoopNode>& nodes, bool strict)
{
    const LoopProcess& process = wf.spec.process;
    Derived d;
    Snapshot& snap = d.snapshot;
    snap.planPresent = wf.plan.has_value();
    snap.briefPresent = !wf.brief.empty();
    snap.openBlocking = anyOpenBlocking(wf);
    for (const LoopNode& n : nodes) {
        const std::string state = nodeState(n, wf, strict);
        ++(state == "accepted" ? snap.accepted : state == "running" ? snap.running : state == "failed" ? snap.failed : snap.pending);
    }
    snap.node = rootFacts(wf, nodes, {}, strict, snap);
    Vocabulary vocabulary;
    vocabulary.nodeFacts = true;
    for (const RootStep& s : process.root) vocabulary.steps.push_back(s.job.step);
    for (const JobRecord* j : mine.all) {
        if (!j->spec.item.empty() || std::find(vocabulary.steps.begin(), vocabulary.steps.end(), j->spec.role) == vocabulary.steps.end()) continue;
        Snapshot::JobFacts& f = snap.jobs[j->spec.role];   // jobs are in submission order: the last one seen is the latest
        if (!voidsTaskAttempt(*j)) ++f.tries;
        f.active = !terminalJob(j);
        f.succeeded = j->state == JobState::succeeded;
        f.failed = terminalJob(j) && !f.succeeded;
    }
    const auto steps = stepsOf(process);
    bool skipping = false;
    if (!wf.spec.startFrom.empty()) {
        for (const Step& step : steps) {
            const std::string stg = step.job ? std::string{toString(step.job->stage)} : std::string{"delegate"};
            if (*step.name == wf.spec.startFrom || stg == wf.spec.startFrom) { skipping = true; break; }
        }
    }
    for (const Step& step : steps) {
        const std::string stg = step.job ? std::string{toString(step.job->stage)} : std::string{"delegate"};
        if (skipping && (*step.name == wf.spec.startFrom || stg == wf.spec.startFrom)) skipping = false;
        StepView sv;
        sv.step = step;
        if (skipping) {
            sv.entered = true;
            sv.done = true;
            sv.skipped = true;
        } else {
            const auto entry = Predicate::parse(*step.when, vocabulary), exit = Predicate::parse(*step.done, vocabulary);   // checked when the process was loaded
            sv.entered = entry && entry->eval(snap);
            sv.done = sv.entered && exit && exit->eval(snap);
            if (!sv.entered) sv.waitingOn = entry ? entry->firstFalse(snap) : entry.error();
            else if (!sv.done) sv.waitingOn = exit ? exit->firstFalse(snap) : exit.error();
            if (step.job) { const auto it = snap.jobs.find(step.job->job.step); sv.failed = !sv.done && it != snap.jobs.end() && it->second.failed && it->second.tries >= 1 + step.job->job.retries; }
            else sv.failed = sv.entered && snap.failed > 0;
        }
        snap.stages[*step.name] = {sv.done, sv.entered && !sv.done, sv.failed};
        vocabulary.stages.push_back(*step.name);
        d.steps.push_back(std::move(sv));
    }
    return d;
}

/// What a finished workflow achieved, from its steps: the standard process reads "all items accepted; integration passed".
std::string successNote(const LoopProcess& process, bool asks)
{
    std::string note;
    for (const Step& s : stepsOf(process)) {
        if (s.job && s.job->job.accept == "plan") continue;   // that there was a plan goes without saying
        note += (note.empty() ? "" : "; ") + (s.job ? s.job->job.label + " passed" : std::string{asks ? "all nodes accepted" : "all items accepted"});
    }
    return note.empty() ? "every stage is done" : note;
}

// ---- what a decision recorded --------------------------------------------------------------------------------------------

/// What an earlier decision of the loop says about its pass: the findings it took, the statements it found met and the artefact (written by `decisionJson`).
struct PassFacts
{
    std::vector<std::pair<std::string, int>> raised;   ///< fingerprint and value of the `now` findings of the pass
    int met = 0;
    std::string artefact, rule, question;
    std::vector<std::string> deficiencies;
    int rev = 0;          ///< `askParent`: the contract revision the node was at when it asked
    std::vector<std::string> registered;   ///< fingerprints of the findings the decision registered (or moved to the register)
    std::vector<std::string> take;         ///< the ids of the findings the next pass was told to take (parallel to the first of `raised`)
    std::vector<std::string> overturned;   ///< fingerprints of the findings an arbitrator overturned at this pass: they stay dropped
    std::vector<std::pair<std::string, std::string>> disputed;   ///< a `dispute` arbitration: the id and fingerprint of each finding the author called wrong
};

PassFacts passFactsOf(const DecisionRecord& d)
{
    PassFacts f;
    try {
        json::withObject(d.json, [&](simdjson::ondemand::object& obj) {
            for (auto field : obj) {
                const std::string_view k = json::keyOf(field);
                if (k == "met") f.met = static_cast<int>(field.value().get_int64());
                else if (k == "artefact") f.artefact = json::toString(field.value());
                else if (k == "rule") f.rule = json::toString(field.value());
                else if (k == "question") f.question = json::toString(field.value());
                else if (k == "rev") f.rev = static_cast<int>(field.value().get_int64());
                else if (k == "findings") {
                    for (auto g : field.value().get_object()) {
                        const std::string_view gk = json::keyOf(g);
                        if (gk == "registered" || gk == "moved")
                            for (auto x : g.value().get_array())
                                for (auto y : x.get_object()) if (json::keyOf(y) == "fp") f.registered.push_back(json::toString(y.value()));
                    }
                }
                else if (k == "deficiencies") { for (auto x : field.value().get_array()) f.deficiencies.push_back(json::toString(x.value())); }
                else if (k == "take") { for (auto x : field.value().get_array()) f.take.push_back(json::toString(x.value())); }
                else if (k == "disputed") {
                    for (auto x : field.value().get_array()) {
                        std::pair<std::string, std::string> one;
                        for (auto y : x.get_object()) {
                            const std::string_view yk = json::keyOf(y);
                            if (yk == "id") one.first = json::toString(y.value());
                            else if (yk == "fp") one.second = json::toString(y.value());
                        }
                        f.disputed.push_back(std::move(one));
                    }
                }
                else if (k == "overturned") {
                    for (auto x : field.value().get_array())
                        for (auto y : x.get_object()) if (json::keyOf(y) == "fp") f.overturned.push_back(json::toString(y.value()));
                }
                else if (k == "raised") {
                    for (auto x : field.value().get_array()) {
                        std::string fp;
                        int value = 1;
                        for (auto y : x.get_object()) {
                            const std::string_view yk = json::keyOf(y);
                            if (yk == "fp") fp = json::toString(y.value());
                            else if (yk == "value") value = static_cast<int>(y.value().get_int64());
                        }
                        f.raised.emplace_back(std::move(fp), value);
                    }
                }
            }
        });
    } catch (const simdjson::simdjson_error&) {}
    return f;
}

/// An arbitration that settles a point inside a pass (two reviews that disagree, a finding the author calls wrong) and is no pass of the node's own.
bool sideArbitration(const PassFacts& f) { return f.question == "conflict" || f.question == "dispute"; }

/// The passes of `node` before `pass` as the termination rules read them: one record per pass that was decided, oldest first, the findings each resolved worked out
/// from the pass before.
std::vector<PassRecord> historyOf(const WorkflowRecord& wf, const std::string& node, int pass)
{
    std::vector<PassRecord> history;
    const std::vector<std::pair<std::string, int>>* before = nullptr;
    std::vector<PassFacts> facts;
    for (int k = disputedOf(wf, node).at + 1; k < pass; ++k) {   // a dispute began the work again: passes before it converge with none after
        for (const auto& d : wf.decisions) {
            if (d.item != node || d.attempt != k || (d.action != "revise" && d.action != "continue" && d.action != "arbitrate" && d.action != "accept")) continue;
            PassFacts f = passFactsOf(d);
            if (d.action == "arbitrate" && sideArbitration(f)) continue;   // the arbitration of two reviews, or of a disputed finding, is no pass of the node's own
            PassRecord r;
            r.pass = k;
            r.gatePassed = true;
            r.statementsMet = f.met;
            r.nowOpen = static_cast<int>(f.raised.size());
            r.artefact = f.artefact;
            facts.push_back(std::move(f));
            history.push_back(std::move(r));
            break;
        }
    }
    for (std::size_t i = 0; i < history.size(); ++i) {
        for (const auto& [fp, value] : facts[i].raised) history[i].raised.push_back(fp);
        if (i == 0) continue;
        before = &facts[i - 1].raised;
        for (const auto& [fp, value] : *before) {
            if (std::ranges::any_of(facts[i].raised, [&](const auto& x) { return x.first == fp; })) continue;
            history[i].resolved.push_back(fp);
            history[i].maxResolvedValue = std::max(history[i].maxResolvedValue, value);
        }
        history[i].nowResolved = static_cast<int>(history[i].resolved.size());
    }
    return history;
}

// ---- one pass of a node: critique and decide ------------------------------------------------------------------------------

/// Everything the critique and decide stages of one node's pass read and write.
struct PassCtx
{
    const WorkflowRecord& wf;
    const Mine& mine;
    WorkflowSettings& st;
    const LoopProcess& process;
    const NodeRules& rules;
    const WorkflowSettings& settings;
    std::vector<WorkflowAction>& out;
};

WorkflowAction record(const std::string& node, int pass, std::string action, std::string tier, std::string json)
{
    WorkflowAction a;
    a.kind = WorkflowAction::Kind::recordDecision;
    a.item = node; a.attempt = pass; a.decisionAction = std::move(action); a.decisionTier = std::move(tier); a.decisionJson = std::move(json);
    return a;
}

const JobRecord* lastJob(const Mine& mine, std::string_view role, const std::string& node, int pass)
{
    const JobRecord* found = nullptr;
    for (const JobRecord* j : mine.of(node)) if (j->spec.role == role && j->spec.attempt == pass) found = j;
    return found;
}

long lostCount(const Mine& mine, std::string_view role, const std::string& node, int pass)
{
    return std::ranges::count_if(mine.of(node), [&](const JobRecord* j) { return j->spec.role == role && j->spec.attempt == pass && j->state == JobState::lost; });
}

/// The arbitration job of a pass for `question` (a pass can hold a dispute and a conflict, each with its own job).
const JobRecord* arbitrationJobOf(const Mine& mine, const std::string& node, int pass, std::string_view question)
{
    const JobRecord* found = nullptr;
    for (const JobRecord* j : mine.of(node)) {
        if (j->spec.role != "arbitrate" || j->spec.attempt != pass) continue;
        const auto at = std::ranges::find(j->spec.argv, std::string{"--question"});
        if (at != j->spec.argv.end() && at + 1 != j->spec.argv.end() && *(at + 1) == question) found = j;
    }
    return found;
}

long lostArbitrations(const Mine& mine, const std::string& node, int pass, std::string_view question)
{
    return std::ranges::count_if(mine.of(node), [&](const JobRecord* j) {
        if (j->spec.role != "arbitrate" || j->spec.attempt != pass || j->state != JobState::lost) return false;
        const auto at = std::ranges::find(j->spec.argv, std::string{"--question"});
        return at != j->spec.argv.end() && at + 1 != j->spec.argv.end() && *(at + 1) == question;
    });
}

/// The findings of the pass before that the author of `pass` called wrong (a `wrong` concern naming the finding's id): the id and fingerprint of each. Only a finding the
/// pass before told the author to take can be disputed.
std::vector<std::pair<std::string, std::string>> findingsCalledWrong(const WorkflowRecord& wf, const std::string& node, int pass, const JobRecord* author)
{
    std::vector<std::pair<std::string, std::string>> out;
    if (!author || pass < 2) return out;
    const DecisionRecord* before = nullptr;
    for (const auto& d : wf.decisions)
        if (d.item == node && d.attempt == pass - 1 && (d.action == "revise" || d.action == "continue")) before = &d;
    if (!before) return out;
    const PassFacts facts = passFactsOf(*before);
    const std::vector<ConcernSaid> concerns = concernsIn(author->exitJson);
    for (std::size_t i = 0; i < facts.take.size() && i < facts.raised.size(); ++i)
        if (std::ranges::any_of(concerns, [&](const ConcernSaid& c) { return c.kind == "wrong" && namesFinding(c.text, facts.take[i]); })) out.emplace_back(facts.take[i], facts.raised[i].first);
    return out;
}

/// What the arbitrator of a `dispute` decided: the fingerprints of the findings it overturned (one verdict per finding in `arbitration.json`, else the one decision for all;
/// anything but `overturn`, a failed or lost job included, leaves the reviewer's finding standing).
std::vector<std::pair<std::string, std::string>> overturnedBy(const WorkflowRecord& wf, const JobRecord& job, const std::string& node, int pass, const DecisionRecord& dispute)
{
    std::vector<std::pair<std::string, std::string>> out;
    if (job.state != JobState::succeeded) return out;
    const auto said = arbitrationOf(job);
    const auto file = arbitrationFromJson(readArtefact(wf.spec.sandboxDir, artefact::arbitration, {node, pass}));
    for (const auto& [id, fp] : passFactsOf(dispute).disputed) {
        std::string verdict = said ? said->decision : std::string{};
        if (file) if (const auto at = file->findings.find(id); at != file->findings.end()) verdict = at->second;
        if (verdict == "overturn") out.emplace_back(id, fp);
    }
    return out;
}

/// Whether `critique.trivialWhen` holds for the node: it is then reviewed mechanically.
bool trivialNode(const WorkflowRecord& wf, const LoopProcess& process, const WorkItem& item, int pass, const Envelope& env, const Spend& spent)
{
    Vocabulary vocabulary;
    vocabulary.nodeFacts = true;
    const auto predicate = Predicate::parse(process.critique.trivialWhen, vocabulary);   // checked when the process was loaded
    if (!predicate) return false;
    Snapshot snap;
    NodeFacts& f = snap.node;
    f.delegates = false;
    f.depth = depthOf(item.id);
    f.complexity = item.complexity;
    f.contractRev = item.rev;
    f.pass = pass;
    for (int k = 0; k < NodeFacts::budgetKinds; ++k) f.left[k] = leftPercent(env, spent, static_cast<NodeFacts::Budget>(k));
    f.held = blockedByRequest(wf, item.id);
    return predicate->eval(snap);
}

/// `owners`: the item each finding (by fingerprint) is registered for when it is another's to act on (`findingOwner`), written as `for`.
void writeFindings(json::Writer& w, const char* key, const std::vector<Finding>& list, const std::map<std::string, std::string>& owners = {})
{
    w.key(key).beginArray();
    for (const auto& f : list) {
        w.beginObject().kv("id", f.id).kv("text", f.text).kv("value", f.value).kv("cost", std::string(1, f.cost)).kv("trace", f.trace).kv("fp", f.fingerprint);
        if (const auto owner = owners.find(f.fingerprint); owner != owners.end()) w.kv("for", owner->second);
        w.endObject();
    }
    w.endArray();
}

// ---- the parent's part: contract requests --------------------------------------------------------------------------------------

/// The contract request a node raised at `pass` (pass 0: before its first author job, the budget estimate): a non-blocking `proposal` from the node.
const RequestRecord* contractRequestOf(const WorkflowRecord& wf, const std::string& node, int pass)
{
    for (const auto& r : wf.requests)
        if (r.kind == "proposal" && r.from == node && r.attempt == pass && r.title.starts_with("contract request")) return &r;
    return nullptr;
}

enum class Ask { waiting, revised, declined };

/// The value after `flag` in a job's arguments ("" when there is none).
bool listsRequest(const std::vector<std::string>& argv, std::string_view rid)
{
    std::stringstream ss{jobArg(argv, "merged")};
    for (std::string one; std::getline(ss, one, ',');) if (one == rid) return true;
    return false;
}

/// The `revise` job another node started with the request `rid` merged into it: found when there is one, in the record (`job`) or only among the actions of this step (`job` null).
struct MergedJob { bool found = false; const JobRecord* job = nullptr; };

MergedJob mergedLeaderOf(const PassCtx& c, const std::string& rid)
{
    for (const JobRecord* j : c.mine.all) if (j->spec.role == "revise" && listsRequest(j->spec.argv, rid)) return {true, j};
    for (const WorkflowAction& a : c.out) if (a.kind == WorkflowAction::Kind::startJob && a.job.role == "revise" && listsRequest(a.job.argv, rid)) return {true, nullptr};
    return {};
}

/// One step of a node's contract request to its parent: record `askParent` and raise the request; run the parent's `revise` job; when it ends, apply a revision
/// (`reviseContract`) and answer the request. Once the request is answered the result is `revised` (the node's contract is at a later revision than when it asked)
/// or `declined`; until then `waiting`, and the actions of this step are in `c.out`.
Ask askParentFlow(const PassCtx& c, const WorkItem& item, int pass, const std::string& why, const std::string& detail, std::string& rid)
{
    const WorkflowRecord& wf = c.wf;
    const std::string& id = item.id;
    const RequestRecord* req = contractRequestOf(wf, id, pass);
    if (!req) {
        json::Writer w;
        w.beginObject().kv("action", "askParent").kv("node", id).kv("pass", pass).kv("rev", item.rev).kv("why", why).kv("request", detail)
            .key("reasons").beginArray().str(detail).endArray().endObject();
        c.out.push_back(record(id, pass, "askParent", "local", w.take()));
        WorkflowAction rq;
        rq.kind = WorkflowAction::Kind::raiseRequest;
        rq.request.kind = "proposal"; rq.request.from = id; rq.request.attempt = pass; rq.request.blocking = false; rq.request.scope = {id};
        rq.request.title = "contract request of '" + id + "' (" + why + ")";
        rq.request.detail = detail;
        rq.request.options = {"revise the contract", "decline"};
        c.out.push_back(std::move(rq));
        return Ask::waiting;
    }
    rid = req->id;
    if (req->status == "answered") {
        int asked = item.rev;
        for (const auto& d : wf.decisions) if (d.item == id && d.attempt == pass && d.action == "askParent") asked = passFactsOf(d).rev;
        return item.rev > asked ? Ask::revised : Ask::declined;
    }
    // Requests of nodes under one parent that are open together are settled by ONE job of that parent (12.6): the first node's flow starts it with every request in its text
    // and names the others (`--merged`); each of those waits for it and is told its answer. A request raised after the job started is a request of its own.
    if (const MergedJob leader = mergedLeaderOf(c, req->id); leader.found) {
        if (!leader.job || !terminalJob(leader.job) || leader.job->state == JobState::lost || asksAgain(c.st, *leader.job)) return Ask::waiting;   // the job is the first node's: it runs it again if it was lost or stopped
        const auto settled = contractChangeFromJson(readArtefact(wf.spec.sandboxDir, artefact::contract, {leader.job->spec.item, static_cast<int>(leader.job->spec.attempt)}));
        WorkflowAction answer;
        answer.kind = WorkflowAction::Kind::answerRequest;
        answer.request.id = req->id;
        answer.request.answer = settled ? "Settled together with the request of '" + leader.job->spec.item + "': " + settled->answer : std::string{"The parent could not answer: the contract stands."};
        c.out.push_back(std::move(answer));
        return Ask::waiting;
    }
    const std::string detailText = req->detail;
    const JobRecord* job = lastJob(c.mine, "revise", id, pass);
    const auto begin = [&] {
        auto built = architectJob(wf, c.st, item, pass, "revise", c.rules.wall);
        if (!built) return start(std::move(built));
        JobSpec& spec = *built;
        std::string text = detailText, merged;
        if (job) {   // run again after a loss: the same requests
            text = jobArg(job->spec.argv, "request");
            merged = jobArg(job->spec.argv, "merged");
        } else {
            for (const RequestRecord& other : wf.requests) {
                if (&other == req || other.from == id || other.kind != "proposal" || other.status != "open" || !other.title.starts_with("contract request") || parentOf(other.from) != parentOf(id)) continue;
                if (lastJob(c.mine, "revise", other.from, other.attempt) || mergedLeaderOf(c, other.id).found) continue;
                text += "\n\nAt the same time '" + other.from + "' asks (" + other.id + "):\n" + other.detail;
                merged += (merged.empty() ? "" : ",") + other.id;
            }
            if (!merged.empty()) text += "\n\nSettle these together: your answer is given to each of them, and the contract this job revises is that of '" + id + "'.";
        }
        spec.argv.insert(spec.argv.end(), {"--request", text});
        if (!merged.empty()) spec.argv.insert(spec.argv.end(), {"--merged", merged});
        return start(std::move(spec));
    };
    if (!job) { c.out.push_back(begin()); return Ask::waiting; }
    if (!terminalJob(job)) return Ask::waiting;
    if (asksAgain(c.st, *job)) { c.out.push_back(begin()); return Ask::waiting; }
    if (job->state == JobState::lost && c.process.lostJob == "rerun" &&
        retryLost(wf, id, pass, lostCount(c.mine, "revise", id, pass), "The parent of '" + id + "' cannot answer", "The revise job for pass " + std::to_string(pass) + " was lost twice. Repair the cause, then answer retry; nothing is spent.", begin, c.out))
        return Ask::waiting;
    const auto change = contractChangeFromJson(readArtefact(wf.spec.sandboxDir, artefact::contract, {id, pass}));
    if (job->state == JobState::succeeded && change && change->decision == "revised") {
        WorkflowAction a;
        a.kind = WorkflowAction::Kind::reviseContract;
        a.item = id; a.attempt = pass;
        c.out.push_back(std::move(a));
    }
    WorkflowAction answer;
    answer.kind = WorkflowAction::Kind::answerRequest;
    answer.request.id = req->id;
    answer.request.answer = change ? change->answer : std::string{"The parent could not answer: the contract stands."};
    c.out.push_back(std::move(answer));
    return Ask::waiting;
}

/// A worker's own question or concern, raised by a failed pass of a plan item; a contract request is the loop's, and its parent answers it.
bool ofWorker(const WorkflowRecord& wf, const RequestRecord& r)
{
    return !r.blocking && (r.kind == "question" || r.kind == "proposal") && !r.title.starts_with("contract request") && wf.plan && wf.plan->find(r.from);
}

/// Whether open request `r` is something the node in its scope is accepted without. A worker's own is settled by that acceptance (settleRequests), and the
/// arbitrator's question to the owner comes with a decision that stands: it waits in the inbox and is named when the run ends.
bool leavesGap(const WorkflowRecord& wf, const RequestRecord& r) { return !ofWorker(wf, r) && !(r.kind == "question" && r.from == "arbitrator"); }

/// A leaf whose ladder is spent asks its parent once to revise the contract (`decide.sendBack`). A revision first reopens the tests written from the old
/// contract, then starts a fresh pass; a refusal ends the node as the ladder would have (the owner is asked when the run has one).
void sendBack(const PassCtx& c, const NodeView& v)
{
    const WorkflowRecord& wf = c.wf;
    const WorkItem& item = *v.item;
    const std::string& id = item.id;
    const int pass = v.maxAttempt;
    const std::string failure = v.latest ? std::string{toString(v.latest->state)} + (v.latest->note.empty() ? "" : ": " + v.latest->note) : std::string{};
    const std::string gate = readArtefact(wf.spec.sandboxDir, artefact::gateText, {id, pass});
    std::string rid;
    const Ask asked = askParentFlow(c, item, pass, "failed",
        "Every attempt at this item failed. Its last check: " + failure + (gate.empty() ? "" : "\n" + fitText(gate, 3000)) +
        "\nWhere the contract is the cause (it contradicts itself, names or shapes something differently from what it depends on, or asks for what cannot be done), "
        "revise it. Decline when the contract is right.", rid);
    if (asked == Ask::waiting) return;
    if (asked == Ask::declined) {
        const bool owner = wf.spec.ask;
        const std::string action = owner ? "deferred" : "fail";
        json::Writer w;
        w.beginObject().kv("action", action).kv("node", id).kv("pass", pass).key("reasons").beginArray().str("the parent left the contract as it is").endArray().endObject();
        c.out.push_back(record(id, pass, action, "local", w.take()));
        if (owner) {
            WorkflowAction rq;
            rq.kind = WorkflowAction::Kind::raiseRequest;
            rq.request.kind = "escalation"; rq.request.from = "engine"; rq.request.attempt = pass; rq.request.blocking = true; rq.request.scope = {id};
            rq.request.title = "'" + id + "' could not be completed";
            rq.request.detail = "Every rung of the ladder was tried and the parent left the contract as it is. Last failure: " + failure;
            rq.request.options = {"retry with my guidance", "stop the workflow"};
            c.out.push_back(std::move(rq));
        }
        return;
    }
    // Revised. Every test written from the old contract is rewritten first, and this node waits for them like any dependency. Each is a dispute, so one that
    // cannot be made to work again keeps its accepted version. What depends on this node has not run, as it was never accepted: it reads the new contract.
    if (!hasAction(wf, id, pass, "sendBackTests")) {
        const auto reopen = [&](const WorkItem& other, const std::string& why) {
            WorkflowAction dispute;
            dispute.kind = WorkflowAction::Kind::writeDispute; dispute.item = other.id; dispute.fromItem = id; dispute.attempt = pass;
            dispute.note = why + "\n" + item.card.contract;
            c.out.push_back(std::move(dispute));
            json::Writer w;
            w.beginObject().kv("action", "disputed").kv("item", other.id).key("reasons").beginArray().str("the contract of '" + id + "' was revised").endArray().endObject();
            int last = 1;
            for (const JobRecord* j : c.mine.of(other.id)) if (j->spec.role == "agent") last = std::max(last, static_cast<int>(j->spec.attempt));
            c.out.push_back(record(other.id, last, "disputed", "local", w.take()));
        };
        bool reopened = false;
        for (const auto& dep : item.deps)
            if (const WorkItem* tests = wf.plan->find(dep); tests && workOf(*tests) == Work::tests) {
                reopen(*tests, "The contract these tests check was revised. Rewrite them to it:");
                reopened = true;
            }
        if (reopened) {
            json::Writer mark;
            mark.beginObject().kv("action", "sendBackTests").kv("node", id).kv("pass", pass).endObject();
            c.out.push_back(record(id, pass, "sendBackTests", "local", mark.take()));
            return;
        }
    }
    c.out.push_back(start(agentJob(wf, c.st, item, pass + 1, "local", c.rules.author, c.rules.wall)));
}

/// "" or what the budget check says: the card's estimate times `budget.estimateFactor` is over the node's token envelope.
std::string estimateProblem(const WorkflowRecord& wf, const LoopProcess& process, const WorkItem& item)
{
    if (process.budget.estimateFactor <= 0 || !wf.plan) return {};
    const Envelope env = envelopeOf(process, *wf.plan, item.id, wf.spec.rootBudget);
    const double estimate = static_cast<double>(item.card.estimatedTokens());
    if (env.tokens <= 0 || estimate * process.budget.estimateFactor <= env.tokens) return {};
    return std::format("'{}': its card is estimated at {:.0f} tokens, and the work takes about {} times that ({:.0f}), over its envelope of {:.0f} tokens. Revise the contract (smaller, or split), or the budget.",
                       item.id, estimate, process.budget.estimateFactor, estimate * process.budget.estimateFactor, env.tokens);
}

/// The review job of a pass: the first reviewer's, or (`second`) the second reviewer's of a panel of two (`--panel 2`).
const JobRecord* panelJob(const Mine& mine, const std::string& node, int pass, bool second)
{
    const JobRecord* found = nullptr;
    for (const JobRecord* j : mine.of(node)) {
        if (j->spec.role != "review" || j->spec.attempt != pass) continue;
        const bool hasPanel = std::ranges::find(j->spec.argv, "--panel") != j->spec.argv.end();
        if (hasPanel == second) found = j;
    }
    return found;
}

/// Two reviews disagree when their verdicts differ or one finds a statement met that the other does not.
bool reviewsDisagree(const Review& a, const Review& b)
{
    if (a.verdict != b.verdict) return true;
    for (const auto& x : a.statements)
        for (const auto& y : b.statements)
            if (x.id == y.id && x.met != y.met) return true;
    return false;
}

/// The critique and decide stages of a leaf whose gate passed at `pass` and that no decision settles yet. Returns the node's id when it failed.
std::string critiqueAndDecide(const PassCtx& c, const LoopNode& node)
{
    const WorkflowRecord& wf = c.wf;
    const LoopProcess& process = c.process;
    const WorkItem& item = *node.view.item;
    const std::string& id = item.id;
    const int pass = node.passed;
    const bool rerun = process.lostJob == "rerun";
    bool conflictDecided = false;   // the arbitrator settled two reviews that disagree: `winner` (1 or 2) is the review that stands
    int winner = 1;

    // A decision of this pass that its follow-up has not carried out yet, or an arbitration to read.
    if (const DecisionRecord* last = lastLoopDecision(wf, id, pass)) {
        if (last->action == "fail") return id;
        if (last->action == "revise" || last->action == "continue") { c.out.push_back(start(agentJob(wf, c.st, item, pass + 1, "local", c.rules.author, c.rules.wall))); return {}; }
        if (last->action == "decompose-by-arbitrator") { c.out.push_back(start(architectJob(wf, c.st, item, pass + 1, "decompose", c.rules.wall))); return {}; }
        if (last->action == "arbitrate") {
            const PassFacts facts = passFactsOf(*last);
            const std::string question = facts.question.empty() ? std::string{"converged"} : facts.question;
            const JobRecord* job = arbitrationJobOf(c.mine, id, pass, question);
            const auto startIt = [&] { return start(arbitrateJob(wf, c.st, id, pass, question, c.rules.wall)); };
            if (!job) { c.out.push_back(startIt()); return {}; }
            if (asksAgain(c.st, *job)) { c.out.push_back(startIt()); return {}; }
            if (job->state == JobState::lost && rerun) {
                if (!retryLost(wf, id, pass, lostArbitrations(c.mine, id, pass, question), "The arbitrator of '" + id + "' cannot run", "The arbitration of pass " + std::to_string(pass) + " was lost twice. Repair the cause, then answer retry; nothing is spent.", startIt, c.out)) return id;
                return {};
            }
            const auto said = job->state == JobState::succeeded ? arbitrationOf(*job) : std::nullopt;
            const std::string decision = said ? said->decision : std::string{};
            const auto askIntent = [&] {   // a decision that settles what the owner meant: asked once, with the decision as the provisional default
                const std::string title = "'" + id + "': the arbitrator decided what you meant";
                if (std::ranges::any_of(wf.requests, [&](const RequestRecord& r) { return r.from == "arbitrator" && r.attempt == pass && r.title == title; })) return;
                WorkflowAction rq;
                rq.kind = WorkflowAction::Kind::raiseRequest;
                rq.request.kind = "question"; rq.request.from = "arbitrator"; rq.request.attempt = pass; rq.request.blocking = false; rq.request.scope = {id};
                rq.request.title = title;
                rq.request.detail = "Question '" + question + "' at pass " + std::to_string(pass) + ": the decision '" + decision + "' stands unless you say otherwise.";
                rq.request.options = {decision, "decide differently"};
                c.out.push_back(std::move(rq));
            };
            if (question == "dispute") {
                // The author called findings of the pass before wrong and the arbitrator has settled it (a failed one leaves the reviewer standing): the review of this pass is next, and
                // what was overturned is read from the job below. An `intent` decision asks the owner what was meant, as any other.
                if (said && said->intent) askIntent();
            } else if (question == "conflict" && decision != "fail" && decision != "accept-with-deficiencies" && decision != "divide" && decision != "continue") {
                conflictDecided = true;   // uphold: the first review stands; overturn: the second; no decision at all: the first (the conservative one)
                winner = decision == "overturn" ? 2 : 1;
                if (said && said->intent) askIntent();
            } else {
            json::Writer w;
            if (decision == "continue") {
                w.beginObject().kv("action", "continue").kv("node", id).kv("pass", pass).kv("rule", "arbitrator").kv("question", question).key("reasons").beginArray().str("the arbitrator allows the node to go on past its pass budget (" + question + ")").endArray().endObject();
                c.out.push_back(record(id, pass, "continue", "arbitrator", w.take()));
                c.out.push_back(start(agentJob(wf, c.st, item, pass + 1, "local", c.rules.author, c.rules.wall)));
            } else if (decision == "accept-with-deficiencies") {
                std::vector<std::string> deficiencies = facts.deficiencies;
                deficiencies.push_back(question == "oscillation" ? "oscillating" : question);
                w.beginObject().kv("action", "accept").kv("node", id).kv("pass", pass).kv("outcome", "accepted-with-deficiencies").kv("review", "arbitrated").key("deficiencies").beginArray();
                for (const auto& d : deficiencies) w.str(d);
                w.endArray().kv("met", facts.met).kv("artefact", facts.artefact).key("reasons").beginArray().str("the arbitrator accepts the node with its deficiencies (" + question + ")").endArray().endObject();
                c.out.push_back(record(id, pass, "accept", "arbitrator", w.take()));
            } else if (decision == "divide") {
                w.beginObject().kv("action", "decompose-by-arbitrator").kv("node", id).kv("pass", pass).key("reasons").beginArray().str("the arbitrator divides the node").endArray().endObject();
                c.out.push_back(record(id, pass, "decompose-by-arbitrator", "arbitrator", w.take()));
                c.out.push_back(start(architectJob(wf, c.st, item, pass + 1, "decompose", c.rules.wall)));
            } else {
                w.beginObject().kv("action", "fail").kv("node", id).kv("pass", pass).key("reasons").beginArray()
                    .str(said ? "the arbitrator decided '" + decision + "', which ends the node" : "the arbitrator could not decide (" + question + ")").endArray().endObject();
                c.out.push_back(record(id, pass, "fail", "arbitrator", w.take()));
            }
            if (said && said->intent) askIntent();
            return {};
            }
        }
    }

    // ---- dispute: a finding of the pass before that this pass's author called wrong goes to the arbitrator before the review (12.2) -----------------
    const DecisionRecord* dispute = nullptr;
    for (const auto& d : wf.decisions)
        if (d.item == id && d.attempt == pass && d.action == "arbitrate" && passFactsOf(d).question == "dispute") dispute = &d;
    if (!dispute && process.decide.arbitrator) {
        const auto wrong = findingsCalledWrong(wf, id, pass, node.author);
        if (!wrong.empty()) {
            json::Writer w;
            w.beginObject().kv("action", "arbitrate").kv("node", id).kv("pass", pass).kv("question", "dispute").key("disputed").beginArray();
            for (const auto& [fid, fp] : wrong) w.beginObject().kv("id", fid).kv("fp", fp).endObject();
            w.endArray().key("reasons").beginArray().str("the author of pass " + std::to_string(pass) + " says " + std::to_string(wrong.size()) + " finding(s) of the pass before are wrong").endArray().endObject();
            c.out.push_back(record(id, pass, "arbitrate", "arbitrator", w.take()));
            c.out.push_back(start(arbitrateJob(wf, c.st, id, pass, "dispute", c.rules.wall)));
            return {};
        }
    }
    std::vector<std::pair<std::string, std::string>> overturned;   // the id and fingerprint of what this pass's arbitration overturned
    if (dispute)
        if (const JobRecord* job = arbitrationJobOf(c.mine, id, pass, "dispute")) overturned = overturnedBy(wf, *job, id, pass, *dispute);
    std::set<std::string> stayDropped;                             // fingerprints an arbitrator overturned at this pass or an earlier one: the reviewer's word does not return
    int overturnedBefore = 0;
    for (const auto& d : wf.decisions)
        if (d.item == id && d.attempt < pass && (d.action == "revise" || d.action == "continue")) {
            for (const auto& fp : passFactsOf(d).overturned) { stayDropped.insert(fp); ++overturnedBefore; }
        }
    for (const auto& [fid, fp] : overturned) stayDropped.insert(fp);

    // ---- critique -------------------------------------------------------------------------------------------------------
    const Envelope env = envelopeOf(process, *wf.plan, id, wf.spec.rootBudget);
    const Spend spent = spendOf(id, c.settings.ledger, std::span<const JobRecord* const>{c.mine.of(id)}, node.view.briefAttempts, node.view.taskAttempts);
    const bool trivial = trivialNode(wf, process, item, pass, env, spent);
    const std::string authorActor = node.author ? actorOf(node.author->spec) : std::string{};
    std::string independence = process.critique.reviewer == "independent" && !trivial ? independenceFor(wf, c.st, process.critique.fallback, engineOf(authorActor)) : std::string{"mechanical"};
    const JobRecord* reviewJobRecord = panelJob(c.mine, id, pass, false);
    const JobRecord* secondJobRecord = panelJob(c.mine, id, pass, true);
    bool panel = process.critique.panel == 2;
    Review review, secondReview;
    review.node = id; review.pass = pass; review.independence = "mechanical"; review.contractRev = item.rev;
    bool haveSecond = false;
    bool reviewFailed = false;
    int summaryNow = 0;
    if (independence != "mechanical") {
        const auto build = [&](bool second) { return reviewJob(wf, c.st, item, pass, independence, engineOf(authorActor), process.critique, c.rules.wall, second ? 2 : 1); };
        bool started = false;
        if (!reviewJobRecord) {
            auto job = build(false);
            if (job) { c.out.push_back(start(std::move(*job))); started = true; }
            else { independence = "mechanical"; panel = false; }   // no engine can review it: the critique is the gate's, and the node says so (`unreviewed`)
        }
        if (independence != "mechanical" && panel && !secondJobRecord) {
            auto job = build(true);
            if (job) { c.out.push_back(start(std::move(*job))); started = true; }
            else panel = false;   // no second reviewer to be had: one review stands
        }
        if (started) return {};
        if (independence != "mechanical") {
            for (const bool second : {false, true}) {
                const JobRecord* job = second ? secondJobRecord : reviewJobRecord;
                if (!job || (second && !panel)) continue;
                if (asksAgain(c.st, *job)) { c.out.push_back(start(build(second))); return {}; }
                if (job->state == JobState::lost && rerun) {
                    const auto begin = [&] { return start(build(second)); };
                    if (!retryLost(wf, id, pass, lostCount(c.mine, "review", id, pass), "The review of '" + id + "' cannot run", "The review of pass " + std::to_string(pass) + " was lost twice. Repair the cause, then answer retry; nothing is spent.", begin, c.out)) return id;
                    return {};
                }
                // A review that failed (an engine error, a reply cut off at its limit, no verdict) judged nothing: it is asked once more, then the
                // node goes on unreviewed and says so (`reviewFailed`): it is never taken for an accept (calc-haiku-7).
                if (job->state == JobState::failed) {
                    const auto failed = std::ranges::count_if(c.mine.of(id), [&](const JobRecord* j) {
                        return j->spec.role == "review" && j->spec.attempt == pass && j->state == JobState::failed && !stoppedByProvider(*j) && (std::ranges::find(j->spec.argv, "--panel") != j->spec.argv.end()) == second; });
                    if (failed < 2) { c.out.push_back(start(build(second))); return {}; }
                    if (!second) reviewFailed = true;
                }
            }
            if (reviewJobRecord && reviewJobRecord->state == JobState::succeeded) {
                const auto said = reviewOf(*reviewJobRecord);
                if (auto parsed = reviewFromJson(readArtefact(wf.spec.sandboxDir, artefact::review, {id, pass}))) review = std::move(*parsed);
                else if (said) { review.verdict = said->verdict; review.independence = said->independence.empty() ? independence : said->independence; }
                if (said) summaryNow = said->now;
                if (panel && secondJobRecord && secondJobRecord->state == JobState::succeeded)
                    if (auto parsed = reviewFromJson(readArtefact(wf.spec.sandboxDir, artefact::secondReview, {id, pass}))) { secondReview = std::move(*parsed); haveSecond = true; }
            }
        }
    }
    if (haveSecond && !conflictDecided && reviewsDisagree(review, secondReview)) {   // two reviews that disagree are the arbitrator's to settle
        json::Writer w;
        w.beginObject().kv("action", "arbitrate").kv("node", id).kv("pass", pass).kv("question", "conflict").kv("review", review.independence).kv("verdicts", review.verdict + "/" + secondReview.verdict)
            .key("reasons").beginArray().str("the two reviews disagree (" + review.verdict + " against " + secondReview.verdict + ")").endArray().endObject();
        c.out.push_back(record(id, pass, "arbitrate", "arbitrator", w.take()));
        c.out.push_back(start(arbitrateJob(wf, c.st, id, pass, "conflict", c.rules.wall)));
        return {};
    }
    if (haveSecond && winner == 2) review = std::move(secondReview);

    // ---- the trial: author and reviewer both say that the card and the passing tests exclude each other, which neither can put right ----------------
    if (!decisionFor(wf, id, pass) && onTrial(wf, c.st, c.rules, node.view, pass, c.out)) return {};
    const Trial trial = trialOf(wf.spec.sandboxDir, *wf.plan, item, pass, {});

    // ---- findings: the review's, and the scope check's -------------------------------------------------------------------------
    std::vector<Finding> findings = review.findings;
    std::set<std::string> reviewers;   // fingerprints of what the reviewer itself said: only that can be polish, never what the harness adds below
    if (review.independence != "mechanical")
        for (const Finding& f : review.findings) reviewers.insert(f.fingerprint.empty() ? fingerprintOf(f.text, f.anchor) : f.fingerprint);
    const bool statementsMet = !statementIds(item).empty() && std::ranges::all_of(statementIds(item), [&](const std::string& s) {
        return std::ranges::any_of(review.statements, [&](const StatementCheck& c) { return c.id == s && c.met; });
    });
    std::set<std::string> registeredBefore;
    for (const auto& d : wf.decisions)
        if (d.item == id && d.attempt < pass)
            for (std::string& fp : passFactsOf(d).registered) registeredBefore.insert(std::move(fp));
    if (findings.empty() && summaryNow > 0)   // a review whose file cannot be read still said how many findings it wants taken now
        for (int k = 1; k <= summaryNow; ++k) { Finding f; f.id = "f" + std::to_string(k); f.text = "(finding " + std::to_string(k) + " of the review: its file is unreadable)"; f.fingerprint = "unreadable-" + std::to_string(k); f.trace = "contract"; findings.push_back(std::move(f)); }
    std::vector<std::string> scopeQuestions;   // what the author's scope left open: a contract request to the parent, not a finding to take
    if (process.critique.scope != "off") {
        const std::string latest = readArtefact(wf.spec.sandboxDir, artefact::scope, {id, pass});   // what the author of THIS pass said it was asked
        if (!latest.empty()) {   // a node whose author wrote none (canvas, fork) was not asked
            if (const auto scope = scopeFromJson(latest)) {
                int k = 0;
                scopeQuestions = scope->questions;
                for (const std::string& problem : scopeProblems(*scope, item)) {
                    Finding f;
                    f.id = "s" + std::to_string(++k); f.question = Question::gap; f.text = problem; f.trace = "contract"; f.proposed = Disposition::now;
                    f.fingerprint = fingerprintOf(problem, "");
                    findings.push_back(std::move(f));
                }
            }
        }
    }
    for (auto& f : findings) if (f.fingerprint.empty()) f.fingerprint = fingerprintOf(f.text, f.anchor);
    const MergedFindings merged = mergeFindings(findings);
    std::vector<Finding> now, registered, declined, askParent, overturnedAgain, ruled;
    const int tokensLeft = leftPercent(env, spent, NodeFacts::tokens);
    bool extraTaken = false;
    std::map<std::string, std::string> ownerOf;   // fingerprint to the item whose files a registered finding needs ("" none): this node cannot act on it
    const auto passed = verdictFromJson(readArtefact(wf.spec.sandboxDir, artefact::verdict, {id, pass}));
    for (const Finding& f : merged.findings) {
        if (stayDropped.contains(f.fingerprint)) { overturnedAgain.push_back(f); continue; }   // overturned by the arbitrator: said again, and still not acted on
        if (trial.settled.contains(f.fingerprint)) { ruled.push_back(f); continue; }                    // a judge put the card or the test right since it was said
        if (std::ranges::contains(trial.contradiction, f.fingerprint)) { askParent.push_back(f); continue; }   // no judge could: the parent's, never the author's
        if (const auto owner = findingOwner(*wf.plan, item, f, passed ? passed->passing : std::vector<std::string>{})) {
            ownerOf.emplace(f.fingerprint, *owner);
            registered.push_back(f);
            continue;
        }
        const FindingStanding standing = reviewers.contains(f.fingerprint)
                                             ? FindingStanding{review.verdict == "accept", statementsMet, registeredBefore.contains(f.fingerprint)}
                                             : FindingStanding{};
        const Disposition d = guardDisposition(f, tokensLeft, extraTaken, false, standing);
        if (d == Disposition::now) { now.push_back(f); extraTaken = extraTaken || f.trace == "extra"; }
        else if (d == Disposition::registered) registered.push_back(f);
        else if (d == Disposition::declined) declined.push_back(f);
        else askParent.push_back(f);
    }

    // Every decision of this pass carries what was settled here: the next pass is told the findings that are taken, whatever the reviewer proposed for them.
    const std::string settled = review.verdict.empty() && now.empty() ? std::string{} : toJson(settledReview(review, id, pass, now));
    const auto decideWith = [&](std::string action, std::string tier, std::string json) {
        WorkflowAction a = record(id, pass, std::move(action), std::move(tier), std::move(json));
        a.settledReview = settled;
        c.out.push_back(std::move(a));
    };

    // ---- the parent: what the guard or the scope cannot settle goes to the parent as a contract request -------------------------------
    std::string declinedRid;
    bool unsettled = false;   // only the parent could settle it, and it can no longer be asked
    if (env.lifetime > 0 && spent.lifetime >= env.lifetime) {   // a revised contract would need a pass the node no longer has: what was to be asked is registered
        unsettled = std::ranges::contains(askParent, Question::wrong, &Finding::question);
        registered.insert(registered.end(), std::make_move_iterator(askParent.begin()), std::make_move_iterator(askParent.end()));
        askParent.clear();
        for (std::string& question : std::exchange(scopeQuestions, {})) {
            Finding f;
            f.id = "s" + std::to_string(registered.size() + 1); f.trace = "contract"; f.proposed = Disposition::registered; f.fingerprint = fingerprintOf(question, "");
            f.text = std::move(question);
            registered.push_back(std::move(f));
        }
    }
    if (!askParent.empty() || !scopeQuestions.empty()) {
        std::string detail = "'" + id + "' at pass " + std::to_string(pass) + " needs its parent to settle:";
        for (const auto& f : askParent) detail += "\n- " + f.text;
        for (const auto& q : scopeQuestions) detail += "\n- " + q;
        std::string rid;
        switch (askParentFlow(c, item, pass, "contract", detail, rid)) {
            case Ask::waiting: return {};
            case Ask::revised: {   // the contract is at a new revision: the next pass works to it, and takes what the review proposed
                json::Writer w;
                w.beginObject().kv("action", "revise").kv("node", id).kv("pass", pass).kv("review", review.independence).kv("rule", "contract-revised").kv("request", rid).key("take").beginArray();
                for (const auto& f : now) w.str(f.id);
                w.endArray().key("raised").beginArray();
                for (const auto& f : now) w.beginObject().kv("fp", f.fingerprint).kv("value", f.value).endObject();
                for (const auto& f : askParent) w.beginObject().kv("fp", f.fingerprint).kv("value", f.value).endObject();
                w.endArray().key("reasons").beginArray().str("the parent revised the contract of '" + id + "' (" + rid + ")").endArray().endObject();
                decideWith("revise", "local", w.take());
                c.out.push_back(start(agentJob(wf, c.st, item, pass + 1, "local", c.rules.author, c.rules.wall)));
                return {};
            }
            case Ask::declined:   // what was asked stays as it was: registered, and the node says its request was declined
                for (auto& f : askParent) registered.push_back(std::move(f));
                askParent.clear();
                declinedRid = rid;
                break;
        }
    }

    // ---- the floor ------------------------------------------------------------------------------------------------------------
    FloorInput in;
    in.acceptance = process.acceptance;
    in.statements = statementIds(item);
    in.gatePassed = true;
    in.trivial = trivial;
    in.reviewFailed = reviewFailed;
    in.authorActor = authorActor;
    in.review = review;
    if (const auto verdict = in.statements.empty() ? std::expected<Verdict, std::string>{std::unexpected(std::string{})} : verdictFromJson(readArtefact(wf.spec.sandboxDir, artefact::verdict, {id, pass}))) {   // only a node with statements has evidence to read
        for (const auto& s : verdict->statements) if (!s.tests.empty()) in.coveredByTests.push_back(s.id);
        in.passingTests = verdict->passing;
        // A tests node's statements are met by tests that check them, not by tests that pass: what a review may cite is its suite.
        for (const auto* names : {&verdict->failsBefore, &verdict->passesBefore}) in.passingTests.insert(in.passingTests.end(), names->begin(), names->end());
    }
    for (const JobRecord* j : c.mine.of(id))
        if (j->spec.attempt == pass && (j->spec.role == "gate" || j->spec.role == "regate")) in.harnessArtefacts.push_back(j->id);
    for (const auto& r : wf.requests) {
        const bool inScope = r.scope.empty() || std::ranges::find(r.scope, id) != r.scope.end();
        if (r.status == "open" && inScope && !r.blocking && leavesGap(wf, r)) in.openNonBlocking = true;
    }
    in.nowOpen = static_cast<int>(now.size());
    Floor floor = floorOf(in);

    // ---- decide ---------------------------------------------------------------------------------------------------------------
    std::vector<PassRecord> history = historyOf(wf, id, pass);
    PassRecord current;
    current.pass = pass;
    current.gatePassed = true;
    current.nowOpen = in.nowOpen;
    current.artefact = review.artefact;
    for (const auto& s : floor.statements) current.statementsMet += s.met ? 1 : 0;
    for (const auto& f : now) current.raised.push_back(f.fingerprint);
    if (!history.empty()) {
        const PassRecord& before = history.back();
        for (const auto& d : wf.decisions) {   // the findings the pass before took, with their values: what this pass resolved is those it no longer raises
            if (d.item != id || d.attempt != before.pass || (d.action != "revise" && d.action != "continue" && d.action != "arbitrate" && d.action != "accept")) continue;
            const PassFacts beforeFacts = passFactsOf(d);
            if (d.action == "arbitrate" && sideArbitration(beforeFacts)) continue;
            for (const auto& [fp, value] : beforeFacts.raised) {
                if (std::ranges::find(current.raised, fp) != current.raised.end()) continue;
                current.resolved.push_back(fp);
                current.maxResolvedValue = std::max(current.maxResolvedValue, value);
            }
            break;
        }
        current.nowResolved = static_cast<int>(current.resolved.size());
    }
    history.push_back(current);
    bool continueUsed = false, ceilingGranted = false;
    for (const auto& d : wf.decisions)
        if (d.item == id && d.action == "continue") (passFactsOf(d).rule == "arbitrator" ? ceilingGranted : continueUsed) = true;
    StopInput si;
    si.history = history;
    si.stop = process.stop;
    si.envelope = env;
    si.spent = spent;
    si.held = blockedByRequest(wf, id);
    si.floorMet = floor.met;
    si.continueUsed = continueUsed;
    si.ceilingGranted = ceilingGranted;
    const StopVerdict verdict = stopRule(si);
    if (verdict.kind == StopKind::held) return {};
    if (verdict.kind == StopKind::budget) { in.budgetSpent = true; floor = floorOf(in); }
    const StopAction action = actionOf(verdict, process.decide.arbitrator);

    const auto raised = [&](json::Writer& w) {
        w.key("raised").beginArray();
        for (const auto& f : now) w.beginObject().kv("fp", f.fingerprint).kv("value", f.value).endObject();
        w.endArray();
    };
    const auto spendOut = [&](json::Writer& w) {
        w.key("spend").beginObject().kv("passes", spent.passes).kv("tokens", spent.tokens).kv("costUnits", spent.costUnits).kv("wallSeconds", spent.wallSeconds);
        if (spent.lifetime != spent.passes) w.kv("lifetime", spent.lifetime);   // the passes made to earlier briefs too
        w.endObject();
    };
    const auto reasons = [&](json::Writer& w, const std::vector<std::string>& extra) {
        w.key("reasons").beginArray();
        for (const auto& r : verdict.reasons) w.str(r);
        for (const auto& r : extra) w.str(r);
        w.endArray();
    };
    const auto base = [&](json::Writer& w, const char* what) {
        w.beginObject().kv("action", what).kv("node", id).kv("pass", pass).kv("review", review.independence);
    };
    const auto overturnOut = [&](json::Writer& w) {   // written only once an arbitrator has overturned something of this node, so no other record changes
        const int total = overturnedBefore + static_cast<int>(overturned.size());
        if (total == 0) return;
        if (!overturned.empty()) {
            w.key("overturned").beginArray();
            for (const auto& [fid, fp] : overturned) w.beginObject().kv("id", fid).kv("fp", fp).endObject();
            w.endArray();
        }
        w.kv("reviewerOverturned", total);
    };
    const auto findingsOut = [&](json::Writer& w, const std::vector<Finding>& moved) {
        w.key("findings").beginObject().kv("now", static_cast<int>(now.size())).kv("duplicates", merged.duplicates);
        writeFindings(w, "registered", registered, ownerOf);
        writeFindings(w, "moved", moved);
        w.key("declined").beginArray();
        for (const auto& f : declined) w.beginObject().kv("id", f.id).kv("reason", "declined by the reviewer").endObject();
        w.endArray();
        writeFindings(w, "askParent", askParent);
        if (!overturnedAgain.empty()) writeFindings(w, "overturnedAgain", overturnedAgain);
        if (!ruled.empty()) writeFindings(w, "ruled", ruled);
        w.endObject();
    };

    const bool accept = action == StopAction::accept || action == StopAction::acceptWithDeficiency || (action == StopAction::proceed && !verdict.continued && now.empty());
    if (accept) {
        std::vector<std::string> deficiencies = floor.deficiencies;
        if (action == StopAction::acceptWithDeficiency) deficiencies.emplace_back(deficiencyOf(verdict.kind));
        if (!declinedRid.empty()) deficiencies.push_back("contract-request-declined:" + declinedRid);
        if (unsettled) deficiencies.emplace_back("contract-unsettled");
        if (const auto carried = carriedBy(wf.spec.sandboxDir, id); !carried) deficiencies.emplace_back("carried-findings-unreadable");
        else for (const FindingRecord& one : *carried) deficiencies.push_back("carried-finding:" + one.id);   // open until a review can say it is met
        const std::vector<Finding> moved = verdict.kind != StopKind::none && verdict.kind != StopKind::done ? now : std::vector<Finding>{};   // the findings the budget leaves open are registered, none is dropped
        json::Writer w;
        base(w, "accept");
        w.kv("outcome", deficiencies.empty() ? "accepted" : "accepted-with-deficiencies").key("deficiencies").beginArray();
        for (const auto& d : deficiencies) w.str(d);
        w.endArray().key("marks").beginArray();
        for (const auto& m : floor.marks) w.str(m);
        w.endArray().key("statements").beginArray();
        for (const auto& s : floor.statements) w.beginObject().kv("id", s.id).kvBool("met", s.met).kv("by", s.by).kv("evidence", s.evidence).endObject();
        w.endArray().kv("met", current.statementsMet).kv("artefact", review.artefact);
        raised(w);
        overturnOut(w);
        findingsOut(w, moved);
        spendOut(w);
        w.kv("stop", verdict.kind == StopKind::none ? std::string{"floor"} : std::string{toString(verdict.kind)});
        reasons(w, verdict.kind == StopKind::none ? std::vector<std::string>{"nothing is left to take now"} : std::vector<std::string>{});
        w.endObject();
        decideWith("accept", review.independence, w.take());
        return {};
    }
    if (action == StopAction::arbitrate) {
        const std::string question{toString(verdict.kind)};
        json::Writer w;
        base(w, "arbitrate");
        w.kv("question", question).kv("met", current.statementsMet).kv("artefact", review.artefact);
        raised(w);
        w.key("deficiencies").beginArray();
        for (const auto& d : floor.deficiencies) w.str(d);
        w.endArray();
        reasons(w, {});
        w.endObject();
        decideWith("arbitrate", "arbitrator", w.take());
        c.out.push_back(start(arbitrateJob(wf, c.st, id, pass, question, c.rules.wall)));
        return {};
    }
    // proceed: the next pass takes the findings that are `now` (the review's `continue` of rule 5 is granted once)
    json::Writer w;
    base(w, verdict.continued ? "continue" : "revise");
    w.kv("rule", verdict.continued ? "diminishing" : "findings").key("take").beginArray();
    for (const auto& f : now) w.str(f.id);
    w.endArray().kv("met", current.statementsMet).kv("artefact", review.artefact);
    raised(w);
    overturnOut(w);
    findingsOut(w, {});
    reasons(w, {});
    w.endObject();
    decideWith(verdict.continued ? "continue" : "revise", "local", w.take());
    c.out.push_back(start(agentJob(wf, c.st, item, pass + 1, "local", c.rules.author, c.rules.wall)));
    return {};
}

/// What each node was accepted with: the deficiencies of the latest `accept` decision of every node that has one, in the order they were decided.
std::vector<std::pair<std::string, std::vector<std::string>>> acceptedWith(const WorkflowRecord& wf)
{
    std::vector<std::pair<std::string, std::vector<std::string>>> latest;
    for (const auto& d : wf.decisions) {
        if (d.action != "accept") continue;
        PassFacts f = passFactsOf(d);
        const auto at = std::ranges::find_if(latest, [&](const auto& x) { return x.first == d.item; });
        if (at == latest.end()) latest.emplace_back(d.item, std::move(f.deficiencies));
        else at->second = std::move(f.deficiencies);
    }
    return latest;
}

/// "; accepted with deficiencies: game (unevidenced:a4), ..." from the accept decisions (the latest of each node), or nothing.
std::string deficiencyNote(const WorkflowRecord& wf)
{
    std::string note;
    for (const auto& [node, list] : acceptedWith(wf)) {
        if (list.empty()) continue;
        std::string joined;
        for (const auto& x : list) joined += (joined.empty() ? "" : ", ") + x;
        note += (note.empty() ? "" : ", ") + node + " (" + joined + ")";
    }
    return note.empty() ? note : "; accepted with deficiencies: " + note;
}

bool decided(const WorkflowRecord& wf, const std::string& node, std::string_view action)
{
    return std::ranges::any_of(wf.decisions, [&](const DecisionRecord& d) { return d.item == node && d.action == action; });
}

/// The `handUp` decision of a branch (and, at the root, of the workflow): what the subtree hands to its parent. `outcome` is `failed` or, by the deficiencies of the
/// nodes below, `accepted` or `accepted-with-deficiencies`. A branch's round is not reviewed (its children were, and its gate judged the integration): the record is
/// the hand-up, the design's "critiqued and decided" being the round's gate plus the termination rules that already ended each child.
WorkflowAction handUp(const WorkflowRecord& wf, const Mine& mine, const WorkflowSettings& settings, const std::string& node, int pass, bool failed)
{
    std::vector<std::string> deficiencies;
    int registered = 0, statementsTotal = 0, statementsMet = 0, withDeficiencies = 0;
    for (const auto& [item, list] : acceptedWith(wf)) {
        if (!inSubtree(node, item) || item == node) continue;
        for (const auto& x : list) deficiencies.push_back(item + ":" + x);
        withDeficiencies += list.empty() ? 0 : 1;
    }
    for (const auto& d : wf.decisions)
        if (d.action == "accept" && inSubtree(node, d.item) && d.item != node) { const PassFacts f = passFactsOf(d); registered += static_cast<int>(f.registered.size()); statementsMet += f.met; }
    int children = 0;
    if (wf.plan) {
        for (const auto& it : wf.plan->items) {
            if (!inSubtree(node, it.id) || it.id == node) continue;
            statementsTotal += static_cast<int>(statementIds(it).size());
            if (parentOf(it.id) == node) ++children;
        }
    }
    int requests = 0;
    for (const auto& r : wf.requests) if (r.kind == "proposal" && r.title.starts_with("contract request") && inSubtree(node, r.from)) ++requests;
    std::vector<const JobRecord*> jobs;
    for (const JobRecord* j : mine.all) if (inSubtree(node, j->spec.item)) jobs.push_back(j);
    const Spend spent = spendOf(node, settings.ledger, std::span<const JobRecord* const>{jobs}, pass);
    json::Writer w;
    w.beginObject().kv("action", "handUp").kv("node", node).kv("pass", pass).kv("outcome", failed ? "failed" : deficiencies.empty() ? "accepted" : "accepted-with-deficiencies").key("deficiencies").beginArray();
    for (const auto& d : deficiencies) w.str(d);
    w.endArray().key("statements").beginObject().kv("total", statementsTotal).kv("met", statementsMet).endObject()
        .kv("contractRequests", requests).kv("registered", registered)
        .key("spend").beginObject().kv("passes", spent.passes).kv("tokens", spent.tokens).kv("costUnits", spent.costUnits).kv("wallSeconds", spent.wallSeconds).endObject()
        .key("children").beginObject().kv("total", children).kv("withDeficiencies", withDeficiencies).endObject().endObject();
    return record(node, pass, "handUp", "local", w.take());
}

/// Closes the workers' own requests once a pass of the node, the one that asked or a later one, was accepted. The concern stays on the node's record and in the
/// report. Nothing else settles one: tests written again since say nothing of the check it is about, which may stand as it stood.
void settleRequests(const PassCtx& c, const std::vector<LoopNode>& nodes)
{
    const auto nodeOf = [&](const std::string& id) { return std::ranges::find_if(nodes, [&](const LoopNode& n) { return n.view.item->id == id; }); };
    const auto passOf = [](const LoopNode& n) {   // the pass the node was accepted at (0: not accepted, or at work again)
        int pass = 0;
        if (n.view.accepted && !n.view.active) for (const JobRecord* g : n.view.gates) if (g->state == JobState::succeeded) pass = std::max(pass, static_cast<int>(g->spec.attempt));
        return pass;
    };
    for (const RequestRecord& r : c.wf.requests) {
        if (r.status != "open" || !ofWorker(c.wf, r)) continue;
        const auto from = nodeOf(r.from);
        if (from == nodes.end()) continue;
        const int pass = passOf(*from);
        if (pass < r.attempt) continue;
        // One about a test that was set aside is not settled by an acceptance without that test: it stays open, and is named when the run ends.
        if (r.kind == "proposal" && std::ranges::any_of(openGaps(c.wf.spec.sandboxDir, *c.wf.plan, r.from), [&](const SetAside& gap) {
                return gap.meantBy(r.detail, from->view.item->gate.tests.size() == 1 && from->view.item->gate.tests.front() == gap.file);
            })) continue;
        const std::string why = std::format("'{}' was accepted at pass {}{}", r.from, pass, r.kind == "question" ? " without an answer from the planner" : "; the concern stays on its record");
        WorkflowAction settled;
        settled.kind = WorkflowAction::Kind::settleRequest;
        settled.request.id = r.id;
        settled.request.answer = "Settled by the harness: " + why + ".";
        c.out.push_back(std::move(settled));
    }
}

/// The delegate block: every node of the plan, in plan order (a division puts a node's parts right after it, so this is the tree depth first), each under its work: a
/// coordinator ascends, anything else is a leaf. Returns true when `advanceLoop` must return what is in `out` now.
bool delegate(const PassCtx& c, const std::vector<LoopNode>& nodes, bool anyActive)
{
    const WorkflowRecord& wf = c.wf;
    std::vector<NodeView> views;
    views.reserve(nodes.size());
    for (const LoopNode& n : nodes) views.push_back(n.view);
    const NodeCtx nc{wf, c.st, c.rules, views};
    if (advanceLimitations(nc, anyActive, c.out)) return true;
    settleRequests(c, nodes);
    const bool asks = asksCritique(c.process);
    std::string failedNode;
    const auto isAccepted = [&](const std::string& id) { for (const auto& v : views) if (v.item->id == id) return v.accepted; return false; };
    for (const LoopNode& n : nodes) {
        const NodeView& v = n.view;
        const auto below = [&](const std::string& id) { return std::ranges::all_of(views, [&](const NodeView& x) { return !inSubtree(id, x.item->id) || x.item->id == id || x.accepted; }); };
        if (asks && v.accepted && !v.active && workOf(*v.item) == Work::compose && below(v.item->id) && !decided(wf, v.item->id, "handUp")) {   // a branch whose round passed, and all below it, hands up
            int round = 1;
            for (const JobRecord* g : v.gates) round = std::max<int>(round, static_cast<int>(g->spec.attempt));
            c.out.push_back(handUp(wf, c.mine, c.settings, v.item->id, round, false));
        }
        if (v.accepted || v.active) continue;
        if (!std::all_of(v.item->deps.begin(), v.item->deps.end(), isAccepted)) continue;
        if (blockedByRequest(wf, v.item->id)) continue;  // waiting for the owner or the architect: nothing new starts for this node
        if (!n.passed && heldByPlanFault(nc, *v.item, c.out)) continue;
        if (workOf(*v.item) == Work::compose) { advanceBranch(nc, v, c.out, failedNode); continue; }
        if (v.maxAttempt == 0 && !n.reopen && !n.stale) {   // before its first author job: a card the envelope cannot hold goes back to the parent
            if (const std::string tooBig = estimateProblem(wf, c.process, *v.item); !tooBig.empty()) {
                std::string rid;
                if (askParentFlow(c, *v.item, 0, "budget", tooBig, rid) == Ask::waiting) continue;
            }
        }
        const std::string tier = v.latestTier.empty() ? std::string{"local"} : v.latestTier;
        if (n.reopen) {   // its own contract changed after it was accepted: it works again, and the revision is its feedback
            c.out.push_back(start(agentJob(wf, c.st, *v.item, n.passed + 1, "local", c.rules.author, c.rules.wall)));
        } else if (n.stale) {   // a contract it consumed or the tests it is built against changed: its accepted output is judged again, and it reopens only if that fails
            const long lost = n.regate && n.regate->state == JobState::lost ? lostCount(c.mine, "regate", v.item->id, n.passed) : 0;
            const auto regate = [&] { return start(gateJob(wf, c.st, *v.item, n.passed, tier, c.rules.wall.gate, "regate")); };
            if (!n.regate) c.out.push_back(regate());
            else if (lost > 0) { if (!retryLost(wf, v.item->id, n.passed, lost, "The re-gate of '" + v.item->id + "' cannot run", "The accepted output of '" + v.item->id + "' could not be judged again twice. Repair the cause, then answer retry; nothing is spent.", regate, c.out)) failedNode = v.item->id; }
            else if (n.retest) {   // what had passed fails the new tests: disputed as any accepted work is, so it can be restored
                json::Writer w;
                w.beginObject().kv("action", "disputed").key("reasons").beginArray().str("what '" + v.item->id + "' had accepted fails the rewritten tests: it is redone").endArray()
                    .key("inputs").beginObject().kv("item", v.item->id).kv("attempt", n.passed).endObject().endObject();
                c.out.push_back(record(v.item->id, n.passed, "disputed", "local", w.take()));
            }
            else c.out.push_back(start(agentJob(wf, c.st, *v.item, n.passed + 1, "local", c.rules.author, c.rules.wall)));   // the re-gate failed: the node reopens at the next pass
        } else if (asks && n.passed) {
            if (const std::string failed = critiqueAndDecide(c, n); !failed.empty()) failedNode = failed;
        } else if (c.process.lostJob == "rerun" && v.latest && v.latest->state == JobState::lost && v.latest->spec.role == "agent" && !hasAction(wf, v.item->id, v.maxAttempt, "fail")) {
            const int attempt = v.maxAttempt;
            const long lost = lostCount(c.mine, "agent", v.item->id, attempt);
            const auto again = [&] { return start(agentJob(wf, c.st, *v.item, attempt, v.latest->spec.tier, c.rules.author, c.rules.wall)); };
            if (!retryLost(wf, v.item->id, attempt, lost, "The author of '" + v.item->id + "' cannot run", "Pass " + std::to_string(attempt) + " was lost twice. Repair the cause, then answer retry; no attempt is spent.", again, c.out)) failedNode = v.item->id;
        } else if (v.maxAttempt && hasAction(wf, v.item->id, v.maxAttempt, "sendBack") && !hasAction(wf, v.item->id, v.maxAttempt, "fail") &&
                   !hasAction(wf, v.item->id, v.maxAttempt, "deferred")) {
            sendBack(c, v);
        } else advanceLeaf(nc, v, c.out, failedNode);
    }
    return closeFailed(nc, failedNode, anyActive, c.out);
}

}  // namespace

static std::vector<WorkflowAction> advancePass(const WorkflowRecord& wf, const JobStore& store, const WorkflowSettings& settings)
{
    const LoopProcess& process = wf.spec.process;
    WorkflowSettings st = settings;
    st.offMachine = settings.offMachine.forWorkflow(wf.id);
    // Retry watermarks hide obsolete attempts from node scheduling, never from owner consent accounting.
    st.reservedCalls = static_cast<int>(std::ranges::count_if(store.jobs(), [&](const JobRecord& job) {
        return job.spec.workflow == wf.id && job.spec.reservesOffMachineCall;
    }));
    std::vector<WorkflowAction> out;
    if (wf.state != WorkflowState::running) return out;
    const Mine mine = jobsOf(wf, store);
    bool anyActive = false;
    for (const JobRecord* j : mine.all) {
        if (!terminalJob(j)) anyActive = true;
    }

    // Every job left is queued behind an engine that is used up: nothing will move by itself, so the run says so and stops.
    if (!wf.cancelRequested && anyActive && st.engineHealth) {
        const JobRecord* stuck = nullptr;
        bool moving = false;
        for (const JobRecord* j : mine.all) {
            if (terminalJob(j)) continue;
            const auto health = st.engineHealth->stateOf(engineNameOf(j->spec));
            const bool usedUp = j->state == JobState::queued && health && health->status == EngineHealthStatus::exhausted && !st.engineHealth->isEligible(health->engineId, st.nowSec) && health->untilSec <= 0.0;
            if (usedUp) stuck = j; else moving = true;
        }
        const bool sibling = wf.spec.ladder && std::ranges::any_of(wf.spec.engines, [&](const std::string& raw) {
            const auto p = EngineProfile::parse(raw);
            return p && st.engineHealth->isEligible(p->name, st.nowSec);
        });
        if (stuck && !moving && !sibling) {
            const auto health = st.engineHealth->stateOf(engineNameOf(stuck->spec));
            out.push_back(finish(WorkflowState::paused, "engine '" + health->engineId + "' stopped: " + std::string{toString(health->lastFault)} +
                                 " (the spend or call cap or the provider quota is used up, or the key is refused); nothing done is lost: raise or repair it, then `sub0squad project resume " + wf.id + "`"));
            return out;
        }
    }

    if (wf.cancelRequested) {
        for (const JobRecord* j : mine.all) if (!terminalJob(j) && j->state != JobState::cancelling) {
            WorkflowAction a; a.kind = WorkflowAction::Kind::cancelJob; a.jobId = j->id; out.push_back(std::move(a));
        }
        if (!anyActive) out.push_back(finish(WorkflowState::cancelled, "cancelled by request"));
        return out;
    }

    const bool asks = asksCritique(process);
    const bool strict = asks || !wf.revisions.empty();
    const NodeRules rules = rulesOf(process);
    const std::vector<LoopNode> nodes = nodesOf(wf, mine, asks);
    const Derived derived = derive(wf, mine, nodes, strict);
    // `--stop-after <stage|node>`: pause cleanly once the requested stage is done or the requested node is accepted.
    if (!wf.spec.stopAfter.empty()) {
        bool hit = false;
        for (const StepView& sv : derived.steps) {
            const std::string stg = sv.step.job ? std::string{toString(sv.step.job->stage)} : std::string{"delegate"};
            if (sv.done && (*sv.step.name == wf.spec.stopAfter || stg == wf.spec.stopAfter)) { hit = true; break; }
        }
        if (!hit) {
            for (const LoopNode& n : nodes)
                if (n.view.item->id == wf.spec.stopAfter && n.view.accepted) { hit = true; break; }
        }
        if (hit) {
            if (!anyActive) out.push_back(finish(WorkflowState::paused, "stopped after '" + wf.spec.stopAfter + "' (resume with `sub0squad project resume " + wf.id + "`)"));
            return out;
        }
    }
    const PassCtx ctx{wf, mine, st, process, rules, settings, out};
    bool allDone = true;
    for (const StepView& sv : derived.steps) {
        allDone = allDone && sv.done;
        if (!sv.entered) continue;
        if (sv.step.job) { if (!sv.done && advanceJobStep(wf, mine, st, *sv.step.name, sv.step.job->job, derived.snapshot, out)) return out; }
        else if (!sv.skipped && wf.plan && delegate(ctx, nodes, anyActive)) return out;
    }
    if (allDone) {
        std::string note = successNote(process, asks), unanswered;
        if (asks) note += deficiencyNote(wf);
        for (const auto& r : wf.requests)
            if (r.kind == "question" && (r.status == "open" || r.answeredBy == "harness")) unanswered += (unanswered.empty() ? "" : ", ") + r.id + " from '" + r.from + "'";
        if (!unanswered.empty()) note += "; NOT a clean pass, unanswered requests: " + unanswered;   // what was asked and never answered is never lost
        out.push_back(finish(WorkflowState::succeeded, note));
    }
    return out;
}

std::vector<WorkflowAction> advanceLoop(const WorkflowRecord& wf, const JobStore& store, const WorkflowSettings& settings)
{
    std::vector<WorkflowAction> out = advancePass(wf, store, settings);
    if (!asksCritique(wf.spec.process) || decided(wf, "", "handUp")) return out;
    for (auto at = out.begin(); at != out.end(); ++at) {   // the root hands up what it ends with, before it finishes
        if (at->kind != WorkflowAction::Kind::finish || (at->finalState != WorkflowState::succeeded && at->finalState != WorkflowState::failed)) continue;
        at = out.insert(at, handUp(wf, jobsOf(wf, store), settings, "", 1, at->finalState == WorkflowState::failed));
        break;
    }
    return out;
}

std::vector<StageStatus> loopStageStatuses(const WorkflowRecord& wf, const JobStore& store)
{
    const Mine mine = jobsOf(wf, store);
    const bool asks = asksCritique(wf.spec.process);
    const std::vector<LoopNode> nodes = nodesOf(wf, mine, asks);
    std::vector<StageStatus> r;
    for (const StepView& sv : derive(wf, mine, nodes, asks || !wf.revisions.empty()).steps)
        r.push_back({*sv.step.name, sv.step.job ? "job" : "items", sv.done ? "done" : sv.failed ? "failed" : sv.entered ? "active" : "waiting", sv.waitingOn});
    return r;
}

std::vector<ItemStatus> loopItemStatuses(const WorkflowRecord& wf, const JobStore& store)
{
    std::vector<ItemStatus> r;
    if (!wf.plan) return r;
    const Mine mine = jobsOf(wf, store);
    const bool asks = asksCritique(wf.spec.process);
    const bool strict = asks || !wf.revisions.empty();
    for (const LoopNode& n : nodesOf(wf, mine, asks)) {
        const NodeView& v = n.view;
        ItemStatus s;
        s.id = v.item->id; s.title = v.item->title; s.attempts = v.maxAttempt; s.tier = v.latestTier;
        s.taskAttempts = v.taskAttempts; s.voidedAttempts = v.voidedAttempts;
        if (workOf(*v.item) == Work::compose) { for (const JobRecord* x : v.gates) s.attempts = std::max<int>(s.attempts, static_cast<int>(x->spec.attempt)); s.tier = v.gates.empty() ? "" : "local"; s.taskAttempts = s.attempts; }
        const std::string state = nodeState(n, wf, strict);
        s.status = state == "stale" ? "pending" : state;   // today's four states; `stale` is the loop's own (nodeStatuses)
        r.push_back(std::move(s));
    }
    return r;
}

std::vector<NodeStatus> nodeStatuses(const WorkflowRecord& wf, const JobStore& store, const WorkflowSettings& settings)
{
    std::vector<NodeStatus> r;
    const Mine mine = jobsOf(wf, store);
    const bool asks = asksCritique(wf.spec.process);
    const bool strict = asks || !wf.revisions.empty();
    const std::vector<LoopNode> nodes = nodesOf(wf, mine, asks);
    const Envelope rootEnvelope = wf.spec.rootBudget;
    const auto fill = [&](NodeStatus& s, int pass) {   // the budget side of a node, read as the decide stage reads it: the ledger's tokens and cost, the jobs' wall time
        std::vector<const JobRecord*> jobs;
        for (const JobRecord* j : mine.all) if (inSubtree(s.id, j->spec.item)) jobs.push_back(j);
        const Spend spent = spendOf(s.id, settings.ledger, std::span<const JobRecord* const>{jobs}, pass);
        s.tokens = spent.tokens; s.costUnits = spent.costUnits; s.wallSeconds = spent.wallSeconds;
    };
    {   // the root: the workflow itself, with the stage of its first step that is not done
        NodeStatus s;
        s.work = "compose"; s.pass = s.passBudget = 1;   // the root runs one pass (loop-core.md 2.3)
        const Derived derived = derive(wf, mine, nodes, strict);
        s.stage = "done";
        for (const StepView& sv : derived.steps)
            if (!sv.done) { s.stage = sv.step.job ? std::string{toString(sv.step.job->stage)} : "delegate"; s.waitingOn = sv.waitingOn; break; }
        s.state = wf.state == WorkflowState::succeeded ? "accepted" : wf.state == WorkflowState::failed || wf.state == WorkflowState::cancelled ? "failed" : anyOpenBlocking(wf) ? "held" : "running";
        if (s.state == "accepted" || s.state == "failed") { s.stage = "done"; s.waitingOn.clear(); s.outcome = s.state == "failed" ? "failed" : "accepted"; }
        for (const auto& d : wf.decisions)
            if (d.item.empty() && d.action == "handUp") {
                s.deficiencies = passFactsOf(d).deficiencies;
                if (s.outcome == "accepted" && !s.deficiencies.empty()) s.outcome = "accepted-with-deficiencies";
            }
        fill(s, 1);
        r.push_back(std::move(s));
        // Root phase steps (clarify, design, plan, integrate, qa) appear as normal child nodes under root so planning and
        // multi-phase root work are visible in the same node tree as worker items.
        for (const StepView& sv : derived.steps) {
            if (!sv.step.job || !sv.step.name) continue;
            NodeStatus ps;
            ps.id = "root." + *sv.step.name;
            ps.parent = "root";
            ps.work = *sv.step.name;
            ps.stage = sv.done || sv.failed ? "done" : std::string{toString(sv.step.job->stage)};
            ps.state = sv.done ? "accepted" : sv.failed ? "failed" : sv.entered ? "running" : "pending";
            if (sv.done) ps.outcome = "accepted";
            else if (sv.failed) ps.outcome = "failed";
            if (!sv.done && !sv.failed) ps.waitingOn = sv.waitingOn;
            ps.passBudget = sv.step.job->job.retries + 1;
            const std::string& stepRole = sv.step.job->job.step;
            for (const JobRecord* j : mine.all) {
                if (j->spec.item.empty() && j->spec.role == stepRole) {
                    ++ps.pass;
                    if (j->finishedAt > j->startedAt) ps.wallSeconds += (j->finishedAt - j->startedAt);
                }
            }
            for (const LedgerRecord& rec : settings.ledger) {
                if (rec.workflow == wf.id && rec.item.empty() && rec.role == stepRole) {
                    ps.tokens += rec.tokensIn + rec.tokensOut;
                    ps.costUnits += rec.costUnits;
                }
            }
            r.push_back(std::move(ps));
        }
    }
    for (const LoopNode& n : nodes) {
        const NodeView& v = n.view;
        const std::string& id = v.item->id;
        NodeStatus s;
        s.id = id; s.parent = parentOf(id); s.work = std::string{toString(workOf(*v.item))}; s.state = nodeState(n, wf, strict);
        s.stale = n.stale;
        s.pass = v.taskAttempts; s.rawPass = v.maxAttempt; s.voidedAttempts = v.voidedAttempts; s.contractRev = v.item->rev;
        s.passBudget = envelopeOf(wf.spec.process, *wf.plan, id, rootEnvelope).passes;
        if (blockedByRequest(wf, id) && s.state != "accepted" && s.state != "failed") s.state = "held";
        for (const auto& d : wf.decisions)
            if (d.item == id && d.action == "accept") {
                s.deficiencies = passFactsOf(d).deficiencies;
                s.outcome = s.deficiencies.empty() ? "accepted" : "accepted-with-deficiencies";
            }
        if (s.state == "failed") s.outcome = "failed";
        if (s.state == "accepted" || s.state == "failed") s.stage = "done";
        else if (workOf(*v.item) == Work::compose) {   // a branch: its children, then its integration rounds
            const auto kids = childrenOf(*wf.plan, id);
            const bool childrenDone = std::ranges::all_of(kids, [&](const WorkItem* k) {
                return std::ranges::any_of(nodes, [&](const LoopNode& m) { return m.view.item->id == k->id && m.view.accepted; }); });
            s.stage = kids.empty() || childrenDone ? "integrate" : "delegate";
        } else if (v.maxAttempt == 0) s.stage = "frame";
        else if (const JobRecord* review = lastJob(mine, "review", id, v.maxAttempt); review && !terminalJob(review)) s.stage = "critique";
        else s.stage = n.passed == v.maxAttempt ? "decide" : "shape";
        fill(s, std::max(1, v.maxAttempt));
        r.push_back(std::move(s));
    }
    return r;
}

}  // namespace sub0squad
