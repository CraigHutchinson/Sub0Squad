#include "text_util.hpp"
#include "sub0squad/design.hpp"

#include <algorithm>
#include <sstream>
#include <cctype>
#include <cstdlib>
#include <format>
#include <map>
#include <regex>
#include <set>

namespace sub0squad {

namespace {

/// One line of a section: a fact of the closed list, or prose.
void readLine(DesignModule& m, std::string_view line)
{
    const auto colon = line.find(':');
    const std::string_view key = colon == std::string_view::npos ? std::string_view{} : line.substr(0, colon);
    const std::string_view value = colon == std::string_view::npos ? std::string_view{} : text::trimmedLine(line.substr(colon + 1));
    if (key == "Provides") m.provides = value;
    else if (key == "Check") m.check = value;
    else if (key == "Split") m.split = value;
    else if (key == "Covers") m.covers = value;
    else if (key == "Observable") m.observable.emplace_back(value);
    else if (key == "Size") m.size = std::atoi(std::string{value}.c_str());
    else if (key == "Needs") {
        for (std::string_view rest = value; !rest.empty();) {
            const auto comma = rest.find(',');
            if (const auto need = text::trimmedLine(rest.substr(0, comma)); !need.empty()) m.needs.emplace_back(need);
            rest = comma == std::string_view::npos ? std::string_view{} : rest.substr(comma + 1);
        }
    } else if (!text::trimmedLine(line).empty()) {
        if (!m.prose.empty()) m.prose += '\n';
        m.prose += text::trimmedLine(line);
    }
}

std::vector<DesignModule> parseModules(std::string_view text)
{
    std::vector<DesignModule> modules;
    for (std::size_t start = 0; start < text.size();) {
        const auto end = std::min(text.find('\n', start), text.size());
        const std::string_view line = text.substr(start, end - start);
        start = end + 1;
        if (line.starts_with("## ")) modules.emplace_back().id = text::trimmedLine(line.substr(3));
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

/// The functions, types and files a Provides line names. What stands in braces is the shape of a value, not something provided.
std::set<std::string> providedNames(std::string_view provides)
{
    std::string said;
    int depth = 0;
    for (const char c : provides) {
        if (c == '{') ++depth;
        if (depth == 0) said += c;
        if (c == '}' && depth > 0) --depth;
    }
    std::set<std::string> out;
    for (const std::string& f : providedFunctions(said)) out.insert(f.substr(0, f.find('(')));
    static const std::regex type(R"(\b(?:class|struct|enum(?:\s+class)?)\s+([A-Za-z_]\w*))"), word(R"([\w./-]*\w)");
    for (std::sregex_iterator it(said.begin(), said.end(), type), end; it != end; ++it) out.insert((*it)[1]);
    for (std::sregex_iterator it(said.begin(), said.end(), word), end; it != end; ++it)
        if (namesSourceFile(it->str())) out.insert(it->str());
    return out;
}

/// Whether `id` stands under `ancestor` in the tree.
bool under(std::string_view id, std::string_view ancestor) { return id.size() > ancestor.size() && id.starts_with(ancestor) && id[ancestor.size()] == '.'; }

void writeRegion(std::string& out, const std::string& id, const std::vector<const DesignModule*>& modules)
{
    out += "// #region " + id + "\n";
    std::vector<std::string> done;
    for (const DesignModule* module : modules) {
        if (module->id == id) {
            std::set<std::string> ofParts;
            for (const DesignModule* part : modules)
                if (part != module) ofParts.merge(providedNames(part->provides));
            for (const std::string& f : providedFunctions(module->provides))
                if (!ofParts.contains(f.substr(0, f.find('(')))) out += "@@ function " + f + "\n";
            continue;
        }
        const std::string child = module->id.substr(0, module->id.find('.', id.size() + 1));
        if (std::ranges::find(done, child) != done.end()) continue;
        done.push_back(child);
        std::vector<const DesignModule*> within;
        for (const DesignModule* other : modules)
            if (other->id == child || under(other->id, child)) within.push_back(other);
        writeRegion(out, child, within);
    }
    out += "// #endregion " + id + "\n";
}

}  // namespace

std::string scriptSkeleton(const DesignProjection& design)
{
    std::string out = "<!doctype html>\n<meta charset=\"utf-8\">\n<body>\n<script>\n";
    std::vector<std::string> roots;
    for (const DesignModule& module : design.modules) {
        const std::string root = module.id.substr(0, module.id.find('.'));
        if (std::ranges::find(roots, root) != roots.end()) continue;
        roots.push_back(root);
        std::vector<const DesignModule*> within;
        for (const DesignModule& other : design.modules)
            if (other.id == root || under(other.id, root)) within.push_back(&other);
        writeRegion(out, root, within);
    }
    return out + "</script>\n</body>\n";
}

namespace {

/// A design read as a tree: what each module is part of, which levers stopped a division, and which divided modules are built too.
struct Tree
{
    std::vector<DesignModule> modules;
    std::map<std::string, std::size_t> byId;
    std::map<std::string, std::vector<std::string>> children;
    std::set<std::string> stopped, assembled;
    std::vector<std::string> deficiencies;

    [[nodiscard]] bool hidden(const std::string& id) const { return std::ranges::any_of(stopped, [&](const std::string& s) { return under(id, s); }); }

    /// What is built: every leaf, every module a lever stopped, and each divided module with code of its own.
    [[nodiscard]] std::vector<const DesignModule*> built() const
    {
        std::vector<const DesignModule*> out;
        for (const auto& m : modules)
            if (!hidden(m.id) && (!children.contains(m.id) || stopped.contains(m.id) || assembled.contains(m.id))) out.push_back(&m);
        return out;
    }
};

std::expected<Tree, std::string> treeOf(std::string_view markdown, const DesignLimits& limits)
{
    Tree tree{.modules = parseModules(markdown), .byId = {}, .children = {}, .stopped = {}, .assembled = {}, .deficiencies = {}};
    const std::vector<DesignModule>& modules = tree.modules;
    auto& [ignored, byId, children, stopped, assembled, deficiencies] = tree;
    if (modules.empty()) return std::unexpected("no module: a design has one `## <id>` section per module");

    for (std::size_t i = 0; i < modules.size(); ++i)
        if (modules[i].id.find(' ') != std::string::npos) return std::unexpected("'## " + modules[i].id + "' is not a module id: a heading of the design names one module, with no spaces");
        else if (!byId.emplace(modules[i].id, i).second) return std::unexpected(modules[i].id + ": twice");
    for (const auto& m : modules) {
        const std::string parent = parentOf(m.id);
        if (parent.empty()) continue;
        if (!byId.contains(parent)) return std::unexpected(std::format("{}: no module '{}'", m.id, parent));
        children[parent].push_back(m.id);
    }

    // A module a lever stops from being divided is a leaf; what was written under it is left out. Parents may come after children in the document.
    for (const auto& m : modules) {
        const auto found = children.find(m.id);
        if (found == children.end()) continue;
        const auto depth = std::ranges::count(m.id, '.');
        if (limits.maxDepth > 0 && depth >= limits.maxDepth) {
            deficiencies.push_back(std::format("{}: stopped-by-guard design.maxDepth {}", m.id, limits.maxDepth));
            stopped.insert(m.id);
        } else if (limits.maxChildren > 0 && std::ssize(found->second) > limits.maxChildren) {
            deficiencies.push_back(std::format("{}: stopped-by-guard design.maxChildren {}", m.id, limits.maxChildren));
            stopped.insert(m.id);
        }
    }
    std::erase_if(deficiencies, [&](const std::string& d) { return tree.hidden(d.substr(0, d.find(':'))); });

    // A divided module is built too, after its parts and out of them, when it provides what none of them does. Otherwise it is only its parts.
    for (const auto& [id, parts] : children) {
        if (tree.hidden(id) || stopped.contains(id)) continue;
        std::set<std::string> own = providedNames(modules[byId.at(id)].provides);
        for (const auto& m : modules)
            if (under(m.id, id))
                for (const std::string& name : providedNames(m.provides)) own.erase(name);
        if (!own.empty()) assembled.insert(id);
    }
    return tree;
}

/// For each module of `built`, those it is built after, and the words of the design that make it so. A module waits for its own needs and those of its
/// ancestors that are only their parts; a need that names a divided module stands for all of it. A need no module answers is no wait: its caller judges it.
std::vector<std::map<std::size_t, std::string>> waitsAmong(const Tree& tree, const std::vector<const DesignModule*>& built)
{
    std::vector<std::map<std::size_t, std::string>> waits(built.size());
    for (std::size_t i = 0; i < built.size(); ++i) {
        const DesignModule& module = *built[i];
        for (std::string at = module.id; !at.empty(); at = parentOf(at)) {
            if (at != module.id && tree.assembled.contains(at)) continue;
            for (const std::string& need : tree.modules[tree.byId.at(at)].needs) {
                if (!tree.byId.contains(need) || under(module.id, need)) continue;
                for (std::size_t j = 0; j < built.size(); ++j) {
                    if (j == i || (built[j]->id != need && !under(built[j]->id, need) && !(tree.stopped.contains(built[j]->id) && under(need, built[j]->id)))) continue;
                    std::string why = at + " needs " + need;
                    if (at != module.id || need != built[j]->id) why += " (so " + module.id + " is built after " + built[j]->id + ")";
                    waits[i].emplace(j, std::move(why));
                }
            }
        }
        if (tree.assembled.contains(module.id))
            for (std::size_t j = 0; j < built.size(); ++j)
                if (under(built[j]->id, module.id)) waits[i].emplace(j, module.id + " is made of " + built[j]->id);
    }
    return waits;
}

/// One loop of the wait graph, as the words that make each of its steps; "" when there is none.
std::string loopAmong(const std::vector<std::map<std::size_t, std::string>>& waits)
{
    enum class Mark { unseen, open, done };
    std::vector<Mark> marks(waits.size(), Mark::unseen);
    std::vector<std::pair<std::size_t, const std::string*>> path;   // a module, and the words of the step from it
    std::string found;
    const auto walk = [&](this const auto& self, std::size_t at) -> bool {
        marks[at] = Mark::open;
        path.emplace_back(at, nullptr);
        for (const auto& [next, why] : waits[at]) {
            path.back().second = &why;
            if (marks[next] == Mark::open) {
                for (auto step = std::ranges::find(path, next, [](const auto& p) { return p.first; }); step != path.end(); ++step)
                    found += (found.empty() ? "" : "; ") + *step->second;
                return true;
            }
            if (marks[next] == Mark::unseen && self(next)) return true;
        }
        marks[at] = Mark::done;
        path.pop_back();
        return false;
    };
    for (std::size_t i = 0; i < waits.size() && found.empty(); ++i)
        if (marks[i] == Mark::unseen) (void)walk(i);
    return found;
}

}  // namespace

std::string needsLoop(std::string_view markdown, const DesignLimits& limits)
{
    const auto tree = treeOf(markdown, limits);
    return tree ? loopAmong(waitsAmong(*tree, tree->built())) : std::string{};
}

std::expected<DesignProjection, std::string> projectDesign(std::string_view markdown, const DesignLimits& limits, const std::set<std::string>& existing)
{
    const auto read = treeOf(markdown, limits);
    if (!read) return std::unexpected(read.error());
    const Tree& tree = *read;
    const auto& [modules, byId, children, stopped, assembled, ignored] = tree;

    DesignProjection out;
    out.deficiencies = tree.deficiencies;
    /// `m` as it is projected: a need of what it is itself a part of says nothing, and a divided module needs its parts.
    const auto projected = [&](const DesignModule& m) {
        DesignModule whole = m;
        std::erase_if(whole.needs, [&](const std::string& need) { return under(m.id, need); });
        if (const auto parts = children.find(m.id); parts != children.end() && !stopped.contains(m.id))
            for (const std::string& part : parts->second)
                if (!std::ranges::contains(whole.needs, part)) whole.needs.push_back(part);
        return whole;
    };

    const std::vector<const DesignModule*> built = tree.built();
    for (const auto& m : modules)
        if (!tree.hidden(m.id) && !std::ranges::contains(built, &m)) out.divided.push_back(projected(m));

    for (const DesignModule* module : built) {
        const bool whole = assembled.contains(module->id);
        if (!whole && module->check.empty()) return std::unexpected(module->id + ": a leaf has no Check");
        if (!whole && module->size > limits.divideAt) out.deficiencies.push_back(std::format("{}: {} tokens is over design.divideAt {} and was not divided", module->id, module->size, limits.divideAt));
        for (std::string at = module->id; !at.empty(); at = parentOf(at)) {
            if (at != module->id && assembled.contains(at)) continue;
            for (const std::string& need : modules[byId.at(at)].needs)
                if (!byId.contains(need) && !existing.contains(need)) return std::unexpected(std::format("{}: needs '{}', which no module is", at, need));
        }
    }

    const auto waits = waitsAmong(tree, built);
    if (const std::string loop = loopAmong(waits); !loop.empty()) return std::unexpected("a cycle of needs: " + loop);
    std::vector<bool> placed(built.size(), false);
    while (out.modules.size() < built.size()) {
        std::size_t next = 0;
        while (next < built.size() && (placed[next] || std::ranges::any_of(waits[next], [&](const auto& wait) { return !placed[wait.first]; }))) ++next;
        placed[next] = true;   // with no loop, one is always ready
        DesignModule module = projected(*built[next]);
        // What a divided module meets, each of its parts carries, up to one that is built and answers for it itself.
        for (std::string at = parentOf(module.id); !at.empty() && !assembled.contains(at); at = parentOf(at))
            for (const std::string& id : coveredIds(modules[byId.at(at)].covers))
                if (!std::ranges::contains(coveredIds(module.covers), id)) module.covers += (module.covers.empty() ? "" : ", ") + id;
        out.modules.push_back(std::move(module));
    }
    return out;
}

bool namesSourceFile(std::string_view word)
{
    static constexpr std::string_view kExtensions[] = {"js", "mjs", "cjs", "ts", "html", "htm", "css", "py", "cpp", "cc", "cxx", "c", "hpp", "hh", "h"};
    const auto dot = word.rfind('.');
    return dot != std::string_view::npos && dot > 0 && std::ranges::contains(kExtensions, word.substr(dot + 1));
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

std::string withModuleFiles(std::string_view brief, const DesignProjection& design, std::string_view modulePath, std::string_view testSuffix,
                            const std::set<std::string>& kitFiles)
{
    const std::string sample = moduleSource(modulePath, "x");
    const std::string extension = sample.substr(sample.rfind('.') == std::string::npos ? sample.size() : sample.rfind('.'));
    /// The last word of a module's id -> its slug; "" when two of `modules` share it.
    const auto slugsOf = [](const std::vector<DesignModule>& modules) {
        std::map<std::string, std::string> out;
        for (const DesignModule& module : modules) {
            const std::string slug = moduleSlug(module.id), word = moduleSlug(std::string_view{module.id}.substr(module.id.rfind('.') + 1));
            if (const auto [at, added] = out.emplace(word, slug); !added) at->second.clear();
        }
        return out;
    };
    std::map<std::string, std::string> slugs = slugsOf(design.modules);
    slugs.merge(slugsOf(design.divided));   // a word that a built module has stays its own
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
        std::string_view line = text::trimmedLine(brief.substr(start, end - start));
        start = end + 1;
        if (line.starts_with("- ") || line.starts_with("* ")) line = text::trimmedLine(line.substr(2));
        while (line.starts_with("*") || line.starts_with("`")) line.remove_prefix(1);   // **R1:** or `R1`:
        if (line.size() < 3 || line[0] != 'R' || !std::isdigit(static_cast<unsigned char>(line[1]))) continue;
        std::size_t digits = 1;
        while (digits < line.size() && std::isdigit(static_cast<unsigned char>(line[digits]))) ++digits;
        std::string id{line.substr(0, digits)};
        std::string_view rest = line.substr(digits);
        while (rest.starts_with("*") || rest.starts_with("`")) rest.remove_prefix(1);
        if (!rest.starts_with(":")) continue;
        rest = text::trimmedLine(rest.substr(1));
        while (rest.starts_with("*")) rest.remove_prefix(1);
        if (text::trimmedLine(rest).empty() || std::ranges::contains(out, id, &Obligation::id)) continue;
        out.push_back({std::move(id), std::string{text::trimmedLine(rest)}});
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

namespace {

struct TextSection
{
    std::string heading, text;   // the heading line without trailing blanks ("" before the first one); the whole section, heading included
};

/// `text` cut at its headings. A `#` line inside a code fence is none.
std::vector<TextSection> sectionsOf(std::string_view text)
{
    std::vector<TextSection> out{{}};
    bool fenced = false;
    for (std::size_t start = 0; start < text.size();) {
        const auto end = std::min(text.find('\n', start), text.size());
        const std::string_view line = text.substr(start, end - start);
        start = end + 1;
        if (text::trimmedLine(line).starts_with("```")) fenced = !fenced;
        else if (!fenced && line.starts_with("#")) out.push_back({std::string{line.substr(0, line.find_last_not_of(" \t\r") + 1)}, {}});
        out.back().text += std::string{line} + "\n";
    }
    return out;
}

/// The identifiers of `text`.
std::set<std::string> identifiersOf(std::string_view text)
{
    std::set<std::string> out;
    std::string word;
    const auto take = [&] {
        if (!word.empty() && std::isdigit(static_cast<unsigned char>(word.front())) == 0) out.insert(word);
        word.clear();
    };
    for (const char c : text) {
        if (std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '$') word += c;
        else take();
    }
    take();
    return out;
}

/// The numbers of `text`.
std::set<std::string> numbersOf(std::string_view text)
{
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
}

/// What `part` of a document holds that `revised` does not.
std::vector<std::string> missingFrom(std::string_view part, std::string_view revised)
{
    std::set<std::string> headings, spans;
    for (const TextSection& s : sectionsOf(part))
        if (!s.heading.empty()) headings.insert(s.heading);
    for (std::size_t open = part.find('`'); open != std::string_view::npos;) {
        const std::size_t close = part.find('`', open + 1);
        if (close == std::string_view::npos) break;
        if (close > open + 1 && part.substr(open, close - open).find('\n') == std::string_view::npos) spans.insert(std::string{part.substr(open, close - open + 1)});
        open = part.find('`', close + 1);
    }
    std::vector<std::string> lost;
    for (const auto& heading : headings)
        if (revised.find(heading) == std::string_view::npos) lost.push_back(heading);
    const auto named = identifiersOf(revised);
    for (const auto& span : spans) {
        const auto inside = identifiersOf(span);
        const bool gone = inside.empty() ? revised.find(span) == std::string_view::npos
                                         : std::ranges::any_of(inside, [&](const std::string& name) { return !named.contains(name); });
        if (gone) lost.push_back(span);
    }
    const auto kept = numbersOf(revised);
    for (const auto& number : numbersOf(part))
        if (!kept.contains(number)) lost.push_back(number);
    return lost;
}

}  // namespace

Revision keepRevision(std::string_view document, std::string_view revised)
{
    const std::vector<TextSection> was = sectionsOf(document);
    std::vector<TextSection> now = sectionsOf(revised);
    const auto in = [](const std::vector<TextSection>& sections, const std::string& heading) {
        return std::ranges::find(sections, heading, &TextSection::heading) - sections.begin();
    };
    const auto has = [&](const std::vector<TextSection>& sections, const std::string& heading) { return in(sections, heading) < std::ssize(sections); };
    std::size_t headings = 0, stand = 0;
    for (const TextSection& s : was)
        if (!s.heading.empty()) {
            ++headings;
            stand += has(now, s.heading) ? 1 : 0;
        }
    if (stand * 2 < headings) return {std::string{document}, missingFrom(document, revised)};
    Revision out;
    std::vector<bool> takenBack(was.size(), false);
    for (std::size_t i = 0; i < was.size(); ++i) {
        const auto lost = missingFrom(was[i].text, revised);
        if (lost.empty()) continue;
        out.lost.insert(out.lost.end(), lost.begin(), lost.end());
        takenBack[i] = true;
    }
    if (out.lost.empty()) return {std::string{revised}, {}};
    std::ptrdiff_t after = 0;   // where in `now` the section after the last one of `was` belongs
    for (std::size_t i = 0; i < was.size(); ++i) {
        const auto at = in(now, was[i].heading);
        if (at < std::ssize(now)) {
            if (takenBack[i]) now[static_cast<std::size_t>(at)].text = was[i].text;
            after = at + 1;
            continue;
        }
        if (!takenBack[i]) continue;   // the preamble of a reply that has none of its own
        // One new heading where this one was, and the next is where the next was: it was renamed, and gives its place back.
        const bool renamed = after < std::ssize(now) && !has(was, now[static_cast<std::size_t>(after)].heading) &&
                             (i + 1 == was.size() ? after + 1 == std::ssize(now) : after + 1 < std::ssize(now) && now[static_cast<std::size_t>(after + 1)].heading == was[i + 1].heading);
        if (renamed) now[static_cast<std::size_t>(after)] = was[i];
        else now.insert(now.begin() + after, was[i]);
        ++after;
    }
    for (const TextSection& s : now) {
        if (!out.text.empty() && !out.text.ends_with('\n')) out.text += '\n';
        out.text += s.text;
    }
    if (!revised.ends_with('\n') && out.text.ends_with('\n')) out.text.pop_back();
    return out;
}

std::string briefAlone(std::string_view reply)
{
    constexpr std::string_view kDesign = "# Module Design";
    constexpr std::string_view kParts[] = {"# Kit brief (", kDesign, "# Request", "# Feature Vision", "# Available Kits"};
    std::string out;
    std::string_view under;   // the part of the request being passed over; "": none
    for (const TextSection& s : sectionsOf(reply)) {
        const auto part = std::ranges::find_if(kParts, [&](std::string_view heading) { return s.heading.starts_with(heading); });
        const bool ofDesign = under == kDesign && (s.heading == "## app" || s.heading.starts_with("## app."));
        if (part != std::end(kParts)) under = *part;
        else if (!ofDesign) under = {};
        if (under.empty()) out += s.text;
    }
    out.erase(out.find_last_not_of(" \t\r\n") + 1);
    return out;
}

std::string flattenedIds(std::string_view reply, const std::string& parent, const std::set<std::string>& known)
{
    std::set<std::string> written;
    for (const DesignModule& m : parseModules(reply)) written.insert(m.id);
    const auto shortName = [](const std::string& id) { return id.substr(id.rfind('.') + 1); };
    std::map<std::string, std::string> renamed;
    for (const std::string& id : written) {
        if (!id.starts_with(parent + ".") || id.find(' ') != std::string::npos || id.find('.', parent.size() + 1) == std::string::npos) continue;
        const std::string name = shortName(id), flat = parent + "." + name;
        if (name == "test" || name == "tests") continue;
        bool taken = known.contains(flat) || std::ranges::any_of(written, [&](const std::string& other) { return other != id && shortName(other) == name; });
        for (std::string between = parentOf(id); between != parent; between = parentOf(between)) taken = taken || written.contains(between) || known.contains(between);
        if (!taken) renamed.emplace(id, flat);
    }
    const auto part = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '-' || c == '.'; };
    std::string out;
    for (std::size_t at = 0; at < reply.size();) {
        if (!part(reply[at])) { out += reply[at++]; continue; }
        std::size_t end = at;
        while (end < reply.size() && part(reply[end])) ++end;
        std::string token{reply.substr(at, end - at)}, after;
        while (token.ends_with('.')) { after += '.'; token.pop_back(); }
        const auto found = renamed.find(token);
        out += (found == renamed.end() ? token : found->second) + after;
        at = end;
    }
    return out;
}

bool notePageOwner(std::string& document, std::vector<DesignModule>& modules, std::size_t owner, std::string_view entryFile)
{
    static constexpr std::string_view kMark = "Page owner: ";
    const auto unmarked = [](std::string_view text) {
        std::string out;
        for (std::size_t start = 0; start < text.size();) {
            const auto end = std::min(text.find('\n', start), text.size());
            if (const std::string_view line = text.substr(start, end - start); !line.starts_with(kMark))
                out += std::string{line} + (end < text.size() ? "\n" : "");
            start = end + 1;
        }
        while (out.ends_with('\n') && !text.ends_with('\n')) out.pop_back();
        return out;
    };
    // A sentence that names the file and says who owns or writes it.
    const auto claims = [&](std::string_view text) {
        static const std::regex owning(R"(\b(?:owns?|owned|owner|writes?|written)\b)", std::regex::icase);
        for (std::size_t start = 0; start < text.size();) {
            std::size_t end = start;
            while (end < text.size() && text[end] != '\n' && !((text[end] == '.' || text[end] == ';') && (end + 1 == text.size() || text[end + 1] == ' '))) ++end;
            const std::string sentence{text.substr(start, end - start)};
            if (sentence.find(entryFile) != std::string::npos && std::regex_search(sentence, owning)) return true;
            start = end + 1;
        }
        return false;
    };
    if (entryFile.empty() || owner >= modules.size()) return false;
    const std::string was = document;
    bool changed = false;
    document = unmarked(document);
    for (std::size_t i = 0; i < modules.size(); ++i) {
        DesignModule& m = modules[i];
        const std::string prose = unmarked(m.prose);
        std::string note;
        if (i != owner && (claims(prose) || claims(m.provides)))
            note = std::string{kMark} + std::string{entryFile} + " is written by " + modules[owner].id + ", not by " + m.id +
                   ". What this section says of that file is what " + m.id + " builds and exports for " + modules[owner].id + " to put there.";
        const std::string told = note.empty() ? prose : prose + "\n" + note;
        changed = changed || told != m.prose;
        m.prose = told;
        if (note.empty()) continue;
        const std::string heading = "## " + m.id + "\n";
        std::size_t at = document.starts_with(heading) ? 0 : document.find("\n" + heading);
        if (at == std::string::npos) continue;
        at += document[at] == '\n' ? 1 : 0;
        document.insert(at + heading.size(), note + "\n");
    }
    return changed || document != was;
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
