#include "sub0squad/node.hpp"

#include <algorithm>
#include <charconv>

namespace sub0squad {

namespace {

bool listed(const std::vector<std::string>& list, std::string_view name) { return std::ranges::find(list, name) != list.end(); }

/// A whole decimal number, or -1.
int wholeNumber(std::string_view text)
{
    int n = 0;
    const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), n);
    return ec == std::errc{} && end == text.data() + text.size() && n >= 0 ? n : -1;
}

/// How WIDE a setting of a narrowable parameter is, 0 and up (a narrowing never has a higher rank than what it narrows), or -1 for a value the parameter has not.
struct NarrowKey
{
    std::string_view key, block;
    int (*rank)(std::string_view value);
    std::string_view values;   ///< for the error message
};
int reviewerRank(std::string_view v) { return v == "none" ? 0 : v == "independent" ? 1 : -1; }
int panelRank(std::string_view v) { const int n = wholeNumber(v); return n == 1 || n == 2 ? n : -1; }
int scopeRank(std::string_view v) { return v == "off" ? 0 : v == "echo" ? 1 : v == "reviewed" ? 2 : -1; }
int depthRank(std::string_view v) { const int n = wholeNumber(v); return n >= 1 && n <= 8 ? n : -1; }

constexpr NarrowKey kNarrowKeys[] = {
    {"critique.reviewer", "critique", reviewerRank, "none or independent"},
    {"critique.panel", "critique", panelRank, "1 or 2"},
    {"critique.scope", "critique", scopeRank, "off, echo or reviewed"},
    {"delegate.maxDepth", "delegate", depthRank, "a whole number from 1 to 8"},
};

const NarrowKey* narrowKey(std::string_view key)
{
    for (const NarrowKey& k : kNarrowKeys) if (k.key == key) return &k;
    return nullptr;
}

/// The setting of `key` the process itself has, as text (empty: the process has none, a `delegate` key without a delegate).
std::string processSetting(const LoopProcess& p, std::string_view key)
{
    if (key == "critique.reviewer") return p.critique.reviewer;
    if (key == "critique.panel") return std::to_string(p.critique.panel);
    if (key == "critique.scope") return p.critique.scope;
    if (key == "delegate.maxDepth" && p.delegate) return std::to_string(p.delegate->maxDepth);
    return {};
}

std::string narrowNames()
{
    std::string out;
    for (const NarrowKey& k : kNarrowKeys) out += (out.empty() ? "" : ", ") + std::string{k.key};
    return out;
}

/// One revisable field: its path, the kind of its value and how a change is made.
struct Revisable
{
    std::string_view path, kind;
    std::string (*apply)(WorkItem& item, const FieldChange& change);   ///< "" or why the value is not acceptable
};
std::string setText(std::string& to, const FieldChange& c) { to = c.values.front(); return {}; }
std::string setNumber(int& to, const FieldChange& c, int lo, int hi)
{
    const int n = wholeNumber(c.values.front());
    if (n < lo || n > hi) return "'" + c.values.front() + "' is not a whole number from " + std::to_string(lo) + " to " + std::to_string(hi);
    to = n;
    return {};
}
constexpr Revisable kRevisable[] = {
    {"title", "text", [](WorkItem& i, const FieldChange& c) { return setText(i.title, c); }},
    {"goal", "text", [](WorkItem& i, const FieldChange& c) { return setText(i.goal, c); }},
    {"complexity", "number", [](WorkItem& i, const FieldChange& c) { return setNumber(i.complexity, c, 1, 5); }},
    {"card.context", "text", [](WorkItem& i, const FieldChange& c) { return setText(i.card.context, c); }},
    {"card.contract", "text", [](WorkItem& i, const FieldChange& c) { return setText(i.card.contract, c); }},
    {"card.acceptance", "list", [](WorkItem& i, const FieldChange& c) { i.card.acceptance = c.values; return std::string{}; }},
    {"card.notes", "list", [](WorkItem& i, const FieldChange& c) { i.card.notes = c.values; return std::string{}; }},
    {"card.examples", "list", [](WorkItem& i, const FieldChange& c) { i.card.examples = c.values; return std::string{}; }},
    {"constraints", "list", [](WorkItem& i, const FieldChange& c) {
        for (const auto& v : c.values) if (!listed(i.constraints, v)) i.constraints.push_back(v);
        return std::string{};
    }},
    {"gate.tests", "list", [](WorkItem& i, const FieldChange& c) { i.gate.tests = c.values; return std::string{}; }},
    {"gate.minTests", "number", [](WorkItem& i, const FieldChange& c) { return setNumber(i.gate.minTests, c, 0, 1000); }},
};

const Revisable* revisable(std::string_view path)
{
    for (const Revisable& r : kRevisable) if (r.path == path) return &r;
    return nullptr;
}

}  // namespace

std::vector<std::string> revisablePaths()
{
    std::vector<std::string> out;
    for (const Revisable& r : kRevisable) out.emplace_back(r.path);
    return out;
}

std::string_view revisableKind(std::string_view path)
{
    const Revisable* r = revisable(path);
    return r ? r->kind : std::string_view{};
}

std::expected<WorkItem, std::string> revisedItem(const WorkItem& before, const std::map<std::string, FieldChange>& changes)
{
    WorkItem out = before;
    for (const auto& [path, change] : changes) {
        const Revisable* r = revisable(path);
        if (!r) return std::unexpected("'" + path + "' is not a field a revision may change");
        if (r->kind == "list" ? !change.list : change.list || change.values.size() != 1)
            return std::unexpected("'" + path + "' takes " + (r->kind == "list" ? "a list" : "one " + std::string{r->kind}));
        if (auto problem = r->apply(out, change); !problem.empty()) return std::unexpected("'" + path + "': " + problem);
    }
    out.rev = before.rev + 1;
    return out;
}

std::string_view toString(Work work)
{
    switch (work) {
        case Work::code: return "code";
        case Work::tests: return "tests";
        case Work::mixed: return "mixed";
        case Work::compose: return "compose";
    }
    return "code";
}

Work workOf(const WorkItem& item)
{
    if (item.files.empty()) return Work::compose;
    bool tests = false, code = false;
    for (const auto& f : item.files) (isTestPath(f) ? tests : code) = true;
    return tests && code ? Work::mixed : tests ? Work::tests : Work::code;
}

bool writesCode(Work work) { return work == Work::code || work == Work::mixed; }

std::string_view engineRoleOf(Work work) { return work == Work::tests ? "test-author" : "author"; }

std::string_view workWord(Work work)
{
    switch (work) {
        case Work::tests: return "tester";
        case Work::compose: return "integrator";
        case Work::code:
        case Work::mixed: break;
    }
    return "developer";
}

std::string parentOf(std::string_view id)
{
    const auto dot = id.rfind('.');
    return dot == std::string_view::npos ? std::string{} : std::string{id.substr(0, dot)};
}

int depthOf(std::string_view id) { return id.empty() ? 0 : static_cast<int>(std::ranges::count(id, '.')) + 1; }

std::vector<const WorkItem*> childrenOf(const Plan& plan, std::string_view id)
{
    std::vector<const WorkItem*> out;
    for (const WorkItem& it : plan.items)
        if (!it.id.empty() && it.id != id && parentOf(it.id) == id) out.push_back(&it);
    return out;
}

std::vector<std::string> ancestorsOf(std::string_view id)
{
    std::vector<std::string> out;
    std::string at{id};
    while (!at.empty()) { at = parentOf(at); out.push_back(at); }
    return out;
}

std::vector<std::string> statementIds(const WorkItem& item)
{
    std::vector<std::string> ids;
    for (std::size_t i = 0; i < item.card.acceptance.size(); ++i) ids.push_back("a" + std::to_string(i + 1));
    return ids;
}

std::vector<std::string> rootClauseIds(const Plan& plan)
{
    std::vector<std::string> ids;
    for (std::size_t i = 0; i < plan.acceptance.size(); ++i) ids.push_back("R" + std::to_string(i + 1));
    return ids;
}

std::vector<std::string> constraintsOf(const Plan& plan, std::string_view id)
{
    std::vector<std::string> out;
    const auto add = [&](const std::vector<std::string>& more) {
        for (const auto& c : more) if (!listed(out, c)) out.push_back(c);
    };
    add(plan.constraints);
    std::vector<std::string> chain = ancestorsOf(id);
    for (auto it = chain.rbegin(); it != chain.rend(); ++it)
        if (const WorkItem* a = it->empty() ? nullptr : plan.find(*it)) add(a->constraints);
    if (const WorkItem* own = id.empty() ? nullptr : plan.find(id)) add(own->constraints);
    return out;
}

std::string narrowKeyProblem(std::string_view key, std::string_view value)
{
    const NarrowKey* k = narrowKey(key);
    if (!k) return "'" + std::string{key} + "' is not a parameter a node may narrow (" + narrowNames() + ")";
    if (k->rank(value) < 0) return "'" + std::string{key} + "' cannot be '" + std::string{value} + "' (" + std::string{k->values} + ")";
    return {};
}

std::string narrowingProblem(const WorkItem& before, const WorkItem& revised, const std::vector<std::string>& mayNarrow)
{
    const std::string who = "item '" + before.id + "'";
    if (revised.id != before.id) return who + ": a revision keeps the id (it is '" + revised.id + "')";
    if (revised.rev != before.rev + 1) return who + ": the revision after " + std::to_string(before.rev) + " is " + std::to_string(before.rev + 1) + ", not " + std::to_string(revised.rev);
    if (revised.files != before.files) return who + ": a revision changes the contract, not the files (dividing the item does that)";
    if (revised.deps != before.deps) return who + ": a revision changes the contract, not the dependencies";
    if (revised.kit != before.kit || revised.region != before.region) return who + ": a revision changes the contract, not the kit or the region";
    for (const auto& c : before.constraints)
        if (!listed(revised.constraints, c)) return who + ": a revision may add constraints, never remove one ('" + c + "')";
    const auto bigger = [](auto was, auto now) { return was != 0 && (now == 0 || now > was); };   // 0 is "no limit of its own": wider than any limit
    const NodeBudget& was = before.budget;
    const NodeBudget& now = revised.budget;
    if (bigger(was.passes, now.passes) || bigger(was.tokens, now.tokens) || bigger(was.costUnits, now.costUnits) || bigger(was.wallSeconds, now.wallSeconds))
        return who + ": a revision may narrow the budget, never widen it";
    if (now.any() && !listed(mayNarrow, "budget")) return who + ": this process does not let a node narrow its budget (child.mayNarrow lacks 'budget')";
    for (const auto& [key, value] : before.narrow)
        if (!revised.narrow.contains(key)) return who + ": a revision may not give up the narrowing of '" + key + "'";
    for (const auto& [key, value] : revised.narrow) {
        if (auto problem = narrowKeyProblem(key, value); !problem.empty()) return who + ": narrow " + problem;
        const NarrowKey* k = narrowKey(key);
        if (!listed(mayNarrow, k->block)) return who + ": this process does not let a node narrow '" + key + "' (child.mayNarrow lacks '" + std::string{k->block} + "')";
        if (const auto was2 = before.narrow.find(key); was2 != before.narrow.end() && k->rank(value) > k->rank(was2->second))
            return who + ": a revision may narrow '" + key + "' further, never widen it ('" + was2->second + "' to '" + value + "')";
    }
    return {};
}

std::string planNarrowingProblem(const Plan& plan, const LoopProcess& process)
{
    for (const WorkItem& it : plan.items) {
        const std::string who = "item '" + it.id + "'";
        if (it.budget.any() && !listed(process.mayNarrow, "budget")) return who + ": process '" + process.name + "' does not let a node narrow its budget (child.mayNarrow lacks 'budget')";
        for (const auto& [key, value] : it.narrow) {
            if (auto problem = narrowKeyProblem(key, value); !problem.empty()) return who + ": narrow " + problem;
            const NarrowKey* k = narrowKey(key);
            if (!listed(process.mayNarrow, k->block)) return who + ": process '" + process.name + "' does not let a node narrow '" + key + "' (child.mayNarrow lacks '" + std::string{k->block} + "')";
            // the nearest ancestor that narrows the key bounds it, else the process
            std::string bound = processSetting(process, key);
            std::string from = "the process";
            for (const auto& a : ancestorsOf(it.id)) {
                const WorkItem* parent = a.empty() ? nullptr : plan.find(a);
                if (!parent) continue;
                if (const auto at = parent->narrow.find(key); at != parent->narrow.end()) { bound = at->second; from = "'" + a + "'"; break; }
            }
            if (bound.empty()) return who + ": narrow '" + key + "': the process has no " + std::string{k->block} + " to narrow";
            if (k->rank(value) > k->rank(bound)) return who + ": narrow '" + key + "' is '" + value + "', wider than " + from + " allows ('" + bound + "')";
        }
    }
    return {};
}

int revisionAt(std::span<const ContractRevision> revisions, std::string_view node, std::uint64_t seq)
{
    int rev = 1;
    for (const auto& r : revisions) if (r.node == node && r.seq <= seq) rev = std::max(rev, r.rev);
    return rev;
}

Staleness stalenessOf(const Plan& plan, std::span<const ContractRevision> revisions, std::string_view node, std::uint64_t acceptedSeq)
{
    const auto revisedAfter = [&](std::string_view who) {
        return std::ranges::any_of(revisions, [&](const ContractRevision& r) { return r.node == who && r.seq > acceptedSeq; });
    };
    if (node.empty()) return Staleness::fresh;
    if (revisedAfter(node)) return Staleness::reopen;
    for (const auto& a : ancestorsOf(node)) if (revisedAfter(a)) return Staleness::stale;
    if (const WorkItem* it = plan.find(node))
        for (const auto& d : it->deps) if (revisedAfter(d)) return Staleness::stale;
    return Staleness::fresh;
}

}  // namespace sub0squad
