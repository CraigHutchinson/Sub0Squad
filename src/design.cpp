#include "sub0squad/design.hpp"

#include <algorithm>
#include <sstream>
#include <cctype>
#include <cstdlib>
#include <format>
#include <map>
#include <set>

namespace sub0squad {

namespace {

std::string_view trimmed(std::string_view s)
{
    const auto first = s.find_first_not_of(" \t\r");
    if (first == std::string_view::npos) return {};
    return s.substr(first, s.find_last_not_of(" \t\r") - first + 1);
}

/// One line of a section: a fact of the closed list, or prose.
void readLine(DesignModule& m, std::string_view line)
{
    const auto colon = line.find(':');
    const std::string_view key = colon == std::string_view::npos ? std::string_view{} : line.substr(0, colon);
    const std::string_view value = colon == std::string_view::npos ? std::string_view{} : trimmed(line.substr(colon + 1));
    if (key == "Provides") m.provides = value;
    else if (key == "Check") m.check = value;
    else if (key == "Split") m.split = value;
    else if (key == "Covers") m.covers = value;
    else if (key == "Observable") m.observable.emplace_back(value);
    else if (key == "Size") m.size = std::atoi(std::string{value}.c_str());
    else if (key == "Needs") {
        for (std::string_view rest = value; !rest.empty();) {
            const auto comma = rest.find(',');
            if (const auto need = trimmed(rest.substr(0, comma)); !need.empty()) m.needs.emplace_back(need);
            rest = comma == std::string_view::npos ? std::string_view{} : rest.substr(comma + 1);
        }
    } else if (!trimmed(line).empty()) {
        if (!m.prose.empty()) m.prose += '\n';
        m.prose += trimmed(line);
    }
}

std::vector<DesignModule> parseModules(std::string_view text)
{
    std::vector<DesignModule> modules;
    for (std::size_t start = 0; start < text.size();) {
        const auto end = std::min(text.find('\n', start), text.size());
        const std::string_view line = text.substr(start, end - start);
        start = end + 1;
        if (line.starts_with("## ")) modules.emplace_back().id = trimmed(line.substr(3));
        else if (!modules.empty()) readLine(modules.back(), line);
    }
    return modules;
}

std::string parentOf(const std::string& id)
{
    const auto dot = id.rfind('.');
    return dot == std::string::npos ? std::string{} : id.substr(0, dot);
}

}  // namespace

namespace {

/// The `name(args)` entries of a Provides line, split at `;` or at a `,` outside brackets; a dotted name is written with `_`.
std::vector<std::string> providedFunctions(std::string_view provides)
{
    std::vector<std::string> out;
    for (std::size_t i = 0; i < provides.size(); ++i) {
        if (provides[i] != '(') continue;
        std::size_t from = i;
        while (from > 0 && (std::isalnum(static_cast<unsigned char>(provides[from - 1])) || provides[from - 1] == '_' || provides[from - 1] == '.')) --from;
        int depth = 0;
        std::size_t to = i;
        while (to < provides.size()) {
            if (provides[to] == '(') ++depth;
            else if (provides[to] == ')' && --depth == 0) break;
            ++to;
        }
        if (from == i || to >= provides.size()) continue;
        std::string name{provides.substr(from, i - from)};
        std::ranges::replace(name, '.', '_');
        out.push_back(name + std::string{provides.substr(i, to - i + 1)});
        i = to;
    }
    return out;
}

void writeRegion(std::string& out, const std::string& id, const std::vector<const DesignModule*>& leaves)
{
    out += "// #region " + id + "\n";
    std::vector<std::string> done;
    for (const DesignModule* leaf : leaves) {
        if (leaf->id == id) {
            for (const std::string& f : providedFunctions(leaf->provides)) out += "@@ function " + f + "\n";
            continue;
        }
        const std::string child = leaf->id.substr(0, leaf->id.find('.', id.size() + 1));
        if (std::ranges::find(done, child) != done.end()) continue;
        done.push_back(child);
        std::vector<const DesignModule*> under;
        for (const DesignModule* other : leaves)
            if (other->id == child || other->id.starts_with(child + ".")) under.push_back(other);
        writeRegion(out, child, under);
    }
    out += "// #endregion " + id + "\n";
}

}  // namespace

std::string scriptSkeleton(const DesignProjection& design)
{
    std::string out = "<!doctype html>\n<meta charset=\"utf-8\">\n<body>\n<script>\n";
    std::vector<std::string> roots;
    for (const DesignModule& leaf : design.leaves) {
        const std::string root = leaf.id.substr(0, leaf.id.find('.'));
        if (std::ranges::find(roots, root) != roots.end()) continue;
        roots.push_back(root);
        std::vector<const DesignModule*> under;
        for (const DesignModule& other : design.leaves)
            if (other.id == root || other.id.starts_with(root + ".")) under.push_back(&other);
        writeRegion(out, root, under);
    }
    return out + "</script>\n</body>\n";
}

std::expected<DesignProjection, std::string> projectDesign(std::string_view markdown, const DesignLimits& limits, const std::set<std::string>& existing)
{
    const std::vector<DesignModule> modules = parseModules(markdown);
    if (modules.empty()) return std::unexpected("no module: a design has one `## <id>` section per module");

    std::map<std::string, std::size_t> byId;
    for (std::size_t i = 0; i < modules.size(); ++i)
        if (modules[i].id.find(' ') != std::string::npos) return std::unexpected("'## " + modules[i].id + "' is not a module id: a heading of the design names one module, with no spaces");
        else if (!byId.emplace(modules[i].id, i).second) return std::unexpected(modules[i].id + ": twice");
    std::map<std::string, std::vector<std::string>> children;
    for (const auto& m : modules) {
        const std::string parent = parentOf(m.id);
        if (parent.empty()) continue;
        if (!byId.contains(parent)) return std::unexpected(std::format("{}: no module '{}'", m.id, parent));
        children[parent].push_back(m.id);
    }

    DesignProjection out;
    // A module a lever stops from being divided is a leaf; what was written under it is left out. Parents may come after children in the document.
    std::set<std::string> stopped;
    for (const auto& m : modules) {
        const auto found = children.find(m.id);
        if (found == children.end()) continue;
        const auto depth = std::ranges::count(m.id, '.');
        if (limits.maxDepth > 0 && depth >= limits.maxDepth) {
            out.deficiencies.push_back(std::format("{}: stopped-by-guard design.maxDepth {}", m.id, limits.maxDepth));
            stopped.insert(m.id);
        } else if (limits.maxChildren > 0 && std::ssize(found->second) > limits.maxChildren) {
            out.deficiencies.push_back(std::format("{}: stopped-by-guard design.maxChildren {}", m.id, limits.maxChildren));
            stopped.insert(m.id);
        }
    }
    const auto under = [](const std::string& id, const std::string& ancestor) { return id.size() > ancestor.size() && id.starts_with(ancestor) && id[ancestor.size()] == '.'; };
    const auto hidden = [&](const std::string& id) { return std::ranges::any_of(stopped, [&](const std::string& s) { return under(id, s); }); };
    std::erase_if(out.deficiencies, [&](const std::string& d) { return hidden(d.substr(0, d.find(':'))); });

    std::vector<const DesignModule*> leaves;
    for (const auto& m : modules)
        if (!hidden(m.id) && (!children.contains(m.id) || stopped.contains(m.id))) leaves.push_back(&m);

    // A leaf's needs are its own and its ancestors'; a need that names a divided module stands for all its leaves.
    std::vector<std::set<std::size_t>> waits(leaves.size());
    for (std::size_t i = 0; i < leaves.size(); ++i) {
        const DesignModule& leaf = *leaves[i];
        if (leaf.check.empty()) return std::unexpected(leaf.id + ": a leaf has no Check");
        if (leaf.size > limits.divideAt) out.deficiencies.push_back(std::format("{}: {} tokens is over design.divideAt {} and was not divided", leaf.id, leaf.size, limits.divideAt));
        for (std::string at = leaf.id; !at.empty(); at = parentOf(at)) {
            for (const std::string& need : modules[byId.at(at)].needs) {
                if (!byId.contains(need) && existing.contains(need)) continue;
                if (!byId.contains(need)) return std::unexpected(std::format("{}: needs '{}', which no module is", at, need));
                for (std::size_t j = 0; j < leaves.size(); ++j)
                    if (j != i && (leaves[j]->id == need || under(leaves[j]->id, need) || under(need, leaves[j]->id))) waits[i].insert(j);
            }
        }
    }

    std::vector<bool> placed(leaves.size(), false);
    while (out.leaves.size() < leaves.size()) {
        std::size_t next = 0;
        while (next < leaves.size() && (placed[next] || std::ranges::any_of(waits[next], [&](std::size_t j) { return !placed[j]; }))) ++next;
        if (next == leaves.size()) {
            std::string left;
            for (std::size_t i = 0; i < leaves.size(); ++i)
                if (!placed[i]) left += (left.empty() ? "" : ", ") + leaves[i]->id;
            return std::unexpected("a cycle of needs among: " + left);
        }
        placed[next] = true;
        DesignModule leaf = *leaves[next];
        for (std::string at = parentOf(leaf.id); !at.empty(); at = parentOf(at))   // what a divided module meets, each of its leaves carries
            for (const std::string& id : coveredIds(modules[byId.at(at)].covers))
                if (!std::ranges::contains(coveredIds(leaf.covers), id)) leaf.covers += (leaf.covers.empty() ? "" : ", ") + id;
        out.leaves.push_back(std::move(leaf));
    }
    return out;
}

std::string moduleSlug(std::string_view id)
{
    std::string slug{id};
    for (char& c : slug) c = c == '.' ? '-' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return slug;
}

std::string moduleSource(std::string_view modulePath, std::string_view slug)
{
    std::string path{modulePath.empty() ? std::string_view{"src/{module}.js"} : modulePath};
    if (const auto at = path.find("{module}"); at != std::string::npos) path.replace(at, 8, slug);
    return path;
}

std::string moduleTest(std::string_view testSuffix, std::string_view slug) { return "tests/" + std::string{slug} + std::string{testSuffix}; }

std::string withModuleFiles(std::string_view brief, const std::vector<DesignModule>& leaves, std::string_view modulePath, std::string_view testSuffix,
                            const std::set<std::string>& kitFiles)
{
    const std::string sample = moduleSource(modulePath, "x");
    const std::string extension = sample.substr(sample.rfind('.') == std::string::npos ? sample.size() : sample.rfind('.'));
    std::map<std::string, std::string> slugs;   // the last word of a module's id -> its slug; "" when two modules share it
    for (const DesignModule& leaf : leaves) {
        const std::string slug = moduleSlug(leaf.id), word = moduleSlug(std::string_view{leaf.id}.substr(leaf.id.rfind('.') + 1));
        if (const auto [at, added] = slugs.emplace(word, slug); !added) at->second.clear();
    }
    const auto named = [&](const std::string& token) -> std::string {
        const auto slash = token.rfind('/');
        const std::string dir = slash == std::string::npos ? std::string{} : token.substr(0, slash), file = slash == std::string::npos ? token : token.substr(slash + 1);
        const std::string word = file.substr(0, file.find_first_of("._"));
        const auto module = slugs.find(word);
        if (module == slugs.end() || module->second.empty() || module->second == word) return {};
        if (std::ranges::any_of(kitFiles, [&](const std::string& path) { return path == file || path.ends_with("/" + file); })) return {};
        const std::string rest = file.substr(word.size());
        if (rest == extension && (dir.empty() || dir == "src" || dir == "js" || dir == "lib")) return moduleSource(modulePath, module->second);
        if ((rest.starts_with(".test.") || rest.starts_with("_test.")) && (dir.empty() || dir == "test" || dir == "tests")) return moduleTest(testSuffix, module->second);
        return {};
    };
    const auto part = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '-' || c == '.' || c == '/'; };
    std::string out;
    for (std::size_t at = 0; at < brief.size();) {
        if (!part(brief[at])) { out += brief[at++]; continue; }
        std::size_t end = at;
        while (end < brief.size() && part(brief[end])) ++end;
        std::string token{brief.substr(at, end - at)}, before, after;
        for (const std::string_view up : {"./", "../"})
            while (token.starts_with(up)) { before += up; token.erase(0, up.size()); }
        while (token.ends_with('.')) { after += '.'; token.pop_back(); }
        std::string ours = named(token);
        if (!before.empty() && !token.contains('/')) ours.erase(0, ours.rfind('/') + 1);   // './arith.js' is what a module beside it imports: only the file is named anew
        out += before + (ours.empty() ? token : ours) + after;
        at = end;
    }
    return out;
}

std::vector<Obligation> obligationsOf(std::string_view brief)
{
    std::vector<Obligation> out;
    for (std::size_t start = 0; start < brief.size();) {
        const auto end = std::min(brief.find('\n', start), brief.size());
        std::string_view line = trimmed(brief.substr(start, end - start));
        start = end + 1;
        if (line.starts_with("- ") || line.starts_with("* ")) line = trimmed(line.substr(2));
        while (line.starts_with("*") || line.starts_with("`")) line.remove_prefix(1);   // **R1:** or `R1`:
        if (line.size() < 3 || line[0] != 'R' || !std::isdigit(static_cast<unsigned char>(line[1]))) continue;
        std::size_t digits = 1;
        while (digits < line.size() && std::isdigit(static_cast<unsigned char>(line[digits]))) ++digits;
        std::string id{line.substr(0, digits)};
        std::string_view rest = line.substr(digits);
        while (rest.starts_with("*") || rest.starts_with("`")) rest.remove_prefix(1);
        if (!rest.starts_with(":")) continue;
        rest = trimmed(rest.substr(1));
        while (rest.starts_with("*")) rest.remove_prefix(1);
        if (trimmed(rest).empty() || std::ranges::contains(out, id, &Obligation::id)) continue;
        out.push_back({std::move(id), std::string{trimmed(rest)}});
    }
    return out;
}

std::vector<std::string> coveredIds(std::string_view covers)
{
    std::vector<std::string> out;
    for (std::size_t i = 0; i < covers.size(); ++i) {
        if (covers[i] != 'R' || (i > 0 && std::isalnum(static_cast<unsigned char>(covers[i - 1])))) continue;
        std::size_t j = i + 1;
        while (j < covers.size() && std::isdigit(static_cast<unsigned char>(covers[j]))) ++j;
        if (j == i + 1 || (j < covers.size() && std::isalpha(static_cast<unsigned char>(covers[j])))) continue;
        if (std::string id{covers.substr(i, j - i)}; !std::ranges::contains(out, id)) out.push_back(std::move(id));
        i = j - 1;
    }
    return out;
}

std::vector<std::string> unownedObligations(const std::vector<Obligation>& obligations, const std::vector<std::string>& covers)
{
    std::set<std::string> owned;
    for (const std::string& c : covers)
        for (std::string& id : coveredIds(c)) owned.insert(std::move(id));
    std::vector<std::string> out;
    for (const Obligation& o : obligations)
        if (!owned.contains(o.id)) out.push_back(o.id);
    return out;
}

std::vector<std::string> uncalledNewModules(const std::vector<std::pair<std::string, std::vector<std::string>>>& idAndNeeds, const std::set<std::string>& existing)
{
    if (existing.empty()) return {};
    std::set<std::string> reached;
    for (const auto& [id, needs] : idAndNeeds)
        if (existing.contains(id)) reached.insert(id);
    for (bool grew = true; grew;) {
        grew = false;
        for (const auto& [id, needs] : idAndNeeds)
            if (reached.contains(id))
                for (const auto& need : needs) grew = reached.insert(need).second || grew;
    }
    std::vector<std::string> out;
    for (const auto& [id, needs] : idAndNeeds)
        if (!reached.contains(id)) out.push_back(id);
    return out;
}

std::vector<std::string> lostByRevision(std::string_view document, std::string_view revised)
{
    std::set<std::string> held;
    std::istringstream lines{std::string{document}};
    for (std::string line; std::getline(lines, line);)
        if (line.starts_with("#")) held.insert(line.substr(0, line.find_last_not_of(" \t\r") + 1));
    for (std::size_t open = document.find('`'); open != std::string_view::npos;) {
        const std::size_t close = document.find('`', open + 1);
        if (close == std::string_view::npos) break;
        if (close > open + 1 && document.substr(open, close - open).find('\n') == std::string_view::npos) held.insert(std::string{document.substr(open, close - open + 1)});
        open = document.find('`', close + 1);
    }
    const auto numbers = [](std::string_view text) {
        std::set<std::string> out;
        std::string run;
        for (const char c : std::string{text} + " ") {
            if (std::isdigit(static_cast<unsigned char>(c)) != 0 || (c == '.' && !run.empty())) run += c;
            else {
                while (!run.empty() && run.back() == '.') run.pop_back();
                if (!run.empty()) out.insert(run);
                run.clear();
            }
        }
        return out;
    };
    std::vector<std::string> lost;
    for (const auto& item : held)
        if (revised.find(item) == std::string_view::npos) lost.push_back(item);
    const auto kept = numbers(revised);
    for (const auto& number : numbers(document))
        if (!kept.contains(number)) lost.push_back(number);
    return lost;
}

std::string unsaidPoints(std::string_view already, std::string_view round)
{
    const auto entries = [](std::string_view text) {   // each list entry with its continuation lines
        std::vector<std::string> out;
        bool in = false;
        std::istringstream lines{std::string{text}};
        for (std::string line; std::getline(lines, line);) {
            std::size_t i = 0;
            while (i < line.size() && std::isdigit(static_cast<unsigned char>(line[i])) != 0) ++i;
            if (line.starts_with("- ") || line.starts_with("* ") || (i > 0 && line.substr(i).starts_with(". "))) { out.push_back(line + "\n"); in = true; }
            else if (line.starts_with("#") || line.starts_with("---")) in = false;
            else if (in && !line.empty()) out.back() += line + "\n";
        }
        return out;
    };
    const auto words = [](const std::string& text) {
        std::set<std::string> out;
        std::string word;
        for (const char c : text + " ") {
            if (std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_') word += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            else { if (word.size() > 2) out.insert(word); word.clear(); }
        }
        return out;
    };
    const auto said = entries(round);
    if (said.empty()) return std::string{round};
    std::vector<std::set<std::string>> seen;
    for (const auto& e : entries(already)) seen.push_back(words(e));
    std::string out;
    for (const auto& e : said) {
        const auto mine = words(e);
        const bool repeat = std::ranges::any_of(seen, [&](const std::set<std::string>& other) {
            std::size_t shared = 0;
            for (const auto& w : mine) shared += other.count(w);
            return shared * 100 >= 45 * std::max<std::size_t>(1, mine.size() + other.size() - shared);
        });
        if (repeat) continue;
        seen.push_back(mine);
        out += e;
    }
    return out;
}

}  // namespace sub0squad
