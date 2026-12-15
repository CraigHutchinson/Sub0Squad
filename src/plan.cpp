#include "sub0squad/plan.hpp"
#include "sub0squad/kit.hpp"
#include "sub0squad/node.hpp"

#include "json_util.hpp"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <set>
#include <stdexcept>

namespace sub0squad {

bool isTestPath(std::string_view path) { return path.starts_with("tests/"); }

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

std::expected<void, std::string> Plan::validateKits(const KitCatalogue& kits) const
{
    const KitManifest* root = kits.find(kit);
    if (!root) return std::unexpected("the plan's kit '" + kit + "' is not installed");
    std::map<std::string, std::string> fileKit;   // path: the kit of the items that own it
    for (const auto& it : items) {
        const KitManifest* own = kits.find(kitOf(it));
        if (!own) return std::unexpected("item '" + it.id + "': kit '" + kitOf(it) + "' is not installed");
        if (own->id != root->id && std::ranges::find(root->children, own->id.family + "/" + own->id.kind) == root->children.end())
            return std::unexpected("item '" + it.id + "': kit '" + own->id.str() + "' is not one a '" + root->id.str() + "' project may contain");
        for (const auto& f : it.files)
            if (const auto [at, added] = fileKit.try_emplace(f, own->id.str()); !added && at->second != own->id.str())
                return std::unexpected("'" + f + "' is owned by items of two kits (" + at->second + " and " + own->id.str() + ")");
        for (const auto& t : it.gate.tests)
            if (!own->testSuffix.empty() && !t.ends_with(own->testSuffix))
                return std::unexpected("item '" + it.id + "': the test file '" + t + "' of a " + own->id.str() + " item must end in '" + own->testSuffix + "'");
        for (const auto& f : scaffold)
            if (const KitFile* mine = own->file(f.path); mine && mine->role == KitFile::Role::instrument)
                return std::unexpected("scaffold: '" + f.path + "' is an instrument of the kit " + own->id.str() + " and may not be replaced");
    }
    return {};
}

std::string Plan::toJson() const
{
    json::Writer w;
    const bool v4 = schema == 4;
    w.beginObject().kv("schema", v4 ? "plan-4" : "plan-3").kv("task", task).kv("kit", kit).kv("project", project);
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
        if (!v4) w.kv("persona", workWord(workOf(it)));   // a plan-3 says it (derived: the words agree with the files); a plan-4's work is the files
        w.kv("goal", it.goal).kv("complexity", it.complexity);
        w.key("card").beginObject().kv("context", it.card.context).kv("contract", it.card.contract);
        w.key("acceptance").beginArray(); for (const auto& x : it.card.acceptance) w.str(x); w.endArray();
        w.key("include").beginArray(); for (const auto& x : it.card.include) w.str(x); w.endArray();
        w.key("notes").beginArray(); for (const auto& x : it.card.notes) w.str(x); w.endArray();
        w.key("examples").beginArray(); for (const auto& x : it.card.examples) w.str(x); w.endArray();
        w.endObject();
        if (!it.kit.empty()) w.kv("kit", it.kit);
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
        if (v4) {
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
            if (!it.narrow.empty()) {
                w.key("narrow").beginObject();
                for (const auto& [k, v] : it.narrow) w.kv(k, v);
                w.endObject();
            }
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
// Tolerant reading, because small models write what comes naturally: a single string where a list is wanted, a number or a boolean written as text.
void readStrings(simdjson::ondemand::value v, std::vector<std::string>& out)
{
    if (v.type().value() == simdjson::ondemand::json_type::string) { out.push_back(json::toString(v)); return; }
    for (auto x : v.get_array()) out.push_back(json::toString(x.value()));
}
/// A parse problem that is the plan's, not the JSON's: the message says what to write instead.
struct PlanError : std::runtime_error { using std::runtime_error::runtime_error; };
std::int64_t readBig(simdjson::ondemand::value v)
{
    if (v.type().value() == simdjson::ondemand::json_type::string) return std::atoll(json::toString(v).c_str());
    return v.get_int64();
}
/// A narrow value: text, or a whole number written as a number (a small model writes `"delegate.maxDepth": 2`).
std::string readSetting(simdjson::ondemand::value v)
{
    if (v.type().value() == simdjson::ondemand::json_type::number) return std::to_string(v.get_int64());
    return json::toString(v);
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
    Plan plan;
    std::string schema;
    std::string personaOf4;   // the first item that wrote a persona: refused in a plan-4, once the schema is known
    std::vector<std::string> stated;   // each item's persona word as a plan-3 wrote it ("developer" when it left it out): checked against the files once all are read
    bool namesHarness = false;
    std::string where = "the plan";   // where the parser is, so a type error can say which field is wrong
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string_view k = f.unescaped_key();
                auto v = f.value();
                if (k == "schema") schema = json::toString(v);
                else if (k == "task") plan.task = json::toString(v);
                else if (k == "harness") namesHarness = true;
                else if (k == "kit") plan.kit = json::toString(v);
                else if (k == "project") plan.project = json::toString(v);
                else if (k == "document") plan.document = json::toString(v);
                else if (k == "reasons") { where = "the plan: reasons"; readStrings(v.value(), plan.reasons); }
                else if (k == "acceptance") { where = "the plan: acceptance"; readStrings(v.value(), plan.acceptance); }
                else if (k == "constraints") { where = "the plan: constraints"; readStrings(v.value(), plan.constraints); }
                else if (k == "limitations") {
                    where = "the plan: limitations";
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
                else if (k == "scaffold" || k == "given") {
                    where = std::string{"the plan: "} + std::string{k};
                    auto& list = k == "scaffold" ? plan.scaffold : plan.given;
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
                        std::string persona = "developer";
                        for (auto g : itv.get_object()) {
                            const std::string_view gk = g.unescaped_key();
                            auto gv = g.value();
                            where = "item #" + std::to_string(plan.items.size() + 1) + (it.id.empty() ? std::string{} : " ('" + it.id + "')") + ", field '" + std::string{gk} + "'";
                            if (gk == "id") it.id = json::toString(gv);
                            else if (gk == "title") it.title = json::toString(gv);
                            else if (gk == "goal") it.goal = json::toString(gv);
                            else if (gk == "complexity") it.complexity = readInt(gv.value());
                            else if (gk == "persona") { persona = json::toString(gv); if (personaOf4.empty()) personaOf4 = it.id.empty() ? "#" + std::to_string(plan.items.size() + 1) : it.id; }
                            else if (gk == "rev") it.rev = readInt(gv.value());
                            else if (gk == "constraints") { where += ".constraints"; readStrings(gv.value(), it.constraints); }
                            else if (gk == "budget") {
                                for (auto bf : gv.get_object()) {
                                    const std::string_view bk = bf.unescaped_key();
                                    auto bv = bf.value();
                                    if (bk == "passes") it.budget.passes = readInt(bv.value());
                                    else if (bk == "tokens") it.budget.tokens = readBig(bv.value());
                                    else if (bk == "costUnits") it.budget.costUnits = bv.get_double();
                                    else if (bk == "wallSeconds") it.budget.wallSeconds = readInt(bv.value());
                                    else throw PlanError("item '" + it.id + "': budget has no '" + std::string{bk} + "' (passes, tokens, costUnits, wallSeconds)");
                                }
                            }
                            else if (gk == "narrow") {
                                for (auto nf : gv.get_object()) {
                                    const std::string_view nk = nf.unescaped_key();
                                    auto nv = nf.value();
                                    it.narrow[std::string{nk}] = readSetting(nv.value());
                                }
                            }
                            else if (gk == "kit") it.kit = json::toString(gv);
                            else if (gk == "card") {
                                for (auto cf : gv.get_object()) {
                                    const std::string_view ck = cf.unescaped_key();
                                    auto cv = cf.value();
                                    if (ck == "context") it.card.context = json::toString(cv);
                                    else if (ck == "contract") it.card.contract = json::toString(cv);
                                    else if (ck == "acceptance") { where += ".acceptance"; readStrings(cv.value(), it.card.acceptance); }
                                    else if (ck == "include") { where += ".include"; readStrings(cv.value(), it.card.include); }
                                    else if (ck == "notes") { where += ".notes"; readStrings(cv.value(), it.card.notes); }
                                    else if (ck == "examples") { where += ".examples"; readStrings(cv.value(), it.card.examples); }
                                }
                            } else if (gk == "gate") {
                                for (auto cf : gv.get_object()) {
                                    const std::string_view ck = cf.unescaped_key();
                                    auto cv = cf.value();
                                    if (ck == "minTests") it.gate.minTests = readInt(cv.value());
                                    else if (ck == "tests") { where += ".tests"; readStrings(cv.value(), it.gate.tests); }
                                }
                            }
                            else if (gk == "files") readStrings(gv.value(), it.files);
                            else if (gk == "region") it.region = json::toString(gv);
                            else if (gk == "deps") readStrings(gv.value(), it.deps);
                        }
                        stated.push_back(std::move(persona));
                        plan.items.push_back(std::move(it));
                    }
                }
            }
        });
    } catch (const PlanError& e) {
        return std::unexpected(std::string{e.what()});
    } catch (const simdjson::simdjson_error& e) {
        return std::unexpected("plan is not valid JSON of the expected shape (at " + where + "): " + e.what());
    }
    if (schema == "plan-2") return std::unexpected("plan-2 is retired: write plan-3 with \"kit\"");
    if (schema != "plan-3" && schema != "plan-4") return std::unexpected("unsupported plan schema '" + schema + "' (plan-3 and plan-4 are read)");
    plan.schema = schema == "plan-4" ? 4 : 3;
    if (namesHarness) return std::unexpected("a " + schema + " names a \"kit\", not a \"harness\"");
    if (plan.schema == 4) {
        if (!personaOf4.empty())
            return std::unexpected("item '" + personaOf4 + "': a plan-4 has no persona: a node's work is derived from its files (only files under tests/: tests; none: it composes its children; else code)");
    } else {
        for (std::size_t i = 0; i < plan.items.size(); ++i) {   // a plan-3's word must agree with what the files make of the item (a tester writes only tests/, a developer none, an integrator nothing)
            const WorkItem& it = plan.items[i];
            const std::string& word = stated[i];
            if (word != "developer" && word != "tester" && word != "integrator") return std::unexpected("item '" + it.id + "': unknown persona '" + word + "'");
            if (word == "integrator") {
                if (!it.files.empty()) return std::unexpected("item '" + it.id + "': an integrator writes nothing, not '" + it.files.front() + "'");
                continue;
            }
            if (it.files.empty()) return std::unexpected("item '" + it.id + "' has no editable files");
            for (const auto& f : it.files) {
                if (word == "tester" && !isTestPath(f)) return std::unexpected("item '" + it.id + "': a tester may only write under tests/, not '" + f + "'");
                if (word == "developer" && isTestPath(f)) return std::unexpected("item '" + it.id + "': a developer may not write tests ('" + f + "')");
            }
        }
    }
    for (const auto& it : plan.items)
        if (!it.kit.empty()) if (const auto own = KitId::parse(it.kit); !own) return std::unexpected("item '" + it.id + "': kit: " + own.error());
    if (auto ok = plan.validate(cardBudgetTokens); !ok) return std::unexpected(ok.error());
    return plan;
}


namespace {
/// The contract fields (docs/architecture/loop-core.md section 5.3): a plan-3 has none of them; a plan-4's are within limits, and a dotted id has its parent in
/// the plan (a node's parent is its id up to the last dot).
std::expected<void, std::string> validateContracts(const Plan& plan)
{
    const auto listProblem = [](const std::string& where, const std::vector<std::string>& list) -> std::string {
        if (list.size() > 16) return where + " has more than 16 entries";
        for (const auto& c : list) if (c.empty() || c.size() > 400) return where + ": each entry must be 1 to 400 bytes";
        return {};
    };
    if (plan.schema == 3) {
        if (!plan.acceptance.empty() || !plan.constraints.empty()) return std::unexpected("a plan-3 has no root acceptance or constraints: write plan-4");
        for (const auto& it : plan.items)
            if (it.rev != 1 || !it.constraints.empty() || it.budget.any() || !it.narrow.empty())
                return std::unexpected("item '" + it.id + "': a plan-3 has no revision, constraints, budget or narrow: write plan-4");
        return {};
    }
    if (auto p = listProblem("the plan's acceptance", plan.acceptance); !p.empty()) return std::unexpected(p);
    if (auto p = listProblem("the plan's constraints", plan.constraints); !p.empty()) return std::unexpected(p);
    for (const auto& it : plan.items) {
        const std::string who = "item '" + it.id + "'";
        if (it.rev < 1 || it.rev > 1000) return std::unexpected(who + ": rev must be 1 to 1000");
        if (auto p = listProblem(who + ": constraints", it.constraints); !p.empty()) return std::unexpected(p);
        if (auto p = listProblem(who + ": card acceptance", it.card.acceptance); !p.empty()) return std::unexpected(p);
        if (it.budget.passes < 0 || it.budget.passes > 20 || it.budget.tokens < 0 || it.budget.costUnits < 0 || it.budget.wallSeconds < 0)
            return std::unexpected(who + ": budget passes must be 0 to 20 and no limit may be negative");
        for (const auto& [key, value] : it.narrow)
            if (auto p = narrowKeyProblem(key, value); !p.empty()) return std::unexpected(who + ": narrow " + p);
        if (!it.id.empty() && (it.id.find("..") != std::string::npos || it.id.front() == '.' || it.id.back() == '.')) return std::unexpected(who + ": an id may not have an empty part between dots");
        if (const std::string parent = parentOf(it.id); !parent.empty() && !plan.find(parent))
            return std::unexpected(who + ": its parent '" + parent + "' (the id up to the last dot) is not in the plan");
    }
    return {};
}
}  // namespace

std::expected<void, std::string> Plan::validate(int cardBudgetTokens) const
{
    const Plan& plan = *this;
    if (const auto root = KitId::parse(plan.kit); !root) return std::unexpected("the plan's kit: " + root.error());
    if (!plan.document.empty() && plan.document != "exclusive" && plan.document != "shared")
        return std::unexpected("plan document mode must be 'exclusive' or 'shared', not '" + plan.document + "'");
    if (plan.items.empty()) return std::unexpected("plan has no items");
    if (plan.schema != 3 && plan.schema != 4) return std::unexpected("plan schema must be 3 or 4");
    const bool v4 = plan.schema == 4;
    if (auto ok = validateContracts(plan); !ok) return ok;
    {
        std::set<std::string> seen;
        for (const auto& f : plan.scaffold) {
            if (!validPath(f.path)) return std::unexpected("scaffold: bad path '" + f.path + "'");
            // the kit owns the build files and the test helpers: a plan supplies the PROJECT's interface and stubs, never the instruments that judge it
            if (f.path == "CMakeLists.txt" || f.path.rfind("tests/helpers/", 0) == 0 || f.path.rfind("tests/", 0) == 0)
                return std::unexpected("scaffold: '" + f.path + "' belongs to the kit or to a tester, not to the plan's scaffold (a plan supplies headers and stubs under include/ and src/)");
            if (f.content.empty() || f.content.size() > 16384) return std::unexpected("scaffold: '" + f.path + "' must be 1 to 16384 bytes");
            if (!seen.insert(f.path).second) return std::unexpected("scaffold: '" + f.path + "' is listed twice");
        }
    }
    std::set<std::string> ids;
    std::map<std::string, std::vector<const WorkItem*>> fileOwner;
    const char* canvasTarget = std::getenv("SUB0SQUAD_CANVAS_TARGET");
    const bool regionsShare = plan.document == "shared" || (canvasTarget && std::string_view{canvasTarget} == "1");
    const auto holds = [](const std::string& outer, const std::string& inner) { return inner == outer || inner.starts_with(outer + "."); };
    for (const auto& it : plan.items) {
        if (!validId(it.id)) return std::unexpected("invalid item id '" + it.id + "'");
        if (!ids.insert(it.id).second) return std::unexpected("duplicate item id '" + it.id + "'");
        if (it.complexity < 1 || it.complexity > 5) return std::unexpected("item '" + it.id + "': complexity must be 1..5");
        // a node with no files is a coordinator: it writes nothing, waits for its parts and runs its own level's tests over them (the V's ascent)
        if (it.card.estimatedTokens() > cardBudgetTokens)
            return std::unexpected("item '" + it.id + "': work card is about " + std::to_string(it.card.estimatedTokens()) + " tokens, over the budget of " + std::to_string(cardBudgetTokens));
        if (it.gate.tests.empty()) return std::unexpected("item '" + it.id + "': a " + plan.kitOf(it) + " gate needs test files");
        for (const auto& t : it.gate.tests) if (!validPath(t)) return std::unexpected("item '" + it.id + "': bad gate test path '" + t + "'");
        for (const auto& t : it.card.include) if (!validPath(t)) return std::unexpected("item '" + it.id + "': bad include path '" + t + "'");
        if (v4) {   // a node's work is derived from its files: no files is a node that composes its children (or what it waits for) and runs its own tests over them
            if (it.files.empty() && it.deps.empty() && childrenOf(plan, it.id).empty())
                return std::unexpected("item '" + it.id + "': a node with no files composes other nodes' work and needs children or dependencies");
        } else {
            if (it.files.empty() && it.deps.empty()) return std::unexpected("item '" + it.id + "' has no editable files");   // nothing to write and no parts to wait for
        }
        for (const auto& f : it.files) {
            if (!validPath(f)) return std::unexpected("item '" + it.id + "': bad file path '" + f + "'");
            auto& owners = fileOwner[f];
            for (const WorkItem* other : owners) {
                const std::string both = "items '" + other->id + "' and '" + it.id + "' both edit '" + f + "'";
                if (!regionsShare || it.region.empty() || other->region.empty()) return std::unexpected(both + " (editable sets must be disjoint)");
                if (holds(other->region, it.region) || holds(it.region, other->region))
                    return std::unexpected(both + " and region '" + it.region + "' overlaps region '" + other->region + "'");
            }
            owners.push_back(&it);
        }
    }
    {   // the author's acceptance tests: under tests/ (never the kit's helpers), and no item may edit what grades it
        if (plan.given.size() > 8) return std::unexpected("the plan gives more than 8 test files");
        std::set<std::string> seen;
        for (const auto& f : plan.given) {
            if (!validPath(f.path)) return std::unexpected("given: bad path '" + f.path + "'");
            if (f.path.rfind("tests/", 0) != 0 || f.path.rfind("tests/helpers/", 0) == 0)
                return std::unexpected("given: '" + f.path + "' is not a test file (given files are acceptance tests under tests/, outside tests/helpers/)");
            if (f.content.empty() || f.content.size() > 16384) return std::unexpected("given: '" + f.path + "' must be 1 to 16384 bytes");
            if (!seen.insert(f.path).second) return std::unexpected("given: '" + f.path + "' is listed twice");
            if (const auto owner = fileOwner.find(f.path); owner != fileOwner.end())
                return std::unexpected("given: '" + f.path + "' is the plan author's test, but item '" + owner->second.front()->id + "' would edit it");
        }
    }
    for (const auto& it : plan.items)
        for (const auto& d : it.deps) {
            if (!ids.count(d)) return std::unexpected("item '" + it.id + "' depends on unknown item '" + d + "'");
            if (d == it.id) return std::unexpected("item '" + it.id + "' depends on itself");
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
    if (done.size() != plan.items.size()) return std::unexpected("plan dependencies contain a cycle");
    return {};
}

std::expected<Plan, std::string> Plan::amended(const Plan& base, const std::string& parentId, const Plan& fragment, int maxDepth, int cardBudgetTokens)
{
    const WorkItem* parent = base.find(parentId);
    if (!parent) return std::unexpected("no item '" + parentId + "' to replace");
    const int depth = static_cast<int>(std::count(parentId.begin(), parentId.end(), '.'));
    if (depth >= maxDepth) return std::unexpected("item '" + parentId + "' is already at the maximum division depth (" + std::to_string(maxDepth) + ")");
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
    const bool coordinate = workOf(*parent) != Work::compose;   // a divided item stays as the coordinator of its parts; dividing a coordinator replaces it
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
    // include lists that named the parent's output stay valid: children deliver the same files
    if (auto ok = out.validate(cardBudgetTokens); !ok) return std::unexpected("the division is not a valid plan: " + ok.error());
    return out;
}

}  // namespace sub0squad
