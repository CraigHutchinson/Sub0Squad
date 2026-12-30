#include "sub0squad/finding_route.hpp"

#include <algorithm>
#include <cctype>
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

}  // namespace sub0squad
