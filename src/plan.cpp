#include "sub0squad/plan.hpp"
#include "sub0squad/division.hpp"
#include "sub0squad/kit.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/part.hpp"

#include "json_util.hpp"

#include <algorithm>
#include <cstdlib>
#include <format>
#include <map>
#include <set>
#include <stdexcept>

namespace sub0squad {

bool isTestPath(std::string_view path) { return path.starts_with("tests/"); }

std::string PlanProblem::key() const
{
    std::string out = rule;
    for (const auto* list : {&items, &over}) {
        std::vector<std::string> sorted = *list;
        std::ranges::sort(sorted);
        out += " |";
        for (const std::string& one : sorted) out += " " + one;
    }
    return out;
}

std::string toText(const PlanProblems& problems)
{
    std::string out;
    for (const PlanProblem& problem : problems) out += (out.empty() || out.ends_with('\n') ? "" : "\n") + problem.text;
    return out;
}

namespace {
/// The refusal of a plan by `rule`.
std::unexpected<PlanProblem> refusedBy(std::string rule, std::vector<std::string> items, std::vector<std::string> over, std::string text)
{
    return std::unexpected(PlanProblem{std::move(rule), std::move(items), std::move(over), std::move(text)});
}
}  // namespace

std::string Plan::kitOf(const WorkItem& item) const { return item.kit.empty() ? kit : item.kit; }

std::set<std::string> Plan::dependencyClosure(const std::string& id) const
{
    std::set<std::string> seen;
    std::vector<std::string> work{id};
    while (!work.empty()) {
        const WorkItem* it = find(work.back());
        work.pop_back();
        if (!it) continue;
        for (const auto& d : it->deps) if (seen.insert(d).second) work.push_back(d);
    }
    return seen;
}

std::expected<void, PlanProblem> Plan::validateKits(const KitCatalogue& kits) const
{
    const KitManifest* root = kits.find(kit);
    if (!root) return refusedBy("kit-missing", {}, {kit}, "the plan's kit '" + kit + "' is not installed");
    std::map<std::string, std::string> fileKit;   // path: the kit of the items that own it
    for (const auto& it : items) {
        const KitManifest* own = kits.find(kitOf(it));
        if (!own) return refusedBy("kit-missing", {it.id}, {kitOf(it)}, "item '" + it.id + "': kit '" + kitOf(it) + "' is not installed");
        if (own->id != root->id && std::ranges::find(root->children, own->id.family + "/" + own->id.kind) == root->children.end())
            return refusedBy("kit-not-allowed", {it.id}, {own->id.str()}, "item '" + it.id + "': kit '" + own->id.str() + "' is not one a '" + root->id.str() + "' project may contain");
        for (const auto& f : it.files)
            if (const auto [at, added] = fileKit.try_emplace(f, own->id.str()); !added && at->second != own->id.str())
                return refusedBy("file-of-two-kits", {it.id}, {f}, "'" + f + "' is owned by items of two kits (" + at->second + " and " + own->id.str() + ")");
        for (const auto& t : it.gate.tests)
            if (!own->testSuffix.empty() && !t.ends_with(own->testSuffix))
                return refusedBy("test-suffix", {it.id}, {t}, "item '" + it.id + "': the test file '" + t + "' of a " + own->id.str() + " item must end in '" + own->testSuffix + "'");
        for (const auto& f : scaffold)
            if (const KitFile* mine = own->file(f.path); mine && mine->role == KitFile::Role::instrument)
                return refusedBy("kit-file", {}, {f.path}, "scaffold: '" + f.path + "' is an instrument of the kit " + own->id.str() + " and may not be replaced");
    }
    return {};
}

std::string partUsesJson(const std::vector<PartUse>& choices)
{
    json::Writer w;
    w.beginArray();
    const auto strings = [&](const char* name, const std::vector<std::string>& list) {
        w.key(name).beginArray();
        for (const auto& x : list) w.str(x);
        w.endArray();
    };
    for (const auto& p : choices) {
        w.beginObject().kv("module", p.module).kv("origin", p.origin).kv("decision", p.decision)
         .kv("contract", p.contract).kv("reason", p.reason);
        if (!p.ref.empty()) w.kv("ref", p.ref);
        if (!p.sha256.empty()) w.kv("sha256", p.sha256);
        if (!p.test.empty()) w.kv("test", p.test);
        if (!p.outputRef.empty()) w.kv("outputRef", p.outputRef);
        if (!p.migration.empty()) w.kv("migration", p.migration);
        strings("examples", p.examples);
        strings("rejected", p.rejected);
        w.endObject();
    }
    return w.endArray().take();
}

std::string Plan::toJson() const
{
    json::Writer w;
    w.beginObject().kv("schema", "plan-4").kv("task", task).kv("kit", kit).kv("project", project);
    if (document == "shared") w.kv("document", document);
    const auto strings = [&](const char* name, const std::vector<std::string>& list) {   // written only when present: a plan without them keeps its bytes
        if (list.empty()) return;
        w.key(name).beginArray();
        for (const auto& x : list) w.str(x);
        w.endArray();
    };
    strings("acceptance", acceptance);
    strings("constraints", constraints);
    w.key("reasons").beginArray();
    for (const auto& r : reasons) w.str(r);
    w.endArray().key("scaffold").beginArray();
    for (const auto& f : scaffold) w.beginObject().kv("path", f.path).kv("content", f.content).endObject();
    w.endArray();
    if (!given.empty()) {   // written only when present: a plan without given tests keeps its bytes
        w.key("given").beginArray();
        for (const auto& f : given) w.beginObject().kv("path", f.path).kv("content", f.content).endObject();
        w.endArray();
    }
    if (!base.empty()) {
        w.key("base").beginArray();
        for (const auto& f : base) w.beginObject().kv("path", f.path).kv("content", f.content).endObject();
        w.endArray();
    }
    if (!limitations.empty()) {
        w.key("limitations").beginArray();
        for (const auto& l : limitations) {
            w.beginObject().kv("need", l.need).kv("missing", l.missing).kv("proposal", l.proposal).kvBool("blocking", l.blocking);
            if (!l.kit.empty()) w.kv("kit", l.kit);
            if (!l.wants.empty()) w.kv("wants", l.wants);
            w.endObject();
        }
        w.endArray();
    }
    w.key("items").beginArray();
    for (const auto& it : items) {
        w.beginObject().kv("id", it.id).kv("title", it.title);
        w.kv("goal", it.goal).kv("complexity", it.complexity);
        w.key("card").beginObject().kv("context", it.card.context).kv("contract", it.card.contract);
        w.key("acceptance").beginArray(); for (const auto& x : it.card.acceptance) w.str(x); w.endArray();
        w.key("include").beginArray(); for (const auto& x : it.card.include) w.str(x); w.endArray();
        w.key("notes").beginArray(); for (const auto& x : it.card.notes) w.str(x); w.endArray();
        w.key("examples").beginArray(); for (const auto& x : it.card.examples) w.str(x); w.endArray();
        w.endObject();
        if (!it.kit.empty()) w.kv("kit", it.kit);
        if (!it.parts.empty()) w.kvRaw("parts", partUsesJson(it.parts));
        w.key("gate").beginObject();
        w.kv("minTests", it.gate.minTests);
        w.key("tests").beginArray(); for (const auto& x : it.gate.tests) w.str(x); w.endArray();
        w.endObject();
        if (!it.region.empty()) w.kv("region", it.region);   // written only when present: other plans keep their bytes
        w.key("files").beginArray();
        for (const auto& f : it.files) w.str(f);
        w.endArray().key("deps").beginArray();
        for (const auto& d : it.deps) w.str(d);
        w.endArray();
        w.kv("rev", it.rev);
        strings("constraints", it.constraints);
        if (it.budget.any()) {
            w.key("budget").beginObject();
            if (it.budget.passes) w.kv("passes", it.budget.passes);
            if (it.budget.tokens) w.kv("tokens", static_cast<std::int64_t>(it.budget.tokens));
            if (it.budget.costUnits > 0) w.kv("costUnits", it.budget.costUnits);
            if (it.budget.wallSeconds) w.kv("wallSeconds", it.budget.wallSeconds);
            w.endObject();
        }
        w.endObject();
    }
    w.endArray().endObject();
    return w.take();
}

int WorkCard::estimatedTokens() const
{
    std::size_t n = context.size() + contract.size();
    for (const auto& x : acceptance) n += x.size();
    for (const auto& x : notes) n += x.size();
    for (const auto& x : examples) n += x.size();
    return static_cast<int>(n / 4);
}

const WorkItem* Plan::find(std::string_view id) const
{
    for (const auto& it : items) if (it.id == id) return &it;
    return nullptr;
}

namespace {
bool validId(const std::string& id)
{
    return !id.empty() && id.size() <= 60 && std::all_of(id.begin(), id.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.'; });
}
bool validPath(const std::string& p)
{
    if (p.empty() || p[0] == '/' || p.find('\\') != std::string::npos) return false;
    std::size_t pos = 0;
    while (pos <= p.size()) {
        auto e = p.find('/', pos);
        const std::string part = p.substr(pos, e == std::string::npos ? std::string::npos : e - pos);
        if (part.empty() || part == "." || part == "..") return false;
        if (e == std::string::npos) break;
        pos = e + 1;
    }
    return true;
}
}  // namespace

namespace {
/// A parse problem that is the plan's, not the JSON's: the message says what to write instead.
struct PlanError : std::runtime_error { using std::runtime_error::runtime_error; };
std::string jsonTypeName(simdjson::ondemand::json_type t)
{
    switch (t) {
        case simdjson::ondemand::json_type::array: return "array";
        case simdjson::ondemand::json_type::object: return "object";
        case simdjson::ondemand::json_type::number: return "number";
        case simdjson::ondemand::json_type::string: return "string";
        case simdjson::ondemand::json_type::boolean: return "boolean";
        case simdjson::ondemand::json_type::null: return "null";
        case simdjson::ondemand::json_type::unknown: return "unknown";
    }
    return "unknown";
}
// Tolerant reading, because small models write what comes naturally: a single string where a list is wanted, a number or a boolean written as text.
void readStrings(simdjson::ondemand::value v, std::vector<std::string>& out, const std::string& where)
{
    const auto t = v.type().value();
    if (t == simdjson::ondemand::json_type::null) return;
    if (t == simdjson::ondemand::json_type::string) { out.push_back(json::toString(v)); return; }
    if (t != simdjson::ondemand::json_type::array)
        throw PlanError("plan field " + where + ": expected an array of strings (or a single string), got " + jsonTypeName(t));
    for (auto x : v.get_array()) {
        auto xv = x.value();
        const auto xt = xv.type().value();
        if (xt != simdjson::ondemand::json_type::string)
            throw PlanError("plan field " + where + ": expected string entries in array, got " + jsonTypeName(xt));
        out.push_back(json::toString(xv));
    }
}
// Prose scalar fields (card.context, card.contract) tolerate a list of strings joined with newlines, or null as empty.
std::string readProseScalar(simdjson::ondemand::value v, const std::string& where)
{
    const auto t = v.type().value();
    if (t == simdjson::ondemand::json_type::null) return {};
    if (t == simdjson::ondemand::json_type::string) return json::toString(v);
    if (t == simdjson::ondemand::json_type::array) {
        std::string joined;
        for (auto x : v.get_array()) {
            auto xv = x.value();
            const auto xt = xv.type().value();
            std::string part = xt == simdjson::ondemand::json_type::string ? json::toString(xv)
                             : xt == simdjson::ondemand::json_type::null ? std::string{}
                             : std::string{simdjson::to_json_string(xv).value()};
            if (!part.empty()) joined += (joined.empty() ? "" : "\n") + part;
        }
        return joined;
    }
    throw PlanError("plan field " + where + ": expected a string, got " + jsonTypeName(t));
}
// Prose lists (acceptance, notes, examples, reasons, constraints) also tolerate structured entries such as `{call, returns}` objects.
void readProseStrings(simdjson::ondemand::value v, std::vector<std::string>& out)
{
    const auto elem = [](simdjson::ondemand::value x) -> std::string {
        const auto t = x.type().value();
        if (t == simdjson::ondemand::json_type::string) return json::toString(x);
        if (t == simdjson::ondemand::json_type::null) return {};
        return std::string{simdjson::to_json_string(x).value()};
    };
    const auto t = v.type().value();
    if (t == simdjson::ondemand::json_type::null) return;
    if (t != simdjson::ondemand::json_type::array) {
        if (std::string s = elem(v); !s.empty()) out.push_back(std::move(s));
        return;
    }
    for (auto x : v.get_array())
        if (std::string s = elem(x.value()); !s.empty()) out.push_back(std::move(s));
}
std::int64_t readBig(simdjson::ondemand::value v)
{
    if (v.type().value() == simdjson::ondemand::json_type::string) return std::atoll(json::toString(v).c_str());
    return v.get_int64();
}
int readInt(simdjson::ondemand::value v)
{
    if (v.type().value() == simdjson::ondemand::json_type::string) return std::atoi(json::toString(v).c_str());
    if (v.type().value() == simdjson::ondemand::json_type::number) return static_cast<int>(v.get_double());
    return static_cast<int>(v.get_int64());
}
}  // namespace

std::expected<Plan, std::string> Plan::fromJson(std::string_view text, int cardBudgetTokens)
{
    auto plan = read(text);
    if (!plan) return plan;
    if (auto ok = plan->validate(cardBudgetTokens); !ok) return std::unexpected(ok.error().text);
    return plan;
}

std::expected<Plan, std::string> Plan::read(std::string_view text)
{
    Plan plan;
    std::string schema;
    bool namesHarness = false;
    std::string where = "the plan";   // where the parser is, so a type error can say which field is wrong
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string_view k = f.unescaped_key();
                auto v = f.value();
                where = "the plan: " + std::string{k};
                if (k == "schema") schema = json::toString(v);
                else if (k == "task") plan.task = json::toString(v);
                else if (k == "harness") namesHarness = true;
                else if (k == "kit") plan.kit = json::toString(v);
                else if (k == "project") plan.project = json::toString(v);
                else if (k == "document") plan.document = json::toString(v);
                else if (k == "reasons") readProseStrings(v.value(), plan.reasons);
                else if (k == "acceptance") readProseStrings(v.value(), plan.acceptance);
                else if (k == "constraints") readProseStrings(v.value(), plan.constraints);
                else if (k == "limitations") {
                    for (auto entry : v.get_array()) {
                        PlanLimitation limit;
                        for (auto lf : entry.get_object()) {
                            const std::string_view lk = lf.unescaped_key();
                            auto lv = lf.value();
                            if (lk == "need") limit.need = json::toString(lv);
                            else if (lk == "missing") limit.missing = json::toString(lv);
                            else if (lk == "proposal") limit.proposal = json::toString(lv);
                            else if (lk == "blocking") limit.blocking = lv.get_bool();
                            else if (lk == "kit") limit.kit = json::toString(lv);
                            else if (lk == "wants") limit.wants = json::toString(lv);
                        }
                        plan.limitations.push_back(std::move(limit));
                    }
                }
                else if (k == "scaffold" || k == "given" || k == "base") {
                    auto& list = k == "scaffold" ? plan.scaffold : k == "given" ? plan.given : plan.base;
                    for (auto fv : v.get_array()) {
                        PlanFile pf;
                        for (auto ff : fv.get_object()) {
                            const std::string_view fk = ff.unescaped_key();
                            auto fvv = ff.value();
                            if (fk == "path") pf.path = json::toString(fvv);
                            else if (fk == "content") pf.content = json::toString(fvv);
                        }
                        list.push_back(std::move(pf));
                    }
                }
                else if (k == "items") {
                    for (auto itv : v.get_array()) {
                        WorkItem it;
                        const std::string itemPos = "item #" + std::to_string(plan.items.size() + 1);
                        where = itemPos;
                        if (const auto t = itv.type().value(); t != simdjson::ondemand::json_type::object)
                            throw PlanError("plan is not valid JSON of the expected shape (at " + where + "): expected an item object, got " + jsonTypeName(t) +
                                            " (check for an extra '}' closing the previous item or card early)");
                        for (auto g : itv.get_object()) {
                            const std::string_view gk = g.unescaped_key();
                            auto gv = g.value();
                            const std::string itemWhere = itemPos + (it.id.empty() ? std::string{} : " ('" + it.id + "')");
                            where = itemWhere + ", field '" + std::string{gk} + "'";
                            if (gk == "id") it.id = json::toString(gv);
                            else if (gk == "title") it.title = json::toString(gv);
                            else if (gk == "goal") it.goal = json::toString(gv);
                            else if (gk == "complexity") it.complexity = readInt(gv.value());
                            else if (gk == "rev") it.rev = readInt(gv.value());
                            else if (gk == "constraints") readProseStrings(gv.value(), it.constraints);
                            else if (gk == "budget") {
                                const std::string budgetWhere = where;
                                for (auto bf : gv.get_object()) {
                                    const std::string_view bk = bf.unescaped_key();
                                    auto bv = bf.value();
                                    where = budgetWhere + "." + std::string{bk};
                                    if (bk == "passes") it.budget.passes = readInt(bv.value());
                                    else if (bk == "tokens") it.budget.tokens = readBig(bv.value());
                                    else if (bk == "costUnits") it.budget.costUnits = bv.get_double();
                                    else if (bk == "wallSeconds") it.budget.wallSeconds = readInt(bv.value());
                                    else throw PlanError("item '" + it.id + "': budget has no '" + std::string{bk} + "' (passes, tokens, costUnits, wallSeconds)");
                                    where = budgetWhere;
                                }
                            }
                            else if (gk == "kit") it.kit = json::toString(gv);
                            else if (gk == "parts") {
                                if (!it.parts.empty()) throw PlanError("duplicate parts list");
                                for (auto choice : gv.get_array()) {
                                    auto& p = it.parts.emplace_back();
                                    std::set<std::string> keys;
                                    for (auto field : choice.get_object()) {
                                        const std::string key{json::keyOf(field)};
                                        if (!keys.insert(key).second) throw PlanError("duplicate part field " + key);
                                        auto value = field.value();
                                        if (key == "module") p.module = json::toString(value);
                                        else if (key == "origin") p.origin = json::toString(value);
                                        else if (key == "decision") p.decision = json::toString(value);
                                        else if (key == "ref") p.ref = json::toString(value);
                                        else if (key == "sha256") p.sha256 = json::toString(value);
                                        else if (key == "contract") p.contract = json::toString(value);
                                        else if (key == "reason") p.reason = json::toString(value);
                                        else if (key == "test") p.test = json::toString(value);
                                        else if (key == "outputRef") p.outputRef = json::toString(value);
                                        else if (key == "migration") p.migration = json::toString(value);
                                        else if (key == "examples") readProseStrings(value.value(), p.examples);
                                        else if (key == "rejected") readProseStrings(value.value(), p.rejected);
                                        else throw PlanError("unknown part field " + key);
                                    }
                                }
                            }
                            else if (gk == "card") {
                                const std::string cardWhere = where;
                                for (auto cf : gv.get_object()) {
                                    const std::string_view ck = cf.unescaped_key();
                                    auto cv = cf.value();
                                    where = cardWhere + "." + std::string{ck};
                                    if (ck == "context") it.card.context = readProseScalar(cv.value(), where);
                                    else if (ck == "contract") it.card.contract = readProseScalar(cv.value(), where);
                                    else if (ck == "acceptance") readProseStrings(cv.value(), it.card.acceptance);
                                    else if (ck == "include") readStrings(cv.value(), it.card.include, where);
                                    else if (ck == "notes") readProseStrings(cv.value(), it.card.notes);
                                    else if (ck == "examples") readProseStrings(cv.value(), it.card.examples);
                                    where = cardWhere;
                                }
                            } else if (gk == "gate") {
                                const std::string gateWhere = where;
                                for (auto cf : gv.get_object()) {
                                    const std::string_view ck = cf.unescaped_key();
                                    auto cv = cf.value();
                                    where = gateWhere + "." + std::string{ck};
                                    if (ck == "minTests") it.gate.minTests = readInt(cv.value());
                                    else if (ck == "tests") readStrings(cv.value(), it.gate.tests, where);
                                    where = gateWhere;
                                }
                            }
                            else if (gk == "files") readStrings(gv.value(), it.files, where);
                            else if (gk == "region") it.region = json::toString(gv);
                            else if (gk == "deps") readStrings(gv.value(), it.deps, where);
                            where = itemWhere;
                        }
                        plan.items.push_back(std::move(it));
                        where = "the plan: items";
                    }
                }
                where = "the plan";
            }
        });
    } catch (const PlanError& e) {
        return std::unexpected(std::string{e.what()});
    } catch (const simdjson::simdjson_error& e) {
        return std::unexpected("plan is not valid JSON of the expected shape (at " + where + "): " + e.what());
    }
    if (schema == "plan-2" || schema == "plan-3") return std::unexpected(schema + " is retired: write plan-4 (a node's work is derived from its files; a \"kit\")");
    if (schema != "plan-4") return std::unexpected("unsupported plan schema '" + schema + "' (plan-4 is the only one)");
    if (namesHarness) return std::unexpected("a plan-4 names a \"kit\", not a \"harness\"");
    for (const auto& it : plan.items)
        if (!it.kit.empty()) if (const auto own = KitId::parse(it.kit); !own) return std::unexpected("item '" + it.id + "': kit: " + own.error());
    return plan;
}


namespace {
/// The contract fields (docs/architecture/loop-core.md section 5.3): within limits, and a dotted id has its parent in the plan (a node's parent is its id up to the last dot).
std::expected<void, PlanProblem> validateContracts(const Plan& plan)
{
    const auto listProblem = [](const std::string& where, const std::vector<std::string>& list) -> std::string {
        if (list.size() > Plan::kMaxStatements) return std::format("{} has {} entries, over the limit of {}", where, list.size(), Plan::kMaxStatements);
        std::string wrong;   // every one at once
        for (std::size_t i = 0; i < list.size(); ++i)
            if (list[i].empty() || list[i].size() > Plan::mostTaken(Plan::kStatementBytes))
                wrong += std::format("{}entry {} is {} bytes", wrong.empty() ? "" : ", ", i + 1, list[i].size());
        return wrong.empty() ? std::string{} : std::format("{}: each entry must be 1 to {} bytes: {}", where, Plan::kStatementBytes, wrong);
    };
    if (auto p = listProblem("the plan's acceptance", plan.acceptance); !p.empty()) return refusedBy("entry-length", {}, {}, p);
    if (auto p = listProblem("the plan's constraints", plan.constraints); !p.empty()) return refusedBy("entry-length", {}, {}, p);
    for (const auto& it : plan.items) {
        const std::string who = "item '" + it.id + "'";
        if (it.rev < 1 || it.rev > 1000) return refusedBy("item-rev", {it.id}, {}, who + ": rev must be 1 to 1000");
        if (auto p = listProblem(who + ": constraints", it.constraints); !p.empty()) return refusedBy("entry-length", {it.id}, {"constraints"}, p);
        if (auto p = listProblem(who + ": card acceptance", it.card.acceptance); !p.empty()) return refusedBy("entry-length", {it.id}, {"card.acceptance"}, p);
        if (it.budget.passes < 0 || it.budget.passes > 100 || it.budget.tokens < 0 || it.budget.costUnits < 0 || it.budget.wallSeconds < 0)
            return refusedBy("item-budget", {it.id}, {}, who + ": budget passes must be 0 to 100 and no limit may be negative");
        if (!it.id.empty() && (it.id.find("..") != std::string::npos || it.id.front() == '.' || it.id.back() == '.')) return refusedBy("item-id", {it.id}, {}, who + ": an id may not have an empty part between dots");
        if (const std::string parent = parentOf(it.id); !parent.empty() && !plan.find(parent))
            return refusedBy("item-parent", {it.id}, {parent}, who + ": its parent '" + parent + "' (the id up to the last dot) is not in the plan");
    }
    return {};
}
}  // namespace

int Plan::scaledCardBudget(int base, std::size_t depCount, std::size_t moduleCount)
{
    if (base <= 0) return base;
    const int fanInBonus = depCount > 3 ? static_cast<int>(depCount - 3) * 60 : 0;
    const int projectBonus = moduleCount > 6 ? static_cast<int>(moduleCount - 6) * 20 : 0;
    return std::min(base * 2, base + fanInBonus + projectBonus);
}

namespace {
/// The module an item is of: its id without the role.
std::string_view moduleOf(std::string_view id)
{
    for (const std::string_view role : {"dev-", "test-"})
        if (id.starts_with(role)) return id.substr(role.size());
    return id;
}
}  // namespace

int Plan::cardBudgetOf(const WorkItem& item, int base) const
{
    const std::string_view module = moduleOf(item.id);
    const std::string test = "test-" + std::string{module};
    std::set<std::string_view> modules;
    for (const WorkItem& one : items) modules.insert(moduleOf(one.id));
    const auto waits = [&](const WorkItem& one) { return static_cast<std::size_t>(std::ranges::count_if(one.deps, [&](const std::string& d) { return d != test; })); };
    std::size_t fanIn = waits(item);
    if (item.id == test)
        if (const WorkItem* developer = find("dev-" + std::string{module})) fanIn = std::max(fanIn, waits(*developer));
    return scaledCardBudget(base, fanIn, modules.size());
}

int Plan::ownCardTokens(const WorkItem& item) const
{
    const bool copied = workOf(item) == Work::tests && std::ranges::any_of(items, [&](const WorkItem& other) { return std::ranges::contains(other.deps, item.id) && carriesContractOf(item, other); });
    if (!copied) return item.card.estimatedTokens();
    WorkCard own = item.card;
    own.contract.clear();
    own.examples.clear();
    return own.estimatedTokens();
}

std::vector<Plan::OverLimit> Plan::overLimit(int cardBudgetTokens) const
{
    std::vector<OverLimit> out;
    const auto lines = [&](const std::string& subject, std::string_view list, const std::vector<std::string>& entries) {
        for (std::size_t i = 0; i < entries.size(); ++i)
            if (entries[i].size() > kStatementBytes) out.push_back({subject, std::format("{} entry {} is {} bytes, the limit is {}", list, i + 1, entries[i].size(), kStatementBytes)});
    };
    lines("plan", "acceptance", acceptance);
    lines("plan", "constraints", constraints);
    for (const WorkItem& item : items) {
        if (const int tokens = ownCardTokens(item), budget = cardBudgetOf(item, cardBudgetTokens); tokens > budget)
            out.push_back({item.id, std::format("the card is about {} tokens, its budget is {}", tokens, budget)});
        lines(item.id, "constraints", item.constraints);
        lines(item.id, "card.acceptance", item.card.acceptance);
    }
    return out;
}

std::expected<void, PlanProblem> Plan::validate(int cardBudgetTokens) const
{
    const Plan& plan = *this;
    if (const auto root = KitId::parse(plan.kit); !root) return refusedBy("plan-kit", {}, {}, "the plan's kit: " + root.error());
    if (!plan.document.empty() && plan.document != "exclusive" && plan.document != "shared")
        return refusedBy("document-mode", {}, {}, "plan document mode must be 'exclusive' or 'shared', not '" + plan.document + "'");
    if (plan.items.empty()) return refusedBy("no-items", {}, {}, "plan has no items");
    if (auto ok = validateContracts(plan); !ok) return ok;
    {
        std::set<std::string> seen;
        for (const auto& f : plan.scaffold) {
            if (!validPath(f.path)) return refusedBy("scaffold-path", {}, {f.path}, "scaffold: bad path '" + f.path + "'");
            // the kit owns the build files and the test helpers: a plan supplies the PROJECT's interface and stubs, never the instruments that judge it
            if (f.path == "CMakeLists.txt" || f.path.rfind("tests/helpers/", 0) == 0 || f.path.rfind("tests/", 0) == 0)
                return refusedBy("scaffold-path", {}, {f.path}, "scaffold: '" + f.path + "' belongs to the kit or to a tester, not to the plan's scaffold (a plan supplies headers and stubs under include/ and src/)");
            if (f.content.empty() || f.content.size() > 262144) return refusedBy("scaffold-size", {}, {f.path}, "scaffold: '" + f.path + "' must be 1 to 262144 bytes");
            if (!seen.insert(f.path).second) return refusedBy("scaffold-twice", {}, {f.path}, "scaffold: '" + f.path + "' is listed twice");
        }
    }
    std::set<std::string> ids, outputs;
    std::map<std::string, std::vector<const WorkItem*>> fileOwner;
    const char* canvasTarget = std::getenv("SUB0SQUAD_CANVAS_TARGET");
    const bool regionsShare = plan.document == "shared" || (canvasTarget && std::string_view{canvasTarget} == "1");
    const auto holds = [](const std::string& outer, const std::string& inner) { return inner == outer || inner.starts_with(outer + "."); };
    PlanProblem oversized{.rule = "card-budget", .text = {}};   // every card over its budget, for one refusal: told of one, an author cuts that one alone
    for (const auto& it : plan.items) {
        std::set<std::string> modules;
        for (const auto& p : it.parts) {
            const bool reuse = p.decision == "reuse";
            if (p.module.empty() || !modules.insert(p.module).second || p.contract.empty() || p.reason.empty())
                return refusedBy("part-contract", {it.id}, {}, "each part needs a unique module, contract and reason");
            if (!p.outputRef.empty()) {
                if (it.parts.size() != 1 || !it.region.empty() || !std::ranges::contains(it.files, p.module) ||
                    !outputs.insert(p.outputRef).second || it.card.contract != p.contract || it.card.examples != p.examples ||
                    p.origin != (p.decision == "create" ? "project" : "local") || !std::ranges::contains(it.gate.tests, p.test) || it.gate.minTests < 1)
                    return refusedBy("part-output", {it.id}, {}, "one part output needs a unique name, owned module, matching card, origin and gate test");
                try {
                    const auto target = PartRef::parse(p.outputRef);
                    if (target.str() != p.outputRef) throw std::runtime_error("use owner/name@version for outputRef");
                    PartChange{p.decision, p.ref, p.sha256, p.reason, p.migration}.validate(target);
                } catch (const std::exception& e) { return refusedBy("part-output", {it.id}, {}, e.what()); }
                continue;
            }
            if (!p.migration.empty()) return refusedBy("part-output", {it.id}, {}, "migration needs outputRef");
            if (reuse && (p.test.empty() || !std::ranges::contains(it.gate.tests, p.test) || it.gate.minTests < 1))
                return refusedBy("part-test", {it.id}, {}, "bind reuse to a test in the consuming item's gate");
            if (reuse ? p.origin != "local" || p.ref.empty() || p.sha256.size() != 64 :
                (p.decision != "build" && p.decision != "replace") || p.origin != "project" || !p.ref.empty() || !p.sha256.empty())
                return refusedBy("part-choice", {it.id}, {}, "reuse needs a local ref and sha256; build or replace needs project origin without a pin");
        }
        if (!validId(it.id)) return refusedBy("item-id", {it.id}, {}, "invalid item id '" + it.id + "'");
        if (!ids.insert(it.id).second) return refusedBy("item-id", {it.id}, {}, "duplicate item id '" + it.id + "'");
        if (it.complexity < 1 || it.complexity > 5) return refusedBy("item-complexity", {it.id}, {}, "item '" + it.id + "': complexity must be 1..5");
        // a node with no files is a coordinator: it writes nothing, waits for its parts and runs its own level's tests over them (the V's ascent)
        if (const int tokens = plan.ownCardTokens(it), budget = plan.cardBudgetOf(it, cardBudgetTokens); tokens > static_cast<int>(mostTaken(static_cast<std::size_t>(std::max(0, budget))))) {
            oversized.text += std::format("{}item '{}': work card is about {} tokens, over the budget of {}: cut at least {} bytes", oversized.items.empty() ? "" : "; ", it.id, tokens, budget, (tokens - budget) * 4);
            oversized.items.push_back(it.id);
        }
        if (it.gate.tests.empty()) return refusedBy("gate-tests", {it.id}, {}, "item '" + it.id + "': a " + plan.kitOf(it) + " gate needs test files");
        for (const auto& t : it.gate.tests) if (!validPath(t)) return refusedBy("gate-tests", {it.id}, {t}, "item '" + it.id + "': bad gate test path '" + t + "'");
        for (const auto& t : it.card.include) if (!validPath(t)) return refusedBy("include-path", {it.id}, {t}, "item '" + it.id + "': bad include path '" + t + "'");
        // a node's work is derived from its files: no files is a node that composes its children (or what it waits for) and runs its own tests over them
        if (it.files.empty() && it.deps.empty() && childrenOf(plan, it.id).empty())
            return refusedBy("item-files", {it.id}, {}, "item '" + it.id + "': a node with no files composes other nodes' work and needs children or dependencies");
        for (const auto& f : it.files) {
            if (!validPath(f)) return refusedBy("item-files", {it.id}, {f}, "item '" + it.id + "': bad file path '" + f + "'");
            auto& owners = fileOwner[f];
            for (const WorkItem* other : owners) {
                const std::string both = "items '" + other->id + "' and '" + it.id + "' both edit '" + f + "'";
                if (!regionsShare || it.region.empty() || other->region.empty()) return refusedBy("file-of-two-items", {it.id}, {other->id, f}, both + " (editable sets must be disjoint)");
                if (holds(other->region, it.region) || holds(it.region, other->region))
                    return refusedBy("file-of-two-items", {it.id}, {other->id, f}, both + " and region '" + it.region + "' overlaps region '" + other->region + "'");
            }
            owners.push_back(&it);
        }
    }
    if (!oversized.items.empty()) {
        oversized.text += " (4 bytes a token over a card's context, contract, acceptance, notes and examples; what a test's card copies from its developer's counts there)";
        return std::unexpected<PlanProblem>{std::move(oversized)};
    }
    {
        std::set<std::string> seen;
        for (const auto& f : plan.base) {
            if (!validPath(f.path)) return refusedBy("base-path", {}, {f.path}, "base: bad path '" + f.path + "'");
            if (f.content.size() > 262144) return refusedBy("base-path", {}, {f.path}, "base: '" + f.path + "' is over 262144 bytes");
            if (!seen.insert(f.path).second) return refusedBy("base-path", {}, {f.path}, "base: '" + f.path + "' is listed twice");
        }
    }
    {   // the author's acceptance tests: under tests/ (never the kit's helpers), and no item may edit what grades it
        if (plan.given.size() > 8) return refusedBy("given-tests", {}, {}, "the plan gives more than 8 test files");
        std::set<std::string> seen;
        for (const auto& f : plan.given) {
            if (!validPath(f.path)) return refusedBy("given-tests", {}, {f.path}, "given: bad path '" + f.path + "'");
            if (f.path.rfind("tests/", 0) != 0 || f.path.rfind("tests/helpers/", 0) == 0)
                return refusedBy("given-tests", {}, {f.path}, "given: '" + f.path + "' is not a test file (given files are acceptance tests under tests/, outside tests/helpers/)");
            if (f.content.empty() || f.content.size() > 262144) return refusedBy("given-tests", {}, {f.path}, "given: '" + f.path + "' must be 1 to 262144 bytes");
            if (!seen.insert(f.path).second) return refusedBy("given-tests", {}, {f.path}, "given: '" + f.path + "' is listed twice");
            if (const auto owner = fileOwner.find(f.path); owner != fileOwner.end())
                return refusedBy("given-tests", {owner->second.front()->id}, {f.path}, "given: '" + f.path + "' is the plan author's test, but item '" + owner->second.front()->id + "' would edit it");
        }
    }
    for (const auto& it : plan.items)
        for (const auto& d : it.deps) {
            if (!ids.count(d)) return refusedBy("unknown-dependency", {it.id}, {d}, "item '" + it.id + "' depends on unknown item '" + d + "'");
            if (d == it.id) return refusedBy("unknown-dependency", {it.id}, {d}, "item '" + it.id + "' depends on itself");
        }
    // Acyclic: repeatedly remove items whose dependencies are gone.
    std::set<std::string> done;
    for (bool progress = true; progress && done.size() < plan.items.size();) {
        progress = false;
        for (const auto& it : plan.items) {
            if (done.count(it.id)) continue;
            if (std::all_of(it.deps.begin(), it.deps.end(), [&](const std::string& d) { return done.count(d) > 0; })) { done.insert(it.id); progress = true; }
        }
    }
    if (done.size() != plan.items.size()) {
        PlanProblem cycle{.rule = "dependency-cycle", .text = "plan dependencies contain a cycle"};
        for (const auto& it : plan.items)
            if (!done.contains(it.id)) cycle.items.push_back(it.id);
        return std::unexpected<PlanProblem>{std::move(cycle)};
    }
    return {};
}

std::expected<Plan, std::string> Plan::amended(const Plan& base, const std::string& parentId, const Plan& fragment, int cardBudgetTokens)
{
    const WorkItem* parent = base.find(parentId);
    if (!parent) return std::unexpected("no item '" + parentId + "' to replace");
    if (fragment.items.size() < 2) return std::unexpected("a division needs at least two items");
    if (workOf(*parent) == Work::tests) {   // a tester writes one test file; dividing it invents implementation work (docs/proving/interventions.md row 44)
        for (const auto& f : fragment.items)
            if (writesCode(workOf(f))) return std::unexpected("'" + parentId + "' is a tester's item and cannot be divided into implementation work (part '" + f.id + "' is a developer's)");
        return std::unexpected("'" + parentId + "' is a tester's item: a tester's item is not divided");
    }
    std::set<std::string> fragIds, depended;
    for (const auto& f : fragment.items) fragIds.insert(f.id);
    for (const auto& f : fragment.items) for (const auto& d : f.deps) depended.insert(d);
    // The V: on a web project the parent stays in the plan as a coordinator that integrates its parts. Each part must be gradeable on its own:
    // a part whose gate is the parent's test file could only pass when every other part's code exists too (the first real page item).
    const bool coordinate = workOf(*parent) != Work::compose || !parent->parts.empty();   // a locked consumer keeps the id and tests bound by the lock
    if (coordinate) {
        const std::set<std::string> parentTests(parent->gate.tests.begin(), parent->gate.tests.end());
        int developers = 0;
        for (const auto& f : fragment.items) if (writesCode(workOf(f))) ++developers;
        if (developers >= 2)
            for (const auto& f : fragment.items)
                if (writesCode(workOf(f)))
                    for (const auto& t : f.gate.tests)
                        if (parentTests.count(t)) return std::unexpected("part '" + f.id + "' is graded by the parent's test file '" + t + "', which needs the other parts' code too: give each part its own tests (a tester item first)");
    }
    std::set<std::string> covered;
    Plan out = base;
    out.items.clear();
    std::vector<std::string> leaves;
    std::vector<WorkItem> children;
    for (const auto& f : fragment.items) {
        WorkItem c = f;
        c.id = parentId + "." + f.id;
        if (c.kit.empty()) c.kit = parent->kit;
        c.deps.clear();
        if (f.deps.empty()) c.deps = parent->deps;
        for (const auto& d : f.deps) c.deps.push_back(parentId + "." + d);
        for (const auto& file : f.files) covered.insert(file);
        if (!depended.count(f.id)) leaves.push_back(c.id);
        children.push_back(std::move(c));
    }
    for (const auto& file : parent->files)
        if (!covered.count(file)) return std::unexpected("the division does not cover '" + file + "', which the original item delivered");
    for (const auto& it : base.items) {
        if (it.id == parentId) {
            for (auto& c : children) out.items.push_back(c);
            if (coordinate) {  // the same id, so whatever depended on the parent still does; it now waits for the integration too
                WorkItem co;
                co.id = parentId;
                co.title = parent->title + " (integration)";
                co.goal = "Integrate the parts of '" + parentId + "' and pass its tests";
                co.complexity = 1;
                co.deps = leaves;
                co.card = parent->card;
                co.kit = parent->kit;
                co.parts = parent->parts;
                co.gate = parent->gate;
                out.items.push_back(std::move(co));
            }
            continue;
        }
        WorkItem copy = it;
        std::vector<std::string> deps;
        for (const auto& d : it.deps) {
            if (d != parentId || coordinate) deps.push_back(d);
            else for (const auto& leaf : leaves) deps.push_back(leaf);
        }
        copy.deps = deps;
        out.items.push_back(std::move(copy));
    }
    // A module the division introduces has no stub yet: take the fragment's. A file that already has one keeps it.
    for (const auto& stub : fragment.scaffold)
        if (std::none_of(out.scaffold.begin(), out.scaffold.end(), [&](const PlanFile& have) { return have.path == stub.path; })) out.scaffold.push_back(stub);
    // include lists that named the parent's output stay valid: children deliver the same files
    if (auto ok = out.validate(cardBudgetTokens); !ok) return std::unexpected("the division is not a valid plan: " + ok.error().text);
    return out;
}

}  // namespace sub0squad
