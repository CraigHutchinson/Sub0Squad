#include "sub0squad/plan.hpp"
#include "sub0squad/kit.hpp"

#include "json_util.hpp"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <set>

namespace sub0squad {

namespace {
struct LegacyKit { std::string_view harness, kit; };
constexpr LegacyKit kLegacyKits[] = {{"web-static", "web/app@1"}, {"cpp-cmake", "cpp/app@1"}, {"py-unittest", "py/app@1"}};

std::string unknownHarness(const std::string& name)
{
    std::string known;
    for (const auto& pair : kLegacyKits) known += (known.empty() ? "" : ", ") + std::string{pair.harness};
    return "unknown project harness '" + name + "' (known: " + known + ")";
}

/// A gate kind a plan-2 may name: the runner of a built-in kit.
bool knownGateKind(const std::string& kind)
{
    return std::ranges::any_of(builtinKits().all(), [&](const KitManifest& kit) { return kit.runner == kind; });
}
}  // namespace

std::vector<std::string_view> legacyHarnesses()
{
    std::vector<std::string_view> names;
    for (const auto& pair : kLegacyKits) names.push_back(pair.harness);
    return names;
}

std::expected<void, std::string> Plan::requireHarness() const
{
    if (!harness.empty()) return {};
    return std::unexpected("the kit '" + rootKit() + "' has no project harness: submit with --kit-core");
}

std::string_view kitForLegacyHarness(std::string_view harness)
{
    for (const auto& pair : kLegacyKits) if (pair.harness == harness) return pair.kit;
    return {};
}

std::string_view legacyHarnessForKit(std::string_view kit)
{
    for (const auto& pair : kLegacyKits) if (pair.kit == kit) return pair.harness;
    return {};
}

std::string Plan::rootKit() const { return kit.empty() ? std::string{kitForLegacyHarness(harness)} : kit; }
std::string Plan::kitOf(const WorkItem& item) const { return item.kit.empty() ? rootKit() : item.kit; }

std::expected<void, std::string> Plan::validateKits(const KitCatalogue& kits) const
{
    const KitManifest* root = kits.find(rootKit());
    if (!root) return std::unexpected("the plan's kit '" + rootKit() + "' is not installed");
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
    const bool three = schema == 3;
    w.beginObject().kv("schema", three ? "plan-3" : "plan-2").kv("task", task);
    if (three) w.kv("kit", kit);
    else w.kv("harness", harness);
    w.kv("project", project);
    if (document == "shared") w.kv("document", document);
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
            if (three && !l.kit.empty()) w.kv("kit", l.kit);
            if (three && !l.wants.empty()) w.kv("wants", l.wants);
            w.endObject();
        }
        w.endArray();
    }
    w.key("items").beginArray();
    for (const auto& it : items) {
        w.beginObject().kv("id", it.id).kv("title", it.title).kv("persona", it.persona).kv("goal", it.goal).kv("complexity", it.complexity);
        w.key("card").beginObject().kv("context", it.card.context).kv("contract", it.card.contract);
        w.key("acceptance").beginArray(); for (const auto& x : it.card.acceptance) w.str(x); w.endArray();
        w.key("include").beginArray(); for (const auto& x : it.card.include) w.str(x); w.endArray();
        w.key("notes").beginArray(); for (const auto& x : it.card.notes) w.str(x); w.endArray();
        w.key("examples").beginArray(); for (const auto& x : it.card.examples) w.str(x); w.endArray();
        w.endObject();
        if (three && !it.kit.empty()) w.kv("kit", it.kit);
        w.key("gate").beginObject();
        if (three) w.kv("minTests", it.gate.minTests);   // the kit says how a gate runs, and a tester's item is judged as one
        else w.kv("kind", it.gate.kind).kv("minTests", it.gate.minTests).kvBool("mustFailOnStub", it.gate.mustFailOnStub);
        w.key("tests").beginArray(); for (const auto& x : it.gate.tests) w.str(x); w.endArray();
        w.endObject();
        if (!it.region.empty()) w.kv("region", it.region);   // written only when present: other plans keep their bytes
        w.key("files").beginArray();
        for (const auto& f : it.files) w.str(f);
        w.endArray().key("deps").beginArray();
        for (const auto& d : it.deps) w.str(d);
        w.endArray().endObject();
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
int readInt(simdjson::ondemand::value v)
{
    if (v.type().value() == simdjson::ondemand::json_type::string) return std::atoi(json::toString(v).c_str());
    if (v.type().value() == simdjson::ondemand::json_type::number) return static_cast<int>(v.get_double());
    return static_cast<int>(v.get_int64());
}
bool readBool(simdjson::ondemand::value v)
{
    if (v.type().value() == simdjson::ondemand::json_type::string) { const std::string t = json::toString(v); return t == "true" || t == "yes" || t == "1"; }
    return v.get_bool();
}
}  // namespace

std::expected<Plan, std::string> Plan::fromJson(std::string_view text, int cardBudgetTokens)
{
    Plan plan;
    std::string schema;
    std::string where = "the plan";   // where the parser is, so a type error can say which field is wrong
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string_view k = f.unescaped_key();
                auto v = f.value();
                if (k == "schema") schema = json::toString(v);
                else if (k == "task") plan.task = json::toString(v);
                else if (k == "harness") plan.harness = json::toString(v);
                else if (k == "kit") plan.kit = json::toString(v);
                else if (k == "project") plan.project = json::toString(v);
                else if (k == "document") plan.document = json::toString(v);
                else if (k == "reasons") { where = "the plan: reasons"; readStrings(v.value(), plan.reasons); }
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
                        for (auto g : itv.get_object()) {
                            const std::string_view gk = g.unescaped_key();
                            auto gv = g.value();
                            where = "item #" + std::to_string(plan.items.size() + 1) + (it.id.empty() ? std::string{} : " ('" + it.id + "')") + ", field '" + std::string{gk} + "'";
                            if (gk == "id") it.id = json::toString(gv);
                            else if (gk == "title") it.title = json::toString(gv);
                            else if (gk == "goal") it.goal = json::toString(gv);
                            else if (gk == "complexity") it.complexity = readInt(gv.value());
                            else if (gk == "persona") it.persona = json::toString(gv);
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
                                    if (ck == "kind") it.gate.kind = json::toString(cv);
                                    else if (ck == "minTests") it.gate.minTests = readInt(cv.value());
                                    else if (ck == "mustFailOnStub") it.gate.mustFailOnStub = readBool(cv.value());
                                    else if (ck == "tests") { where += ".tests"; readStrings(cv.value(), it.gate.tests); }
                                }
                            }
                            else if (gk == "files") readStrings(gv.value(), it.files);
                            else if (gk == "region") it.region = json::toString(gv);
                            else if (gk == "deps") readStrings(gv.value(), it.deps);
                        }
                        plan.items.push_back(std::move(it));
                    }
                }
            }
        });
    } catch (const simdjson::simdjson_error& e) {
        return std::unexpected("plan is not valid JSON of the expected shape (at " + where + "): " + e.what());
    }
    if (schema == "plan-3") {
        plan.schema = 3;
        if (!plan.harness.empty()) return std::unexpected("a plan-3 names a \"kit\", not a \"harness\"");
        if (const auto root = KitId::parse(plan.kit); !root) return std::unexpected("the plan's kit: " + root.error());
        plan.harness = legacyHarnessForKit(plan.kit);   // "": a kit only the kit core can run (requireHarness)
        // A plan of a harness's kit keeps that harness's gate kind, which is the kit's runner.
        const KitManifest* builtin = plan.harness.empty() ? nullptr : builtinKits().find(plan.kit);
        for (auto& it : plan.items) {
            if (!it.kit.empty()) if (const auto own = KitId::parse(it.kit); !own) return std::unexpected("item '" + it.id + "': kit: " + own.error());
            it.gate.kind = builtin ? builtin->runner : std::string{};
            it.gate.mustFailOnStub = it.persona == "tester";
        }
    } else if (schema != "plan-2") {
        return std::unexpected("unsupported plan schema '" + schema + "' (plan-2 and plan-3 are read)");
    } else if (!plan.kit.empty()) {
        return std::unexpected("a plan-2 names a \"harness\": \"kit\" belongs to plan-3");
    }
    if (auto ok = plan.validate(cardBudgetTokens); !ok) return std::unexpected(ok.error());
    return plan;
}


std::expected<void, std::string> Plan::validate(int cardBudgetTokens) const
{
    const Plan& plan = *this;
    const bool three = plan.schema == 3;
    if (three) { if (const auto root = KitId::parse(plan.kit); !root) return std::unexpected("the plan's kit: " + root.error()); }
    else if (kitForLegacyHarness(plan.harness).empty()) return std::unexpected(unknownHarness(plan.harness));
    if (!plan.document.empty() && plan.document != "exclusive" && plan.document != "shared")
        return std::unexpected("plan document mode must be 'exclusive' or 'shared', not '" + plan.document + "'");
    if (plan.items.empty()) return std::unexpected("plan has no items");
    {
        std::set<std::string> seen;
        for (const auto& f : plan.scaffold) {
            if (!validPath(f.path)) return std::unexpected("scaffold: bad path '" + f.path + "'");
            // the harness owns the build files and the test helpers: a plan supplies the PROJECT's interface and stubs, never the instruments that judge it
            if (f.path == "CMakeLists.txt" || f.path.rfind("tests/helpers/", 0) == 0 || f.path.rfind("tests/", 0) == 0)
                return std::unexpected("scaffold: '" + f.path + "' belongs to the harness or to a tester, not to the plan's scaffold (a plan supplies headers and stubs under include/ and src/)");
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
        // "integrator" is a coordinator: it writes nothing, waits for its parts and runs its own level's tests over them (the V's ascent)
        if (it.persona != "developer" && it.persona != "tester" && it.persona != "integrator") return std::unexpected("item '" + it.id + "': unknown persona '" + it.persona + "'");
        if (it.card.estimatedTokens() > cardBudgetTokens)
            return std::unexpected("item '" + it.id + "': work card is about " + std::to_string(it.card.estimatedTokens()) + " tokens, over the budget of " + std::to_string(cardBudgetTokens));
        if (!it.gate.kind.empty() && !knownGateKind(it.gate.kind)) return std::unexpected("item '" + it.id + "': unknown gate kind '" + it.gate.kind + "'");
        if ((three || !it.gate.kind.empty()) && it.gate.tests.empty())
            return std::unexpected("item '" + it.id + "': a " + (it.gate.kind.empty() ? plan.kitOf(it) : it.gate.kind) + " gate needs test files");
        if (!three && it.gate.kind.empty()) return std::unexpected("item '" + it.id + "': a harness project needs a gate");
        for (const auto& t : it.gate.tests) if (!validPath(t)) return std::unexpected("item '" + it.id + "': bad gate test path '" + t + "'");
        for (const auto& t : it.card.include) if (!validPath(t)) return std::unexpected("item '" + it.id + "': bad include path '" + t + "'");
        if (it.files.empty() && it.persona != "integrator") return std::unexpected("item '" + it.id + "' has no editable files");
        if (it.persona == "integrator" && (it.deps.empty() || it.gate.tests.empty())) return std::unexpected("item '" + it.id + "': an integrator needs parts to wait for and tests to run");
        for (const auto& f : it.files) {
            if (!validPath(f)) return std::unexpected("item '" + it.id + "': bad file path '" + f + "'");
            const bool isTest = f.rfind("tests/", 0) == 0;
            if (it.persona == "tester" && !isTest) return std::unexpected("item '" + it.id + "': a tester may only write under tests/, not '" + f + "'");
            if (it.persona == "developer" && isTest) return std::unexpected("item '" + it.id + "': a developer may not write tests ('" + f + "')");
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
    {   // the author's acceptance tests: under tests/ (never the harness's helpers), and no item may edit what grades it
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
    if (parent->persona == "tester") {   // a tester writes one test file; dividing it invents implementation work (docs/INTERVENTIONS.md row 44)
        for (const auto& f : fragment.items)
            if (f.persona == "developer") return std::unexpected("'" + parentId + "' is a tester's item and cannot be divided into implementation work (part '" + f.id + "' is a developer's)");
        return std::unexpected("'" + parentId + "' is a tester's item: a tester's item is not divided");
    }
    std::set<std::string> fragIds, depended;
    for (const auto& f : fragment.items) fragIds.insert(f.id);
    for (const auto& f : fragment.items) for (const auto& d : f.deps) depended.insert(d);
    // The V: on a web project the parent stays in the plan as a coordinator that integrates its parts. Each part must be gradeable on its own:
    // a part whose gate is the parent's test file could only pass when every other part's code exists too (the first real page item).
    const bool coordinate = parent->persona != "integrator";   // a divided item stays as the coordinator of its parts; dividing a coordinator replaces it
    if (coordinate) {
        const std::set<std::string> parentTests(parent->gate.tests.begin(), parent->gate.tests.end());
        int developers = 0;
        for (const auto& f : fragment.items) if (f.persona == "developer") ++developers;
        if (developers >= 2)
            for (const auto& f : fragment.items)
                if (f.persona == "developer")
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
                co.persona = "integrator";
                co.complexity = 1;
                co.deps = leaves;
                co.card = parent->card;
                co.kit = parent->kit;
                co.gate = parent->gate;
                co.gate.mustFailOnStub = false;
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
