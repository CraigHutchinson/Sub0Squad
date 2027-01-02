#include "sub0squad/plan_checks.hpp"
#include "sub0squad/division.hpp"
#include "code_names.hpp"
#include "file_util.hpp"
#include "model_rows.hpp"
#include "sub0squad/stubs.hpp"
#include "sub0squad/node.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <functional>
#include <iterator>
#include <map>
#include <regex>
#include <set>
#include <sstream>

namespace sub0squad {

namespace {

bool endsWith(const std::string& s, const std::string& suffix) { return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0; }
/// A header of the project's own interface. The build puts include/ and src/ on the include path, so it may sit beside its source.
bool isProjectHeader(const std::string& path)
{
    return (path.rfind("include/", 0) == 0 || path.rfind("src/", 0) == 0) && (endsWith(path, ".hpp") || endsWith(path, ".h"));
}

// A stub ignores its parameters, and -Werror turns that into a failure the planner has made in every probe. Name only what the body reads: in every function
// definition `name(params) ... { body }`, a parameter whose last identifier the body never mentions loses that identifier.
std::string unnameUnusedParams(const std::string& src)
{
    std::string out;
    std::size_t at = 0;
    const auto isId = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; };
    while (at < src.size()) {
        const std::size_t open = src.find('(', at);
        if (open == std::string::npos) break;
        int depth = 0;
        std::size_t close = open;
        for (; close < src.size(); ++close) { if (src[close] == '(') ++depth; else if (src[close] == ')' && --depth == 0) break; }
        if (close >= src.size()) break;
        std::size_t brace = close + 1;
        while (brace < src.size() && (std::isspace(static_cast<unsigned char>(src[brace])) || src.compare(brace, 5, "const") == 0 || src.compare(brace, 8, "noexcept") == 0)) brace += src.compare(brace, 5, "const") == 0 ? 5 : src.compare(brace, 8, "noexcept") == 0 ? 8 : 1;
        if (brace >= src.size() || src[brace] != '{') { out += src.substr(at, close + 1 - at); at = close + 1; continue; }   // a call or a declaration
        int bd = 0;
        std::size_t end = brace;
        for (; end < src.size(); ++end) { if (src[end] == '{') ++bd; else if (src[end] == '}' && --bd == 0) break; }
        const std::string body = src.substr(brace, end - brace);
        std::string params = src.substr(open + 1, close - open - 1), rebuilt;
        std::size_t start = 0;
        while (start <= params.size()) {
            std::size_t comma = params.find(',', start);
            if (comma == std::string::npos) comma = params.size();
            std::string one = params.substr(start, comma - start);
            if (one.find('(') == std::string::npos && one.find('=') == std::string::npos) {
                std::size_t e = one.size();
                while (e > 0 && std::isspace(static_cast<unsigned char>(one[e - 1]))) --e;
                std::size_t b = e;
                while (b > 0 && isId(one[b - 1])) --b;
                const std::string name = one.substr(b, e - b);
                const bool hasType = one.substr(0, b).find_first_not_of(" \t\n") != std::string::npos;
                bool used = false;
                for (std::size_t f = body.find(name); !name.empty() && f != std::string::npos; f = body.find(name, f + 1))
                    if ((f == 0 || !isId(body[f - 1])) && (f + name.size() >= body.size() || !isId(body[f + name.size()]))) { used = true; break; }
                const bool keyword = name == "int" || name == "double" || name == "float" || name == "char" || name == "bool" || name == "long" || name == "void" || name == "string" || name == "unsigned";
                if (!name.empty() && hasType && !used && !keyword) { one = one.substr(0, b); while (!one.empty() && std::isspace(static_cast<unsigned char>(one.back()))) one.pop_back(); }
            }
            rebuilt += (start ? "," : "") + (start && !one.empty() && one[0] != ' ' ? std::string(" ") : std::string{}) + one;
            if (comma == params.size()) break;
            start = comma + 1;
        }
        out += src.substr(at, open + 1 - at) + rebuilt + ")";
        at = close + 1;
    }
    out += src.substr(at);
    return out;
}

[[nodiscard]] const KitManifest* rootKitOf(const Plan& plan, const KitManifest* kit) { return kit ? kit : builtinKits().find(plan.kit); }

}  // namespace

std::vector<std::string> waitForNamedModules(Plan& plan)
{
    std::vector<std::string> added;
    for (auto& user : plan.items) {
        if (!writesCode(workOf(user))) continue;
        for (const auto& other : plan.items) {
            if (other.id == user.id || !writesCode(workOf(other))) continue;
            // One already waits for the other, either way round: nothing to add, and the reverse edge would be a cycle.
            if (plan.dependencyClosure(user.id).contains(other.id) || plan.dependencyClosure(other.id).contains(user.id)) continue;
            for (const auto& file : other.files) {
                if (!endsWith(file, ".js") && !endsWith(file, ".mjs")) continue;
                const std::string base = file.substr(file.rfind('/') + 1), stem = base.substr(0, base.rfind('.'));
                if (!std::all_of(stem.begin(), stem.end(), [](unsigned char ch) { return std::isalnum(ch) || ch == '_' || ch == '-'; })) continue;
                const std::regex uses{"(\\b(using|uses|imports?|calls?|via)\\s+(the\\s+)?" + stem + "\\b)|(\\bfrom\\s+['\"]?[\\w./-]*\\b" + stem + "\\.m?js\\b)",
                                      std::regex::icase};
                if (!std::regex_search(user.card.contract, uses)) continue;
                user.deps.push_back(other.id);
                added.push_back("item '" + user.id + "': depends on '" + other.id + "' (its contract uses '" + file + "')");
                break;
            }
        }
    }
    return added;
}

namespace {

/// The members an object literal names at its top level, each with its value as written ("" for the shorthand `{ html }`). `text` starts at the brace.
std::map<std::string, std::string> membersOf(std::string_view text)
{
    std::map<std::string, std::string> out;
    std::string name, value;
    bool inValue = false;
    int depth = 0;
    char quote = 0;
    const auto trimmed = [](const std::string& s) {
        const auto from = s.find_first_not_of(" \t\r\n");
        return from == std::string::npos ? std::string{} : s.substr(from, s.find_last_not_of(" \t\r\n") - from + 1);
    };
    const auto finish = [&] {
        if (const std::string key = trimmed(name); !key.empty()) out.emplace(key, trimmed(value));
        name.clear(); value.clear(); inValue = false;
    };
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (quote != 0) {
            (inValue ? value : name) += c;
            if (c == '\\' && i + 1 < text.size()) (inValue ? value : name) += text[++i];
            else if (c == quote) quote = 0;
            continue;
        }
        if (c == '{' || c == '(' || c == '[') { if (++depth == 1) continue; }
        else if (c == '}' || c == ')' || c == ']') { if (--depth == 0) break; }
        else if (depth == 1 && c == ',') { finish(); continue; }
        else if (depth == 1 && c == ':' && !inValue) { inValue = true; continue; }
        else if (c == '\'' || c == '"' || c == '`') quote = c;
        (inValue ? value : name) += c;
    }
    finish();
    return out;
}

/// The project path of the page a quoted address is for: `'/about.html?x=1'` is `about.html`, the root is `index.html`. nullopt when it is not one literal.
std::optional<std::string> pageOf(std::string_view quoted)
{
    if (quoted.size() < 2 || quoted.front() != quoted.back() || (quoted.front() != '\'' && quoted.front() != '"' && quoted.front() != '`')) return std::nullopt;
    std::string_view path = quoted.substr(1, quoted.size() - 2);
    if (path.contains(quoted.front()) || path.contains("${")) return std::nullopt;
    if (const auto host = path.find("://"); host != std::string_view::npos) {
        const auto root = path.find('/', host + 3);
        path = root == std::string_view::npos ? std::string_view{} : path.substr(root);
    }
    path = path.substr(0, path.find_first_of("?#"));
    while (path.starts_with("./") || path.starts_with('/')) path.remove_prefix(path.starts_with('/') ? 1 : 2);
    return path.empty() || path.ends_with('/') ? std::string{path} + "index.html" : std::string{path};
}

/// Whether `text` gives a page a name or a content other than in the braces of an `openPage` call (`{ html }` passed to a helper, `options.url = ...`): what a
/// variable given to `openPage` may then hold cannot be read. `calls`: where the arguments of those calls stand.
bool namesPageElsewhere(std::string_view text, const std::vector<std::string_view>& calls)
{
    std::string rest{text};
    for (const std::string_view args : calls)
        if (const auto from = args.find_first_not_of(" \t\r\n"); from != std::string_view::npos && args[from] == '{' && !args.contains("..."))   // what is spread in may be written out there
            std::fill_n(rest.begin() + (args.data() - text.data()), args.size(), ' ');
    static const std::regex names(R"([{,]\s*(?:html|url|path)\s*[:,}]|\.(?:html|url|path)\s*=(?!=))");
    return std::regex_search(rest, names);
}

/// The page `openPage(args)` opens: `index.html` unless it is given another. nullopt when it is one of the test's own, or named by a variable; `elsewhere`
/// (`namesPageElsewhere`): what `args` passes on may name one.
std::optional<std::string> pageOpenedWith(std::string_view args, bool elsewhere)
{
    const auto byDefault = elsewhere ? std::nullopt : std::optional<std::string>{"index.html"};
    const auto from = args.find_first_not_of(" \t\r\n");
    if (from == std::string_view::npos) return "index.html";
    if (args[from] != '{') return byDefault;
    const auto members = membersOf(args.substr(from));
    for (const char* own : {"url", "path"}) {   // the helper's own order: an address, then a page of the test's own, then a path
        if (const auto it = members.find(own); it != members.end()) return pageOf(it->second);
        if (members.contains("html")) return std::nullopt;
    }
    return std::ranges::any_of(members, [](const auto& m) { return m.first.starts_with("..."); }) ? byDefault : std::optional<std::string>{"index.html"};
}

/// How many times `pattern` is found in `text`.
std::ptrdiff_t timesIn(std::string_view text, const std::string& pattern)
{
    const std::regex sought{pattern};
    return std::distance(std::cregex_iterator{text.data(), text.data() + text.size(), sought}, std::cregex_iterator{});
}

/// The object literal `args` passes by name (`withPage(PAGE, ...)` with `const PAGE = { path: 'index.html' };`): the literal as `text` writes it, from its brace.
/// Empty unless the name is bound once, by that `const`, is no function's parameter and has no member assigned to.
std::string_view namedLiteral(std::string_view text, std::string_view args)
{
    static const std::regex first(R"(^\s*([A-Za-z_][A-Za-z0-9_]*)\s*(?:,|$))");
    std::match_results<std::string_view::const_iterator> said;
    if (!std::regex_search(args.begin(), args.end(), said, first)) return {};
    const std::string name = said[1].str(), whole{text};
    if (timesIn(text, "\\b(?:const|let|var)\\s+" + name + "\\b") != 1 || timesIn(text, "\\b" + name + "\\s*(?:\\.\\s*\\w+|\\[[^\\]]*\\])\\s*=(?!=)") != 0 ||
        timesIn(text, "\\([^()]*\\b" + name + "\\b[^()]*\\)\\s*(?:=>|\\{)|\\b" + name + "\\s*=>") != 0)
        return {};
    std::smatch bound;
    if (!std::regex_search(whole, bound, std::regex{"(?:^|\n)[ \t]*(?:export\\s+)?const\\s+" + name + "\\s*=\\s*(?=\\{)"})) return {};
    const std::size_t from = static_cast<std::size_t>(bound.position() + bound.length());
    int depth = 0;
    char quote = 0;
    for (std::size_t i = from; i < text.size(); ++i) {
        const char c = text[i];
        if (quote != 0) { if (c == '\\') ++i; else if (c == quote) quote = 0; }
        else if (c == '\'' || c == '"' || c == '`') quote = c;
        else if (c == '{') ++depth;
        else if (c == '}' && --depth == 0) return text.substr(from, i + 1 - from);
    }
    return {};
}

/// The end of the call whose parenthesis opens at `open`, past its closing one; npos when it is not closed.
std::size_t callEnd(std::string_view text, std::size_t open)
{
    int depth = 0;
    for (std::size_t i = open; i < text.size(); ++i) {
        if (text[i] == '(') ++depth;
        else if (text[i] == ')' && --depth == 0) return i + 1;
    }
    return std::string_view::npos;
}

}  // namespace

std::vector<OpenedPage> pagesOpened(const std::string& file, std::string_view text)
{
    struct Call { std::size_t at = 0, nameSize = 0; std::string_view args; bool opens = false; };
    std::vector<Call> found;
    bool ownHelper = false;   // the text defines an `openPage` itself: what that does with its argument is its own
    const auto add = [&](std::size_t at, std::size_t nameSize, std::string_view args, bool opens) {
        const std::size_t after = text.find_first_not_of(" \t\r\n", static_cast<std::size_t>(args.data() + args.size() - text.data()) + 1);
        if (!file.empty() && after != std::string_view::npos && text[after] == '{') ownHelper = ownHelper || opens;   // a definition, not a call
        else found.push_back({at, nameSize, args, opens});
    };
    const auto resolve = [&](const Call& call, bool elsewhere, std::vector<OpenedPage>& out) {
        const auto& [at, nameSize, args, opens] = call;
        const auto first = args.find_first_not_of(" \t\r\n");
        const std::string_view literal = opens ? namedLiteral(text, args) : std::string_view{};
        const auto page = opens ? pageOpenedWith(literal.empty() ? args : literal, elsewhere) : first == std::string_view::npos ? std::nullopt : pageOf(args.substr(first, args.find_last_not_of(" \t\r\n") - first + 1));
        if (page) out.push_back({*page, at, nameSize + args.size() + 2});
    };
    // The kits' own helpers over `openPage` take its options and open the same page; in a file they are theirs only where it imports them.
    const std::pair<std::string, bool> calls[] = {{"openPage", true}, {"withPage", true}, {"openMeasured", true}, {"withMeasured", true}, {"goto", false}};
    if (!file.empty()) {
        CodeNames code{file, text};
        for (const auto& [name, opens] : calls) {
            const auto sites = code.of(name);
            if (opens && name != "openPage" && std::ranges::none_of(sites, [](const CodeNames::Site& s) { return s.import; })) continue;
            for (const CodeNames::Site& s : sites)
                if (!s.import)
                    if (const auto args = code.argumentsAfter(s.at + name.size())) add(s.at, name.size(), *args, opens);
        }
    } else
        for (const auto& [name, opens] : calls)
            for (std::size_t at = text.find(name + "("); at != std::string_view::npos; at = text.find(name + "(", at + 1)) {
                const std::size_t open = at + name.size(), end = callEnd(text, open);
                if (end != std::string_view::npos && (at == 0 || std::isalnum(static_cast<unsigned char>(text[at - 1])) == 0)) add(at, name.size(), text.substr(open + 1, end - open - 2), opens);
            }
    std::vector<std::string_view> opened;
    std::map<const char*, std::pair<std::string_view, std::size_t>> named;   // by where it is written: each literal passed by name, and by how many calls
    for (const Call& call : found) {
        if (!call.opens) continue;
        opened.push_back(call.args);
        if (const auto literal = namedLiteral(text, call.args); !literal.empty()) {
            auto& [view, calls] = named[literal.data()];
            view = literal;
            ++calls;
        }
    }
    // One that goes nowhere but into those calls names no page to pass on: its name is written once for each and once where it is bound.
    for (const auto& [from, literal] : named) {
        const std::string before{text.substr(0, static_cast<std::size_t>(from - text.data()))};
        std::smatch bound;
        static const std::regex binding(R"(\bconst\s+([A-Za-z_][A-Za-z0-9_]*)\s*=\s*$)");
        if (!std::regex_search(before, bound, binding)) continue;
        if (static_cast<std::size_t>(timesIn(text, "\\b" + bound[1].str() + "\\b")) == literal.second + 1) opened.push_back(literal.first);
    }
    const bool elsewhere = ownHelper || namesPageElsewhere(text, opened);
    std::vector<OpenedPage> out;
    for (const Call& call : found) resolve(call, elsewhere, out);
    std::ranges::sort(out, {}, &OpenedPage::at);
    return out;
}

const WorkItem* ownerOutside(const Plan& plan, const std::string& id, const std::string& path)
{
    const auto writes = [&](const WorkItem& item) { return writesCode(workOf(item)) && std::ranges::find(item.files, path) != item.files.end(); };
    const auto closure = plan.dependencyClosure(id);
    const WorkItem* owner = nullptr;
    for (const WorkItem& item : plan.items) {
        if (!writes(item)) continue;
        if (item.id == id || closure.contains(item.id)) return nullptr;
        if (!owner) owner = &item;
    }
    return owner;
}

const WorkItem* demandOnTests(const Plan& plan, const std::string& id, std::string_view line)
{
    const std::size_t from = line.find_first_not_of(" \t-*`'\"");
    if (from == std::string_view::npos) return nullptr;
    line.remove_prefix(from);
    for (const WorkItem& item : plan.items) {
        if (item.id == id || workOf(item) != Work::tests) continue;
        for (const std::string& file : item.files) {
            if (!line.starts_with(file)) continue;
            static const std::regex outcome(R"(^[`'"]?\s*(?:\([^)]*\)\s*)?(?:(?:still|all|must|should|now|then)\s+)*(?:pass|passes|build|builds|compile|compiles|link|links|run|runs|exit|exits|succeed|succeeds|is green|stays green)\b)");
            const std::string rest{line.substr(file.size())};
            return std::regex_search(rest, outcome) ? nullptr : &item;
        }
    }
    return nullptr;
}

std::optional<Refusal> unpassablePageTest(const Plan& plan, const std::string& testFile, std::string_view source)
{
    // What the test does is read from its syntax tree (code_names.hpp): a call, an assignment or a file name in a comment is not the test's.
    CodeNames code{testFile, source};
    const auto calls = [&](const std::string& name) {
        std::vector<std::pair<std::size_t, std::string_view>> out;   // where it is called, and the text between its parentheses
        for (const CodeNames::Site& s : code.of(name))
            if (!s.import)
                if (const auto args = code.argumentsAfter(s.at + name.size())) out.emplace_back(s.at, *args);
        return out;
    };
    const auto installs = std::ranges::find_if(code.of("document"), [&](const CodeNames::Site& s) {
        return (s.qualifier == "globalThis" || s.qualifier == "global") && code.binds("document", s);
    });
    const auto readsPage = [&](const std::string& name) {
        return std::ranges::any_of(calls(name), [](const auto& call) { return call.second.contains(".html"); });
    };
    if (installs != code.of("document").end() && (readsPage("readFile") || readsPage("readFileSync")))
        return refusalAt("page-copy", testFile, source, installs->at - installs->qualifier.size() - 1, installs->qualifier + ".document",
                         testFile + " reads the page's HTML and installs a document of its own as the global one: that tests a copy of the page, which fails a "
                                    "correct page wherever the copy differs. Test the page in the real browser (openPage()); keep hand-built documents for a "
                                    "module that needs no page.");
    for (const OpenedPage& opened : pagesOpened(testFile, source))
        for (const auto& dev : plan.items) {
            if (!writesCode(workOf(dev)) || std::ranges::find(dev.gate.tests, testFile) == dev.gate.tests.end()) continue;
            const WorkItem* page = ownerOutside(plan, dev.id, opened.path);
            if (!page || !plan.dependencyClosure(page->id).contains(dev.id)) continue;   // one that can be waited for is (testImportWaits)
            return refusalAt("page-later", testFile, source, opened.at, std::string{source.substr(opened.at, opened.length)},
                             testFile + " opens the project's page " + opened.path + ", which '" + page->id + "' writes only after '" + dev.id + "' is done: nothing '" +
                                 dev.id + "' writes can make it pass. Import the module into a page of the test's own (openPage({ html })) or test it with "
                                 "./helpers/dom-stub.mjs.");
        }
    return std::nullopt;
}

std::vector<std::string> testImportWaits(const Plan& plan, const std::string& id, const std::vector<std::string>& testSources)
{
    static const std::regex imported{R"((?:\bfrom\s+|\bimport\s*\(\s*)['"](?:\.{1,2}/)+([\w./-]+\.m?js)['"])"};
    std::set<std::string> targets, waits;
    for (const auto& source : testSources)
        for (std::sregex_iterator it{source.begin(), source.end(), imported}, end; it != end; ++it) targets.insert((*it)[1]);
    for (const auto& source : testSources)
        for (const OpenedPage& opened : pagesOpened("test.mjs", source))
            if (const WorkItem* page = ownerOutside(plan, id, opened.path); page && !plan.dependencyClosure(page->id).contains(id)) waits.insert(page->id);
    const auto closure = plan.dependencyClosure(id);
    for (const auto& other : plan.items) {
        if (other.id == id || !writesCode(workOf(other)) || closure.contains(other.id) || plan.dependencyClosure(other.id).contains(id)) continue;
        if (std::ranges::any_of(other.files, [&](const std::string& f) { return std::ranges::any_of(targets, [&](const std::string& t) { return f == t || f.ends_with("/" + t); }); }))
            waits.insert(other.id);
    }
    return {waits.begin(), waits.end()};
}

void deriveGateCounts(Plan& plan, std::vector<std::string>* mends)
{
    for (auto& it : plan.items) {
        if (workOf(it) == Work::compose) continue;
        const int reachable = std::max(3, static_cast<int>(it.card.examples.size()));
        if (workOf(it) == Work::tests) it.gate.minTests = std::max(3, it.gate.minTests);
        if (it.gate.minTests > reachable) {   // a supplied or hand-written count no worker can reach
            it.gate.minTests = reachable;
            if (mends) mends->push_back("item '" + it.id + "': gate.minTests lowered to " + std::to_string(reachable));
        }
    }
}

namespace {

/// `text` in its sentences and lines, each with the space that follows it: joined, they are `text` again.
std::vector<std::string> sentencesOf(const std::string& text)
{
    std::vector<std::string> out;
    std::size_t from = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const bool ends = text[i] == '\n' || ((text[i] == '.' || text[i] == ';') && i + 1 < text.size() && std::isspace(static_cast<unsigned char>(text[i + 1])) != 0);
        if (!ends) continue;
        while (i + 1 < text.size() && std::isspace(static_cast<unsigned char>(text[i + 1])) != 0) ++i;
        out.push_back(text.substr(from, i + 1 - from));
        from = i + 1;
    }
    if (from < text.size()) out.push_back(text.substr(from));
    return out;
}

/// A card asks for a check on a page that another item writes. Where that item can be waited for, it is; where it is itself built on this one, no attempt could
/// ever pass the check, so it goes to the items of the page, whose tests can make it (calc-haiku-full-6: a wiring module was asked for browser checks on the page
/// that loads it, and two items spent 27 passes on it).
void moveLaterPageChecks(Plan& plan, std::vector<std::string>& mends)
{
    static const std::regex forbids(R"(\b(?:not|never|without|instead of|rather than)\b)", std::regex::icase);   // "import it into your own page, never openPage()"
    const auto testerOf = [&](const WorkItem& dev) -> WorkItem* {
        const auto at = std::ranges::find_if(plan.items, [&](const WorkItem& t) {
            return workOf(t) == Work::tests && std::ranges::any_of(t.files, [&](const std::string& f) { return std::ranges::find(dev.gate.tests, f) != dev.gate.tests.end(); });
        });
        return at == plan.items.end() ? nullptr : &*at;
    };
    for (WorkItem& dev : plan.items) {
        if (!writesCode(workOf(dev)) || dev.gate.tests.empty()) continue;
        WorkItem* tester = testerOf(dev);
        // The item whose page `line` opens too early; nullptr when it opens none, or one that is there by then.
        const auto tooEarly = [&](const std::string& line) -> const WorkItem* {
            for (const OpenedPage& opened : pagesOpened({}, line)) {
                const WorkItem* page = ownerOutside(plan, dev.id, opened.path);
                if (!page || std::regex_search(line.substr(0, opened.at), forbids)) continue;
                if (plan.dependencyClosure(page->id).contains(dev.id)) return page;
                dev.deps.push_back(page->id);
                mends.push_back("item '" + dev.id + "': depends on '" + page->id + "' (it is checked on " + opened.path + ")");
            }
            return nullptr;
        };
        for (WorkItem* from : {tester, &dev}) {
            if (!from) continue;
            const auto move = [&](const std::string& line, bool acceptance) {
                const WorkItem* page = tooEarly(line);
                if (!page) return false;
                WorkItem& owner = *std::ranges::find(plan.items, page->id, &WorkItem::id);
                WorkItem* to = from == &dev ? &owner : testerOf(owner);
                if (!to || to == from) return false;   // the page has no tests of its own to take it: the gate refuses the test that opens it
                std::string moved = line;
                while (!moved.empty() && std::isspace(static_cast<unsigned char>(moved.back())) != 0) moved.pop_back();
                if (from->files.size() == 1 && to->files.size() == 1)
                    if (const auto at = moved.find(from->files[0]); at != std::string::npos) moved.replace(at, from->files[0].size(), to->files[0]);
                auto& list = acceptance ? to->card.acceptance : to->card.notes;
                if (std::ranges::find(list, moved) == list.end()) list.push_back(moved);
                mends.push_back("item '" + from->id + "': a check on the page of '" + page->id + "', which is built after it, moved to '" + to->id + "': " + moved);
                return true;
            };
            const bool asked = !from->card.acceptance.empty();
            std::erase_if(from->card.acceptance, [&](const std::string& line) { return move(line, true); });
            if (asked && from->card.acceptance.empty()) from->card.acceptance.push_back("each worked example of the contract holds, checked without the page");
            std::erase_if(from->card.notes, [&](const std::string& line) { return move(line, false); });
            std::string kept;
            for (const std::string& sentence : sentencesOf(from->card.contract))
                if (!move(sentence, false)) kept += sentence;
            from->card.contract = std::move(kept);
        }
    }
}

/// What a developer's card asks of the test file that grades it is asked of the item that writes it.
void moveTestDemands(Plan& plan, std::vector<std::string>& mends)
{
    for (WorkItem& dev : plan.items) {
        if (!writesCode(workOf(dev))) continue;
        const bool asked = !dev.card.acceptance.empty();
        std::erase_if(dev.card.acceptance, [&](const std::string& line) {
            const WorkItem* owner = demandOnTests(plan, dev.id, line);
            if (!owner) return false;
            auto& lines = std::ranges::find(plan.items, owner->id, &WorkItem::id)->card.acceptance;
            if (std::ranges::find(lines, line) == lines.end()) lines.push_back(line);
            mends.push_back("item '" + dev.id + "': an acceptance line about a test file it does not write moved to '" + owner->id + "': " + line);
            return true;
        });
        if (asked && dev.card.acceptance.empty()) dev.card.acceptance.push_back(dev.gate.tests.empty() ? "each worked example of the contract holds" : "every test in " + dev.gate.tests.front() + " passes");
    }
}

}  // namespace

std::vector<std::string> mendPlan(Plan& plan, const KitManifest* kit)
{
    std::vector<std::string> mends;
    const KitManifest* root = rootKitOf(plan, kit);
    const std::string suffix = root ? root->testSuffix : std::string{};
    const bool cppInterface = root && root->planRules == "cpp-interface";
    if (root)   // a scaffold that writes a file the project type ships is dropped, not a reason to refuse the plan: the type's own is in every workspace
        std::erase_if(plan.scaffold, [&](const PlanFile& f) {
            const KitFile* shipped = root->file(f.path);
            if (!shipped || shipped->role != KitFile::Role::instrument) return false;
            mends.push_back("scaffold '" + f.path + "' dropped: the project type supplies it");
            return true;
        });
    std::erase_if(plan.scaffold, [&](const PlanFile& f) {   // an empty file says nothing: whoever needs it is told it is missing
        if (!f.content.empty()) return false;
        mends.push_back("scaffold '" + f.path + "' dropped: it is empty");
        return true;
    });
    if (root && root->planRules == "web-modules")   // a page or stylesheet a developer's contract names and no item writes: its author may not write it, so no pass could succeed
        for (auto& it : plan.items) {
            if (!writesCode(workOf(it))) continue;
            static const std::regex asset(R"([A-Za-z0-9_][\w./-]*\.(?:css|html)\b)");
            const std::string contract = it.card.contract;
            for (std::sregex_iterator found(contract.begin(), contract.end(), asset), end; found != end; ++found) {
                const std::string path = found->str();
                const bool owned = std::ranges::any_of(plan.items, [&](const WorkItem& other) { return std::ranges::find(other.files, path) != other.files.end(); });
                const bool there = root->file(path) != nullptr || std::ranges::find(plan.base, path, &PlanFile::path) != plan.base.end();
                if (owned || there || path.starts_with("tests/")) continue;
                it.files.push_back(path);
                mends.push_back("item '" + it.id + "': its contract names '" + path + "', which no item wrote: it is now one of its files");
            }
        }
    deriveGateCounts(plan, &mends);
    // The build compiles exactly tests/NAME<suffix>: a test file the planner named another way (tests/test_calc.cpp) is renamed everywhere it is mentioned.
    if (!suffix.empty()) {
        for (auto& t : plan.items) {
            if (workOf(t) != Work::tests) continue;
            for (auto& f : t.files) {
                if (f.rfind("tests/", 0) != 0 || endsWith(f, suffix) || f.find('/', 6) != std::string::npos) continue;
                const std::string stem = f.substr(6, f.rfind('.') == std::string::npos || f.rfind('.') < 6 ? std::string::npos : f.rfind('.') - 6);
                const std::string name = "tests/" + (stem.rfind("test_", 0) == 0 ? stem.substr(5) : stem) + suffix;
                const std::string old = f;
                for (auto& o : plan.items) {
                    for (auto* list : {&o.files, &o.gate.tests, &o.card.include}) for (auto& x : *list) if (x == old) x = name;
                }
                mends.push_back("item '" + t.id + "': test file '" + old + "' renamed to '" + name + "' (the build compiles tests/NAME" + suffix + ")");
            }
        }
    }
    for (auto& dev : plan.items) {
        if (!writesCode(workOf(dev))) continue;
        const bool tied = std::any_of(dev.deps.begin(), dev.deps.end(), [&](const std::string& d) {
            return std::any_of(plan.items.begin(), plan.items.end(), [&](const WorkItem& o) { return o.id == d && workOf(o) == Work::tests; }); });
        if (tied || dev.gate.tests.empty()) continue;
        std::vector<const WorkItem*> owners;
        for (const auto& o : plan.items)
            if (workOf(o) == Work::tests && !o.files.empty() && std::all_of(dev.gate.tests.begin(), dev.gate.tests.end(), [&](const std::string& t) { return std::find(o.files.begin(), o.files.end(), t) != o.files.end(); })) owners.push_back(&o);
        if (owners.size() == 1) { dev.deps.push_back(owners[0]->id); mends.push_back("item '" + dev.id + "': depends on '" + owners[0]->id + "' (the tester that owns its tests)"); }
    }
    for (auto& dev : plan.items) {   // a developer is shown the tests that grade it
        if (!writesCode(workOf(dev))) continue;
        for (const std::string& test : dev.gate.tests)
            if (std::ranges::find(dev.card.include, test) == dev.card.include.end()) {
                dev.card.include.push_back(test);
                mends.push_back("item '" + dev.id + "': card.include gains its test '" + test + "'");
            }
    }
    // A card's `include` names files the worker is shown. A path no item writes and the scaffold does not hold shows nothing (the first end-to-end run: a
    // card listed "src/engine.h" while the header was include/calc/engine.h, and the tester invented "calc/calc.hpp"). Drop those, and show every project
    // header to every tester and developer, so the include line the code needs is on the card.
    {
        std::set<std::string> known;
        for (const auto& f : plan.scaffold) known.insert(f.path);
        for (const auto& f : plan.given) known.insert(f.path);
        for (const auto& f : plan.base) known.insert(f.path);
        for (const auto& it : plan.items) for (const auto& f : it.files) known.insert(f);
        std::vector<std::string> headers;
        for (const auto& f : plan.scaffold) if (isProjectHeader(f.path)) headers.push_back(f.path);
        for (auto& it : plan.items) {
            if (workOf(it) == Work::compose) continue;
            for (auto at = it.card.include.begin(); at != it.card.include.end();) {
                if (known.count(*at) == 0) { mends.push_back("item '" + it.id + "': card.include '" + *at + "' names no file; dropped"); at = it.card.include.erase(at); }
                else ++at;
            }
            for (const auto& h : headers)
                if (std::find(it.card.include.begin(), it.card.include.end(), h) == it.card.include.end()) {
                    it.card.include.push_back(h);
                    mends.push_back("item '" + it.id + "': card.include gains the project header '" + h + "'");
                }
        }
    }
    // The command-line program links the whole library: its gate builds the app against whatever the other developers' items have produced, and an app whose
    // item does not depend on them is built against their STUBS and can never pass (the first full clean-slate run: dev-cli depended on its tests only).
    if (cppInterface) {
        const auto closureOf = [&](const WorkItem& start) {
            std::set<std::string> seen;
            std::vector<std::string> todo = start.deps;
            while (!todo.empty()) {
                const std::string id = todo.back(); todo.pop_back();
                if (!seen.insert(id).second) continue;
                for (const auto& o : plan.items) if (o.id == id) for (const auto& d : o.deps) todo.push_back(d);
            }
            return seen;
        };
        for (auto& app : plan.items) {
            if (!writesCode(workOf(app)) || std::find(app.files.begin(), app.files.end(), "src/main.cpp") == app.files.end()) continue;
            const std::set<std::string> have = closureOf(app);
            for (const auto& lib : plan.items)
                if (writesCode(workOf(lib)) && lib.id != app.id && have.count(lib.id) == 0 && closureOf(lib).count(app.id) == 0) {
                    app.deps.push_back(lib.id);
                    mends.push_back("item '" + app.id + "': depends on '" + lib.id + "' (the program links the library it builds on, so the library is built first)");
                }
        }
    }
    if (cppInterface)
        for (auto& f : plan.scaffold)
            if (endsWith(f.path, ".cpp"))
                if (const std::string fixed = unnameUnusedParams(f.content); fixed != f.content) { f.content = fixed; mends.push_back("scaffold: '" + f.path + "' stub parameters the body does not read were left unnamed"); }
    if (cppInterface) {
        const bool hasMain = std::any_of(plan.scaffold.begin(), plan.scaffold.end(), [](const PlanFile& f) { return f.path == "src/main.cpp"; });
        const bool wantsMain = std::any_of(plan.items.begin(), plan.items.end(), [](const WorkItem& it) { return writesCode(workOf(it)) && std::find(it.files.begin(), it.files.end(), "src/main.cpp") != it.files.end(); });
        if (wantsMain && !hasMain) { plan.scaffold.push_back({"src/main.cpp", "int main() { return 0; }\n"}); mends.push_back("scaffold: stub src/main.cpp added (an empty main)"); }
    }
    for (auto& wait : waitForNamedModules(plan)) mends.push_back(std::move(wait));
    moveTestDemands(plan, mends);
    moveLaterPageChecks(plan, mends);   // once every dependency is known
    return mends;
}

std::string UnmetCall::toText() const
{
    if (!owner.empty())
        return "`" + item + "` reads `" + module + "." + name + "`, and the card of `" + owner + "`, which writes `" + module +
               "`, says no `" + name + "`: state it there (name, value and unit), or use the name its contract declares.";
    if (bare) {
        if (!cycleHolder.empty())
            return "`" + item + "` calls `" + name + "()` by its bare name, and `" + cycleHolder + "` already depends on `" + item +
                   "`, so `" + item + "` cannot import or depend on `" + cycleHolder + "` without a dependency cycle: remove the call, accept a callback/parameter, or use a function of its own.";
        return "`" + item + "` calls `" + name + "()` by its bare name, and only `" + module + "`, which it does not depend on, exports one: say in the contract where it comes from "
               "(the import, or the object that holds it), or use a function of its own.";
    }
    if (!cycleHolder.empty())
        return "`" + item + "` calls `" + module + "." + name + "()`, and `" + cycleHolder + "` already depends on `" + item +
               "`, so `" + item + "` cannot depend on `" + cycleHolder + "` without a dependency cycle: remove the call, accept a callback/parameter, or read shared state instead.";
    return "`" + item + "` calls `" + module + "." + name + "()`, which no item it depends on exports: use the name and arguments the module's contract declares, or add it to that contract (and the dependency).";
}

namespace {

/// What one contract says about functions: the names it declares (`name(`) and the calls it makes on something else (`a.b(`, "calls a.b").
struct ContractNames
{
    std::set<std::string> declared;
    std::set<std::pair<std::string, std::string>> called;
};

/// Whether the words that end in `before` say that what follows is not to be: "never as `", "not ", "instead of calling ". A word that starts a new
/// statement ("does not throw and calls ") ends what the negation is about.
bool deniedAfter(std::string_view before)
{
    static const std::regex denies(R"(\b(?:not|never|no|without|instead of|rather than)(?:\s+(?!(?:and|but|then|so|or)\b)\w+){0,3}\s+[`'"]?$)", std::regex::icase);
    constexpr std::size_t kReach = 80;   // three words and the negation, at any likely length
    const std::string near{before.substr(before.size() - std::min(before.size(), kReach))};
    return std::regex_search(near, denies);
}

ContractNames contractNames(std::string_view text)
{
    const auto word = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_'; };
    ContractNames out;
    std::string previous;
    for (std::size_t i = 0; i < text.size();) {
        if (!word(text[i])) { ++i; continue; }
        const std::size_t start = i;
        std::vector<std::string> chain;
        while (true) {
            const std::size_t from = i;
            while (i < text.size() && word(text[i])) ++i;
            chain.emplace_back(text.substr(from, i - from));
            if (i + 1 < text.size() && text[i] == '.' && word(text[i + 1])) { ++i; continue; }
            break;
        }
        std::size_t next = i;
        while (next < text.size() && text[next] == ' ') ++next;
        // A call is written closed up (`a.b(`): "mission.missiles (integer 0 to 8)" is prose about a field.
        const bool applied = next < text.size() && text[next] == '(' && (chain.size() == 1 || next == i);
        const bool said = previous == "call" || previous == "calls" || previous == "Calls";
        if (chain.size() == 1 && applied) out.declared.insert(chain[0]);
        // "layout.hpp (" names a file, and "never as panel.result()" says what is not to be called.
        if (chain.size() > 1 && (applied || said) && !namesSourceFile(text.substr(start, i - start)) && !deniedAfter(text.substr(0, start)))
            out.called.insert({chain.front(), chain.back()});
        previous = chain.back();
    }
    return out;
}

/// Whether a file the kit supplies (not its test helpers) has a function or method of this name: a vendored library's own method is no call on a module.
bool kitDefines(const KitManifest& kit, std::string_view name)
{
    const std::string applied = std::string{name} + "(";
    for (const KitFile& file : kit.files) {
        if (file.role != KitFile::Role::instrument || file.path.starts_with("tests/")) continue;
        for (auto at = file.content.find(applied); at != std::string::npos; at = file.content.find(applied, at + 1))
            if (at == 0 || (std::isalnum(static_cast<unsigned char>(file.content[at - 1])) == 0 && file.content[at - 1] != '_')) return true;
    }
    return false;
}

/// The fields `plan`'s cards read from a shared record of constants that the card of the item writing it never says (UnmetCall).
std::vector<UnmetCall> unsaidFields(const Plan& plan)
{
    static const std::regex exported(R"(\bexport\s+const\s+([A-Z][A-Z0-9_]+)\b)");
    std::map<std::string, std::set<std::string>> writers;   // a record's name -> the code items whose stubs export it
    for (const auto& file : plan.scaffold)
        for (std::sregex_iterator it(file.content.begin(), file.content.end(), exported), end; it != end; ++it)
            for (const auto& item : plan.items)
                if (writesCode(workOf(item)) && std::ranges::contains(item.files, file.path)) writers[(*it)[1]].insert(item.id);
    const auto cardText = [](const WorkItem& item) {
        std::string text = item.goal + "\n" + item.card.context + "\n" + item.card.contract;
        for (const auto* lines : {&item.card.acceptance, &item.card.notes, &item.card.examples})
            for (const auto& line : *lines) text += "\n" + line;
        return text;
    };
    std::vector<UnmetCall> out;
    for (const auto& [record, owners] : writers) {
        if (owners.size() != 1) continue;
        const std::string& owner = *owners.begin();
        const WorkItem* writer = plan.find(owner);
        std::string said = cardText(*writer);
        for (const auto& file : plan.base)
            if (std::ranges::contains(writer->files, file.path)) said += "\n" + file.content;
        const std::regex read("\\b" + record + R"(\.([A-Za-z_]\w*))");
        const std::regex word(R"([A-Za-z_]\w*)");
        std::set<std::string> declared;
        for (std::sregex_iterator it(said.begin(), said.end(), word), end; it != end; ++it) declared.insert(it->str());
        for (const auto& item : plan.items) {
            if (item.id == owner || workOf(item) == Work::tests) continue;
            const std::string text = cardText(item);
            std::set<std::string> seen;
            for (std::sregex_iterator it(text.begin(), text.end(), read), end; it != end; ++it) {
                const std::string field = (*it)[1];
                const auto after = static_cast<std::size_t>(it->position() + it->length());
                if (field == "length" || (after < text.size() && text[after] == '(') || namesSourceFile(it->str()) || declared.contains(field) ||
                    deniedAfter(std::string_view{text}.substr(0, static_cast<std::size_t>(it->position()))) || !seen.insert(field).second)
                    continue;
                out.push_back({item.id, record, field, owner});
            }
        }
    }
    return out;
}

}  // namespace

std::vector<UnmetCall> unmetCalls(const Plan& plan)
{
    // Names the kit's platform objects have themselves: a receiver that happens to share a module's name (`camera.lookAt`) is not a call on that module.
    const KitManifest* kit = builtinKits().find(plan.kit);
    const std::set<std::string> common = kit ? std::set<std::string>{kit->hostCalls.begin(), kit->hostCalls.end()} : std::set<std::string>{};
    std::set<std::string> modules;
    std::map<std::string, const WorkItem*> byId;
    std::map<std::string, ContractNames> names;
    for (const auto& it : plan.items) {
        byId[it.id] = &it;
        names[it.id] = contractNames(it.card.contract);
        for (std::size_t from = it.id.find('-'); from != std::string::npos;) {   // "dev-app-game-flow" names app, game and flow
            const std::size_t to = it.id.find('-', from + 1);
            modules.insert(it.id.substr(from + 1, to == std::string::npos ? std::string::npos : to - from - 1));
            from = to;
        }
    }
    std::set<std::string> existing;   // what the product being built on already defines
    for (const auto& f : plan.base)
        if (f.path.starts_with("src/")) existing.merge(contractNames(f.content).declared);
    std::map<std::string, std::set<std::string>> exporters;   // a function -> the items whose stubs export it
    for (const auto& it : plan.items)
        for (const PlanFile& file : plan.scaffold)
            if (writesCode(workOf(it)) && std::ranges::contains(it.files, file.path))
                for (const std::string& name : exportsOfModule(file.content).named) exporters[name].insert(it.id);
    std::vector<UnmetCall> out;
    for (const auto& it : plan.items) {
        if (workOf(it) == Work::tests) continue;
        std::set<std::string> seen{it.id};
        std::vector<std::string> open{it.id};
        std::set<std::string> have;
        while (!open.empty()) {
            const std::string id = open.back();
            open.pop_back();
            have.insert(names[id].declared.begin(), names[id].declared.end());
            for (const auto& dep : byId[id]->deps)
                if (byId.contains(dep) && seen.insert(dep).second) open.push_back(dep);
        }
        have.insert(existing.begin(), existing.end());
        for (const auto& [module, name] : names[it.id].called)
            if (modules.contains(module) && !common.contains(name) && !have.contains(name) && !(kit && kitDefines(*kit, name))) {
                std::vector<std::string> declarers, matching;
                for (const auto& other : plan.items) {
                    if (other.id == it.id || !writesCode(workOf(other)) || !(other.id + "-").contains("-" + module + "-")) continue;
                    matching.push_back(other.id);
                    if (names[other.id].declared.contains(name)) declarers.push_back(other.id);
                }
                std::string cycleHolder;
                if (declarers.size() == 1 && plan.dependencyClosure(declarers[0]).contains(it.id))
                    cycleHolder = declarers[0];
                else if (!matching.empty() && std::ranges::all_of(matching, [&](const std::string& id) { return plan.dependencyClosure(id).contains(it.id); }))
                    cycleHolder = matching.front();
                out.push_back({.item = it.id, .module = module, .name = name, .cycleHolder = std::move(cycleHolder)});
            }
        const auto its = [&](const std::string& name) {   // defined or imported in its own stub. That the card also calls it on what holds it (`parts.ai.isPressure`) does not excuse the bare call
            return std::ranges::any_of(plan.scaffold, [&](const PlanFile& file) { return std::ranges::contains(it.files, file.path) && file.content.contains(name); });
        };
        for (const std::string& name : names[it.id].declared) {   // only what an item depends on itself is in its card: a dependency of a dependency does not say it
            const auto by = exporters.find(name);
            if (by == exporters.end() || by->second.size() != 1 || *by->second.begin() == it.id || std::ranges::contains(it.deps, *by->second.begin()) || common.contains(name) || existing.contains(name) || its(name)) continue;
            const WorkItem& other = *byId[*by->second.begin()];
            std::string slug = other.id.substr(other.id.find('-') + 1), dotted = slug;   // "calls unlockAudio() from app.audio"
            std::ranges::replace(dotted, '-', '.');
            const bool said = it.card.contract.contains(slug) || it.card.contract.contains(dotted) || std::ranges::any_of(other.files, [&](const std::string& file) { return it.card.contract.contains(std::filesystem::path{file}.filename().string()); });
            if (!said)
                out.push_back({.item = it.id, .module = other.id, .name = name, .bare = true,
                               .cycleHolder = plan.dependencyClosure(other.id).contains(it.id) ? other.id : std::string{}});
        }
    }
    for (UnmetCall& read : unsaidFields(plan)) out.push_back(std::move(read));
    return out;
}

PlanProblem problemOf(const UnmetCall& call, const Plan& plan)
{
    // A field nobody says is the record's owner's to state; a call that meets nothing is its caller's to put right.
    PlanProblem out{std::string{kUnmetCall}, {call.owner.empty() ? call.item : call.owner}, {call.bare ? call.name : call.module + "." + call.name}, call.toText()};
    if (!call.owner.empty()) out.over.push_back(call.item);
    else if (call.bare) out.over.push_back(call.module);
    else
        for (const WorkItem& item : plan.items)   // "dev-app-game-flow" is an item of game, and of game-flow
            if (item.id != call.item && writesCode(workOf(item)) && (item.id + "-").contains("-" + call.module + "-")) out.over.push_back(item.id);
    return out;
}

std::vector<std::string> waitForCalledModules(Plan& plan)
{
    std::vector<std::string> added;
    for (const UnmetCall& call : unmetCalls(plan)) {
        std::vector<std::string> owners;
        for (const auto& it : plan.items)
            if (writesCode(workOf(it)) && it.id != call.item && (it.id + "-").find("-" + call.module + "-") != std::string::npos && contractNames(it.card.contract).declared.contains(call.name))
                owners.push_back(it.id);
        if (owners.size() != 1) continue;
        const auto caller = std::ranges::find_if(plan.items, [&](const WorkItem& it) { return it.id == call.item; });
        if (std::ranges::find(caller->deps, owners[0]) != caller->deps.end() || plan.dependencyClosure(owners[0]).contains(call.item)) continue;
        caller->deps.push_back(owners[0]);
        added.push_back("item '" + call.item + "': depends on '" + owners[0] + "' (it calls " + call.module + "." + call.name + ")");
    }
    return added;
}

PlanProblems checkPlan(const Plan& plan, const KitManifest* kit)
{
    PlanProblems problems;
    const KitManifest* root = rootKitOf(plan, kit);
    const std::string suffix = root ? root->testSuffix : std::string{};
    const bool cppInterface = root && root->planRules == "cpp-interface";
    for (const auto& it : plan.items) {
        if (workOf(it) == Work::tests && !suffix.empty())
            for (const auto& f : it.files)
                if (!endsWith(f, suffix) || f.rfind("tests/", 0) != 0)
                    problems.push_back({"test-file-name", {it.id}, {f}, "tester item '" + it.id + "': the test file '" + f + "' must be named tests/NAME" + suffix + " (the build compiles exactly those)"});
    }
    std::set<std::string> testerIds;
    for (const auto& it : plan.items) if (workOf(it) == Work::tests) testerIds.insert(it.id);
    if (testerIds.empty()) problems.push_back({"no-tester", {}, {}, "the plan has no tester item: the work is test-first, so a tester item (one that writes only under tests/, no dependencies) must write the tests the developers are graded by"});

    for (const auto& it : plan.items) {
        if (workOf(it) != Work::tests && it.card.acceptance.empty())   // a tests node is accepted by the intent verdict; no test evidences its statements (loop-core.md 5.7)
            problems.push_back({"no-acceptance", {it.id}, {}, "item '" + it.id + "' has no acceptance: list the observable checks that say it is done"});
        if (it.card.contract.empty()) problems.push_back({"empty-contract", {it.id}, {}, "item '" + it.id + "' has an empty contract: state the interface exactly (names, parameters, results, errors)"});
        if (workOf(it) == Work::tests) {
            for (const auto& t : it.gate.tests)
                if (std::find(it.files.begin(), it.files.end(), t) == it.files.end()) problems.push_back({"gate-tests", {it.id}, {t}, "tester item '" + it.id + "': the gate runs '" + t + "' but the item does not list it in files"});
            if (static_cast<int>(it.card.examples.size()) < kMinWorkedExamples)
                problems.push_back({"worked-examples", {it.id}, {}, "tester item '" + it.id + "': give at least " + std::to_string(kMinWorkedExamples) + " worked examples in card.examples (one per line, input and exact result, for example \"2 + 3 * 4 = 14\"); the tests are checked against them"});
        }
        if (writesCode(workOf(it))) {
            const bool hasTester = std::any_of(it.deps.begin(), it.deps.end(), [&](const std::string& d) { return testerIds.count(d) > 0; });
            if (!hasTester) problems.push_back({"no-tester", {it.id}, {}, "developer item '" + it.id + "' depends on no tester item: add the tester item's id to deps so the developer is graded by tests it did not write"});
            if (it.gate.tests.empty()) problems.push_back({"gate-tests", {it.id}, {}, "developer item '" + it.id + "' has no gate.tests: name the tester's test files it must pass"});
            if (static_cast<int>(it.card.examples.size()) < kMinWorkedExamples)
                problems.push_back({"worked-examples", {it.id}, {}, "developer item '" + it.id + "': give at least " + std::to_string(kMinWorkedExamples) + " worked examples in card.examples (the same facts the tester is given)"});
            for (const auto& t : it.gate.tests)
                if (std::find(it.card.include.begin(), it.card.include.end(), t) == it.card.include.end())
                    problems.push_back({"include-tests", {it.id}, {t}, "developer item '" + it.id + "': put '" + t + "' in card.include so the developer reads the tests it is graded by"});
        }
    }

    // The words and the header must agree: a contract that names `calc::evaluate` while the header declares a global `evaluate` is built two ways (the tester
    // and the developer follow the card, the link follows the header: "undefined reference", run w-000017). Every `NAME::` the cards use must be a namespace, class
    // or struct the scaffold's headers declare (std, the kit's helpers and its toolkit aside).
    if (cppInterface && !plan.scaffold.empty()) {
        std::set<std::string> declared = {"std"};
        const auto declares = [&](const std::string& c) {
            for (const char* kw : {"namespace ", "class ", "struct ", "enum class ", "enum "}) {
                for (std::size_t at = c.find(kw); at != std::string::npos; at = c.find(kw, at + 1)) {
                    std::size_t b = at + std::string(kw).size(), e = b;
                    while (e < c.size() && (std::isalnum(static_cast<unsigned char>(c[e])) || c[e] == '_')) ++e;
                    if (e > b) declared.insert(c.substr(b, e - b));
                }
            }
        };
        for (const auto& f : plan.scaffold) declares(f.content);
        for (const auto& f : root->files) declares(f.content);   // the kit's helpers
        const bool withQt = std::ranges::contains(root->needs, "qt6");
        const auto ofQt = [&](const std::string& name) { return withQt && name.size() > 1 && name[0] == 'Q' && (name == "Qt" || std::isupper(static_cast<unsigned char>(name[1]))); };
        std::set<std::string> flagged;
        for (const auto& it : plan.items)
            for (const std::string* text : {&it.card.contract, &it.goal})
                for (std::size_t at = text->find("::"); at != std::string::npos; at = text->find("::", at + 2)) {
                    std::size_t b = at;
                    while (b > 0 && (std::isalnum(static_cast<unsigned char>((*text)[b - 1])) || (*text)[b - 1] == '_')) --b;
                    const std::string ns = text->substr(b, at - b);
                    if (!ns.empty() && std::isalpha(static_cast<unsigned char>(ns[0])) && declared.count(ns) == 0 && !ofQt(ns) && flagged.insert(ns).second)
                        problems.push_back({"undeclared-name", {it.id}, {ns}, "item '" + it.id + "': the contract uses '" + ns + "::...' but no header in the scaffold declares a namespace or type '" + ns + "': make the header declare it (namespace " + ns + " { ... }), or write the contract without it"});
                }
    }

    // The project's own interface (the "cpp-interface" plan rules): every file a developer writes needs a stub the tests can link against, and some header
    // must say what the stubs implement.
    if (cppInterface) {
        const auto has = [&](const std::string& path) { return std::any_of(plan.scaffold.begin(), plan.scaffold.end(), [&](const PlanFile& f) { return f.path == path; }); };
        const bool header = std::ranges::any_of(plan.scaffold, isProjectHeader, &PlanFile::path);
        if (!header) problems.push_back({"no-header", {}, {}, "the plan's scaffold has no header under include/ or src/: write the project's interface as a header (scaffold: [{\"path\": \"include/NAME/NAME.hpp\", \"content\": \"...\"}]) that declares what the developers implement"});
        for (const auto& it : plan.items) {
            if (!writesCode(workOf(it))) continue;
            for (const auto& f : it.files)
                if (endsWith(f, ".cpp") && f.rfind("src/", 0) == 0 && !has(f))
                    problems.push_back({"stub-missing", {it.id}, {f}, "developer file '" + f + "' has no stub in the scaffold: add {\"path\": \"" + f + "\", \"content\": \"...\"} defining every declared function with a body that returns a neutral value and never throws, so the tester's tests fail against it instead of crashing"});
        }
    }
    return problems;
}

std::string unloadedScript(const Plan& plan, const WorkItem& item)
{
    const auto isScript = [](const std::string& f) { return f.starts_with("src/") && (f.ends_with(".js") || f.ends_with(".mjs")); };
    if (!writesCode(workOf(item)) || !std::ranges::contains(item.files, "index.html") || std::ranges::none_of(item.files, isScript)) return {};
    if (std::ranges::any_of(plan.items, [&](const WorkItem& other) { return other.id != item.id && writesCode(workOf(other)) && std::ranges::contains(other.deps, item.id); })) return {};
    std::string card = item.card.context + "\n" + item.card.contract;
    for (const auto* lines : {&item.card.acceptance, &item.card.notes})
        for (const std::string& line : *lines) card += "\n" + line;
    // A file or another developer's card that names one of its scripts, or a function that one exports, may be what loads it: nothing is said against such a plan.
    static const std::regex exported(R"(\bexport\s+(?:async\s+)?(?:function\*?|class|const|let)\s+(\w+))");
    std::vector<std::string> names;
    for (const std::string& f : item.files)
        if (isScript(f)) names.push_back(f.substr(f.rfind('/') + 1));
    for (const PlanFile& f : plan.scaffold)
        if (isScript(f.path) && std::ranges::contains(item.files, f.path))
            for (std::sregex_iterator it(f.content.begin(), f.content.end(), exported), end; it != end; ++it) names.push_back((*it)[1].str() + "(");
    const auto namesOne = [&](const std::string& text) { return std::ranges::any_of(names, [&](const std::string& name) { return text.contains(name); }); };
    for (const auto* list : {&plan.scaffold, &plan.given, &plan.base})
        if (std::ranges::any_of(*list, [&](const PlanFile& f) { return (f.path == "index.html" || !std::ranges::contains(item.files, f.path)) && namesOne(f.content); })) return {};
    if (std::ranges::any_of(plan.items, [&](const WorkItem& other) { return other.id != item.id && writesCode(workOf(other)) && namesOne(other.card.context + "\n" + other.card.contract); })) return {};
    // "src='./src/a.js'", "loads only ./src/a.js", "a module script, ./src/a.js", "imports start from './src/a.js'"
    static const std::regex said(R"re(\b(src|loads?|loading|script|scripts|imports?|importing|from|runs?)\b([^\n.;:]{0,60}?)[`'"(\s=]\.?/?(src/[\w./-]+\.m?js)\b)re", std::regex::icase);
    static const std::regex byTests(R"(\btests?\b)", std::regex::icase);
    std::set<std::string> loaded;
    bool pageLoads = false;
    for (std::sregex_iterator it(card.begin(), card.end(), said), end; it != end; ++it) {
        const std::string path = (*it)[3].str();
        const std::string_view before = std::string_view{card}.substr(0, static_cast<std::size_t>(it->position(0)));
        std::string_view toPath = std::string_view{card}.substr(0, static_cast<std::size_t>(it->position(3)));
        while (toPath.ends_with('.') || toPath.ends_with('/')) toPath.remove_suffix(1);
        if (deniedAfter(before) || deniedAfter(toPath)) continue;
        std::string word = (*it)[1].str();
        std::ranges::transform(word, word.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        const bool byPage = word == "src" || word.starts_with("load") || word.starts_with("script");
        const std::size_t line = before.find_last_of("\n;"), sentence = before.rfind(". ");
        const std::size_t from = std::max(line == std::string_view::npos ? 0 : line, sentence == std::string_view::npos ? 0 : sentence);
        if (!byPage && std::regex_search(std::string{before.substr(from)}, byTests)) continue;   // what a test imports, the page does not
        loaded.insert(path);
        pageLoads = pageLoads || byPage;
    }
    if (!pageLoads || std::ranges::any_of(item.files, [&](const std::string& f) { return loaded.contains(f); })) return {};
    return *std::ranges::find_if(item.files, isScript);
}

std::string unloadedScriptText(const std::string& script, const std::string& item)
{
    return "'" + item + "' writes " + script + ", and by its card index.html loads other scripts only: the gate refuses a script that the page does not load, whatever the card says, and "
           "tests that use it do not count. Let the page load it (its own module script, or an import from a script the page loads) and say so in the card";
}

PlanProblems checkWebModules(const Plan& plan)
{
    PlanProblems missing;
    for (const auto& item : plan.items) {
        if (!writesCode(workOf(item))) continue;
        for (const auto& file : item.files) {
            if (!file.ends_with(".js") && !file.ends_with(".mjs")) continue;
            const auto holds = [&](const std::vector<PlanFile>& list) { return std::any_of(list.begin(), list.end(), [&](const PlanFile& f) { return f.path == file; }); };
            if (!holds(plan.scaffold) && !holds(plan.base))
                missing.push_back({"stub-missing", {item.id}, {file}, "the plan has no stub for '" + file + "' (item '" + item.id + "'): add a scaffold file block for it that exports every name the tests import, with bodies that do nothing and never throw"});
        }
    }
    const bool page = std::any_of(plan.items.begin(), plan.items.end(), [](const WorkItem& i) {
        return writesCode(workOf(i)) && std::find(i.files.begin(), i.files.end(), "index.html") != i.files.end(); });
    if (!page && std::none_of(plan.base.begin(), plan.base.end(), [](const PlanFile& f) { return f.path == "index.html"; }))
        missing.push_back({"no-page", {}, {"index.html"}, "no developer item writes index.html: it is the page a person opens, and nothing assembles it after the items. Add it to a developer item (with its "
                   "tester item; its tests open it in the browser) that depends on the modules it loads; it loads them, and the harness builds the one-file copy"});
    // A developer item is written with sight of what it depends on only: one that wires modules without depending on their items writes them blind.
    // The page depends on every module's item; any other item on those its card says it imports from.
    const auto reaches = [&](const WorkItem& from, const std::string& id) {
        std::vector<std::string> todo = from.deps;
        for (std::size_t n = 0; n < todo.size(); ++n) {
            if (todo[n] == id) return true;
            for (const auto& i : plan.items) {
                if (i.id != todo[n]) continue;
                for (const auto& d : i.deps)
                    if (std::find(todo.begin(), todo.end(), d) == todo.end()) todo.push_back(d);
            }
        }
        return false;
    };
    for (const auto& item : plan.items) {
        if (!writesCode(workOf(item))) continue;
        const bool wiresAll = std::find(item.files.begin(), item.files.end(), "index.html") != item.files.end();
        const std::string card = item.card.context + "\n" + item.card.contract;
        for (const auto& other : plan.items) {
            if (other.id == item.id || !writesCode(workOf(other))) continue;
            for (const auto& file : other.files) {
                if (!file.ends_with(".js") && !file.ends_with(".mjs")) continue;
                const bool named = card.find("from " + file) != std::string::npos || card.find("from '" + file) != std::string::npos || card.find("from './" + file) != std::string::npos;
                if ((wiresAll || named) && !reaches(item, other.id)) {
                    const bool cycle = reaches(other, item.id);
                    const std::string fix = cycle
                        ? "'" + other.id + "' already depends on '" + item.id + "', so adding it to deps would create a dependency cycle: remove this import and invert the call (pass a callback/data via arguments or state, or import from a lower shared module)"
                        : "add it to deps";
                    missing.push_back({"load-without-dependency", {item.id}, {other.id, file}, "item '" + item.id + "' loads '" + file + "' but does not depend on item '" + other.id + "': " + fix});
                }
            }
        }
    }
    for (const auto& item : plan.items)
        if (const std::string script = unloadedScript(plan, item); !script.empty())
            missing.push_back({"unloaded-script", {item.id}, {script}, unloadedScriptText(script, item.id) + ", or take the file out of the item and the functions only tests call out of its card"});
    std::ranges::move(checkWebScaffoldImports(plan), std::back_inserter(missing));
    return missing;
}

namespace {
/// The rules of `checkWebScaffoldImports`.
enum ScaffoldImportRule { kNoExport, kStubLogic, kImportMissing, kImportWait, kImportName, kPageScript };
constexpr const char* kScaffoldImports[] = {"stub-without-export", "stub-with-logic", "import-of-nothing", "import-without-dependency", "import-of-unknown-name", "page-script-missing"};
}  // namespace

bool ofScaffoldImports(std::string_view rule) { return std::ranges::contains(kScaffoldImports, rule); }

PlanProblems checkWebScaffoldImports(const Plan& plan)
{
    PlanProblems problems;
    std::map<std::string, std::string> scaffoldByPath;
    for (const auto& f : plan.scaffold) scaffoldByPath[f.path] = f.content;
    std::set<std::string> built;   // the existing product's files: there to be imported, not stubs to be judged (and a changed one gains its exports later)
    for (const auto& f : plan.base) { scaffoldByPath[f.path] = f.content; built.insert(f.path); }
    if (const KitManifest* kit = rootKitOf(plan, nullptr))   // the project type's own files (a vendored library) are there in every workspace
        for (const auto& f : kit->files) { scaffoldByPath.emplace(f.path, f.content); built.insert(f.path); }
    std::map<std::string, std::string> ownerByPath;
    for (const auto& it : plan.items)
        if (writesCode(workOf(it)))
            for (const auto& f : it.files) ownerByPath[f] = it.id;
    const auto writer = [&](const std::string& path) {   // whose the file is: whoever writes it puts it right
        const auto at = ownerByPath.find(path);
        return at == ownerByPath.end() ? std::vector<std::string>{} : std::vector{at->second};
    };

    const auto with = [](std::vector<std::string> list, const std::vector<std::string>& more) { list.insert(list.end(), more.begin(), more.end()); return list; };
    const auto exportedNames = [](const std::string& content) {
        std::set<std::string> names;
        static const std::regex declRe{R"(\bexport\s+(?:default\s+)?(?:async\s+)?(?:function\*?|const|let|var|class)\s+([A-Za-z_$][\w$]*))"};
        for (std::sregex_iterator it{content.begin(), content.end(), declRe}, end; it != end; ++it) names.insert((*it)[1]);
        static const std::regex listRe{R"(\bexport\s*\{([^}]+)\})"};
        for (std::sregex_iterator it{content.begin(), content.end(), listRe}, end; it != end; ++it) {
            std::string inner = (*it)[1];
            std::size_t pos = 0;
            while (pos < inner.size()) {
                std::size_t comma = inner.find(',', pos);
                if (comma == std::string::npos) comma = inner.size();
                std::string tok = inner.substr(pos, comma - pos);
                const std::size_t asPos = tok.find(" as ");
                if (asPos != std::string::npos) tok = tok.substr(asPos + 4);
                const auto b = tok.find_first_not_of(" \t\r\n");
                if (b != std::string::npos) {
                    const auto e = tok.find_last_not_of(" \t\r\n");
                    names.insert(tok.substr(b, e - b + 1));
                }
                pos = comma + 1;
            }
        }
        if (content.find("export default") != std::string::npos) names.insert("default");
        return names;
    };

    const auto resolveRel = [](const std::string& fromFile, std::string spec) {
        if (spec.starts_with('/')) spec.erase(0, 1);
        else spec = (std::filesystem::path(fromFile).parent_path() / spec).lexically_normal().generic_string();
        while (spec.starts_with("./")) spec.erase(0, 2);
        return spec;
    };

    static const std::regex esmImportRe{R"(\bimport\s*(?:(\{[^}]*\})|[^'"]*?\s+from\s+|)['"](\.\.?/[^'"]+)['"])"};
    static const std::regex esmNamedFromRe{R"(\bimport\s+[^;'"]*?\{([^}]*)\}[^;'"]*?\bfrom\s+['"](\.\.?/[^'"]+)['"])"};
    static const std::regex dynImportRe{R"(\bimport\s*\(\s*['"](\.\.?/[^'"]+)['"]\s*\))"};
    static const std::regex htmlScriptRe{R"(<script\b[^>]*\bsrc\s*=\s*['"]([^'"]+)['"][^>]*>)", std::regex::icase};

    for (const auto& f : plan.scaffold) {
        if (endsWith(f.path, ".js") || endsWith(f.path, ".mjs")) {
            const auto owner = std::ranges::find_if(plan.items, [&](const WorkItem& it) { return writesCode(workOf(it)) && std::ranges::find(it.files, f.path) != it.files.end(); });
            if (f.content.find("export ") == std::string::npos && f.content.find("export{") == std::string::npos && (owner == plan.items.end() || declaresFunctions(owner->card.contract)))
                problems.push_back({kScaffoldImports[kNoExport], writer(f.path), {f.path}, "scaffold '" + f.path + "' has no export declarations: export every contract symbol as a thin neutral stub"});
            // Structural non-functionality guard (no arbitrary total line cap — scales to any number of exports):
            // refuse imperative control flow, stateful collections, or DOM/RAF runtime wiring inside stubs so intent:new tests fail before implementation.
            static constexpr std::string_view kImplMarkers[] = {
                "for (", "for(", "while (", "while(", "switch (", "switch(",
                "new Map(", "new Set(", "addEventListener(", "requestAnimationFrame("
            };
            // An empty collection is a declared shape, not logic: `new Map()` and `new Set()` are allowed, one that is filled is not.
            static const std::regex emptyCollection{R"(\bnew\s+(?:Map|Set)\(\s*\))"};
            static const std::regex comment{R"((^|[^:'"])//[^\n]*|/\*[\s\S]*?\*/)"};
            const std::string code = std::regex_replace(std::regex_replace(f.content, comment, "$1"),   // a comment that says "for (each) ..." is not a loop
                                                        emptyCollection, "null");
            for (const std::string_view marker : kImplMarkers) {
                if (code.find(marker) != std::string::npos) {
                    problems.push_back({kScaffoldImports[kStubLogic], writer(f.path), {f.path}, "scaffold '" + f.path + "' contains implementation logic ('" + std::string{marker} + "'): keep stubs non-functional (exported declarations with neutral returns only) so intent:new tests fail against the stub"});
                    break;
                }
            }
            // Also catch multi-statement logic crammed into a single exported function (or nested method) body,
            // even if minified onto one line, while allowing factory stubs that return an object literal of trivial 1-statement method stubs.
            std::size_t fnPos = 0;
            while ((fnPos = code.find("export function ", fnPos)) != std::string::npos) {
                const std::size_t open = code.find('{', fnPos);
                if (open == std::string::npos) break;
                std::vector<int> blockSemis{0};
                int maxBlockSemis = 0;
                char quote = 0;
                std::size_t i = open + 1;
                for (; i < code.size() && !blockSemis.empty(); ++i) {
                    const char c = code[i];
                    if (quote != 0) {
                        if (c == '\\') ++i;
                        else if (c == quote) quote = 0;
                    } else if (c == '\'' || c == '"' || c == '`') {
                        quote = c;
                    } else if (c == '{') {
                        blockSemis.push_back(0);
                    } else if (c == '}') {
                        maxBlockSemis = std::max(maxBlockSemis, blockSemis.back());
                        blockSemis.pop_back();
                    } else if (c == ';') {
                        ++blockSemis.back();
                    }
                }
                if (maxBlockSemis > 2) {
                    problems.push_back({kScaffoldImports[kStubLogic], writer(f.path), {f.path, "statements"}, "scaffold '" + f.path + "' has an exported function with " + std::to_string(maxBlockSemis) + " statements: keep stub function bodies trivial (single neutral return) so intent:new tests fail against the stub"});
                    break;
                }
                fnPos = i;
            }
            std::set<std::string> checkedSpecs;
            const auto checkTarget = [&](const std::string& spec, const std::vector<std::string>& named) {
                const std::string resolved = resolveRel(f.path, spec);
                const auto found = scaffoldByPath.find(resolved);
                if (found == scaffoldByPath.end()) {
                    if (checkedSpecs.insert("missing:" + resolved).second)
                        problems.push_back({kScaffoldImports[kImportMissing], writer(f.path), {f.path, resolved}, "scaffold '" + f.path + "' imports '" + spec + "' (resolves to '" + resolved + "'), which is not in plan.scaffold"});
                    return;
                }
                const auto ownIt = ownerByPath.find(f.path);
                const auto tgtIt = ownerByPath.find(resolved);
                if (ownIt != ownerByPath.end() && tgtIt != ownerByPath.end() && ownIt->second != tgtIt->second) {
                    if (!plan.dependencyClosure(ownIt->second).contains(tgtIt->second) && checkedSpecs.insert("dep:" + tgtIt->second).second) {
                        const bool cycle = plan.dependencyClosure(tgtIt->second).contains(ownIt->second);
                        const std::string fix = cycle
                            ? "'" + tgtIt->second + "' already depends on '" + ownIt->second + "', so adding it to deps would create a dependency cycle: remove this import from '" + f.path + "' and invert the call (pass a callback/data via arguments or state, or import from a lower shared module)"
                            : "add '" + tgtIt->second + "' to deps";
                        problems.push_back({kScaffoldImports[kImportWait], {ownIt->second}, {tgtIt->second, resolved},
                                            "item '" + ownIt->second + "' ('" + f.path + "') imports '" + resolved + "' owned by '" + tgtIt->second + "' without depending on it: " + fix});
                    }
                }
                if (!named.empty()) {
                    const auto exports = exportedNames(found->second);
                    if (!exports.empty()) {
                        for (const auto& sym : named) {
                            if (!exports.contains(sym) && !built.contains(resolved) && checkedSpecs.insert("sym:" + resolved + ":" + sym).second)
                                problems.push_back({kScaffoldImports[kImportName], writer(f.path), with({f.path, resolved, sym}, writer(resolved)), "scaffold '" + f.path + "' imports '" + sym + "' from '" + resolved + "', which does not export '" + sym + "'"});
                        }
                    }
                }
            };
            for (std::sregex_iterator it{f.content.begin(), f.content.end(), esmNamedFromRe}, end; it != end; ++it) {
                std::vector<std::string> named;
                std::string inner = (*it)[1];
                std::size_t pos = 0;
                while (pos < inner.size()) {
                    std::size_t comma = inner.find(',', pos);
                    if (comma == std::string::npos) comma = inner.size();
                    std::string tok = inner.substr(pos, comma - pos);
                    const std::size_t asPos = tok.find(" as ");
                    if (asPos != std::string::npos) tok = tok.substr(0, asPos);
                    const auto b = tok.find_first_not_of(" \t\r\n");
                    if (b != std::string::npos) {
                        const auto e = tok.find_last_not_of(" \t\r\n");
                        named.push_back(tok.substr(b, e - b + 1));
                    }
                    pos = comma + 1;
                }
                checkTarget((*it)[2], named);
            }
            for (std::sregex_iterator it{f.content.begin(), f.content.end(), esmImportRe}, end; it != end; ++it)
                checkTarget((*it)[2], {});
            for (std::sregex_iterator it{f.content.begin(), f.content.end(), dynImportRe}, end; it != end; ++it)
                checkTarget((*it)[1], {});
        } else if (endsWith(f.path, ".html")) {
            for (std::sregex_iterator it{f.content.begin(), f.content.end(), htmlScriptRe}, end; it != end; ++it) {
                const std::string src = (*it)[1];
                if (src.starts_with("http://") || src.starts_with("https://") || src.starts_with("data:")) continue;
                const std::string resolved = resolveRel(f.path, src);
                if (!scaffoldByPath.contains(resolved))
                    problems.push_back({kScaffoldImports[kPageScript], writer(f.path), {f.path, resolved}, "scaffold '" + f.path + "' loads script '" + src + "' (resolves to '" + resolved + "'), which is not in plan.scaffold"});
            }
        }
    }
    return problems;
}

std::vector<MissingValue> missingIn(std::string_view reply)
{
    static const std::regex line(R"((?:^|\n)[ \t*-]*MISSING[ \t]*\|[ \t`]*([\w.-]+)[ \t`]*\|[ \t]*([^\n]*[^ \t\r\n]))");
    std::vector<MissingValue> out;
    for (std::cregex_iterator it(reply.data(), reply.data() + reply.size(), line), end; it != end; ++it) out.push_back({(*it)[1], (*it)[2]});
    return out;
}

std::vector<std::string> checkPlanCoversDesign(const Plan& plan, const DesignProjection& design)
{
    std::vector<std::string> problems;
    for (const auto& leaf : design.modules) {
        std::string slug = leaf.id;
        for (char& ch : slug) ch = ch == '.' ? '-' : static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        std::string missing;
        for (const std::string& id : {"test-" + slug, "dev-" + slug})
            if (!plan.find(id)) missing += (missing.empty() ? "" : " and ") + id;
        if (!missing.empty()) problems.push_back("the design's module " + leaf.id + " has no item " + missing + ": write a tester item and a developer item for it");
    }
    return problems;
}

std::vector<std::string> unownedExistingFiles(const Plan& plan, std::string_view finding)
{
    static const std::regex said(R"(no (?:plan )?(?:item|card) (?:edits|owns|writes|modifies|changes) [`'"]?(src/[\w.-]*\w))", std::regex::icase);
    std::vector<std::string> out;
    const std::string text{finding};
    for (std::sregex_iterator it(text.begin(), text.end(), said), end; it != end; ++it) {
        const std::string path = (*it)[1].str();
        const bool exists = std::ranges::find(plan.base, path, &PlanFile::path) != plan.base.end();
        const bool owned = std::ranges::any_of(plan.items, [&](const WorkItem& item) { return std::ranges::find(item.files, path) != item.files.end(); });
        if (exists && !owned && std::ranges::find(out, path) == out.end()) out.push_back(path);
    }
    return out;
}

ModuleProximity matchModuleProximity(std::string_view candidate, const std::vector<std::string>& leafIds)
{
    const auto suffixOf = [](std::string_view raw) {
        std::string s;
        for (const char c : raw)
            if (std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' || c == '_')
                s += (c == '.' || c == '_') ? '-' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        for (const std::string_view p : {"dev-", "test-"})
            if (s.starts_with(p)) { s.erase(0, p.size()); break; }
        if (s.starts_with("app-")) s.erase(0, 4);
        std::string flat;
        for (const char c : s) if (std::isalnum(static_cast<unsigned char>(c))) flat += c;
        return flat;
    };
    const auto stemOf = [](std::string flat) {
        if (flat.size() >= 4 && flat.ends_with("ies")) flat.replace(flat.size() - 3, 3, "y");
        else if (flat.size() >= 4 && flat.ends_with('s') && !flat.ends_with("ss")) flat.pop_back();
        return flat;
    };
    const auto editDist = [](std::string_view a, std::string_view b) {
        std::vector<int> prev(b.size() + 1), cur(b.size() + 1);
        for (std::size_t j = 0; j <= b.size(); ++j) prev[j] = static_cast<int>(j);
        for (std::size_t i = 1; i <= a.size(); ++i) {
            cur[0] = static_cast<int>(i);
            for (std::size_t j = 1; j <= b.size(); ++j) {
                const int cost = a[i - 1] == b[j - 1] ? 0 : 1;
                cur[j] = std::min({prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + cost});
            }
            prev.swap(cur);
        }
        return prev[b.size()];
    };
    const auto slug = [](std::string_view id) {
        std::string s;
        for (const char c : id) s += (c == '.') ? '-' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    };

    const auto lowerClean = [](std::string_view raw) {
        std::string s;
        for (const char c : raw)
            if (std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' || c == '_')
                s += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        for (const std::string_view p : {"dev-", "test-"})
            if (s.starts_with(p)) { s.erase(0, p.size()); break; }
        return s;
    };
    const std::string candLower = lowerClean(candidate);
    std::string candDotted = candLower;
    for (char& c : candDotted) if (c == '-' || c == '_') c = '.';
    const std::string wantFlat = suffixOf(candidate);
    if (wantFlat.empty()) return {};
    const std::string wantStem = stemOf(wantFlat);

    ModuleProximity best;
    int bestRank = 100;   // lower is closer: 0 exact flat, 1 plural stem, 2 1-edit typo, 3 2-edit/containment hint
    for (std::size_t i = 0; i < leafIds.size(); ++i) {
        const std::string haveLower = lowerClean(leafIds[i]);
        // Explicit parent/child hierarchy (e.g. app.page vs app.page.keys) is intentional composition, not a near-duplicate.
        if (haveLower.starts_with(candDotted + ".") || candLower.starts_with(haveLower + ".")) continue;
        const std::string haveFlat = suffixOf(leafIds[i]);
        if (haveFlat.empty()) continue;
        const std::string haveStem = stemOf(haveFlat);
        int rank = 100;
        int dist = 0;
        bool same = false;
        if (wantFlat == haveFlat) { rank = 0; same = true; }
        else if (wantStem == haveStem) { rank = 1; same = true; }
        else {
            dist = editDist(wantFlat, haveFlat);
            const std::size_t shorter = std::min(wantFlat.size(), haveFlat.size());
            if (dist == 1 && shorter >= 5) { rank = 2; same = true; }
            else if ((dist == 2 && shorter >= 5) || (shorter >= 3 && (wantFlat.contains(haveFlat) || haveFlat.contains(wantFlat)))) {
                rank = 3 + dist;
            }
        }
        if (rank < bestRank) {
            bestRank = rank;
            best.existingId = leafIds[i];
            best.index = i;
            best.sameModule = same;
            best.distance = dist;
            best.hint = "close to existing module '" + leafIds[i] + "' (`dev-" + slug(leafIds[i]) + "`): reuse or extend it if they cover the same concern";
        }
    }
    return best;
}

std::vector<std::string> unownedNewModules(const PlanFinding& finding, const std::vector<std::string>& leafIds)
{
    std::vector<std::string> out;
    if (finding.severity != "blocking" || !finding.text.starts_with("unowned:")) return out;
    static const std::regex item(R"(\bdev-app-[a-z0-9_]+(?:-[a-z0-9_]+)*)");
    const std::string said = finding.item + " " + finding.text;
    for (std::sregex_iterator it(said.begin(), said.end(), item), end; it != end; ++it) {
        const std::string slug = it->str().substr(4);   // app-<name>
        if (matchModuleProximity(slug, leafIds).sameModule) continue;
        std::string id = slug;
        id[3] = '.';
        if (std::ranges::find(out, id) == out.end()) out.push_back(id);
    }
    return out;
}

std::string contradictedExample(std::string_view cardText, const std::vector<std::string>& examples)
{
    // `call(args)`, then a word or sign that states its value, then the value: a number, a quoted string, or a word such as true or null.
    static const std::regex stated(R"(([A-Za-z_][\w.]*\([^()\n]*\))\s*(?:is|=+|=>|->|returns|gives|yields)\s+(-?\d+(?:\.\d+)?|'[^'\n]*'|"[^"\n]*"|true\b|false\b|null\b))");
    const auto values = [](std::string_view text) {
        std::vector<std::pair<std::string, std::string>> out;
        const std::string s{text};
        for (std::sregex_iterator it(s.begin(), s.end(), stated), end; it != end; ++it) {
            std::string call = (*it)[1].str(), value = (*it)[2].str();
            std::erase(call, ' ');
            if (value.size() > 1 && value.front() == '"') value = "'" + value.substr(1, value.size() - 2) + "'";
            out.emplace_back(std::move(call), std::move(value));
        }
        return out;
    };
    const auto said = values(cardText);
    for (const std::string& example : examples)
        for (const auto& [call, value] : values(example))
            for (const auto& [other, given] : said)
                if (other == call && given != value) return "the card says " + call + " is " + given + ", but its worked example says it is " + value;
    return {};
}

bool declaresFunctions(std::string_view contract) { return !contractNames(contract).declared.empty(); }

bool requestNames(std::string_view request, std::string_view signature)
{
    const std::string name{signature.substr(0, signature.find('('))};
    if (name.empty()) return false;
    const auto word = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_'; };
    const bool compound = std::ranges::any_of(name.substr(1), [](char c) { return c == '_' || std::isupper(static_cast<unsigned char>(c)) != 0; });
    for (std::size_t at = request.find(name); at != std::string_view::npos; at = request.find(name, at + 1)) {
        const std::size_t end = at + name.size();
        if ((at > 0 && word(request[at - 1])) || (end < request.size() && word(request[end]))) continue;
        if (compound || (end < request.size() && request[end] == '(') || (at > 0 && request[at - 1] == '`' && end < request.size() && request[end] == '`')) return true;
    }
    return false;
}

namespace {

/// The finding a `FINDING | ...` line states; nullopt when it names nothing to judge. A line with a column missing, or with a severity that is none of the
/// three, is judged all the same: the severity is taken from wherever it stands, and is `major` when the reviewer gave another.
std::optional<PlanFinding> findingIn(std::string_view line)
{
    const auto parts = splitBars(line, 5);
    if (parts.size() < 2) return std::nullopt;
    const auto severity = [&](std::size_t field) {
        if (field >= parts.size()) return std::string{};
        std::string word = parts[field].substr(0, parts[field].find(':'));
        std::erase_if(word, [](char c) { return c == '*' || c == '`'; });
        for (char& c : word) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return word == "blocking" || word == "major" || word == "minor" ? word : std::string{};
    };
    const auto joined = [&](std::size_t field) { return parts[field].contains(':'); };
    // The category vocabulary only disambiguates missing versus transposed fields. The usual order still accepts novel categories.
    const auto knownCategory = [](std::string_view field) {
        constexpr std::string_view categories[] = {"coverage", "interface", "domain", "composition", "example", "testability", "brief-errata", "polish", "edge-case", "observability"};
        return std::ranges::find(categories, field) != std::ranges::end(categories);
    };
    const auto namedItem = [](std::string_view field) {
        return !field.empty() && std::ranges::all_of(field, [](char c) {
            return std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || c == '.';
        });
    };
    const auto roleItem = [&](std::string_view field) {
        return namedItem(field) && (field.starts_with("dev-") || field.starts_with("test-") || field.starts_with("int-") || field == "brief" || field == "design-brief.md");
    };
    const auto categoryAndItem = [&](std::size_t category, std::size_t item) {
        return parts.size() > item && namedItem(parts[item]) && (knownCategory(parts[category]) || (!roleItem(parts[category]) && roleItem(parts[item])));
    };
    const auto tail = [&](std::size_t field) {
        auto fields = splitBars(line, field + 1);
        return fields.size() > field ? std::move(fields.back()) : std::string{};
    };
    PlanFinding out;
    std::size_t graded = 0;
    std::size_t textFrom = 0;
    // A severity-like label in the payload must not displace a severity already present in a shortened row.
    const bool earlierSeverity = !severity(1).empty() || !severity(2).empty();
    const bool omittedCategory = parts.size() > 2 && roleItem(parts[1]) && !severity(2).empty();
    if (!severity(3).empty() && !omittedCategory && (!joined(3) || !earlierSeverity)) {
        graded = 3; textFrom = 4;
        out.category = parts[1]; out.item = parts[2];
    } else if (!severity(1).empty()) {
        graded = 1; textFrom = 2;
        if (!joined(1) && categoryAndItem(2, 3)) { out.category = parts[2]; out.item = parts[3]; textFrom = 4; }
        else if (!joined(1) && parts.size() >= 4 && namedItem(parts[2]) && !knownCategory(parts[2])) { out.item = parts[2]; textFrom = 3; }
    } else if (!severity(2).empty()) {
        graded = 2; textFrom = 3;
        if (!joined(2) && categoryAndItem(1, 3)) { out.category = parts[1]; out.item = parts[3]; textFrom = 4; }
        else out.item = parts[1];
    } else if (parts.size() == 5 || categoryAndItem(1, 2)) {
        out.category = parts[1]; out.item = parts[2];
        out.severity = "major"; textFrom = 3;   // an omitted or unrecognised severity cannot erase the finding
    } else return std::nullopt;
    if (graded != 0) out.severity = severity(graded);
    if (graded != 0 && joined(graded)) {
        // A reviewer may put the severity and its description in one column. Remove only their separator and any unmatched markup around the severity.
        const std::string combined = tail(graded);
        const auto colon = combined.find(':');
        const std::string_view label = std::string_view{combined}.substr(0, colon);
        const std::string_view marks = label.substr(0, label.find_first_not_of("*`"));
        std::string_view rest = std::string_view{combined}.substr(colon + 1);
        if (!marks.empty() && !label.ends_with(marks) && rest.starts_with(marks)) rest.remove_prefix(marks.size());
        out.text = trimRowField(rest);
    } else out.text = tail(textFrom);
    out.id = takeFindingId(out.text);   // an earlier finding, said again by its id
    if (out.text.find_first_not_of(" |") == std::string::npos) return std::nullopt;
    return out;
}

}  // namespace

PlanReply readPlanReply(std::string_view reply)
{
    PlanReply out;
    std::string said;
    std::optional<std::size_t> above;    // the finding the last FINDING line stated
    std::vector<std::string> edits;      // the REPLACE lines since then, as written
    bool endsInEdit = false;             // whether the reply's last line so far is an edit
    // The edits between two findings are the brief's: they go to the one above when it is on the brief, else to the one below when that is, else above.
    const auto attach = [&](std::optional<std::size_t> below) {
        static const std::regex pointsUp(R"(REPLACE`? lines? above)", std::regex::icase);
        const bool isBelow = below && onBrief(out.findings[*below]) && (!above || !onBrief(out.findings[*above]) || std::regex_search(out.findings[*below].text, pointsUp));
        const auto to = isBelow ? below : above;
        for (std::string& line : edits) {
            if (to) out.findings[*to].replaces.push_back(line.substr(line.find('|') + 1));
            else out.dropped.push_back(std::move(line));
        }
        edits.clear();
    };
    std::istringstream in{std::string{reply}};
    for (std::string line; std::getline(in, line);) {
        const auto b = line.find_first_not_of(" \t`*-");
        if (b == std::string::npos) continue;
        line.erase(0, b);
        endsInEdit = false;
        if (line.starts_with("VERDICT:")) {
            std::string v = line.substr(8);
            const auto vb = v.find_first_not_of(" \t*");
            if (vb != std::string::npos) v = v.substr(vb, v.find_first_of(" \t\r(.*", vb) - vb);
            if (v == "accept" || v == "revise") said = v;
        } else if (isEmptyFindingHeader(line)) {
            continue;
        } else if (line.starts_with("FINDING")) {
            auto finding = findingIn(line);
            std::optional<std::size_t> below;
            if (finding) {
                out.findings.push_back(std::move(*finding));
                below = out.findings.size() - 1;
            } else out.dropped.push_back(line);
            attach(below);
            above = below;
        } else if (line.starts_with("PRIOR") && line.find_first_not_of(" *`", 5) == line.find('|')) {
            auto answers = answersIn(line);
            if (answers.empty()) out.dropped.push_back(line);
            std::ranges::move(answers, std::back_inserter(out.answers));
        } else if (line.starts_with("REPLACE") && line.find_first_not_of(" *`", 7) == line.find('|')) {
            const std::size_t old = line.find('|'), bar = old == std::string::npos ? old : line.find('|', old + 1);
            endsInEdit = bar != std::string::npos && line.find_first_not_of(" \t\r", bar + 1) != std::string::npos;
            (endsInEdit ? edits : out.dropped).push_back(line);
        }
    }
    if (endsInEdit && said.empty()) {   // the reply was cut off in it, so its new words may be half of what was meant
        out.dropped.push_back(std::move(edits.back()));
        edits.pop_back();
    }
    attach(std::nullopt);
    out.concluded = !said.empty();
    if (std::ranges::any_of(out.findings, [](const PlanFinding& f) { return f.needsWork(); })) out.verdict = "revise";
    else if (!said.empty()) out.verdict = said;
    return out;
}

std::set<std::string> findingNames(std::string_view text)
{
    std::set<std::string> out;
    for (std::size_t open = text.find('`'); open != std::string_view::npos;) {
        const std::size_t close = text.find('`', open + 1);
        if (close == std::string_view::npos) break;
        std::string name;
        for (const char c : text.substr(open + 1, close - open - 1)) {
            if (c == '(' || c == ' ' || c == '=') break;
            name += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        if (name.size() > 2) out.insert(std::move(name));
        open = text.find('`', close + 1);
    }
    return out;
}

bool sameTopic(const std::set<std::string>& a, const std::set<std::string>& b)
{
    std::size_t shared = 0;
    for (const auto& name : a) shared += b.count(name);
    return shared >= 2 && shared * 2 >= std::min(a.size(), b.size()) && shared * 3 >= std::max(a.size(), b.size());
}

bool cardSays(const Plan& plan, const std::string& id, std::string_view quoted)
{
    const WorkItem* item = plan.find(id);
    if (!item) return false;
    const WorkCard& card = item->card;
    const auto holds = [&](const std::string& text) { return text.contains(quoted); };
    return holds(card.context) || holds(card.contract) || std::ranges::any_of(card.acceptance, holds) || std::ranges::any_of(card.notes, holds) ||
           std::ranges::any_of(card.examples, holds);
}

std::set<std::string> quotesIn(const std::string& text)
{
    std::set<std::string> quotes;
    for (const char mark : {'`', '"'})
        for (std::size_t open = text.find(mark); open != std::string::npos;) {
            const std::size_t close = text.find(mark, open + 1);
            if (close == std::string::npos) break;
            if (close - open > 3) quotes.insert(text.substr(open + 1, close - open - 1));
            open = text.find(mark, close + 1);
        }
    return quotes;
}

bool standsIn(const PlanFinding& finding, const Plan& judged, const Plan& earlier)
{
    bool found = false;
    for (const std::string& quoted : quotesIn(finding.text))
        for (const WorkItem& item : judged.items) {
            if (!cardSays(judged, item.id, quoted)) continue;
            if (!cardSays(earlier, item.id, quoted)) return false;
            found = true;
        }
    if (found) return true;
    const auto sameCard = [&](const WorkItem& a, const WorkItem& b) {
        if (a.goal != b.goal || a.files != b.files || a.deps != b.deps || a.gate.tests != b.gate.tests ||
            a.card.context != b.card.context || a.card.contract != b.card.contract || a.card.acceptance != b.card.acceptance ||
            a.card.include != b.card.include || a.card.notes != b.card.notes || a.card.examples != b.card.examples)
            return false;
        const auto stubOf = [](const Plan& p, const std::string& path) -> std::string_view {
            const auto at = std::ranges::find(p.scaffold, path, &PlanFile::path);
            return at == p.scaffold.end() ? std::string_view{} : std::string_view{at->content};
        };
        for (const std::string& path : a.files)
            if (stubOf(judged, path) != stubOf(earlier, path)) return false;
        return true;
    };
    std::vector<const WorkItem*> targets;
    if (const WorkItem* exact = judged.find(finding.item)) targets.push_back(exact);
    else if (!finding.item.empty()) {
        for (const WorkItem& item : judged.items)
            if (finding.item.contains(item.id)) targets.push_back(&item);
    }
    if (targets.empty()) return false;
    for (const WorkItem* target : targets) {
        const WorkItem* was = earlier.find(target->id);
        if (!was || !sameCard(*target, *was)) return false;
    }
    for (const WorkItem& other : judged.items) {
        if (std::ranges::contains(targets, &other) || !finding.text.contains(other.id)) continue;
        const WorkItem* otherWas = earlier.find(other.id);
        if (!otherWas || !sameCard(other, *otherWas)) return false;
    }
    return true;
}

std::vector<std::string> carryUnfaulted(Plan& plan, const Plan& later, const std::vector<PlanFinding>& findings)
{
    const auto part = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '-'; };
    const auto says = [&](std::string_view text, std::string_view name) {   // `name` as a whole word; a full stop may end a sentence
        for (auto at = text.find(name); at != std::string_view::npos; at = text.find(name, at + 1)) {
            const std::size_t end = at + name.size();
            if ((at == 0 || (!part(text[at - 1]) && text[at - 1] != '.')) && (end == text.size() || (!part(text[end]) && !(text[end] == '.' && end + 1 < text.size() && part(text[end + 1])))))
                return true;
        }
        return false;
    };
    std::set<std::string> faulted;
    for (const PlanFinding& finding : findings) {
        if (!finding.needsWork()) continue;
        bool named = false;
        for (const WorkItem& item : later.items) {
            std::string module = item.id.substr(item.id.find('-') + 1);
            std::ranges::replace(module, '-', '.');
            const auto inText = [&](const std::string& file) { return says(finding.text, file) || says(finding.text, std::filesystem::path{file}.filename().string()); };
            if (finding.item != item.id && !says(finding.text, item.id) && !(module.contains('.') && says(finding.text, module)) && !std::ranges::any_of(item.files, inText))
                continue;
            faulted.insert(item.id);
            named = true;
        }
        if (!named) return {};   // it may be about any of them
    }
    std::map<std::string, std::string> group;   // item id -> the id that stands for those that share a test file with it
    const std::function<std::string(const std::string&)> root = [&](const std::string& id) { return group[id] == id ? id : root(group[id]); };
    std::map<std::string, std::string> testedBy;
    for (const WorkItem& item : plan.items) group[item.id] = item.id;
    for (const WorkItem& item : plan.items)
        for (const std::string& test : item.gate.tests)
            if (const auto [at, first] = testedBy.try_emplace(test, item.id); !first) group[root(item.id)] = root(at->second);
    const auto stubs = [](const Plan& of, const WorkItem& item) {
        std::map<std::string, std::string> out;
        for (const PlanFile& file : of.scaffold)
            if (std::ranges::contains(item.files, file.path)) out[file.path] = file.content;
        return out;
    };
    std::set<std::string> changed, held;
    for (const WorkItem& was : plan.items) {
        const WorkItem* is = later.find(was.id);
        if (!is || faulted.contains(was.id) || is->card.contract != was.card.contract || is->files != was.files || is->deps != was.deps || is->gate.tests != was.gate.tests ||
            is->card.include != was.card.include || is->region != was.region || is->kit != was.kit || stubs(later, *is) != stubs(plan, was)) {
            held.insert(root(was.id));
            continue;
        }
        const WorkCard &a = was.card, &b = is->card;
        if (a.context != b.context || a.acceptance != b.acceptance || a.notes != b.notes || a.examples != b.examples || was.goal != is->goal || was.title != is->title)
            changed.insert(root(was.id));
    }
    std::vector<std::string> taken;
    for (WorkItem& item : plan.items) {
        const std::string of = root(item.id);
        if (!changed.contains(of) || held.contains(of)) continue;
        item = *later.find(item.id);
        taken.push_back(item.id);
    }
    return taken;
}

std::vector<std::string> mendScaffoldImports(Plan& plan, Canvas* transactions)
{
    Canvas local;
    Canvas& canvas = transactions ? *transactions : local;
    const auto owner = [&](const std::string& path) -> const WorkItem* {
        for (const auto& item : plan.items)
            if (writesCode(workOf(item)) && std::ranges::find(item.files, path) != item.files.end()) return &item;
        return nullptr;
    };
    std::vector<std::string> made;
    for (const PlanFile& file : plan.scaffold) {
        const WorkItem* from = owner(file.path);
        if (!from) continue;
        const KitManifest* kit = builtinKits().find(from->kit.empty() ? plan.kit : from->kit);
        if (!kit) continue;
        const std::string fromId = from->id, content = file.content;
        for (const ImportLine& line : importsOf(*kit, file.path, content)) {
            const auto path = std::ranges::find_if(line.paths, [&](const std::string& p) { return owner(p) != nullptr; });
            if (path == line.paths.end()) continue;
            const WorkItem* to = owner(*path);
            if (to->id == fromId) continue;
            const std::string toId = to->id, contract = to->card.contract;
            const auto waits = plan.dependencyClosure(fromId), back = plan.dependencyClosure(toId);
            if (std::ranges::find(waits, toId) == waits.end() && std::ranges::find(back, fromId) == back.end())
                for (auto& item : plan.items)
                    if (item.id == fromId) { item.deps.push_back(toId); made.push_back("'" + fromId + "' imports " + *path + ": it waits for '" + toId + "'"); }
            const auto stub = std::ranges::find(plan.scaffold, *path, &PlanFile::path);
            if (stub == plan.scaffold.end()) continue;
            std::vector<std::string> added;
            const std::string stubs = promisedStubs(*kit, *path, stub->content, contract, line.names, added);
            if (stubs.empty()) continue;
            if (!canvas.has(*path)) canvas.addFile(*path, stub->content);
            if (!appendStubs(canvas, *path, stubs)) continue;
            stub->content = canvas.text(*path);
            for (const auto& name : added) made.push_back("the stub " + *path + " exports '" + name + "', which its contract states");
        }
    }
    return made;
}

bool sameMatter(const std::string& a, const std::string& b)
{
    const auto namesIn = [](const std::string& text) {
        auto names = findingNames(text);
        std::erase_if(names, [](const std::string& name) { return name.starts_with("dev-") || name.starts_with("test-"); });
        return names;
    };
    const auto inA = namesIn(a), inB = namesIn(b);
    return sameTopic(inA, inB) || (inA == inB && unsaidPoints("- " + a, "- " + b).empty());
}

bool onBrief(const PlanFinding& finding)
{
    std::string item;
    for (const char c : finding.item)
        if (std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_') item += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return finding.category == "brief-errata" || item == "brief" || item == "designbrief" || item == "designbriefmd";
}

bool PlanFinding::saysGateCannotPass() const
{
    static const std::regex said(R"(\b(?:can(?:not|'t| not| never)|could (?:not|never)|never|unable to|impossible to)\s+(?:\w+\s+){0,2}?pass(?:es)?\b)", std::regex::icase);
    static const std::regex judged(R"(\b(?:gates?|tests?)\b)", std::regex::icase);
    // "that line cannot hold when this item runs": said of a check's place in the order, never of what a thing has room for.
    static const std::regex held(R"(\b(?:can(?:not|'t| not| never)|could (?:not|never))\s+hold\b(?=\s*(?:[.,;:]|$|(?:when|while|until|before|at|as|because)\b)))", std::regex::icase);
    static const std::regex checked(R"(\b(?:gates?|tests?|acceptance)\b)", std::regex::icase);
    if ((std::regex_search(text, said) && std::regex_search(text, judged)) || (std::regex_search(text, held) && std::regex_search(text, checked))) return true;
    static const std::regex both(R"(\bcan(?:not|'t| not)\s+both\s+(?:be\s+met|hold|pass|be\s+satisfied)\b)", std::regex::icase);
    if (std::regex_search(text, both)) return true;
    static const std::regex fatal(R"(\b(?:throws|TypeError|ReferenceError|SyntaxError|fails?\s+(?:the\s+|its\s+|every\s+|all\s+)?(?:tests?|gates?)|contradicts)\b)", std::regex::icase);
    for (std::sregex_iterator it(text.begin(), text.end(), fatal), end; it != end; ++it)
        if (!deniedAfter(std::string_view{text}.substr(0, static_cast<std::size_t>(it->position())))) return true;
    return false;
}

std::vector<std::string> filesUsed(const std::filesystem::path& root, const std::string& path, const std::vector<std::string>& files)
{
    std::vector<std::string> used{path};
    for (std::size_t i = 0; i < used.size(); ++i) {
        const std::string text = files::slurp(root / used[i]);
        for (const std::string& file : files)
            if (!std::ranges::contains(used, file) && text.contains(std::filesystem::path{file}.filename().string())) used.push_back(file);
    }
    used.erase(used.begin());
    return used;
}

}  // namespace sub0squad
