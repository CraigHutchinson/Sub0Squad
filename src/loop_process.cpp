#include "sub0squad/loop_process.hpp"

#include "json_util.hpp"
#include "sub0squad/predicate.hpp"
#include "sub0squad/registry_files.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace sub0squad {

namespace fs = std::filesystem;

namespace {

/// One parameter of the format: its dotted path and where it lives. The table is the single description of the file: JSON writing, JSON reading, `set` and
/// the list of paths all come from it, so a new parameter is one line here and cannot be written but not read.
struct Field
{
    std::string path;
    bool* b = nullptr;
    int* i = nullptr;
    long long* l = nullptr;
    double* d = nullptr;
    std::string* s = nullptr;
    std::vector<std::string>* list = nullptr;
    std::vector<Move>* moves = nullptr;
    const char* fixed = nullptr;   ///< a text the file must hold and no parameter changes (`child.process`)
    bool settable = true;          ///< `set` and `parameterPaths` know it
    const char* omitAt = nullptr;  ///< a value (`false` for a flag) that is not written: an optional setting keeps the default process representation
};

/// The fields the three kinds of object share: a builder adds one per parameter.
struct Fields
{
    std::vector<Field> all;
    void flag(const char* path, bool& v, const char* omitAt = nullptr) { all.push_back({.path = path, .b = &v, .omitAt = omitAt}); }
    void num(const char* path, int& v, const char* omitAt = nullptr) { all.push_back({.path = path, .i = &v, .omitAt = omitAt}); }
    void big(const char* path, long long& v) { all.push_back({.path = path, .l = &v}); }
    void real(const char* path, double& v) { all.push_back({.path = path, .d = &v}); }
    void text(const char* path, std::string& v, const char* omitAt = nullptr) { all.push_back({.path = path, .s = &v, .omitAt = omitAt}); }
    void list(const char* path, std::vector<std::string>& v, bool settable = true) { all.push_back({.path = path, .list = &v, .settable = settable}); }
    void moves(const char* path, std::vector<Move>& v) { all.push_back({.path = path, .moves = &v}); }
    void fixed(const char* path, const char* v) { all.push_back({.path = path, .fixed = v, .settable = false}); }
};

std::vector<Field> stepFields(RootStep& st)
{
    Fields f;
    f.text("when", st.when);
    f.text("done", st.done);
    f.text("job.step", st.job.step);
    f.text("job.label", st.job.label);
    f.text("job.tool", st.job.tool);
    f.list("job.args", st.job.args, false);   // arguments hold commas: they are edited in the file
    f.text("job.tier", st.job.tier);
    f.num("job.wallSeconds", st.job.wallSeconds);
    f.num("job.retries", st.job.retries);
    f.text("job.accept", st.job.accept);
    return std::move(f.all);
}

std::vector<Field> delegateFields(DelegateParams& d)
{
    Fields f;
    f.text("delegate.name", d.name);
    f.text("delegate.when", d.when);
    f.text("delegate.done", d.done);
    f.num("delegate.maxDepth", d.maxDepth);
    f.flag("delegate.flexibleDivision", d.flexibleDivision, "false");
    return std::move(f.all);
}

/// Everything after `root` and `delegate`, in file order.
std::vector<Field> settingFields(LoopProcess& p)
{
    Fields f;
    f.text("author.executor.code", p.author.codeExecutor);
    f.text("author.executor.tests", p.author.testsExecutor);
    f.flag("author.contractSections", p.author.contractSections);
    f.flag("author.memberSections", p.author.memberSections);
    f.flag("author.thrashControl", p.author.thrashControl);
    f.flag("author.mends.enabled", p.author.mendsEnabled);
    f.list("author.mends.disabled", p.author.mendsDisabled);
    f.text("critique.reviewer", p.critique.reviewer);
    f.list("critique.fallback", p.critique.fallback);
    f.text("critique.trivialWhen", p.critique.trivialWhen);
    f.text("critique.scope", p.critique.scope);
    f.num("critique.panel", p.critique.panel);
    f.moves("decide.moves", p.decide.moves);
    f.list("decide.strategies", p.decide.strategies);
    f.flag("decide.requests", p.decide.requests);
    f.flag("decide.arbitrator", p.decide.arbitrator);
    f.flag("decide.sendBack", p.decide.sendBack);
    f.num("budget.passes.leaf", p.budget.leafPasses);
    f.num("budget.passes.branch", p.budget.branchPasses);
    f.num("budget.passes.root", p.budget.rootPasses);
    f.num("budget.passes.ceiling", p.budget.ceiling);
    f.big("budget.tokens", p.budget.tokens);
    f.real("budget.costUnits", p.budget.costUnits);
    f.num("budget.wallSeconds", p.budget.wallSeconds);
    f.num("budget.reservePercent", p.budget.reservePercent);
    f.num("budget.estimateFactor", p.budget.estimateFactor);
    f.num("stop.converged", p.stop.converged);
    f.num("stop.oscillation", p.stop.oscillation);
    f.flag("stop.diminishing", p.stop.diminishing);
    f.text("acceptance.statements", p.acceptance.statements);
    f.text("acceptance.reviewer", p.acceptance.reviewer);
    f.text("findings.revise", p.findings.revise, "cards");
    f.text("findings.carry", p.findings.carry, "none");
    f.text("findings.review", p.findings.review, "whole");
    f.text("findings.parts", p.findings.parts, "full");
    f.text("findings.showIds", p.findings.showIds, "off");
    f.text("context.ask", p.context.ask, "current");
    f.text("trial.setup", p.trial.setup, "own");
    f.num("wallSeconds.agentLlm", p.wall.agentLlm);
    f.num("wallSeconds.agentOther", p.wall.agentOther);
    f.num("wallSeconds.gate", p.wall.gate);
    f.text("wallSeconds.gateBudget", p.wall.gateBudget, "fixed");
    f.num("wallSeconds.gateMax", p.wall.gateMax, "300");
    f.num("wallSeconds.architectLlm", p.wall.architectLlm);
    f.num("wallSeconds.architectOther", p.wall.architectOther);
    f.num("wallSeconds.reviewLlm", p.wall.reviewLlm);
    f.num("wallSeconds.reviewOther", p.wall.reviewOther);
    f.text("resume.lostJob", p.lostJob);
    f.fixed("child.process", "inherit");
    f.list("child.mayNarrow", p.mayNarrow);
    return std::move(f.all);
}

/// The fields of a whole process in file order after `root`: the delegate block when there is one, then the settings.
std::vector<Field> processFields(LoopProcess& p)
{
    std::vector<Field> all;
    if (p.delegate) all = delegateFields(*p.delegate);
    auto rest = settingFields(p);
    all.insert(all.end(), std::make_move_iterator(rest.begin()), std::make_move_iterator(rest.end()));
    return all;
}

std::vector<std::string> split(const std::string& path)
{
    std::vector<std::string> v;
    std::istringstream in(path);
    for (std::string part; std::getline(in, part, '.');) v.push_back(part);
    return v;
}

std::string joined(const std::vector<std::string>& v) { std::string s; for (const auto& x : v) s += (s.empty() ? "" : ", ") + x; return s; }

/// "a, b, c" of a list of paths for an error message.
std::string pathsOf(const std::vector<Field>& fields, bool settableOnly)
{
    std::string all;
    for (const auto& f : fields) if (!settableOnly || f.settable) all += (all.empty() ? "" : ", ") + f.path;
    return all;
}

// ---- writing ----

void writeFields(json::Writer& w, const std::vector<Field>& fields)
{
    std::vector<std::string> open;   // the objects currently open, as path components
    for (const Field& f : fields) {
        if (f.omitAt && (f.b ? !*f.b : f.i ? std::to_string(*f.i) == f.omitAt : f.s && *f.s == f.omitAt)) continue;
        auto parts = split(f.path);
        const std::string leafKey = parts.back();
        parts.pop_back();
        std::size_t common = 0;
        while (common < open.size() && common < parts.size() && open[common] == parts[common]) ++common;
        while (open.size() > common) { w.endObject(); open.pop_back(); }
        for (std::size_t k = common; k < parts.size(); ++k) { w.key(parts[k]).beginObject(); open.push_back(parts[k]); }
        if (f.b) w.kvBool(leafKey, *f.b);
        else if (f.i) w.kv(leafKey, *f.i);
        else if (f.l) w.kv(leafKey, static_cast<std::int64_t>(*f.l));
        else if (f.d) { if (*f.d == std::floor(*f.d) && std::abs(*f.d) < 1e15) w.kv(leafKey, static_cast<std::int64_t>(*f.d)); else w.kv(leafKey, *f.d); }   // 0, not 0.0
        else if (f.s) w.kv(leafKey, *f.s);
        else if (f.fixed) w.kv(leafKey, f.fixed);
        else if (f.moves) { w.key(leafKey).beginArray(); for (const Move m : *f.moves) w.str(toString(m)); w.endArray(); }
        else { w.key(leafKey).beginArray(); for (const auto& x : *f.list) w.str(x); w.endArray(); }
    }
    while (!open.empty()) { w.endObject(); open.pop_back(); }
}

// ---- reading ----

struct Scalar { enum class Kind { boolean, number, text, list } kind = Kind::text; bool b = false; double n = 0; std::string s; std::vector<std::string> list; };
using Found = std::vector<std::pair<std::string, Scalar>>;

/// The value of one JSON field with its dotted path: an object nests, an array must hold strings, anything else is an error.
template <class Value>
void addValue(Value&& v, const std::string& path, Found& out)
{
    Scalar sc;
    switch (v.type().value()) {
        case simdjson::ondemand::json_type::object:
            for (auto f : v.get_object()) {
                const std::string key{std::string_view{f.unescaped_key()}};
                addValue(f.value(), path + "." + key, out);
            }
            return;
        case simdjson::ondemand::json_type::boolean: sc.kind = Scalar::Kind::boolean; sc.b = v.get_bool(); break;
        case simdjson::ondemand::json_type::number: sc.kind = Scalar::Kind::number; sc.n = v.get_double(); break;
        case simdjson::ondemand::json_type::string: sc.kind = Scalar::Kind::text; sc.s = json::toString(v); break;
        case simdjson::ondemand::json_type::array:
            sc.kind = Scalar::Kind::list;
            for (auto x : v.get_array()) {
                auto e = x.value();
                if (e.type().value() != simdjson::ondemand::json_type::string) throw std::runtime_error("'" + path + "' must be a list of strings");
                sc.list.push_back(json::toString(e));
            }
            break;
        default: throw std::runtime_error("'" + path + "' must be a boolean, a number, a string, a list of strings or an object");
    }
    out.emplace_back(path, std::move(sc));
}

std::string wholeProblem(double n, const std::string& path)
{
    if (n != std::floor(n)) return "'" + path + "' must be a whole number";
    if (std::abs(n) > 1e15) return "'" + path + "' is out of range";
    return {};
}

/// Put one found value into its field; "" or what is wrong. `where` prefixes the message ("step 'plan': ").
std::string assign(const Field& f, const Scalar& v, const std::string& where)
{
    const std::string& path = f.path;
    if (f.b) { if (v.kind != Scalar::Kind::boolean) return where + "'" + path + "' must be true or false"; *f.b = v.b; return {}; }
    if (f.i || f.l) {
        if (v.kind != Scalar::Kind::number) return where + "'" + path + "' must be a number";
        if (const std::string bad = wholeProblem(v.n, path); !bad.empty()) return where + bad;
        if (f.i) {
            if (std::abs(v.n) > 1e9) return where + "'" + path + "' is out of range";
            *f.i = static_cast<int>(v.n);
        } else *f.l = static_cast<long long>(v.n);
        return {};
    }
    if (f.d) { if (v.kind != Scalar::Kind::number) return where + "'" + path + "' must be a number"; *f.d = v.n; return {}; }
    if (f.s || f.fixed) {
        if (v.kind != Scalar::Kind::text) return where + "'" + path + "' must be a string";
        if (f.fixed) { if (v.s != f.fixed) return where + "'" + path + "' must be \"" + f.fixed + "\" (a child's process is its parent's in this version)"; return {}; }
        *f.s = v.s;
        return {};
    }
    if (v.kind != Scalar::Kind::list) return where + "'" + path + "' must be a list of strings";
    if (f.moves) {
        std::vector<Move> moves;
        for (const auto& name : v.list) {
            const auto m = parseMove(name);
            if (!m) return where + "'" + path + "': '" + name + "' is not a move (the moves are: " + moveNames() + ")";
            moves.push_back(*m);
        }
        *f.moves = std::move(moves);
    } else *f.list = v.list;
    return {};
}

/// The value of `set` from text: a flag, a number, a text or a comma-separated list.
std::string assignText(const Field& f, std::string_view value, const std::string& path)
{
    Scalar v;
    const std::string text{value};
    if (f.b) {
        if (text != "true" && text != "false") return "'" + path + "' must be true or false, not '" + text + "'";
        v.kind = Scalar::Kind::boolean; v.b = text == "true";
    } else if (f.i || f.l || f.d) {
        char* end = nullptr;
        v.kind = Scalar::Kind::number;
        v.n = std::strtod(text.c_str(), &end);
        if (text.empty() || *end != '\0' || !std::isfinite(v.n)) return "'" + path + "' must be a number, not '" + text + "'";
        if (!f.d) { if (const std::string bad = wholeProblem(v.n, path); !bad.empty()) return bad + ", not '" + text + "'"; }
    } else if (f.list || f.moves) {
        v.kind = Scalar::Kind::list;
        std::istringstream in(text);
        for (std::string part; std::getline(in, part, ',');) {
            const auto from = part.find_first_not_of(" \t"), to = part.find_last_not_of(" \t");
            if (from != std::string::npos) v.list.push_back(part.substr(from, to - from + 1));
        }
    } else { v.kind = Scalar::Kind::text; v.s = text; }
    return assign(f, v, "");
}

// ---- validation ----

/// "" or what is wrong with one argument's `${...}` placeholders.
std::string badPlaceholder(const std::string& arg)
{
    for (std::size_t at = arg.find("${"); at != std::string::npos; at = arg.find("${", at + 2)) {
        const std::size_t close = arg.find('}', at);
        const std::string name = close == std::string::npos ? arg.substr(at) : arg.substr(at, close - at + 1);
        if (name != "${task}" && name != "${sandbox}" && name != "${workflow}" && name != "${engine}" && name != "${request}" && name != "${maxTokens}" && name != "${scope}" && name != "${polish}") return "'" + name + "' is not a placeholder (${task}, ${sandbox}, ${workflow}, ${engine}, ${request}, ${maxTokens}, ${scope} and ${polish} are)";
    }
    return {};
}

std::string range(long long v, long long lo, long long hi, const std::string& what)
{
    return v < lo || v > hi ? what + " must be " + std::to_string(lo) + ".." + std::to_string(hi) + ", not " + std::to_string(v) : std::string{};
}

std::string oneOf(const std::string& v, std::initializer_list<const char*> allowed, const std::string& what)
{
    std::string names;
    for (const char* a : allowed) { if (v == a) return {}; names += (names.empty() ? "" : ", ") + std::string{a}; }
    return what + " '" + v + "' must be one of " + names;
}

/// "" or the problem with a list that must hold distinct members of `allowed`.
std::string subsetOf(const std::vector<std::string>& v, std::initializer_list<const char*> allowed, const std::string& what)
{
    std::string names;
    for (const char* a : allowed) names += (names.empty() ? "" : ", ") + std::string{a};
    for (std::size_t k = 0; k < v.size(); ++k) {
        if (std::none_of(allowed.begin(), allowed.end(), [&](const char* a) { return v[k] == a; })) return what + ": '" + v[k] + "' is not one of " + names;
        if (std::find(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(k), v[k]) != v.begin() + static_cast<std::ptrdiff_t>(k)) return what + ": '" + v[k] + "' is listed twice";
    }
    return {};
}

std::string predicateProblem(const std::string& text, const Vocabulary& vocabulary, const std::string& where, const char* key)
{
    if (auto p = Predicate::parse(text, vocabulary); !p) return where + key + " \"" + text + "\": " + p.error();
    return {};
}

/// The keys of a file. A step or the delegate block may not take one of them as its name (`set` reads the first part of a path as a step's name or a block).
constexpr std::string_view kBlocks[] = {"delegate", "author", "critique", "decide", "budget", "stop", "acceptance", "findings", "context", "trial", "wallSeconds", "resume", "child"};
const std::string kTopKeys = "schema, name, version, description, root, delegate, author, critique, decide, budget, stop, acceptance, findings, context, trial, wallSeconds, resume, child";
bool reservedName(std::string_view n)
{
    return n == "schema" || n == "name" || n == "version" || n == "description" || n == "root" || std::find(std::begin(kBlocks), std::end(kBlocks), n) != std::end(kBlocks);
}

int rankOf(LoopStage s) { return s == LoopStage::frame ? 1 : s == LoopStage::shape ? 2 : s == LoopStage::integrate ? 3 : 0; }

}  // namespace

std::string_view toString(LoopStage stage)
{
    switch (stage) {
        case LoopStage::frame: return "frame";
        case LoopStage::shape: return "shape";
        case LoopStage::critique: return "critique";
        case LoopStage::decide: return "decide";
        case LoopStage::delegate: return "delegate";
        case LoopStage::integrate: return "integrate";
    }
    return "?";
}

bool validProcessName(std::string_view n)
{
    if (n.empty() || n.size() > 40) return false;
    for (const char c : n) if (!(std::islower(static_cast<unsigned char>(c)) || std::isdigit(static_cast<unsigned char>(c)) || c == '-')) return false;
    return n.front() != '-';
}

std::string validateJob(const JobParams& j, const std::string& where)
{
    if (!validProcessName(j.step)) return where + "job.step '" + j.step + "' must be 1 to 40 characters of a-z, 0-9 and '-'";
    for (const char* taken : {"agent", "gate", "decompose", "rearchitect", "answer", "referee"}) if (j.step == taken) return where + "job.step '" + j.step + "' is the step of an item's job: pick another name";
    // the jobs a node's pass adds (docs/architecture/loop-core.md section 5.4)
    for (const char* taken : {"review", "arbitrate", "revise", "regate"}) if (j.step == taken) return where + "job.step '" + j.step + "' is the step of a node's job: pick another name";
    if (j.label.empty() || j.label.size() > 40) return where + "job.label must be 1 to 40 characters";
    for (const char c : j.label) if (!std::isprint(static_cast<unsigned char>(c)) || c == '"' || c == '\\') return where + "job.label must be plain printable text";
    const auto& tools = stageTools();
    if (std::none_of(tools.begin(), tools.end(), [&](const StageTool& t) { return j.tool == t.name; })) {
        std::string known;
        for (const auto& t : tools) known += (known.empty() ? "" : ", ") + std::string{t.name};
        return where + "job.tool '" + j.tool + "' is not a registered stage tool (" + known + ")";
    }
    if (j.args.size() > 64) return where + "job.args has more than 64 arguments";
    for (const auto& a : j.args) {
        if (a.size() > 1024) return where + "job.args: an argument is longer than 1024 characters";
        if (const std::string bad = badPlaceholder(a); !bad.empty()) return where + "job.args: " + bad;
    }
    if (j.tier != "stub" && j.tier != "local") return where + "job.tier '" + j.tier + "' must be stub or local";
    if (j.accept != "" && j.accept != "plan" && j.accept != "brief" && j.accept != "enhance") return where + "job.accept '" + j.accept + "' must be \"\", \"plan\", \"brief\" or \"enhance\"";
    for (const std::string& bad : {range(j.wallSeconds, 10, 86400, where + "job.wallSeconds"), range(j.retries, 0, 5, where + "job.retries")}) if (!bad.empty()) return bad;
    return {};
}

const std::vector<StageTool>& stageTools()
{
    static const std::vector<StageTool> tools = {
        {"mock-designer", "check the module design in --design-file and write it to <sandbox>/design.md (a machinery-test fixture: no model designs yet)", false},
        {"llm-designer", "a model divides the request into modules, one call per module that divides, written to <sandbox>/design.md", false},
        {"mock-planner", "record the blueprint plan of a known task as the plan of the workflow whose plan.json follows --out (a machinery-test fixture: a real-model run plans with llm-planner)", false},
        {"llm-planner", "a model plans from the request alone: plan-4 JSON written to <sandbox>/plan.json, refused plans repaired from the validator's messages", false},
        {"kit:integrate", "the integrator of the plan's kit: merge the accepted items into <sandbox>/product and run the whole suite", true},
        {"llm-validate", "post-build integration & system test auditor and repair loop over <sandbox>/product: authors L2/L3 sys-* tests, repairs real integration defects while protecting L1 unit tests, and re-delivers", false},
        {"enhance", "after validation: take up what reviews registered for later, one guidance per node, into <sandbox>/enhancement.json (accept \"enhance\" re-opens those nodes)", false},
        {"qa", "quality findings over a source tree: duplicated code, the same helper declared twice, very long functions", false},
        {"plan-lint", "audit a plan file: width, critical path, rough time, serial tails", false},
        {"plan-questions", "the planning questions: what the request leaves open (platform, executor), written to <sandbox>/questions.json for a stage that accepts a brief", false},
    };
    return tools;
}

const RootStep* LoopProcess::step(std::string_view n) const
{
    for (const auto& s : root) if (s.name == n) return &s;
    return nullptr;
}

bool LoopProcess::producesPlan() const
{
    return std::any_of(root.begin(), root.end(), [](const RootStep& s) { return s.job.accept == "plan"; });
}

std::string LoopProcess::validate() const
{
    if (!validProcessName(name)) return "process name '" + name + "' must be 1 to 40 characters of a-z, 0-9 and '-', not starting with '-'";
    if (version < 1 || version > 1000) return "process version must be 1..1000";
    if (root.empty() && !delegate) return "a process needs at least one root step or a delegate block";
    if (root.size() > 64) return "a process has at most 64 root steps";
    Vocabulary vocabulary;
    vocabulary.nodeFacts = true;
    for (const auto& s : root) vocabulary.steps.push_back(s.job.step);
    bool delegateChecked = !delegate;
    const auto checkDelegate = [&]() -> std::string {
        delegateChecked = true;
        const DelegateParams& d = *delegate;
        const std::string where = "delegate: ";
        if (!validProcessName(d.name) || reservedName(d.name)) return where + "name '" + d.name + "' must be 1 to 40 characters of a-z, 0-9 and '-', and not a key of the file";
        if (std::any_of(root.begin(), root.end(), [&](const RootStep& s) { return s.name == d.name; })) return where + "the name '" + d.name + "' is also the name of a root step";
        if (const std::string bad = range(d.maxDepth, 1, 64, where + "maxDepth"); !bad.empty()) return bad;
        if (const std::string bad = predicateProblem(d.when, vocabulary, where, "when"); !bad.empty()) return bad;
        if (const std::string bad = predicateProblem(d.done, vocabulary, where, "done"); !bad.empty()) return bad;
        vocabulary.stages.push_back(d.name);
        return {};
    };
    int rank = 0;
    LoopStage previous = LoopStage::frame;
    for (std::size_t k = 0; k < root.size(); ++k) {
        const RootStep& s = root[k];
        const std::string where = "step '" + s.name + "': ";
        if (!validProcessName(s.name) || reservedName(s.name)) return "root step " + std::to_string(k + 1) + ": the name '" + s.name + "' must be 1 to 40 characters of a-z, 0-9 and '-', and not a key of the file";
        for (std::size_t e = 0; e < k; ++e) {
            if (root[e].name == s.name) return where + "the name is used twice";
            if (root[e].job.step == s.job.step) return where + "job.step '" + s.job.step + "' is also the step of '" + root[e].name + "'";
        }
        if (rankOf(s.stage) == 0) return where + "stage '" + std::string{toString(s.stage)} + "' must be frame, shape or integrate (the others are the engine's)";
        if (rankOf(s.stage) < rank) return where + "stage '" + std::string{toString(s.stage)} + "' comes after a step of stage '" + std::string{toString(previous)} + "': the steps are ordered frame, shape, integrate";
        rank = rankOf(s.stage);
        previous = s.stage;
        if (rank == 3 && !delegateChecked) if (const std::string bad = checkDelegate(); !bad.empty()) return bad;   // the integrate steps may read the delegate block
        if (const std::string bad = validateJob(s.job, where); !bad.empty()) return bad;
        if (const std::string bad = predicateProblem(s.when, vocabulary, where, "when"); !bad.empty()) return bad;
        if (const std::string bad = predicateProblem(s.done, vocabulary, where, "done"); !bad.empty()) return bad;
        vocabulary.stages.push_back(s.name);
    }
    if (!delegateChecked) if (const std::string bad = checkDelegate(); !bad.empty()) return bad;

    // author
    if (!oneOf(author.codeExecutor, {"session", "canvas", "fork"}, "").empty()) return "author.executor.code '" + author.codeExecutor + "' must be session, canvas or fork";
    if (!oneOf(author.testsExecutor, {"session", "canvas"}, "").empty()) return "author.executor.tests '" + author.testsExecutor + "' must be session or canvas (a test file has no sections to fork)";
    if (author.mendsDisabled.size() > 32) return "author.mends.disabled has more than 32 names";
    for (const auto& n : author.mendsDisabled) if (!validProcessName(n)) return "author.mends.disabled: '" + n + "' is not a mend name (a-z, 0-9 and '-')";
    // critique
    if (const std::string bad = oneOf(critique.reviewer, {"none", "independent"}, "critique.reviewer"); !bad.empty()) return bad;
    if (const std::string bad = subsetOf(critique.fallback, {"other-engine", "fresh-context", "mechanical"}, "critique.fallback"); !bad.empty()) return bad;
    if (const std::string bad = oneOf(critique.scope, {"off", "echo", "reviewed"}, "critique.scope"); !bad.empty()) return bad;
    if (const std::string bad = range(critique.panel, 1, 2, "critique.panel"); !bad.empty()) return bad;
    {
        Vocabulary nodeOnly;
        nodeOnly.nodeFacts = true;
        if (const std::string bad = predicateProblem(critique.trivialWhen, nodeOnly, "", "critique.trivialWhen"); !bad.empty()) return bad;
    }
    const bool reviewed = critique.reviewer == "independent";
    if (reviewed && critique.fallback.empty()) return "critique.reviewer 'independent' needs critique.fallback: say how a reviewer is found (other-engine, fresh-context, mechanical)";
    if (!reviewed && critique.scope == "reviewed") return "critique.scope 'reviewed' needs critique.reviewer 'independent'";
    if (!reviewed && critique.panel == 2) return "critique.panel 2 needs critique.reviewer 'independent'";
    if (critique.panel == 2 && !decide.arbitrator) return "critique.panel 2 needs decide.arbitrator: two reviews can conflict";
    // decide
    {
        const auto& m = decide.moves;
        const Move leading[] = {Move::pauseHarness, Move::failoverProvider, Move::budgetSpent};
        if (m.size() < 3 || !std::equal(std::begin(leading), std::end(leading), m.begin())) return "decide.moves must start with pause-harness, failover-provider, budget-spent, in that order";
        for (std::size_t k = 0; k < m.size(); ++k)
            if (std::find(m.begin(), m.begin() + static_cast<std::ptrdiff_t>(k), m[k]) != m.begin() + static_cast<std::ptrdiff_t>(k)) return "decide.moves: '" + std::string{toString(m[k])} + "' is listed twice";
        if (std::find(m.begin(), m.end(), Move::retry) == m.end()) return "decide.moves must hold retry: a failing node always has a local attempt to spend first";
    }
    if (const std::string bad = subsetOf(decide.strategies, {"think", "engine"}, "decide.strategies"); !bad.empty()) return bad;
    // budget
    for (const std::string& bad : {range(budget.leafPasses, 1, 100, "budget.passes.leaf"), range(budget.branchPasses, 1, 100, "budget.passes.branch"), range(budget.rootPasses, 1, 20, "budget.passes.root"),
                                   range(budget.ceiling, 0, 100, "budget.passes.ceiling"), range(budget.tokens, 0, 1000000000000LL, "budget.tokens"),
                                   range(budget.wallSeconds, 0, 31536000, "budget.wallSeconds"), range(budget.reservePercent, 0, 50, "budget.reservePercent"),
                                   range(budget.estimateFactor, 0, 20, "budget.estimateFactor")})
        if (!bad.empty()) return bad;
    if (budget.ceiling != 0 && budget.ceiling <= budget.leafPasses) return "budget.passes.ceiling must be 0 (none) or more than budget.passes.leaf, not " + std::to_string(budget.ceiling);
    if (!(budget.costUnits >= 0 && budget.costUnits <= 1e9)) return "budget.costUnits must be 0.. 1000000000";
    // stop, acceptance
    if (const std::string bad = range(stop.converged, 0, 5, "stop.converged"); !bad.empty()) return bad;
    if (const std::string bad = range(stop.oscillation, 0, 5, "stop.oscillation"); !bad.empty()) return bad;
    if (const std::string bad = oneOf(acceptance.statements, {"off", "required"}, "acceptance.statements"); !bad.empty()) return bad;
    if (const std::string bad = oneOf(acceptance.reviewer, {"none", "not-author"}, "acceptance.reviewer"); !bad.empty()) return bad;
    if (acceptance.reviewer == "not-author" && !reviewed) return "acceptance.reviewer 'not-author' needs critique.reviewer 'independent': no node could ever be reviewed";
    if (std::string bad = findings.problem(); !bad.empty()) return bad;
    if (std::string bad = context.problem(); !bad.empty()) return bad;
    if (std::string bad = trial.problem(); !bad.empty()) return bad;
    // wall times
    for (const std::string& bad : {range(wall.agentLlm, 60, 604800, "wallSeconds.agentLlm"), range(wall.agentOther, 10, 3600, "wallSeconds.agentOther"), range(wall.gate, 10, 3600, "wallSeconds.gate"),
                                   range(wall.gateMax, 10, 3600, "wallSeconds.gateMax"),
                                   range(wall.architectLlm, 60, 86400, "wallSeconds.architectLlm"), range(wall.architectOther, 10, 3600, "wallSeconds.architectOther"),
                                   range(wall.reviewLlm, 60, 86400, "wallSeconds.reviewLlm"), range(wall.reviewOther, 10, 3600, "wallSeconds.reviewOther")})
        if (!bad.empty()) return bad;
    if (const std::string bad = oneOf(wall.gateBudget, {"fixed", "scaled"}, "wallSeconds.gateBudget"); !bad.empty()) return bad;
    if (const std::string bad = oneOf(lostJob, {"attempt", "rerun"}, "resume.lostJob"); !bad.empty()) return bad;
    if (const std::string bad = subsetOf(mayNarrow, {"budget"}, "child.mayNarrow"); !bad.empty()) return bad;
    return {};
}

std::string LoopProcess::toJson() const
{
    LoopProcess copy = *this;   // the field table points into a process, and writing does not change it
    json::Writer w;
    w.beginObject().kv("schema", "process-2").kv("name", name).kv("version", version).kv("description", description).key("root").beginArray();
    for (RootStep s : copy.root) {
        w.beginObject().kv("name", s.name).kv("stage", toString(s.stage));
        writeFields(w, stepFields(s));
        w.endObject();
    }
    w.endArray();
    writeFields(w, processFields(copy));
    w.endObject();
    return w.take();
}

std::expected<LoopProcess, std::string> LoopProcess::fromJson(std::string_view text)
{
    LoopProcess p;
    bool schemaSeen = false;
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            Found found;
            for (auto f : obj) {
                const std::string key{std::string_view{f.unescaped_key()}};
                auto v = f.value();
                if (key == "root") {
                    for (auto element : v.get_array()) {
                        Found one;
                        for (auto field : element.get_object()) {
                            const std::string k{std::string_view{field.unescaped_key()}};
                            addValue(field.value(), k, one);
                        }
                        RootStep st;
                        std::string stage;
                        for (const auto& [path, value] : one) {
                            if (path == "name") st.name = value.s;
                            else if (path == "stage") stage = value.s;
                        }
                        const std::string where = "step '" + st.name + "': ";
                        if (stage == "frame") st.stage = LoopStage::frame;
                        else if (stage == "shape") st.stage = LoopStage::shape;
                        else if (stage == "integrate") st.stage = LoopStage::integrate;
                        else throw std::runtime_error(where + "stage '" + stage + "' must be frame, shape or integrate");
                        auto fields = stepFields(st);
                        for (const auto& [path, value] : one) {
                            if (path == "name" || path == "stage") continue;
                            const auto it = std::find_if(fields.begin(), fields.end(), [&](const Field& x) { return x.path == path; });
                            if (it == fields.end()) throw std::runtime_error(where + "unknown key '" + path + "' (a root step has: name, stage, " + pathsOf(fields, false) + ")");
                            if (const std::string bad = assign(*it, value, where); !bad.empty()) throw std::runtime_error(bad);
                        }
                        if (st.job.label.empty()) st.job.label = st.job.step;
                        if (st.done.empty()) st.done = st.job.accept == "plan" ? "plan.present" : st.job.accept == "brief" ? "brief.present" : "job(" + st.job.step + ").succeeded";
                        p.root.push_back(std::move(st));
                    }
                } else {
                    const bool object = v.type().value() == simdjson::ondemand::json_type::object;
                    const std::size_t before = found.size();
                    addValue(v, key, found);
                    // An object with no key in it adds nothing to read: it must still be a block the format has (`"delegate": {}` is the default delegate).
                    if (object && found.size() == before) {
                        if (key == "delegate") p.delegate = DelegateParams{};
                        else if (std::find(std::begin(kBlocks), std::end(kBlocks), key) == std::end(kBlocks)) throw std::runtime_error("unknown key '" + key + "' (a process has: " + kTopKeys + ")");
                    }
                }
            }
            for (const auto& [path, value] : found) {
                if (path == "schema") {
                    if (value.kind == Scalar::Kind::text && value.s.starts_with("process-") && value.s != "process-2") throw std::runtime_error(value.s + " is retired: write process-2 (`sub0squad process show standard` is the worked example)");
                    if (value.kind != Scalar::Kind::text || value.s != "process-2") throw std::runtime_error("unsupported process schema '" + value.s + "' (process-2 is the only one)");
                    schemaSeen = true;
                } else if (path == "name" || path == "description") {
                    if (value.kind != Scalar::Kind::text) throw std::runtime_error("'" + path + "' must be a string");
                    (path == "name" ? p.name : p.description) = value.s;
                } else if (path == "version") {
                    if (value.kind != Scalar::Kind::number || value.n != std::floor(value.n) || std::abs(value.n) > 1e6) throw std::runtime_error("'version' must be a whole number");
                    p.version = static_cast<int>(value.n);
                } else if (path.starts_with("delegate.") && !p.delegate) p.delegate = DelegateParams{};
            }
            std::vector<Field> fields = processFields(p);
            for (const auto& [path, value] : found) {
                if (path == "schema" || path == "name" || path == "description" || path == "version") continue;
                const auto it = std::find_if(fields.begin(), fields.end(), [&](const Field& x) { return x.path == path; });
                if (it == fields.end()) {
                    const std::string top = path.substr(0, path.find('.'));
                    if (path == top) throw std::runtime_error("unknown key '" + path + "' (a process has: " + kTopKeys + ")");
                    throw std::runtime_error("unknown key '" + path + "' (" + top + " has: " + pathsOf(fields, false) + ")");   // a typo is not the default
                }
                if (const std::string bad = assign(*it, value, ""); !bad.empty()) throw std::runtime_error(bad);
            }
        });
    } catch (const simdjson::simdjson_error& e) { return std::unexpected(std::string{"bad process: "} + e.what()); }
    catch (const std::runtime_error& e) { return std::unexpected(std::string{"bad process: "} + e.what()); }
    if (!schemaSeen) return std::unexpected("a process file needs \"schema\": \"process-2\"");
    if (const std::string bad = p.validate(); !bad.empty()) return std::unexpected(bad);
    return p;
}

std::expected<void, std::string> LoopProcess::set(std::string_view pathIn, std::string_view value)
{
    const std::string path{pathIn};
    LoopProcess trial = *this;
    const auto unknown = [&] { return std::unexpected("no parameter '" + path + "' (this process has: " + joined(parameterPaths()) + ")"); };
    if (path == "description") trial.description = std::string{value};
    else {
        const auto dot = path.find('.');
        const std::string head = path.substr(0, dot);
        std::vector<Field> fields;
        std::string rest = path;
        RootStep* st = nullptr;
        for (auto& s : trial.root) if (s.name == head) st = &s;
        if (st && dot != std::string::npos) { fields = stepFields(*st); rest = path.substr(dot + 1); }
        else fields = processFields(trial);
        const auto it = std::find_if(fields.begin(), fields.end(), [&](const Field& f) { return f.path == rest && f.settable; });
        if (it == fields.end()) return unknown();
        if (const std::string bad = assignText(*it, value, path); !bad.empty()) return std::unexpected(bad);
    }
    if (const std::string bad = trial.validate(); !bad.empty()) return std::unexpected(bad);
    *this = std::move(trial);
    return {};
}

std::expected<void, std::string> LoopProcess::removeStep(std::string_view stepName)
{
    LoopProcess trial = *this;
    const auto it = std::find_if(trial.root.begin(), trial.root.end(), [&](const RootStep& s) { return s.name == stepName; });
    if (it != trial.root.end()) trial.root.erase(it);
    else if (trial.delegate && trial.delegate->name == stepName) trial.delegate.reset();
    else return std::unexpected("no step '" + std::string{stepName} + "'");
    if (const std::string bad = trial.validate(); !bad.empty()) return std::unexpected("without step '" + std::string{stepName} + "': " + bad);
    *this = std::move(trial);
    return {};
}

std::vector<std::string> LoopProcess::parameterPaths() const
{
    std::vector<std::string> v;
    LoopProcess copy = *this;
    for (RootStep& s : copy.root)
        for (const Field& f : stepFields(s)) if (f.settable) v.push_back(s.name + "." + f.path);
    for (const Field& f : processFields(copy)) if (f.settable) v.push_back(f.path);
    return v;
}

const std::vector<LoopProcess>& builtinProcesses()
{
    static const std::vector<LoopProcess> all = [] {
        std::vector<LoopProcess> v;
        for (const char* name : {"standard", "sections", "reviewed", "planned", "clarified", "designed", "iterative", "adaptive", "full-polish"}) {
            const std::string path = std::string{"processes/"} + name + "@2.json";
            const auto files = embeddedRegistryFiles();
            const auto file = std::find_if(files.begin(), files.end(), [&](const EmbeddedFile& f) { return f.path == path; });
            if (file == files.end()) throw std::runtime_error("the built-in process file " + path + " is not embedded");
            auto parsed = LoopProcess::fromJson(file->content);
            if (!parsed) throw std::runtime_error(path + ": " + parsed.error());
            if (parsed->name != name) throw std::runtime_error(path + " holds a process named '" + parsed->name + "'");
            v.push_back(std::move(*parsed));
        }
        return v;
    }();
    return all;
}

const LoopProcess& builtinProcess(std::string_view name)
{
    for (const LoopProcess& p : builtinProcesses()) if (p.name == name) return p;
    throw std::logic_error("no built-in process named '" + std::string{name} + "'");
}

std::expected<LoopProcess, std::string> findProcess(std::string_view name, const fs::path& userDir)
{
    for (const LoopProcess& p : builtinProcesses()) if (name == p.name) return p;
    if (!validProcessName(name)) return std::unexpected("'" + std::string{name} + "' is not a process name (a-z, 0-9 and '-')");
    if (!userDir.empty()) {
        const fs::path file = userDir / (std::string{name} + ".json");
        std::ifstream in(file, std::ios::binary);
        if (in) {
            std::stringstream ss;
            ss << in.rdbuf();
            auto p = LoopProcess::fromJson(ss.str());
            if (!p) return std::unexpected(file.string() + ": " + p.error());
            if (p->name != name) return std::unexpected(file.string() + ": the file holds a process named '" + p->name + "', not '" + std::string{name} + "'");
            return p;
        }
    }
    return std::unexpected("no process named '" + std::string{name} + "' (known: " + joined(processNames(userDir)) + ")");
}

std::vector<std::string> processNames(const fs::path& userDir)
{
    std::vector<std::string> names;
    for (const LoopProcess& p : builtinProcesses()) names.push_back(p.name);
    std::vector<std::string> mine;
    std::error_code ec;
    if (!userDir.empty())
        for (auto it = fs::directory_iterator(userDir, ec); !ec && it != fs::directory_iterator(); it.increment(ec))
            if (it->path().extension() == ".json" && validProcessName(it->path().stem().string()) &&
                std::find(names.begin(), names.end(), it->path().stem().string()) == names.end()) mine.push_back(it->path().stem().string());
    std::sort(mine.begin(), mine.end());
    names.insert(names.end(), mine.begin(), mine.end());
    return names;
}

}  // namespace sub0squad
