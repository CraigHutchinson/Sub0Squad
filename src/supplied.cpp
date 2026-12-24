#include "sub0squad/supplied.hpp"

#include "sub0canvas/names.hpp"
#include "sub0squad/division.hpp"
#include "text_util.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <format>
#include <mutex>
#include <regex>

namespace sub0squad {

namespace {

/// Where a script or a Python file writes a name as code, read from its syntax tree (`sub0canvas::usesOf`, `declarationsOf`): a name in a comment, a
/// string, a regular expression or a path is not written there, and nothing has to guess where those start (calc-haiku-4: a quote inside the regular
/// expression `/http:\/\/[^\s'"]+\s/` was taken for a string's start, and `'src/app-page.js'` after it was read as `page.js`).
class CodeNames
{
public:
    /// One place the name is written.
    struct Site
    {
        std::size_t at = 0;       ///< its byte offset in the text
        bool qualified = false;   ///< written after something (`x.name`, `(await import(...)).name`): a member, not the name itself
        bool import = false;      ///< in an import
    };

    CodeNames(std::string_view path, std::string_view text) : path_{path}, text_{text}, decls_{sub0canvas::declarationsOf(path, text)}
    {
        starts_.push_back(text.starts_with("\xef\xbb\xbf") ? 3 : 0);   // the tree is read without a byte-order mark
        for (std::size_t at = 0; at < text.size(); ++at)
            if (text[at] == '\n') starts_.push_back(at + 1);
    }

    /// Every place `name` is written as code, in file order: its uses, and the names of the declarations it is.
    [[nodiscard]] const std::vector<Site>& of(const std::string& name)
    {
        if (const auto it = sites_.find(name); it != sites_.end()) return it->second;
        std::vector<Site> out;
        const auto put = [&](int line, std::size_t column, bool qualified, bool import) {
            if (line < 1 || static_cast<std::size_t>(line) > starts_.size()) return;
            const std::size_t at = starts_[static_cast<std::size_t>(line - 1)] + column;
            if (text_.compare(at, name.size(), name) != 0 || std::ranges::any_of(out, [&](const Site& s) { return s.at == at; })) return;
            out.push_back({at, qualified, import});
        };
        for (const sub0canvas::NameUse& use : sub0canvas::usesOf(path_, text_, name).sites)
            put(use.line, static_cast<std::size_t>(std::max(use.column - 1, 0)), !use.qualifier.empty(), use.kind == sub0canvas::NameUse::Kind::import);
        // A declaration's own name is not a use of it, so it is found on its line: the first place the line writes it as a word.
        for (const sub0canvas::Declaration& d : decls_) {
            if (d.name != name || d.nameLine < 1 || static_cast<std::size_t>(d.nameLine) > starts_.size()) continue;
            const std::size_t from = starts_[static_cast<std::size_t>(d.nameLine - 1)];
            const std::string_view line = text_.substr(from, text_.find('\n', from) - from);
            for (std::size_t at = line.find(name); at != std::string_view::npos; at = line.find(name, at + 1))
                if ((at == 0 || !word(line[at - 1])) && (at + name.size() >= line.size() || !word(line[at + name.size()]))) {
                    put(d.nameLine, at, false, false);
                    break;
                }
        }
        std::ranges::sort(out, {}, &Site::at);
        return sites_.emplace(name, std::move(out)).first->second;
    }

    /// Whether `name` is written as code at `at`.
    [[nodiscard]] bool writes(const std::string& name, std::size_t at) { return std::ranges::any_of(of(name), [&](const Site& s) { return s.at == at; }); }

    /// The member read on what ends at `end` (`.name` or `?.name`, spaces allowed), and where that name starts; "" when none is.
    [[nodiscard]] std::pair<std::string, std::size_t> memberAfter(std::size_t end) const
    {
        std::size_t at = text_.find_first_not_of(" \t\r\n", end);
        if (at == std::string_view::npos) return {};
        if (text_.compare(at, 2, "?.") == 0) ++at;
        if (text_[at] != '.' || text_.compare(at, 3, "...") == 0) return {};
        at = text_.find_first_not_of(" \t\r\n", at + 1);
        std::size_t stop = at;
        while (stop < text_.size() && word(text_[stop])) ++stop;
        if (at == std::string_view::npos || stop == at || std::isdigit(static_cast<unsigned char>(text_[at]))) return {};
        return {std::string{text_.substr(at, stop - at)}, at};
    }

private:
    [[nodiscard]] static bool word(char c) { return c == '_' || c == '$' || std::isalnum(static_cast<unsigned char>(c)) || static_cast<unsigned char>(c) >= 0x80; }

    std::string path_;
    std::string_view text_;
    std::vector<sub0canvas::Declaration> decls_;
    std::vector<std::size_t> starts_;   // where each line starts
    std::map<std::string, std::vector<Site>> sites_;
};

enum class Lang { script, python, native, other };

[[nodiscard]] Lang langOf(std::string_view path)
{
    for (std::string_view ext : {".js", ".mjs", ".cjs", ".ts"})
        if (path.ends_with(ext)) return Lang::script;
    if (path.ends_with(".py")) return Lang::python;
    for (std::string_view ext : {".hpp", ".h", ".hh", ".cpp", ".cc", ".c"})
        if (path.ends_with(ext)) return Lang::native;
    return Lang::other;
}

/// The opening comment of `text`, as one paragraph: `//`, `///` or `#` lines, a `/* */` block or a Python docstring, after a `#!` line or `#pragma once`.
[[nodiscard]] std::string openingComment(const std::string& text, Lang lang)
{
    std::string out;
    const auto add = [&](std::string line) {
        line = text::trimmed(line);
        if (line.empty()) return;
        out += (out.empty() ? "" : " ") + line;
    };
    const auto lines = text::linesOf(text);
    std::size_t i = 0;
    while (i < lines.size() && (lines[i].starts_with("#!") || text::trimmed(lines[i]) == "#pragma once" || text::trimmed(lines[i]).empty())) ++i;
    if (i >= lines.size()) return out;
    const std::string first = text::trimmed(lines[i]);
    if (lang == Lang::python && (first.starts_with("\"\"\"") || first.starts_with("'''"))) {
        const std::string quote = first.substr(0, 3);
        std::string body = first.substr(3);
        for (++i; !body.contains(quote) && i < lines.size(); ++i) body += "\n" + lines[i];
        body = body.substr(0, body.find(quote));
        for (const auto& l : text::linesOf(body)) add(l);
        return out;
    }
    if (first.starts_with("/*")) {
        std::string body = first.substr(first.starts_with("/**") ? 3 : 2);
        for (++i; !body.contains("*/") && i < lines.size(); ++i) body += "\n" + lines[i];
        body = body.substr(0, body.find("*/"));
        for (auto l : text::linesOf(body)) {
            l = text::trimmed(l);
            if (l.starts_with('*')) l.erase(0, 1);
            add(l);
        }
        return out;
    }
    const std::string_view mark = lang == Lang::python || lang == Lang::other ? "#" : "//";
    for (; i < lines.size(); ++i) {
        std::string l = text::trimmed(lines[i]);
        if (!l.starts_with(mark) || l.starts_with("#!")) break;
        while (l.starts_with('/') || (mark == "#" && l.starts_with('#'))) l.erase(0, 1);
        add(l);
    }
    return out;
}

/// What a declaration's signature says about its parameters: the text from its first `(` to the matching `)`, "" for a value.
[[nodiscard]] std::string parametersOf(const std::string& signature)
{
    const auto open = signature.find('(');
    if (open == std::string::npos) return {};
    int depth = 0;
    for (std::size_t i = open; i < signature.size(); ++i) {
        if (signature[i] == '(' || signature[i] == '{' || signature[i] == '[') ++depth;
        else if ((signature[i] == ')' || signature[i] == '}' || signature[i] == ']') && --depth == 0) return signature.substr(open, i - open + 1);
    }
    return signature.substr(open);
}

/// The lines `first`..`last` (1-based, inclusive) of `text`.
[[nodiscard]] std::string linesBetween(const std::vector<std::string>& lines, int first, int last)
{
    std::string out;
    for (int n = std::max(first, 1); n <= last && n <= static_cast<int>(lines.size()); ++n) out += lines[static_cast<std::size_t>(n - 1)] + "\n";
    return out;
}

/// The names an object literal's text (`{ a, b: 1, ...c(d) }`) gives at its top level, and the functions it spreads.
void literalKeys(std::string_view body, std::vector<std::string>& keys, std::vector<std::string>& spreads)
{
    int depth = 0;
    std::string part;
    const auto take = [&] {
        std::string p = text::trimmed(part);
        part.clear();
        if (p.empty()) return;
        static const std::regex spread{R"(^\.\.\.\s*([A-Za-z_$][\w$]*)\s*\()"}, key{R"(^(?:get\s+|set\s+|async\s+)?([A-Za-z_$][\w$]*))"};
        std::smatch m;
        if (std::regex_search(p, m, spread)) spreads.push_back(m[1]);
        else if (std::regex_search(p, m, key)) keys.push_back(m[1]);
    };
    for (const char c : body) {
        if (c == '(' || c == '{' || c == '[') ++depth;
        else if (c == ')' || c == '}' || c == ']') --depth;
        if (c == ',' && depth == 0) take();
        else part += c;
    }
    take();
}

/// The text inside the braces that open at `at` (which holds `{`), without them.
[[nodiscard]] std::string bracedAt(std::string_view text, std::size_t at)
{
    int depth = 0;
    for (std::size_t i = at; i < text.size(); ++i) {
        if (text[i] == '{') ++depth;
        else if (text[i] == '}' && --depth == 0) return std::string{text.substr(at + 1, i - at - 1)};
    }
    return {};
}

struct ScriptRead
{
    std::vector<sub0canvas::Declaration> decls;
    std::vector<std::string> lines;
};

/// The members of what the function `fn` (a declaration of the file) returns: a returned object literal's keys (a spread of another function of the file
/// gives that one's), or, for a returned local, every member assigned to it and every key of the literal it starts as.
[[nodiscard]] std::vector<SuppliedMember> returnedMembers(const ScriptRead& file, const sub0canvas::Declaration& fn, int hops = 0)
{
    std::vector<SuppliedMember> out;
    if (hops > 4) return out;
    const std::string body = linesBetween(file.lines, fn.first, fn.last);
    const auto member = [&](const std::string& name) {
        if (std::ranges::any_of(out, [&](const SuppliedMember& m) { return m.name == name; })) return;
        SuppliedMember m{name, {}, {}, {}};
        const std::string inner = fn.qualifiedName + "." + name;
        for (const auto& d : file.decls)
            if (d.qualifiedName == inner) { m.signature = parametersOf(d.signature); m.summary = d.summary; }
        // A returned object whose own members are declared (an object literal of functions): what a caller may read on it.
        for (const auto& d : file.decls)
            if (d.qualifiedName.starts_with(inner + ".") && !d.qualifiedName.substr(inner.size() + 1).contains('.') && !d.name.contains('('))
                m.returns.push_back({d.name, parametersOf(d.signature), d.summary});
        out.push_back(std::move(m));
    };
    // The function's own last `return` (not one of a function inside it): the object it gives.
    std::size_t objectAt = std::string::npos;
    std::string last;
    {
        const std::string params = parametersOf(fn.signature);
        std::size_t at = body.find('{', params.empty() ? 0 : body.find(params) + params.size());
        int depth = 0;
        for (; at < body.size(); ++at) {
            const char c = body[at];
            if (c == '/' && at + 1 < body.size() && (body[at + 1] == '/' || body[at + 1] == '*')) {   // a comment: its quotes and braces are prose
                const std::size_t close = body[at + 1] == '/' ? body.find('\n', at) : body.find("*/", at + 2);
                if (close == std::string::npos) break;
                at = close;
                continue;
            }
            if (c == '\'' || c == '"' || c == '`') {   // a string: its braces are not the code's
                for (++at; at < body.size() && body[at] != c; ++at)
                    if (body[at] == '\\') ++at;
                continue;
            }
            if (c == '{') ++depth;
            else if (c == '}' && --depth == 0) break;
            else if (depth == 1 && body.compare(at, 6, "return") == 0 && (at == 0 || !std::isalnum(static_cast<unsigned char>(body[at - 1])))) {
                std::size_t from = body.find_first_not_of(" \t\n", at + 6);
                if (from == std::string::npos) break;
                objectAt = std::string::npos;
                last.clear();
                if (body[from] == '{') objectAt = from;
                else {
                    static const std::regex name{R"(^([A-Za-z_$][\w$]*)\s*;)"};
                    std::smatch m;
                    const std::string rest = body.substr(from, 64);
                    if (std::regex_search(rest, m, name)) last = m[1];
                }
            }
        }
    }
    if (objectAt != std::string::npos) {
        std::vector<std::string> keys, spreads;
        literalKeys(bracedAt(body, objectAt), keys, spreads);
        for (const auto& k : keys) member(k);
        for (const auto& s : spreads)
            for (const auto& d : file.decls)
                if (d.qualifiedName == s)
                    for (auto& m : returnedMembers(file, d, hops + 1)) out.push_back(std::move(m));
        return out;
    }
    if (last.empty()) return out;
    std::smatch named;
    const std::regex starts{"\\b(?:const|let|var)\\s+" + last + "\\s*=\\s*\\{"}, assigned{"\\b" + last + "\\.([A-Za-z_$][\\w$]*)\\s*=[^=]"};
    if (std::regex_search(body, named, starts)) {
        std::vector<std::string> keys, spreads;
        literalKeys(bracedAt(body, static_cast<std::size_t>(named.position() + named.length() - 1)), keys, spreads);
        for (const auto& k : keys) member(k);
    }
    for (std::sregex_iterator it{body.begin(), body.end(), assigned}, end; it != end; ++it) {
        const std::string name = (*it)[1];
        if (std::ranges::any_of(out, [&](const SuppliedMember& m) { return m.name == name; })) continue;
        SuppliedMember m{name, {}, {}, {}};
        for (const auto& d : file.decls)
            if (d.qualifiedName == fn.qualifiedName + "." + last + "." + name) { m.signature = parametersOf(d.signature); m.summary = d.summary; }
        out.push_back(std::move(m));
    }
    return out;
}

[[nodiscard]] std::vector<SuppliedMember> scriptMembers(const std::string& path, const std::string& text)
{
    ScriptRead file{sub0canvas::declarationsOf(path, text), text::linesOf(text)};
    const ModuleExports exports = exportsOfModule(text);
    std::vector<SuppliedMember> out;
    std::set<std::string> listed;
    for (const auto& d : file.decls) {
        if (d.qualifiedName.contains('.') || !exports.named.contains(d.name) || !listed.insert(d.name).second) continue;
        SuppliedMember m{d.name, d.kind == "class" ? std::string{} : parametersOf(d.signature), d.summary};
        if (d.kind == "class") {
            for (const auto& c : file.decls)
                if (c.qualifiedName.starts_with(d.name + ".") && !c.qualifiedName.substr(d.name.size() + 1).contains('.') && !c.name.starts_with('#') &&
                    !c.name.starts_with('_'))
                    m.returns.push_back({c.name == "constructor" ? "new " + d.name : c.name, parametersOf(c.signature), c.summary});
        } else if (d.kind == "function") {
            m.returns = returnedMembers(file, d);
        }
        out.push_back(std::move(m));
    }
    for (const auto& name : exports.named)   // exported in a list, or a value the tree does not call a declaration
        if (listed.insert(name).second) out.push_back({name, {}, {}, {}});
    if (exports.isDefault && listed.insert("default").second) out.push_back({"default", {}, {}, {}});
    return out;
}

[[nodiscard]] std::vector<SuppliedMember> pythonMembers(const std::string& path, const std::string& text)
{
    std::vector<SuppliedMember> out;
    const auto decls = sub0canvas::declarationsOf(path, text);
    for (const auto& d : decls) {
        if (d.qualifiedName.contains('.') || d.name.starts_with('_')) continue;
        SuppliedMember m{d.name, d.kind == "class" ? std::string{} : parametersOf(d.signature), d.summary};
        for (const auto& c : decls)
            if (d.kind == "class" && c.qualifiedName.starts_with(d.name + ".") && !c.qualifiedName.substr(d.name.size() + 1).contains('.') && !c.name.starts_with('_'))
                m.returns.push_back({c.name, parametersOf(c.signature), c.summary});
        out.push_back(std::move(m));
    }
    return out;
}

[[nodiscard]] std::vector<SuppliedMember> nativeMembers(const std::string& path, const std::string& text)
{
    std::vector<SuppliedMember> out;
    // A source file is compiled, not included: it offers nothing to call.
    if (!path.ends_with(".hpp") && !path.ends_with(".h") && !path.ends_with(".hh")) return out;
    static const std::regex macro{R"(^[ \t]*#[ \t]*define[ \t]+([A-Za-z_]\w*)(\([^)]*\)))", std::regex::ECMAScript | std::regex::multiline};
    for (std::sregex_iterator it{text.begin(), text.end(), macro}, end; it != end; ++it)
        if (!(*it)[1].str().starts_with('_')) out.push_back({(*it)[1], (*it)[2], {}});
    std::set<std::string> seen;
    for (const auto& d : sub0canvas::declarationsOf(path, text)) {
        if (d.qualifiedName.contains("detail::") || d.name.starts_with('_') || !seen.insert(d.qualifiedName + parametersOf(d.signature)).second) continue;
        // A type shows its one-line body (`{ std::string output; int code; }`) when it has one; a function its parameters.
        std::string shape = parametersOf(d.signature);
        if (d.kind == "struct" || d.kind == "class") {
            const auto open = d.signature.find('{'), close = d.signature.find('}');
            shape = open != std::string::npos && close != std::string::npos && close > open ? " " + d.signature.substr(open, close - open + 1) : std::string{};
        }
        out.push_back({d.qualifiedName, std::move(shape), d.summary, {}});
    }
    return out;
}

[[nodiscard]] SuppliedFile readSupplied(const KitFile& f)
{
    const Lang lang = langOf(f.path);
    SuppliedFile out{f.path, openingComment(f.content, lang), lang == Lang::script, {}};
    out.script = lang == Lang::script;
    if (lang == Lang::script) out.members = scriptMembers(f.path, f.content);
    else if (lang == Lang::python) out.members = pythonMembers(f.path, f.content);
    else if (lang == Lang::native) out.members = nativeMembers(f.path, f.content);
    return out;
}

/// One member as a view line: `name(params): summary`, with what its result offers.
void writeMember(std::string& out, const SuppliedMember& m, SuppliedDetail detail, std::string_view indent)
{
    if (detail == SuppliedDetail::names) {
        out += m.name;
        if (!m.signature.empty()) out += "()";
        if (!m.returns.empty()) {
            out += " -> {";
            for (std::size_t i = 0; i < m.returns.size(); ++i) out += (i ? ", " : "") + m.returns[i].name;
            out += "}";
        }
        return;
    }
    out += std::format("{}{}{}{}{}\n", indent, m.name, m.signature, m.summary.empty() ? "" : ": ", m.summary);
    if (m.returns.empty()) return;
    out += std::format("{}  returns", indent);
    for (std::size_t i = 0; i < m.returns.size(); ++i) {
        const SuppliedMember& r = m.returns[i];
        out += (i ? ", " : " ") + r.name + r.signature;
        if (!r.returns.empty()) {
            out += " {";
            for (std::size_t j = 0; j < r.returns.size(); ++j) out += (j ? ", " : "") + r.returns[j].name;
            out += "}";
        }
    }
    out += "\n";
    for (const SuppliedMember& r : m.returns)
        if (!r.summary.empty()) out += std::format("{}    {}: {}\n", indent, r.name, r.summary);
}

/// How far one file's entry is folded: 0 as asked, 1 names only, 2 a count.
[[nodiscard]] std::string fileEntry(const SuppliedFile& f, SuppliedDetail detail, int fold)
{
    std::string out = "- " + f.path;
    if (!f.purpose.empty()) out += ": " + f.purpose;
    out += "\n";
    if (f.members.empty()) {
        if (f.script) out += "  It exports nothing: nothing imports it.\n";
        return out;
    }
    if (fold >= 2) return out + std::format("  It offers {} names (folded: open the file to read them).\n", f.members.size());
    const SuppliedDetail shown = fold >= 1 ? SuppliedDetail::names : detail;
    if (shown == SuppliedDetail::names) {
        out += f.script ? "  exports: " : "  offers: ";
        for (std::size_t i = 0; i < f.members.size(); ++i) {
            if (i) out += ", ";
            writeMember(out, f.members[i], SuppliedDetail::names, "");
        }
        return out + "\n";
    }
    for (const SuppliedMember& m : f.members) writeMember(out, m, shown, "  ");
    return out;
}

}  // namespace

const std::vector<SuppliedFile>& suppliedFiles(const KitManifest& kit)
{
    static std::mutex guard;
    static std::map<std::string, std::vector<SuppliedFile>> read;   // by content hash: a kit's files never change under it
    const std::lock_guard lock{guard};
    auto& files = read[kit.contentHash.empty() ? kit.id.str() : kit.contentHash];
    if (files.empty())
        for (const KitFile& f : kit.files)
            if (f.role == KitFile::Role::instrument) files.push_back(readSupplied(f));
    return files;
}

std::string suppliedView(const KitManifest& kit, SuppliedDetail detail, std::size_t room)
{
    const auto& files = suppliedFiles(kit);
    if (files.empty()) return {};
    if (detail == SuppliedDetail::index) {
        std::string out;
        for (const SuppliedFile& f : files) {
            if (f.members.empty() && !f.script) continue;
            std::string names;
            for (const SuppliedMember& m : f.members)
                if (!(", " + names + ",").contains(", " + m.name + ",")) names += (names.empty() ? "" : ", ") + m.name;   // overloads once
            // A library whose names alone would take more room than the kit's whole brief is counted, not listed: the brief says how it is used.
            if (f.members.empty()) names = "nothing to import";
            else if (names.size() > kit.brief.size()) names = std::format("a library of {} names", f.members.size());
            out += (out.empty() ? "" : "; ") + f.path + " (" + names + ")";
        }
        return out.empty() ? out : "Supplied (read only; nothing can be added to them): " + out + ".";
    }
    std::vector<int> fold(files.size(), 0);
    const auto render = [&] {
        std::string out = detail == SuppliedDetail::names
                              ? "Supplied files (in every workspace, read only; nothing can be added to them):\n"
                              : "Supplied files (in every workspace, read only: what they provide is all there is, and nothing any item writes can add to it):\n";
        for (std::size_t i = 0; i < files.size(); ++i) out += fileEntry(files[i], detail, fold[i]);
        return out;
    };
    std::string view = render();
    while (room != 0 && view.size() > room) {
        // The largest entry still unfolded is folded one step.
        std::size_t pick = files.size(), most = 0;
        for (std::size_t i = 0; i < files.size(); ++i)
            if (fold[i] < 2 && !files[i].members.empty())
                if (const std::size_t size = fileEntry(files[i], detail, fold[i]).size(); size > most) { most = size; pick = i; }
        if (pick == files.size()) break;
        ++fold[pick];
        view = render();
    }
    return view;
}

std::vector<Refusal> unsuppliedUses(const KitManifest& kit, const std::string& path, std::string_view source)
{
    std::vector<Refusal> out;
    const Lang lang = langOf(path);
    if (lang != Lang::script && lang != Lang::python) return out;
    const std::string text{source};
    const auto& files = suppliedFiles(kit);
    const auto supplied = [&](const std::string& at) -> const SuppliedFile* {
        const auto it = std::ranges::find(files, at, &SuppliedFile::path);
        return it == files.end() || (lang == Lang::script && !it->script) ? nullptr : &*it;
    };
    const auto provided = [](const SuppliedFile& f) {
        std::string names;
        for (const auto& m : f.members) names += (names.empty() ? "" : ", ") + m.name;
        return names.empty() ? std::string{"nothing"} : names;
    };
    const auto find = [](const std::vector<SuppliedMember>& in, std::string_view name) {
        const auto it = std::ranges::find(in, name, &SuppliedMember::name);
        return it == in.end() ? nullptr : &*it;
    };
    std::set<std::string> said;
    const auto refuse = [&](std::size_t at, const std::string& match, const std::string& line) {
        if (said.insert(line).second) out.push_back(refusalAt("supplied-uses", path, source, at, match, line));
    };
    const std::filesystem::path dir = std::filesystem::path{path}.parent_path();
    // Each local name bound to a supplied file's export: (local, file, export).
    struct Bound { std::string local; const SuppliedFile* file; const SuppliedMember* member; };
    std::vector<Bound> bound;
    std::vector<std::pair<std::string, const SuppliedFile*>> namespaces;   // `import * as ns`, `const ns = await import(...)`
    CodeNames code{path, text};
    const auto check = [&](std::size_t at, const SuppliedFile& f, const std::string& name, const std::string& local) {
        if (const SuppliedMember* m = find(f.members, name)) bound.push_back({local, &f, m});
        else refuse(at, name, std::format("{} uses `{}` of {}, which provides only: {}", path, name, f.path, provided(f)));
    };
    if (lang == Lang::script) {
        const auto resolve = [&](const std::string& spec) -> const SuppliedFile* {
            if (!spec.starts_with('.') && !spec.starts_with('/')) return nullptr;
            const std::string at = spec.starts_with('/') ? spec.substr(1) : (dir / spec).lexically_normal().generic_string();
            return supplied(at);
        };
        static const std::regex named{R"(\bimport\s*\{([^}]*)\}\s*from\s*['"]([^'"]+)['"])"},
            star{R"(\bimport\s*\*\s*as\s+([A-Za-z_$][\w$]*)\s+from\s*['"]([^'"]+)['"])"},
            byDefault{R"(\bimport\s+([A-Za-z_$][\w$]*)\s*(?:,\s*\{[^}]*\})?\s*from\s*['"]([^'"]+)['"])"},
            dynamicNs{R"(\b(?:const|let|var)\s+([A-Za-z_$][\w$]*)\s*=\s*await\s+import\s*\(\s*['"]([^'"]+)['"]\s*\))"},
            dynamicNamed{R"(\b(?:const|let|var)\s*\{([^}]*)\}\s*=\s*await\s+import\s*\(\s*['"]([^'"]+)['"]\s*\))"},
            dynamicRead{R"(\(\s*await\s+import\s*\(\s*['"]([^'"]+)['"]\s*\)\s*\)\s*\.\s*([A-Za-z_$][\w$]*))"},
            entry{R"(([A-Za-z_$][\w$]*)(?:\s*(?:as|:)\s*([A-Za-z_$][\w$]*))?)"};
        const auto names = [&](std::size_t at, const std::string& list, const SuppliedFile& f) {
            for (std::sregex_iterator e{list.begin(), list.end(), entry}, end; e != end; ++e) check(at, f, (*e)[1], (*e)[2].matched ? (*e)[2].str() : (*e)[1].str());
        };
        for (std::sregex_iterator it{text.begin(), text.end(), named}, end; it != end; ++it)
            if (const SuppliedFile* f = resolve((*it)[2])) names(static_cast<std::size_t>(it->position(0)), (*it)[1], *f);
        for (std::sregex_iterator it{text.begin(), text.end(), dynamicNamed}, end; it != end; ++it)
            if (const SuppliedFile* f = resolve((*it)[2])) names(static_cast<std::size_t>(it->position(0)), (*it)[1], *f);
        for (std::sregex_iterator it{text.begin(), text.end(), byDefault}, end; it != end; ++it)
            if (const SuppliedFile* f = resolve((*it)[2]); f && !find(f->members, "default"))
                refuse(static_cast<std::size_t>(it->position(0)), (*it)[1], std::format("{} imports a default from {}, which has none: it provides {}", path, f->path, provided(*f)));
        for (const auto* pattern : {&star, &dynamicNs})
            for (std::sregex_iterator it{text.begin(), text.end(), *pattern}, end; it != end; ++it)
                if (const SuppliedFile* f = resolve((*it)[2])) namespaces.emplace_back((*it)[1], f);
        for (std::sregex_iterator it{text.begin(), text.end(), dynamicRead}, end; it != end; ++it)
            if (const SuppliedFile* f = resolve((*it)[1])) check(static_cast<std::size_t>(it->position(2)), *f, (*it)[2], {});
        for (const auto& [ns, f] : namespaces)
            for (const CodeNames::Site& s : code.of(ns))
                if (const auto [member, at] = code.memberAfter(s.at + ns.size()); !s.qualified && !s.import && !member.empty()) check(at, *f, member, {});
    } else {
        // `from helpers.cli import run` in tests/x_test.py reads tests/helpers/cli.py.
        static const std::regex from{R"(^[ \t]*from\s+([\w.]+)\s+import\s+([^\n#]+))", std::regex::ECMAScript | std::regex::multiline}, entry{R"(([A-Za-z_]\w*)(?:\s+as\s+([A-Za-z_]\w*))?)"};
        for (std::sregex_iterator it{text.begin(), text.end(), from}, end; it != end; ++it) {
            std::string module = (*it)[1];
            std::ranges::replace(module, '.', '/');
            const SuppliedFile* f = supplied((dir / (module + ".py")).lexically_normal().generic_string());
            if (!f) continue;
            std::string list = (*it)[2];
            std::erase_if(list, [](char c) { return c == '(' || c == ')'; });
            for (std::sregex_iterator e{list.begin(), list.end(), entry}, end; e != end; ++e)
                check(static_cast<std::size_t>(it->position(0)), *f, (*e)[1], (*e)[2].matched ? (*e)[2].str() : (*e)[1].str());
        }
    }
    // What is read on the result of a supplied function: `const page = await openPage()`, `page = await openPage()`, `const { add } = createDom()`.
    // A match counts only where the tree has the call there: the function's name written as code.
    for (const Bound& b : bound) {
        if (b.local.empty() || b.member->returns.empty()) continue;
        const std::string call = "\\s*=\\s*(?:await\\s+)?(" + std::regex_replace(b.local, std::regex{R"(\$)"}, "\\$&") + ")\\s*\\(";
        const std::regex result{"\\b([A-Za-z_$][\\w$]*)" + call}, destructured{"\\{([^{}]*)\\}" + call};   // the innermost braces: not a block that holds the line
        const auto called = [&](const std::smatch& m) { return code.writes(b.local, static_cast<std::size_t>(m.position(2))); };
        std::set<std::string> holders;
        for (std::sregex_iterator it{text.begin(), text.end(), result}, end; it != end; ++it)
            if (called(*it) && code.writes((*it)[1], static_cast<std::size_t>(it->position(1)))) holders.insert((*it)[1]);
        for (std::sregex_iterator it{text.begin(), text.end(), destructured}, end; it != end; ++it) {
            if (!called(*it)) continue;
            static const std::regex entry{R"(([A-Za-z_$][\w$]*)(?:\s*:\s*[A-Za-z_$][\w$]*)?)"};
            const std::string list = (*it)[1];
            for (std::sregex_iterator e{list.begin(), list.end(), entry}, end2; e != end2; ++e)
                if (!find(b.member->returns, (*e)[1].str()))
                    refuse(static_cast<std::size_t>(it->position(0)), (*e)[1].str(), std::format("{} takes `{}` from the result of {}() ({}), which has only: {}", path, (*e)[1].str(), b.member->name, b.file->path,
                                       provided(SuppliedFile{{}, {}, false, b.member->returns})));
        }
        for (const std::string& holder : holders)
            for (const CodeNames::Site& s : code.of(holder))
                if (const auto [member, at] = code.memberAfter(s.at + holder.size()); !s.qualified && !s.import && !member.empty() && !find(b.member->returns, member))
                    refuse(at, holder + "." + member, std::format("{} reads `{}.{}`, but what {}() ({}) returns has only: {}", path, holder, member, b.member->name, b.file->path,
                                       provided(SuppliedFile{{}, {}, false, b.member->returns})));
    }
    return out;
}

}  // namespace sub0squad
