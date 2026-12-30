#include "sub0squad/finding_route.hpp"

#include "sub0squad/node.hpp"
#include "sub0squad/review.hpp"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <optional>
#include <regex>
#include <string_view>

namespace sub0squad {

namespace {

/// `leavesForFinding`; `group` says whether the leaves are those under a module it names.
std::vector<std::size_t> leavesOf(const std::string& item, const std::vector<std::string>& leafIds, bool& group)
{
    group = false;
    const auto slug = [](const std::string& id) {
        std::string s = id;
        for (char& ch : s) ch = ch == '.' ? '-' : static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        return s;
    };
    std::string wanted = slug(item);
    std::erase_if(wanted, [](char ch) { return ch == '`' || ch == '*' || ch == '"' || ch == '\''; });   // a model often quotes the name
    // Whole names only: `dev-app-ui-theme` is that module and not `app.ui` too.
    std::vector<std::string> said;
    std::string word;
    for (const char ch : wanted + " ") {
        if (std::isalnum(static_cast<unsigned char>(ch)) || ch == '-' || ch == '_') { word += ch; continue; }
        while (!word.empty() && word.back() == '-') word.pop_back();
        for (const std::string_view role : {"dev-", "test-"})
            if (word.starts_with(role)) { word.erase(0, role.size()); break; }
        if (!word.empty()) said.push_back(word);
        word.clear();
    }
    std::vector<std::size_t> named, under;
    for (std::size_t i = 0; i < leafIds.size(); ++i) {
        const std::string leaf = slug(leafIds[i]);
        if (std::ranges::find(said, leaf) != said.end()) named.push_back(i);
        else if (std::ranges::any_of(said, [&](const std::string& name) { return leaf.starts_with(name + "-"); })) under.push_back(i);
    }
    if (!named.empty()) return named;
    if (!under.empty()) { group = true; return under; }
    // Proximity fallback: route separator/plural/1-edit aliases (e.g. `dev-app-ai-pilot` -> `app.aiPilot`, `dev-app-enemies` -> `app.enemy`).
    for (const std::string& w : said)
        if (const ModuleProximity p = matchModuleProximity(w, leafIds); p.sameModule && !std::ranges::contains(named, p.index))
            named.push_back(p.index);
    return named;
}

}  // namespace

std::vector<std::size_t> leavesForFinding(const std::string& item, const std::vector<std::string>& leafIds)
{
    bool group = false;
    return leavesOf(item, leafIds, group);
}

std::set<std::size_t> leavesNamed(const std::string& text, const std::vector<std::string>& leafIds)
{
    static const std::regex item(R"(\b(?:dev|test)-[a-z0-9_-]*[a-z0-9])", std::regex::icase);
    std::set<std::size_t> out;
    for (std::sregex_iterator it(text.begin(), text.end(), item), end; it != end; ++it) {
        const std::string said = it->str();
        for (std::size_t i = 0; i < leafIds.size(); ++i) {
            std::string slug = leafIds[i];
            std::ranges::replace(slug, '.', '-');
            if (said == "dev-" + slug || said == "test-" + slug) out.insert(i);
        }
    }
    return out;
}

PlanRoute routeOf(const PlanFinding& finding, const std::vector<std::string>& modules)
{
    PlanRoute route;
    route.holders = leavesOf(finding.item, modules, route.together);
    std::set<std::size_t> named = leavesNamed(finding.item + " " + finding.text, modules);
    if (route.together) named.merge(std::set<std::size_t>(route.holders.begin(), route.holders.end()));
    if (route.together || (onBrief(finding) && route.holders.empty())) {
        route.together = true;
        route.holders.assign(named.begin(), named.end());
        for (std::size_t i = 0; named.empty() && i < modules.size(); ++i) route.holders.push_back(i);
        return route;
    }
    if (route.holders.empty() && !named.empty()) {   // the first it names
        const auto at = [&](std::size_t i) {
            std::string slug = modules[i];
            std::ranges::replace(slug, '.', '-');
            return std::min(finding.text.find("dev-" + slug), finding.text.find("test-" + slug));
        };
        route.holders.push_back(*std::ranges::min_element(named, {}, at));
    }
    for (const std::size_t i : named)
        if (!std::ranges::contains(route.holders, i)) route.beside.push_back(i);
    return route;
}

PlanRoute routeOf(const PlanProblem& problem, const std::vector<std::string>& modules, const FileWriter& writerOf)
{
    PlanRoute route;
    const auto add = [&route](std::vector<std::size_t>& to, std::size_t module) {
        if (!std::ranges::contains(route.holders, module) && !std::ranges::contains(to, module)) to.push_back(module);
    };
    const auto ofItem = [&](std::string_view id) -> std::optional<std::size_t> {   // the whole name: these are the harness's own words
        for (std::size_t i = 0; i < modules.size(); ++i)
            if (const std::string slug = moduleSlug(modules[i]); id == "dev-" + slug || id == "test-" + slug) return i;
        return std::nullopt;
    };
    for (const std::string& item : problem.items)
        if (const auto at = ofItem(item)) add(route.holders, *at);
    route.together = route.holders.size() > 1;
    if (route.holders.empty())
        for (const std::string& path : problem.over)
            if (const auto at = writerOf(path)) add(route.holders, *at);
    for (const std::string& name : problem.over)
        if (const auto at = ofItem(name) ? ofItem(name) : writerOf(name)) add(route.beside, *at);
    return route;
}

bool harnessSets(std::string_view rule)
{
    constexpr std::string_view kSets[] = {"plan-kit", "document-mode", "no-items", "kit-missing", "kit-not-allowed", "item-id", "item-rev", "item-budget", "item-parent", "item-complexity",
                                          "gate-tests", "test-suffix", "test-file-name", "no-tester", "include-tests", "unknown-dependency", "dependency-cycle", "base-path", "given-tests"};
    return std::ranges::contains(kSets, rule);
}

std::optional<std::string> fileOwner(const Plan& plan, const WorkItem& item, std::string_view path)
{
    if (std::ranges::contains(item.files, path)) return std::nullopt;
    for (const WorkItem& other : plan.items)
        if (std::ranges::contains(other.files, path)) return other.id;
    for (const auto* supplied : {&plan.scaffold, &plan.given})
        if (std::ranges::contains(*supplied, path, &PlanFile::path)) return std::string{};
    return std::nullopt;
}

namespace {

/// Whether a test is what the finding's `text` is about: its subject, the words it opens with, is one of the test `files`, a test of `passing` by its title
/// (`The "adds two" test ..`), or a test there is none of (`No test checks ..`). One that says what the code does and names a test further on is about the code.
[[nodiscard]] bool aboutATest(std::string_view text, const std::vector<std::string>& files, const std::vector<std::string>& passing)
{
    static const std::regex kNone{R"(^\W*(no|none of the)\s+(\w+\s+)?tests?\b)", std::regex::icase}, kLead{R"(^\s*((the|a|this|in|tests?|case|file)\s+)*)", std::regex::icase},
        kTest{R"(\btests?\b)", std::regex::icase};
    if (std::regex_search(text.begin(), text.end(), kNone)) return true;
    std::match_results<std::string_view::const_iterator> lead;
    std::regex_search(text.begin(), text.end(), lead, kLead);
    const bool saidTest = std::regex_search(lead[0].first, lead[0].second, kTest);
    std::string_view subject = text.substr(static_cast<std::size_t>(lead.length(0)));
    const char quote = !subject.empty() && std::string_view{"`'\""}.contains(subject.front()) ? subject.front() : '\0';
    if (quote != '\0') subject.remove_prefix(1);
    if (std::ranges::any_of(files, [&](const std::string& file) { return subject.starts_with(file) || subject.starts_with(file.substr(file.rfind('/') + 1)); })) return true;
    const auto end = quote == '\0' ? std::string_view::npos : subject.find(quote);
    if (end == std::string_view::npos || end == 0) return false;
    const std::string_view title = subject.substr(0, end), after = subject.substr(end + 1);
    return (saidTest || after.starts_with(" test")) && std::ranges::any_of(passing, [&](const std::string& name) { return name.starts_with(title); });
}

/// The names `text` gives what is on a page or in the code: `#id`, `.class`, and a name in backticks; a colour (`#fff`) is none.
[[nodiscard]] std::set<std::string> elementsNamed(std::string_view text)
{
    static const std::regex kNamed{R"((?:^|[\s(,;:'"`])([#.]?)([A-Za-z_][\w-]*)(`?))", std::regex::optimize};
    static const std::regex kColour{R"([0-9a-fA-F]{3,4}|[0-9a-fA-F]{6}|[0-9a-fA-F]{8})"};
    std::set<std::string> out;
    for (std::cregex_iterator at{text.data(), text.data() + text.size(), kNamed}, end; at != end; ++at) {
        const std::string mark = (*at)[1], name = (*at)[2];
        const bool quoted = at->str().contains('`') && (*at)[3].length() > 0;
        if (mark == "#" ? !std::regex_match(name, kColour) : mark == "." || quoted) out.insert(name);
    }
    return out;
}

/// The passages of `source` that hold `name` as a whole word: its line, and where that opens a block, the block.
[[nodiscard]] std::vector<std::string> passagesWith(const std::string& source, const std::string& name)
{
    const auto part = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '-'; };
    std::vector<std::string> out;
    for (std::size_t at = source.find(name); at != std::string::npos; at = source.find(name, at + 1)) {
        if ((at > 0 && part(source[at - 1])) || (at + name.size() < source.size() && part(source[at + name.size()]))) continue;
        const std::size_t before = source.rfind('\n', at), from = before == std::string::npos ? 0 : before + 1;
        std::size_t to = std::min(source.find('\n', at), source.size());
        if (to > from && source[to - 1] == '{') to = std::min(source.find('}', to), source.size());
        out.push_back(source.substr(from, to - from));
    }
    return out;
}

}  // namespace

std::optional<std::string> findingOwner(const Plan& plan, const WorkItem& item, const Finding& finding, const std::vector<std::string>& passing)
{
    const std::string_view anchor = finding.anchor, file = anchor.substr(0, anchor.rfind(':'));
    if (!file.empty())
        if (auto owner = fileOwner(plan, item, file)) return owner;
    if (std::ranges::any_of(item.files, isTestPath)) return std::nullopt;
    if (finding.question == Question::evidence || (!std::ranges::contains(item.files, file) && aboutATest(finding.text, item.gate.tests, passing)))
        for (const std::string& test : item.gate.tests)
            if (auto owner = fileOwner(plan, item, test)) return owner;
    return std::nullopt;
}

std::string fixOwner(const Plan& plan, const AcceptedWork& accepted, const std::string& node, std::string_view text)
{
    const auto writes = [&](const std::string& id) { const WorkItem* item = plan.find(id); return item && writesCode(workOf(*item)); };
    const auto held = accepted.find(node);
    if (held == accepted.end() || !writes(node)) return node;
    const std::set<std::string> below = plan.dependencyClosure(node);
    std::set<std::string> owners;
    for (const std::string& name : elementsNamed(text)) {
        std::vector<std::string> own;
        for (const auto& [file, source] : held->second) std::ranges::move(passagesWith(source, name), std::back_inserter(own));
        std::set<std::string> others;
        for (const auto& [id, files] : accepted) {
            if (id == node || !writes(id)) continue;
            const auto holds = [&](const auto& inSource) { return std::ranges::any_of(files, [&](const auto& file) { return inSource(file.second); }); };
            if (own.empty() ? holds([&](const std::string& source) { return !passagesWith(source, name).empty(); })
                            : below.contains(id) && std::ranges::all_of(own, [&](const std::string& passage) { return holds([&](const std::string& source) { return source.contains(passage); }); }))
                others.insert(id);
        }
        if (own.empty() && others.empty()) continue;   // nobody's word: it says nothing of the owner
        owners.insert(others.size() == 1 ? *others.begin() : node);
    }
    return owners.size() == 1 ? *owners.begin() : node;
}

}  // namespace sub0squad
