#include "sub0squad/division.hpp"
#include "sub0squad/node.hpp"

#include <regex>
#include <sstream>
#include <algorithm>
#include <set>

namespace sub0squad {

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
            t.card.contract = dev.card.contract;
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
