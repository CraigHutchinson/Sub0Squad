#include "sub0squad/run_record.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/division.hpp"
#include "sub0squad/brief_amend.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/kit_snapshot.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0canvas/content_id.hpp"
#include "sub0platform/file.hpp"
#include "json_util.hpp"

#include <regex>
#include <sstream>
#include <algorithm>
#include <set>

namespace sub0squad {

std::string testsContract(const WorkItem& developer, const std::string& testFile)
{
    std::string files;
    for (const std::string& file : developer.files)
        if (file != testFile) files += (files.empty() ? "`" : ", `") + file + "`";
    return renderPrompt("planner/tests-contract", {{"dev", developer.id}, {"files", files}, {"test", testFile}, {"contract", developer.card.contract}});
}

bool carriesContractOf(const WorkItem& test, const WorkItem& developer)
{
    if (test.files.size() != 1) return false;
    WorkItem unsaid = developer;
    unsaid.card.contract.clear();
    std::string head = testsContract(unsaid, test.files.front());
    head.erase(head.find_last_not_of(" \r\n") + 1);
    return test.card.contract.starts_with(head);
}

std::expected<Plan, std::string> revisedPlan(const Plan& plan, std::string_view node, const ContractChange& change, bool testsRuled)
{
    const WorkItem* before = plan.find(node);
    if (!before) return std::unexpected("no such node: '" + std::string{node} + "'");
    const auto revised = revisedItem(*before, change.changes);
    if (!revised) return std::unexpected(revised.error());
    Plan next = plan;
    const auto isTests = [&](const WorkItem& item) { return workOf(item) == Work::tests && std::ranges::contains(revised->deps, item.id); };
    for (WorkItem& item : next.items) {
        if (item.id == node) { item = *revised; continue; }
        if (!isTests(item)) continue;
        const std::string& old = before->card.contract;
        if (const auto at = old.empty() ? std::string::npos : item.card.contract.find(old); at != std::string::npos) item.card.contract.replace(at, old.size(), revised->card.contract);
        if (item.card.examples == before->card.examples) item.card.examples = revised->card.examples;
    }
    amendCards(next, change.amends);   // a rule that cannot hold is put right on every card that states it
    const WorkItem& now = *next.find(node);
    const bool asksOtherwise = now.goal != before->goal || now.card.contract != before->card.contract || now.card.acceptance != before->card.acceptance || now.card.examples != before->card.examples;
    if (asksOtherwise && !testsRuled)
        for (WorkItem& item : next.items) if (isTests(item)) ++item.rev;
    return next;
}

std::vector<std::string> completeDivision(Plan& fragment, const WorkItem& parent, const KitManifest* kit)
{
    if (!kit) kit = builtinKits().find(fragment.kit);
    const std::string testSuffix = kit ? kit->testSuffix : ".test.mjs", style = kit ? kit->deliverableStyle : "plain ES module, no dependencies";
    std::set<std::string> covered;
    for (const auto& f : fragment.items) for (const auto& file : f.files) covered.insert(file);
    std::vector<std::string> added;
    for (const auto& file : parent.files) {
        if (covered.count(file) || file.rfind("tests/", 0) == 0) continue;
        const auto slash = file.rfind('/'), dot = file.rfind('.');
        const std::string stem = file.substr(slash == std::string::npos ? 0 : slash + 1, dot == std::string::npos || dot < slash ? std::string::npos : dot - (slash == std::string::npos ? 0 : slash + 1));
        const WorkItem* tester = nullptr;
        for (const auto& f : fragment.items)
            if (workOf(f) == Work::tests) for (const auto& t : f.files) if (t == "tests/" + stem + testSuffix) tester = &f;
        if (!tester) continue;
        WorkItem d;
        d.id = "dev-" + stem;
        while (std::any_of(fragment.items.begin(), fragment.items.end(), [&](const WorkItem& x) { return x.id == d.id; })) d.id += "x";
        d.title = "Implement " + file;
        d.goal = "Implement " + file + " so that the provided tests pass";
        d.files = {file};
        d.deps = {tester->id};
        d.complexity = 2;
        d.card.context = "Part of the division of '" + parent.id + "': it delivers " + file + ". The tests below are its specification.";
        d.card.contract = "Implement " + file + " so that every test in " + tester->files.front() + " passes: the tests define its exports, signatures and behaviour. " + style + ".";
        d.card.acceptance = {"every test in " + tester->files.front() + " passes", style};
        d.card.include = {tester->files.front()};
        d.card.notes = {"Output only " + file};
        d.gate.tests = {tester->files.front()};
        d.gate.minTests = std::max(3, tester->gate.minTests);
        const std::string testerId = tester->id, newId = d.id, testFile = tester->files.front();   // copies: pushing below may move the vector's storage
        for (auto& f : fragment.items)
            if (writesCode(workOf(f)) && std::find(f.deps.begin(), f.deps.end(), testerId) != f.deps.end() && std::find(f.deps.begin(), f.deps.end(), newId) == f.deps.end()) f.deps.push_back(newId);
        fragment.items.push_back(std::move(d));
        added.push_back(file + " (part '" + newId + "', graded by " + testFile + ")");
    }
    // The opposite gap (the first real 9B run, 'ui-js.ui-dom'): a developer part graded by a test file that no item writes, so its gate can never run.
    // Give it a tester of its own, built from the part's own card; the part then waits for it.
    std::set<std::string> written, inherited(parent.gate.tests.begin(), parent.gate.tests.end());
    for (const auto& f : fragment.items) for (const auto& file : f.files) written.insert(file);
    const std::size_t count = fragment.items.size();
    for (std::size_t i = 0; i < count; ++i) {
        if (!writesCode(workOf(fragment.items[i]))) continue;
        const std::vector<std::string> wanted = fragment.items[i].gate.tests;   // a copy: the vector below grows
        for (const std::string& testFile : wanted) {
            if (written.count(testFile) || inherited.count(testFile)) continue;
            const WorkItem dev = fragment.items[i];   // copy: pushing below may move the vector's storage
            WorkItem t;
            t.id = "test-" + (dev.id.rfind("dev-", 0) == 0 ? dev.id.substr(4) : dev.id);
            while (std::any_of(fragment.items.begin(), fragment.items.end(), [&](const WorkItem& x) { return x.id == t.id; })) t.id += "x";
            t.title = "Tests for " + dev.title;
            t.goal = "Write the tests in " + testFile + " that specify: " + dev.goal;
            t.files = {testFile};
            t.deps = dev.deps;
            t.complexity = 2;
            t.card.context = "Tests for the part '" + dev.id + "' of the division of '" + parent.id + "'. Write only " + testFile + ".";
            t.card.contract = testsContract(dev, testFile);
            t.card.acceptance = {"at least 4 focused tests of the contract in " + testFile, "the tests fail against the stub"};
            t.card.notes = {"Output only " + testFile};
            t.gate.tests = {testFile};
            t.gate.minTests = 4;
            const std::string newId = t.id;
            fragment.items[i].deps.push_back(newId);
            fragment.items.push_back(std::move(t));
            written.insert(testFile);
            added.push_back("tester '" + newId + "' for " + testFile + " (graded part '" + dev.id + "')");
        }
    }
    return added;
}

namespace {
namespace fs = std::filesystem;

using Pins = std::map<std::string, std::string>;

// The accepted marker and the physical file must agree. A file left in a work directory, or edited after promotion, is not an accepted test.
Pins acceptedTests(const WorkItem& owner, const KitManifest& kit, const WorkflowLayout& layout)
{
    Pins found;
    std::string item, kitName, kitHash;
    int attempt = 0;
    Pins recorded;
    try {
        json::withObject(readArtefact(layout.dir, artefact::acceptance, {owner.id}), [&](simdjson::ondemand::object& object) {
            for (auto f : object) {
                const auto key = json::keyOf(f);
                if (key == "item") item = json::toString(f.value());
                else if (key == "kit") kitName = json::toString(f.value());
                else if (key == "kitHash") kitHash = json::toString(f.value());
                else if (key == "attempt") attempt = static_cast<int>(f.value().get_int64());
                else if (key == "files") for (auto entry : f.value().get_array()) {
                    std::string path, digest;
                    for (auto field : entry.get_object()) {
                        const auto k = json::keyOf(field);
                        if (k == "path") path = json::toString(field.value());
                        else if (k == "textId") digest = json::toString(field.value());
                    }
                    if (!path.empty() && !digest.empty()) recorded.emplace(path, digest);
                }
            }
        });
    } catch (const simdjson::simdjson_error&) { return {}; }
    if (item != owner.id || kitName != kit.id.str() || kitHash != kit.contentHash || attempt <= 0) return {};
    for (const auto& path : owner.files) {
        if (!isTestPath(path) || path.starts_with("tests/helpers/") || (!kit.testSuffix.empty() && !path.ends_with(kit.testSuffix))) continue;
        const auto marker = recorded.find(path);
        const auto held = acceptedText(layout.dir, owner.id, path);
        if (marker == recorded.end() || !held) continue;
        if (const auto actual = sub0canvas::contentId(*held); actual == marker->second)
            found.emplace(path, owner.id + " contract " + std::to_string(owner.rev) + " pass " + std::to_string(attempt) + " content " + actual);
    }
    return found;
}

Pins currentPins(const Plan& base, const WorkItem& parent, const KitManifest& kit, const fs::path& dir)
{
    Pins pins;
    for (const auto& id : base.dependencyClosure(parent.id)) {
        const auto* owner = base.find(id);
        if (!owner || base.kitOf(*owner) != kit.id.str()) continue;
        for (const auto& [path, pin] : acceptedTests(*owner, kit, WorkflowLayout{dir})) pins.emplace(path, pin);
    }
    if (base.kit == kit.id.str()) for (const auto& file : base.given)
        if (isTestPath(file.path) && !file.path.starts_with("tests/helpers/") && (kit.testSuffix.empty() || file.path.ends_with(kit.testSuffix)))
            pins.emplace(file.path, "given content " + sub0canvas::contentId(file.content));
    return pins;
}

struct Evidence
{
    std::string parent, kit, kitHash;
    int revision = 0;
    Pins pins;
};

std::optional<Evidence> readEvidence(std::string_view text)
{
    Evidence result;
    try {
        json::withObject(std::string{text}, [&](simdjson::ondemand::object& object) {
            for (auto f : object) {
                const auto key = json::keyOf(f);
                if (key == "parent") result.parent = json::toString(f.value());
                else if (key == "kit") result.kit = json::toString(f.value());
                else if (key == "kitHash") result.kitHash = json::toString(f.value());
                else if (key == "contractRev") result.revision = static_cast<int>(f.value().get_int64());
                else if (key == "tests") for (auto entry : f.value().get_object()) result.pins.emplace(std::string{json::keyOf(entry)}, json::toString(entry.value()));
            }
        });
    } catch (const simdjson::simdjson_error&) { return std::nullopt; }
    if (result.parent.empty() || result.kit.empty() || result.kitHash.empty() || result.revision <= 0) return std::nullopt;
    return result;
}
}  // namespace

std::expected<std::string, std::string> divisionTestEvidence(const Plan& base, const std::string& parentId, const fs::path& dir)
{
    const auto* parent = base.find(parentId);
    if (!parent) return std::unexpected("no division parent '" + parentId + "'");
    const auto kit = kitOfItem(dir, base, parentId);
    if (!kit) return std::unexpected(kit.error());
    json::Writer w;
    w.beginObject().kv("parent", parentId).kv("kit", kit->id.str()).kv("kitHash", kit->contentHash).kv("contractRev", parent->rev).key("tests").beginObject();
    for (const auto& [path, pin] : currentPins(base, *parent, *kit, dir)) w.kv(path, pin);
    w.endObject().endObject();
    return w.take();
}

std::expected<Plan, std::string> amendFlexibleDivision(const Plan& base, const std::string& parentId, const Plan& fragment,
    const fs::path& dir, std::string_view text, const std::set<std::string>* acceptedOwners)
{
    const auto* parent = base.find(parentId);
    if (!parent || workOf(*parent) == Work::compose) return std::unexpected("flexible division requires an existing leaf parent so its original gate can integrate the parts");
    const auto kit = kitOfItem(dir, base, parentId);
    if (!kit) return std::unexpected(kit.error());
    const auto evidence = readEvidence(text);
    if (!evidence || evidence->parent != parentId || evidence->kit != kit->id.str() || evidence->kitHash != kit->contentHash || evidence->revision != parent->rev)
        return std::unexpected("flexible division evidence is missing or belongs to a stale parent contract or kit");
    if (fragment.kit != kit->id.str() || !fragment.given.empty()) return std::unexpected("flexible division must keep the parent's kit and may not introduce given tests");
    std::set<std::string> assigned;
    for (const auto& part : fragment.items) {
        if (part.gate.minTests < 1) return std::unexpected("part '" + part.id + "' must require at least one test");
        for (const auto& path : part.files) {
            if (!assigned.insert(path).second) return std::unexpected("division parts both write '" + path + "'");
            if (const auto* file = kit->file(path); file && file->role == KitFile::Role::instrument) return std::unexpected("part '" + part.id + "' may not write kit instrument '" + path + "'");
            for (const auto& owner : base.items)
                if (owner.id != parentId && std::ranges::find(owner.files, path) != owner.files.end())
                    return std::unexpected("part '" + part.id + "' may not take '" + path + "' from owner '" + owner.id + "'");
        }
        if (!part.kit.empty() && part.kit != kit->id.str()) return std::unexpected("part '" + part.id + "' changes the parent's kit");
        if (writesCode(workOf(part))) for (const auto& path : part.gate.tests)
            if (std::ranges::find(parent->gate.tests, path) != parent->gate.tests.end())
                return std::unexpected("part '" + part.id + "' names parent-wide gate '" + path + "'; reserve it for integration");
    }
    auto merged = Plan::amended(base, parentId, fragment);
    if (!merged) return merged;
    for (auto& item : merged->items) if (item.id == parentId) {
        item.rev = parent->rev;
        item.constraints = parent->constraints;
        item.budget = parent->budget;
    }
    const Pins current = currentPins(base, *parent, *kit, dir);
    std::set<std::string> local;
    for (const auto& part : fragment.items) local.insert(parentId + "." + part.id);
    for (const auto& part : fragment.items) {
        const std::string child = parentId + "." + part.id;
        const auto reachable = merged->dependencyClosure(child);
        for (const auto& path : part.gate.tests) {
            const auto reject = [&](std::string reason) { return std::unexpected("part '" + child + "' gate '" + path + "': " + reason); };
            if (!isTestPath(path) || path.starts_with("tests/helpers/") || (!kit->testSuffix.empty() && !path.ends_with(kit->testSuffix))) return reject("not a test path of the part's kit");
            if (const auto* file = kit->file(path); file && file->role == KitFile::Role::instrument) return reject("kit instruments are not part-owned acceptance tests");
            const WorkItem* owner = nullptr;
            for (const auto& item : merged->items) if (std::ranges::find(item.files, path) != item.files.end()) {
                if (owner) return reject("test has multiple write owners");
                owner = &item;
            }
            if (owner && merged->kitOf(*owner) != kit->id.str()) return reject("test owner uses a different kit");
            if (owner && owner->id == child) continue;   // a mixed or tester part owns and writes this test
            if (workOf(part) == Work::tests) return reject("tester part must own its own gate test");
            if (owner && !reachable.contains(owner->id)) return reject("test owner is not a dependency of this part");
            if (writesCode(workOf(part)) && std::ranges::find(part.card.include, path) == part.card.include.end()) return reject("put the external test in card.include");
            if (owner && local.contains(owner->id)) continue;   // this division schedules the test's writer first
            const auto pin = evidence->pins.find(path), now = current.find(path);
            if (pin == evidence->pins.end() || now == current.end() || pin->second != now->second)
                return reject("test path has no current pinned acceptance or given evidence");
            if (owner && acceptedOwners && !acceptedOwners->contains(owner->id)) return reject("the test owner is no longer accepted by the workflow");
        }
    }
    if (auto ok = validateAgainstSnapshot(*merged, dir); !ok) return std::unexpected(ok.error());
    return merged;
}

ModuleExports exportsOfModule(std::string_view source)
{
    std::string code;
    std::istringstream lines{std::string{source}};
    for (std::string line; std::getline(lines, line);)
        if (const auto at = line.find_first_not_of(" \t"); at != std::string::npos && line.compare(at, 2, "//") != 0) code += line + "\n";

    ModuleExports found;
    static const std::regex byDefault{R"(\bexport\s+default\b)"};
    static const std::regex declared{R"(\bexport\s+(?:async\s+)?(?:function\s*\*?|class|const|let|var)\s+([A-Za-z_$][\w$]*))"};
    static const std::regex listed{R"(\bexport\s*\{([^}]*)\})"};
    static const std::regex entry{R"(([A-Za-z_$][\w$]*)(?:\s+as\s+([A-Za-z_$][\w$]*))?)"};
    found.isDefault = std::regex_search(code, byDefault);
    for (std::sregex_iterator it{code.begin(), code.end(), declared}, end; it != end; ++it) found.named.insert((*it)[1]);
    for (std::sregex_iterator it{code.begin(), code.end(), listed}, end; it != end; ++it) {
        const std::string list = (*it)[1];
        for (std::sregex_iterator e{list.begin(), list.end(), entry}; e != end; ++e) {
            const std::string name = (*e)[2].matched ? (*e)[2].str() : (*e)[1].str();
            if (name == "default") found.isDefault = true;
            else found.named.insert(name);
        }
    }
    return found;
}

std::string importLines(const ModuleMap& modules)
{
    std::string out;
    for (const auto& [path, exports] : modules) {
        const std::string from = " from './" + path.substr(path.rfind('/') + 1) + "';\n";
        if (exports.isDefault) out += "import " + path.substr(path.rfind('/') + 1, path.rfind('.') - path.rfind('/') - 1) + from;
        if (exports.named.empty()) continue;
        std::string names;
        for (const auto& name : exports.named) names += (names.empty() ? "" : ", ") + name;
        out += "import { " + names + " }" + from;
    }
    return out;
}

std::string wrongImports(std::string_view text, const ModuleMap& modules)
{
    static const std::regex statement{R"((import\s+)?(\{[^}]*\}|[A-Za-z_$][\w$]*)\s+from\s+['"]?([\w./-]+\.m?js))"};
    static const std::regex name{R"(([A-Za-z_$][\w$]*)(?:\s+as\s+[A-Za-z_$][\w$]*)?)"};
    const std::string all{text};
    std::string out;
    for (std::sregex_iterator it{all.begin(), all.end(), statement}, end; it != end; ++it) {
        const std::string what = (*it)[2], target = (*it)[3], file = target.substr(target.rfind('/') + 1);
        for (const auto& [path, exports] : modules) {
            if (path.substr(path.rfind('/') + 1) != file) continue;
            bool wrong = false;
            if (what.starts_with("{")) {
                const std::string list = what.substr(1, what.size() - 2);
                for (std::sregex_iterator e{list.begin(), list.end(), name}; e != end; ++e) wrong = wrong || !exports.named.contains((*e)[1]);
            } else wrong = !exports.isDefault && ((*it)[1].matched || exports.named.contains(what));
            if (wrong) out += "`" + it->str() + "'` => " + importLines(ModuleMap{{path, exports}});
        }
    }
    return out;
}

}  // namespace sub0squad
