#include "sub0squad/test_source.hpp"

#include "evidence.hpp"
#include "sub0canvas/content_id.hpp"
#include "text_util.hpp"

#include <algorithm>
#include <iterator>
#include <map>
#include <memory>
#include <regex>
#include <set>
#include <sstream>
#include <utility>

namespace sub0squad {
namespace {

[[nodiscard]] std::vector<std::string> linesOf(std::string_view source)
{
    std::vector<std::string> out;
    std::istringstream in{std::string{source}};
    for (std::string line; std::getline(in, line);) out.push_back(line);
    return out;
}

[[nodiscard]] std::string joined(const std::vector<std::string>& lines, std::size_t from, std::size_t to)
{
    std::string out;
    for (std::size_t i = from; i < to && i < lines.size(); ++i) out += lines[i] + "\n";
    return out;
}

[[nodiscard]] std::size_t indentOf(const std::string& line) { return std::min(line.find_first_not_of(" \t"), line.size()); }

/// Where the string that opens at `at` ends (exclusive): a template literal at its own backtick, past any it holds in a `${...}`; another at its line's end at the latest.
[[nodiscard]] std::size_t endOfString(std::string_view source, std::size_t at)
{
    const char quote = source[at++];
    while (at < source.size() && source[at] != quote && (quote == '`' || source[at] != '\n')) {
        if (source[at] == '\\') { at += 2; continue; }
        if (quote != '`' || !source.substr(at).starts_with("${")) { ++at; continue; }
        at += 2;
        for (int depth = 1; at < source.size() && depth > 0;) {
            const char c = source[at];
            if (c == '\'' || c == '"' || c == '`') { at = endOfString(source, at); continue; }
            depth += c == '{' ? 1 : c == '}' ? -1 : 0;
            ++at;
        }
    }
    return std::min(at + 1, source.size());
}

/// The parts of `source` that are code, in order, as `each(text, where, string)`: comments are left out, and a string is one part.
template <class Each>
void codeIn(std::string_view source, Each&& each)
{
    bool lineStart = true;
    for (std::size_t i = 0; i < source.size();) {
        const char c = source[i], next = i + 1 < source.size() ? source[i + 1] : '\0';
        if ((c == '/' && next == '/') || (c == '#' && lineStart)) { i = std::min(source.find('\n', i), source.size()); continue; }
        if (c == '/' && next == '*') {
            const auto close = source.find("*/", i + 2);
            i = close == std::string_view::npos ? source.size() : close + 2;
            continue;
        }
        const bool string = c == '\'' || c == '"' || c == '`';
        const std::size_t end = string ? endOfString(source, i) : i + 1;
        each(source.substr(i, end - i), i, string);
        lineStart = c == '\n' || (lineStart && text::isSpace(c));
        i = end;
    }
}

/// `source` without its comments and layout; a string keeps all it says but its spaces.
[[nodiscard]] std::string whatItDoes(std::string_view source)
{
    std::string kept;
    codeIn(source, [&](std::string_view part, std::size_t, bool) { kept += part; });
    return spaceless(kept);
}

/// A source as its lines, each with where it starts and whether that is inside a string: such a line opens and closes nothing.
struct Lines
{
    std::vector<std::string> text;
    std::vector<std::size_t> starts{0};
    std::vector<bool> quoted;

    explicit Lines(std::string_view source) : text(linesOf(source))
    {
        for (std::size_t i = 0; i < source.size(); ++i) if (source[i] == '\n') starts.push_back(i + 1);
        quoted.resize(starts.size());
        codeIn(source, [&](std::string_view part, std::size_t at, bool string) {
            if (!string || !part.contains('\n')) return;
            for (auto line = std::ranges::upper_bound(starts, at); line != starts.end() && *line < at + part.size(); ++line) quoted[static_cast<std::size_t>(line - starts.begin())] = true;
        });
    }
};

/// How a line opens a test: where its callee ends and its title literal lies, as offsets in the source.
struct Opening
{
    std::size_t calleeFrom = 0, calleeTo = 0, titleFrom = 0, titleTo = 0;
    std::string title;
    bool call = false, indented = false;   ///< `call`: `name('title', ..)`; `indented`: its body ends where the indentation does (Python)
};

[[nodiscard]] std::optional<Opening> openingAt(std::string_view source, std::size_t at)
{
    while (at < source.size() && (source[at] == ' ' || source[at] == '\t')) ++at;
    Opening o;
    o.calleeFrom = at;
    for (const std::string_view word : {"async def ", "def "})
        if (source.substr(at).starts_with(word)) {
            o.titleFrom = o.titleTo = at + word.size();
            while (o.titleTo < source.size() && text::isIdentifier(source[o.titleTo])) ++o.titleTo;
            o.title = source.substr(o.titleFrom, o.titleTo - o.titleFrom);
            o.calleeTo = o.titleFrom;
            o.indented = true;
            return o.title.starts_with("test") ? std::optional{o} : std::nullopt;
        }
    std::size_t to = at;
    while (to < source.size() && (text::isIdentifier(source[to]) || source[to] == '.')) ++to;
    if (to == at || to >= source.size()) return std::nullopt;
    const std::string_view callee = source.substr(at, to - at);
    o.calleeTo = to;
    while (to < source.size() && text::isSpace(source[to])) ++to;
    if (to >= source.size() || source[to] != '(') return std::nullopt;
    for (++to; to < source.size() && text::isSpace(source[to]); ++to) {}
    o.titleFrom = to;
    if (callee.starts_with("TEST")) {
        const auto close = source.find(')', to);
        if (close == std::string_view::npos) return std::nullopt;
        o.titleTo = close;
        o.title = source.substr(to, close - to);
        return o;
    }
    if (to >= source.size() || !std::string_view{"'\"`"}.contains(source[to])) return std::nullopt;
    const char quote = source[to++];
    for (; to < source.size() && source[to] != quote; ++to) {
        if (source[to] == '\n' && quote != '`') return std::nullopt;
        if (source[to] == '\\' && to + 1 < source.size()) ++to;
        o.title += source[to];
    }
    o.titleTo = std::min(to + 1, source.size());
    for (to = o.titleTo; to < source.size() && text::isSpace(source[to]); ++to) {}
    if (to >= source.size() || source[to] != ',') return std::nullopt;
    for (const std::string_view group : {"describe", "suite", "context"}) if (callee == group || callee.starts_with(std::string{group} + ".")) return std::nullopt;
    o.call = true;
    return o;
}

/// The last line (exclusive) of the statement that begins at `start`: the line that closes it at its own indentation, or itself when it opens nothing.
[[nodiscard]] std::size_t endOfStatement(const Lines& lines, std::size_t start, bool indented)
{
    const auto& text = lines.text;
    const std::size_t indent = indentOf(text[start]);
    const auto blank = [&](std::size_t i) { return !lines.quoted[i] && indentOf(text[i]) == text[i].size(); };
    if (indented) {
        std::size_t end = start + 1;
        for (std::size_t i = start + 1; i < text.size(); ++i) {
            if (blank(i)) continue;
            if (!lines.quoted[i] && indentOf(text[i]) <= indent) break;
            end = i + 1;
        }
        return end;
    }
    const auto next = [&](std::size_t i) { for (++i; i < text.size() && (blank(i) || lines.quoted[i]); ++i) {} return i; };
    const bool bodyBelow = next(start) < text.size() && text[next(start)].substr(indentOf(text[next(start)])).starts_with("{");
    const std::string head = whatItDoes(text[start]);
    const auto balanced = [&](char open, char close) { return std::ranges::count(head, open) == std::ranges::count(head, close); };
    if (!bodyBelow && !(start + 1 < text.size() && lines.quoted[start + 1]) && (head.ends_with(";") || (head.ends_with(")") && balanced('(', ')')) || (head.ends_with("}") && balanced('{', '}'))))
        return start + 1;
    for (std::size_t i = next(start); i < text.size(); i = next(i)) {
        if (indentOf(text[i]) > indent) continue;
        const std::string line = whatItDoes(text[i]);
        if (line.empty() || (bodyBelow && i == next(start))) continue;
        if (!std::string_view{")}]"}.contains(line.front())) return i;   // another statement: this one was not closed as it should be
        if (!std::string_view{"{([,"}.contains(line.back()) && !line.ends_with("=>")) return i + 1;
    }
    return text.size();
}

/// A statement of a file, or of the body of one of its groups: its lines, and the names it binds.
struct Statement
{
    std::size_t from = 0, to = 0, indent = 0;
    std::vector<std::string> names;
    std::string text;
    std::string hook;   ///< what it runs around tests as (`beforeEach`, `setUp`, a fixture used by all), "" when it is no hook
    bool import = false;
};

/// A form is looked for where the text starts, not at every place of a long statement.
constexpr auto kAtStart = std::regex_constants::match_continuous;

/// The hook that `statement`, at no indentation, declares: a call (`before(..)`), a method by its name, or a pytest fixture every test uses.
[[nodiscard]] std::string hookOf(const std::string& statement)
{
    static const std::regex kCall{R"(^(?:await\s+)?(?:(?:test|it|describe|suite)\.)?(before|after|beforeEach|afterEach|beforeAll|afterAll)\s*\()"};
    static const std::regex kMethod{R"(^(?:@.*\n\s*)*(?:async\s+)?def\s+((?:async)?(?:setUp|tearDown)(?:Class|Module)?|(?:setup|teardown)_(?:method|class|module|function))\s*\()", std::regex::icase};
    static const std::regex kFixture{R"(^@(?:pytest\.)?fixture\([^)]*autouse\s*=\s*True[^]*?\bdef\s+(\w+))"};
    std::smatch m;
    for (const std::regex* form : {&kCall, &kMethod, &kFixture})
        if (std::regex_search(statement, m, *form, kAtStart)) return m[1].str();
    return {};
}

/// Lines `[from, to)` of `source`, those at `was` or more columns moved to `now`; a line inside a string is left as it is.
[[nodiscard]] std::string shifted(const Lines& source, std::size_t from, std::size_t to, std::size_t was, std::size_t now)
{
    std::string out;
    for (std::size_t i = from; i < to && i < source.text.size(); ++i) {
        const std::string& line = source.text[i];
        const std::size_t indent = indentOf(line);
        out += (source.quoted[i] || indent == line.size() || indent < was ? line : std::string(now, ' ') + line.substr(was)) + "\n";
    }
    return out;
}

[[nodiscard]] bool opensPython(std::string_view line)
{
    line = text::trimmedBlock(line);
    return line.ends_with(":") && (line.starts_with("def ") || line.starts_with("async def ") || line.starts_with("class "));
}

/// The statements at `indent` within lines `[from, to)`.
[[nodiscard]] std::vector<Statement> statementsOf(const Lines& source, std::size_t from, std::size_t to, std::size_t indent)
{
    static const std::regex kBinds{R"(^(?:export\s+)?(?:async\s+)?(?:const|let|var|function\*?|class|def|static|inline|constexpr)\s+(.*))"};
    static const std::regex kImports{R"(^(?:import\s+([^]*?)\s+from\b|from\s+\S+\s+import\s+([^]*)|(?:import|using)\s+([^]*)))"};
    const auto& lines = source.text;
    std::vector<Statement> out;
    for (std::size_t i = from; i < to;) {
        const bool include = lines[i].starts_with("#include");
        if (source.quoted[i] || indentOf(lines[i]) != indent || (!include && whatItDoes(lines[i]).empty())) { ++i; continue; }
        std::size_t head = i;   // past the decorators of what follows them
        while (head + 1 < to && lines[head].substr(indent).starts_with("@") && indentOf(lines[head + 1]) == indent) ++head;
        Statement s;
        s.from = i;
        s.to = include ? i + 1 : std::min(endOfStatement(source, head, opensPython(lines[head])), to);
        s.indent = indent;
        s.text = joined(lines, s.from, s.to);
        s.import = include;
        const std::string plain = s.text.substr(indent), first = lines[head].substr(indent);
        s.hook = hookOf(plain);
        std::smatch m;
        std::string bound;
        if (std::regex_search(plain, m, kImports, kAtStart)) {
            s.import = true;
            if (!std::string_view{"'\""}.contains((m[3].str() + " ").front())) bound = m[1].str() + m[2].str() + m[3].str();   // `import './x.mjs'` binds nothing
        } else if (std::regex_search(first, m, kBinds, kAtStart)) { bound = m[1].str(); bound.resize(std::min(bound.find_first_of("=("), bound.size())); }
        for (std::size_t at = 0; at < bound.size();) {
            if (!text::isIdentifier(bound[at])) { ++at; continue; }
            std::size_t end = at;
            while (end < bound.size() && text::isIdentifier(bound[end])) ++end;
            s.names.push_back(bound.substr(at, end - at));
            at = end;
        }
        i = s.to;
        out.push_back(std::move(s));
    }
    return out;
}

/// The statements of one body around a line: the file's, or those of a group, a class or a loop.
struct Level
{
    std::string opener;   ///< the line that opens it, "" for the file
    std::vector<Statement> statements;
};
using Levels = std::vector<std::shared_ptr<const Level>>;

/// Reads the bodies around the lines of one file, each once.
class LevelReader
{
public:
    explicit LevelReader(const Lines& lines) : lines_{lines}
    {
        for (std::size_t i = 0; i < lines.text.size(); ++i) code_.push_back(!lines.quoted[i] && !whatItDoes(lines.text[i]).empty());
    }

    /// The bodies that hold line `at`, the innermost first and the file last.
    [[nodiscard]] Levels around(std::size_t at)
    {
        Levels out;
        const auto& text = lines_.text;
        for (std::size_t inner = at, indent = indentOf(text[at]); indent > 0;) {
            std::size_t above = inner;
            while (above > 0 && !(code_[above - 1] && indentOf(text[above - 1]) < indent)) --above;
            if (above == 0) break;
            --above;
            if (endOfStatement(lines_, above, opensPython(text[above])) > at) {   // else a line that only stands before it, further left
                auto& level = bodies_[above + 1];
                if (!level) {
                    std::size_t below = at + 1;
                    while (below < text.size() && !(code_[below] && indentOf(text[below]) < indent)) ++below;
                    level = std::make_shared<const Level>(Level{text[above], statementsOf(lines_, above + 1, below, indent)});
                }
                out.push_back(level);
            }
            inner = above;
            indent = indentOf(text[above]);
        }
        auto& file = bodies_[0];
        if (!file) file = std::make_shared<const Level>(Level{{}, statementsOf(lines_, 0, text.size(), 0)});
        out.push_back(file);
        return out;
    }

private:
    const Lines& lines_;
    std::vector<bool> code_;   // whether a line is code outside a string
    std::map<std::size_t, std::shared_ptr<const Level>> bodies_;   // by first line
};

[[nodiscard]] bool usesWord(std::string_view text, std::string_view word)
{
    for (auto at = text.find(word); at != std::string_view::npos; at = text.find(word, at + 1))
        if ((at == 0 || !text::isIdentifier(text[at - 1])) && (at + word.size() >= text.size() || !text::isIdentifier(text[at + word.size()]))) return true;
    return false;
}

/// Whether `text` writes a name that `s` binds.
[[nodiscard]] bool usesOneOf(std::string_view text, const Statement& s)
{
    return std::ranges::any_of(s.names, [&](const std::string& name) { return usesWord(text, name); });
}

/// The statements of `levels` that lines `[from, to)` run with, in file order: the hooks, and what `text`, a hook or the opening of a group uses, directly or
/// through one another.
[[nodiscard]] std::vector<const Statement*> runsWith(const std::string& text, std::size_t from, std::size_t to, const Levels& levels)
{
    std::map<std::size_t, const Statement*> used;
    std::vector<const std::string*> readers{&text};
    const auto take = [&](const Statement& s) { if (used.emplace(s.from, &s).second && !s.import) readers.push_back(&s.text); };
    const auto each = [&](auto&& of) {
        for (const auto& level : levels)
            for (const Statement& s : level->statements)
                if (s.to <= from || s.from >= to) of(s);
    };
    for (const auto& level : levels) if (!level->opener.empty()) readers.push_back(&level->opener);
    each([&](const Statement& s) { if (!s.hook.empty()) take(s); });
    for (std::size_t r = 0; r < readers.size(); ++r) {
        const std::string* reader = readers[r];
        each([&](const Statement& s) { if (!used.contains(s.from) && usesOneOf(*reader, s)) take(s); });
    }
    std::vector<const Statement*> out;
    for (const auto& [line, s] : used) out.push_back(s);
    return out;
}

/// `name` as a template literal could give it: its fixed parts, in order.
[[nodiscard]] bool fromTemplate(std::string_view title, std::string_view name)
{
    std::size_t at = 0, given = 0;
    bool first = true, any = false;
    while (true) {
        const auto hole = title.find("${", at);
        const std::string_view part = title.substr(at, hole == std::string_view::npos ? hole : hole - at);
        any = any || part.find_first_not_of(' ') != std::string_view::npos;
        if (hole == std::string_view::npos) return any && name.size() >= given + part.size() && name.ends_with(part);
        const auto found = name.find(part, given);
        if (found == std::string_view::npos || (first && found != 0)) return false;
        given = found + part.size();
        first = false;
        int depth = 1;
        for (at = hole + 2; at < title.size() && depth > 0; ++at) depth += title[at] == '{' ? 1 : title[at] == '}' ? -1 : 0;
    }
}

}  // namespace

bool TestBlock::named(std::string_view name) const
{
    if (title == name) return true;
    if (title.contains("${")) return fromTemplate(title, name);
    const auto dot = name.contains(' ') ? std::string_view::npos : name.rfind('.');   // a runner may report `Class.method`
    return dot != std::string_view::npos && title == name.substr(dot + 1);
}

std::vector<TestBlock> testsIn(std::string_view source)
{
    const Lines lines{source};
    LevelReader levels{lines};
    std::vector<TestBlock> out;
    for (std::size_t i = 0; i < lines.text.size();) {
        const auto opening = lines.quoted[i] ? std::nullopt : openingAt(source, lines.starts[i]);
        if (!opening) { ++i; continue; }
        const std::size_t end = endOfStatement(lines, i, opening->indented);
        TestBlock test;
        test.title = opening->title;
        test.from = i + 1;
        test.to = end;
        test.text = joined(lines.text, i, end);
        const std::string_view callee = source.substr(opening->calleeFrom, opening->calleeTo - opening->calleeFrom);
        test.skipped = callee.ends_with(".skip");
        test.skippable = opening->call && !test.title.contains("${");
        const std::string body = test.text.substr(std::min(opening->titleTo - lines.starts[i], test.text.size()));
        // A wrapper of the file's own is part of what the test does, and so is the fixture class it is given.
        const std::string uses = body + " " + std::string{callee} + (callee == "TEST_F" || callee == "TEST_P" ? " " + test.title : "");
        for (const Statement* s : runsWith(uses, i, end, levels.around(i))) (s->import ? test.imports : test.helpers) += s->text;
        test.id = sub0canvas::contentId(whatItDoes(body) + "\n" + whatItDoes(test.helpers)).substr(0, 16);
        out.push_back(std::move(test));
        i = end;
    }
    return out;
}

std::optional<TestBlock> testNamed(std::string_view source, std::string_view name)
{
    std::optional<TestBlock> found;
    for (TestBlock& test : testsIn(source)) {
        if (!test.named(name)) continue;
        if (!test.title.contains("${")) return std::move(test);
        if (!found) found = std::move(test);
    }
    return found;
}

std::string skipTest(std::string_view source, std::string_view name)
{
    std::string out{source};
    const auto test = testNamed(source, name);
    if (!test || !test->skippable || test->skipped) return out;
    const auto opening = openingAt(source, Lines{source}.starts[test->from - 1]);
    const std::string_view callee = source.substr(opening->calleeFrom, opening->calleeTo - opening->calleeFrom);
    // A wrapper of the file's own has no `.skip`: the runner's own call takes its place.
    return out.replace(opening->calleeFrom, callee.size(), callee == "it" ? "it.skip" : "test.skip");
}

namespace {

/// `source` with lines `[from, to)` replaced by `text`.
[[nodiscard]] std::string withLines(std::string_view source, std::size_t from, std::size_t to, std::string_view text)
{
    const auto starts = Lines{source}.starts;
    const auto at = [&](std::size_t line) { return line < starts.size() ? starts[line] : source.size(); };
    std::string out{source};
    if (from >= starts.size() && !out.empty() && !out.ends_with('\n')) return out + "\n" + std::string{text};
    return out.replace(at(from), at(to) - at(from), text);
}

/// What an import statement binds: each name of the module (`default`, `*`, or its own) with the name the file gives it.
struct Import
{
    std::string module;
    std::vector<std::pair<std::string, std::string>> names;
    bool python = false;

    [[nodiscard]] std::string text() const
    {
        std::string own, whole;
        for (const auto& [name, local] : names) {
            if (name == "default" || name == "*") whole += (whole.empty() ? "" : ", ") + (name == "*" ? "* as " + local : local);
            else own += (own.empty() ? "" : ", ") + name + (name == local ? "" : " as " + local);
        }
        if (python) return "from " + module + " import " + own + "\n";
        return "import " + whole + (whole.empty() || own.empty() ? "" : ", ") + (own.empty() ? "" : "{ " + own + " }") + " from '" + module + "';\n";
    }
};

/// `statement` as an `Import`; nullopt for one that names no names of a module (`import 'x'`, `import os`, `#include`): it is taken or left whole.
[[nodiscard]] std::optional<Import> importOf(const std::string& statement)
{
    static const std::regex kScript{R"(^import\s+([^]*?)\s+from\s*['"]([^'"\n]+)['"])"}, kPython{R"(^from\s+(\S+)\s+import\s+([^]*))"}, kName{R"((\*|[\w$]+)(?:\s+as\s+([\w$]+))?)"};
    std::smatch m;
    Import out;
    std::string names;
    if (std::regex_search(statement, m, kScript, kAtStart)) { names = m[1].str(); out.module = m[2].str(); }
    else if (std::regex_search(statement, m, kPython, kAtStart)) { out.module = m[1].str(); names = whatItDoes(m[2].str()).empty() ? "" : m[2].str(); out.python = true; }
    else return std::nullopt;
    const std::size_t open = names.find('{');
    for (std::sregex_iterator at{names.begin(), names.end(), kName}, end; at != end; ++at) {
        const std::string name = (*at)[1].str(), local = (*at)[2].str();
        const bool whole = !out.python && static_cast<std::size_t>(at->position()) < open;   // before the braces: the module's default
        out.names.emplace_back(whole && name != "*" ? "default" : name, local.empty() ? name : local);
    }
    return out;
}

/// One correction made on a file.
class Correcting
{
public:
    Correcting(std::string_view source, std::string_view name, const TestCorrection& correction) : out_{source}, name_{name}, correction_{correction}
    {
        for (const std::string& text : correction.setup) given_.push_back(parsed(text));
        uses_ = correction.test;
        for (const Statement& s : given_) if (!s.import) uses_ += "\n" + s.text;
        if (const auto own = testsIn(correction.test); !own.empty()) title_ = own.front().title;
    }

    [[nodiscard]] std::expected<std::string, std::string> run()
    {
        if (!read()) return std::unexpected("the file declares no test \"" + name_ + "\"");
        for (const Statement& s : given_) {
            const std::string before = out_;
            if (std::string problem = s.import ? import(s) : !s.hook.empty() ? hook(s) : binding(s); !problem.empty()) return std::unexpected(std::move(problem));
            changed_.push_back(out_ != before);
            if (!read()) return std::unexpected("with its setup the file declares no test \"" + name_ + "\"");
        }
        const std::size_t from = test_->from - 1, indent = indentOf(lines_->text[from]);
        const Lines own{correction_.test};
        return withLines(out_, from, test_->to, own.text.empty() ? std::string{} : shifted(own, 0, own.text.size(), indentOf(own.text.front()), indent));
    }

    /// After `run`: the correction without the setup that the file had already. A hook is kept beside a changed one of its kind: it says which of the two that is.
    [[nodiscard]] TestCorrection made() const
    {
        TestCorrection out{correction_.test, {}};
        for (std::size_t i = 0; i < given_.size(); ++i) {
            bool keeps = changed_[i];
            for (std::size_t other = 0; other < given_.size(); ++other) keeps = keeps || (changed_[other] && !given_[i].hook.empty() && given_[other].hook == given_[i].hook);
            if (keeps) out.setup.push_back(correction_.setup[i]);
        }
        return out;
    }

private:
    [[nodiscard]] static Statement parsed(const std::string& text)
    {
        const Lines lines{text};
        auto statements = statementsOf(lines, 0, lines.text.size(), 0);
        return statements.empty() ? Statement{} : std::move(statements.front());
    }

    /// Reads the file as it stands now. False when the test is not in it.
    [[nodiscard]] bool read()
    {
        test_ = testNamed(out_, name_);
        if (!test_ && !title_.empty()) test_ = testNamed(out_, title_);
        if (!test_) return false;
        lines_.emplace(out_);
        levels_ = LevelReader{*lines_}.around(test_->from - 1);
        return true;
    }

    [[nodiscard]] bool holdsTest(const Statement& s) const { return s.from < test_->to && s.to > test_->from - 1; }
    [[nodiscard]] static std::string does(const Statement& s) { return s.import ? spaceless(s.text) : whatItDoes(s.text); }

    /// The statements around the test, the innermost first.
    template <class Each>
    void around(Each&& each) const
    {
        for (const auto& level : levels_)
            for (const Statement& s : level->statements) if (!holdsTest(s)) each(s);
    }
    [[nodiscard]] bool has(const Statement& given) const
    {
        bool found = false;
        around([&](const Statement& s) { found = found || does(s) == does(given); });
        return found;
    }

    void replace(const Statement& was, const std::string& text)
    {
        const Lines lines{text};
        out_ = withLines(out_, was.from, was.to, shifted(lines, 0, lines.text.size(), 0, was.indent));
    }
    /// Puts `text` before the test and what is said above it, or before the whole group the test is in.
    void insert(const std::string& text, bool inGroup)
    {
        std::size_t at = test_->from - 1;
        if (!inGroup)
            for (const Statement& s : levels_.back()->statements) if (holdsTest(s)) at = s.from;
        const std::size_t indent = indentOf(lines_->text[at]);
        while (at > 0 && !lines_->quoted[at - 1] && indentOf(lines_->text[at - 1]) < lines_->text[at - 1].size() && !lines_->text[at - 1].starts_with("#include") && whatItDoes(lines_->text[at - 1]).empty()) --at;
        const Lines lines{text};
        out_ = withLines(out_, at, at, shifted(lines, 0, lines.text.size(), 0, indent) + "\n");
    }
    void insertImport(const std::string& text)
    {
        std::size_t at = 0;
        for (const Statement& s : levels_.back()->statements) if (s.import) at = s.to;
        out_ = withLines(out_, at, at, text);
    }

    [[nodiscard]] std::string import(const Statement& given)
    {
        if (has(given)) return {};
        const auto wanted = importOf(given.text);
        if (!wanted) { insertImport(given.text); return {}; }
        Import missing{wanted->module, {}, wanted->python};
        for (const auto& name : wanted->names) {
            if (!usesWord(uses_, name.second)) continue;
            bool same = false;
            std::string elsewhere;
            const Statement* other = nullptr;
            around([&](const Statement& s) {
                if (!std::ranges::contains(s.names, name.second)) return;
                const auto had = s.import ? importOf(s.text) : std::nullopt;
                if (!had) elsewhere = s.text.substr(0, s.text.find('\n'));
                else if (had->module == wanted->module && std::ranges::contains(had->names, name)) same = true;
                else if (std::ranges::contains(had->names, name.second, &std::pair<std::string, std::string>::second)) other = &s;
            });
            if (same) continue;
            if (!elsewhere.empty()) return "it imports `" + name.second + "`, which the file declares itself: `" + elsewhere + "`";
            if (other) {   // the file has the name from another place: it is taken from there no more
                Import had = *importOf(other->text);
                std::erase_if(had.names, [&](const auto& one) { return one.second == name.second; });
                out_ = withLines(out_, other->from, other->to, had.names.empty() ? std::string{} : had.text());
                (void)read();
            }
            missing.names.push_back(name);
        }
        if (!missing.names.empty()) insertImport(missing.text());
        return {};
    }

    [[nodiscard]] std::string hook(const Statement& given)
    {
        if (has(given)) return {};
        std::vector<Statement> others;
        around([&](const Statement& s) {
            if (s.hook == given.hook && std::ranges::none_of(given_, [&](const Statement& one) { return does(one) == does(s); })) others.push_back(s);
        });
        if (others.size() > 1) return "the file has " + std::to_string(others.size()) + " `" + given.hook + "` hooks around the test: give each as it must stand";
        if (others.empty()) insert(given.text, true);
        else replace(others.front(), given.text);
        return {};
    }

    [[nodiscard]] std::string binding(const Statement& given)
    {
        static const std::regex kPlain{R"(^(let|var)\s+[\w$]+(?:\s*,\s*[\w$]+)*\s*;?\s*$)"};
        if (has(given)) return {};
        if (given.names.empty()) return "beside the test it holds what is no import, helper or hook: `" + given.text.substr(0, given.text.find('\n')) + "`";
        std::smatch m;
        const bool plain = std::regex_search(given.text, m, kPlain);
        std::vector<Statement> bound;   // what binds a name of it, of the innermost body that does
        std::set<std::string> known;
        for (const auto& level : levels_) {
            const bool first = bound.empty();
            for (const Statement& s : level->statements) {
                if (holdsTest(s) || std::ranges::none_of(given.names, [&](const std::string& name) { return std::ranges::contains(s.names, name); })) continue;
                known.insert(s.names.begin(), s.names.end());
                if (first) bound.push_back(s);
            }
        }
        if (plain) {   // it declares names and says nothing of them: those the file has are its own
            std::string rest;
            for (const std::string& name : given.names) if (!known.contains(name)) rest += (rest.empty() ? "" : ", ") + name;
            if (!rest.empty()) insert(m[1].str() + " " + rest + ";\n", ofGroup(given));
            return {};
        }
        if (bound.empty()) { insert(given.text, ofGroup(given)); return {}; }
        for (const Statement& s : bound) {
            if (s.import) return "it declares `" + given.names.front() + "`, which the file imports: `" + s.text.substr(0, s.text.find('\n')) + "`";
            for (const std::string& name : s.names)
                if (!std::ranges::contains(given.names, name)) return "the file declares `" + name + "` in the statement it changes, `" + s.text.substr(0, s.text.find('\n')) + "`: give the whole of it";
        }
        for (std::size_t i = bound.size(); i-- > 1;) out_ = withLines(out_, bound[i].from, bound[i].to, "");
        replace(bound.front(), given.text);
        return {};
    }

    /// Whether a new statement belongs in the group of the test: it is a method, or uses what a group declares.
    [[nodiscard]] bool ofGroup(const Statement& given) const
    {
        static const std::regex kMethod{R"(\bdef\s+\w+\s*\(\s*(?:self|cls)\b)"};
        if (std::regex_search(given.text, kMethod)) return true;
        return std::any_of(levels_.begin(), std::prev(levels_.end()), [&](const auto& level) {
            return std::ranges::any_of(level->statements, [&](const Statement& s) { return !holdsTest(s) && usesOneOf(given.text, s); });
        });
    }

    std::string out_, name_, title_;
    const TestCorrection& correction_;
    std::vector<Statement> given_;
    std::vector<bool> changed_;   // by setup statement: whether it changed the file
    std::string uses_;   // what the correction's own code is, its imports left out
    std::optional<TestBlock> test_;
    std::optional<Lines> lines_;
    Levels levels_;
};

}  // namespace

std::expected<TestCorrection, std::string> correctionIn(std::string_view given, std::string_view source, const TestBlock& wrong)
{
    const std::vector<TestBlock> tests = testsIn(given);
    if (tests.size() != 1) return std::unexpected(std::string{"it must hold the one corrected test, declared as the one shown is, and with it only the imports, helpers and hooks it runs with"});
    const TestBlock& test = tests.front();
    const Lines lines{given};
    const std::size_t from = test.from - 1, indent = indentOf(lines.text[from]);
    TestCorrection out;
    // The last line of the test it corrects closes as much as its first opens: one that closes less was cut short.
    const auto lastOf = [](const std::vector<std::string>& of) { return whatItDoes(of.back()); };
    const std::vector<std::string> own = linesOf(test.text), whole = linesOf(wrong.text);
    out.test = shifted(lines, from, test.to, indent, 0);
    if (const std::string last = lastOf(own), closes = lastOf(whole); own.size() > 1 && whole.size() > 1 && last != closes && !last.empty() && std::string_view{")}]"}.contains(last.front()) && closes.starts_with(last))
        out.test = joined(linesOf(out.test), 0, own.size() - 1) + closes + "\n";
    const Levels levels = LevelReader{lines}.around(from);
    std::map<std::size_t, std::string> setup;
    std::vector<const Statement*> runs = runsWith(test.text, from, test.to, levels);
    for (const auto& level : levels)   // a statement that is none of the three is not dropped unread
        for (const Statement& s : level->statements)
            if ((s.to <= from || s.from >= test.to) && s.names.empty() && s.hook.empty() && !std::string_view{"'\")}]"}.contains((whatItDoes(s.text) + " ").front())) runs.push_back(&s);
    for (const Statement* s : runs) setup[s->from] = shifted(lines, s->from, s->to, s->indent, 0);
    for (auto& [line, text] : setup) out.setup.push_back(std::move(text));
    Correcting made{source, wrong.title, out};
    if (const auto corrected = made.run(); !corrected) return std::unexpected(corrected.error());
    return made.made();
}

std::expected<std::string, std::string> correctTest(std::string_view source, std::string_view name, const TestCorrection& correction)
{
    return Correcting{source, name, correction}.run();
}

bool assertsIn(std::string_view text)
{
    static const std::regex kAsserts{R"(assert|expect|check|raise|throw)", std::regex::icase};
    return std::regex_search(text.begin(), text.end(), kAsserts);
}

std::vector<Refusal> skippedStepRefusals(const std::string& path, std::string_view source)
{
    if (!path.ends_with(".js") && !path.ends_with(".mjs") && !path.ends_with(".ts") && !path.ends_with(".jsx") && !path.ends_with(".tsx")) return {};
    // Mask comments with spaces (keeping newlines) so byte offsets match `source` for `refusalAt`.
    std::string masked{source};
    for (std::size_t i = 0; i < masked.size();) {
        const char c = masked[i], next = i + 1 < masked.size() ? masked[i + 1] : '\0';
        if (c == '\'' || c == '"' || c == '`') { i = endOfString(source, i); continue; }
        if (c == '/' && next == '/') {
            while (i < masked.size() && masked[i] != '\n') masked[i++] = ' ';
            continue;
        }
        if (c == '/' && next == '*') {
            masked[i++] = ' ';
            masked[i++] = ' ';
            while (i < masked.size()) {
                if (masked[i] == '*' && i + 1 < masked.size() && masked[i + 1] == '/') {
                    masked[i++] = ' ';
                    masked[i++] = ' ';
                    break;
                }
                if (masked[i] != '\n') masked[i] = ' ';
                ++i;
            }
            continue;
        }
        ++i;
    }

    const Lines lines{source};
    const auto skipWs = [](std::string_view s, std::size_t at) {
        while (at < s.size() && text::isSpace(s[at])) ++at;
        return at;
    };
    const auto balanced = [&](std::string_view s, std::size_t open, char o, char c) -> std::size_t {
        if (open >= s.size() || s[open] != o) return std::string_view::npos;
        int depth = 1;
        for (std::size_t i = open + 1; i < s.size();) {
            if (s[i] == '\'' || s[i] == '"' || s[i] == '`') { i = endOfString(s, i); continue; }
            if (s[i] == o) ++depth;
            else if (s[i] == c && --depth == 0) return i + 1;
            ++i;
        }
        return std::string_view::npos;
    };
    const auto hasElseAfter = [&](std::string_view s, std::size_t bodyStart) -> bool {
        const std::size_t at = skipWs(s, bodyStart);
        if (at >= s.size()) return false;
        std::size_t after = std::string_view::npos;
        if (s[at] == '{') {
            after = balanced(s, at, '{', '}');
        } else {
            // Single-statement `if (x) x.click();`: advance to `;` or `\n` outside strings/parens.
            int parens = 0;
            for (std::size_t i = at; i < s.size();) {
                if (s[i] == '\'' || s[i] == '"' || s[i] == '`') { i = endOfString(s, i); continue; }
                if (s[i] == '(') ++parens;
                else if (s[i] == ')' && parens > 0) --parens;
                else if (parens == 0 && (s[i] == ';' || s[i] == '\n')) { after = i + 1; break; }
                ++i;
            }
        }
        if (after == std::string_view::npos) return false;
        const std::size_t next = skipWs(s, after);
        return s.substr(next).starts_with("else") && (next + 4 >= s.size() || !text::isIdentifier(s[next + 4]));
    };

    static const std::regex kDomAssign{R"(\b(?:const|let|var)\s+([A-Za-z_$][A-Za-z0-9_$]*)\s*=[^;]*\b(?:querySelector(?:All)?|getElementById|getElementsBy(?:ClassName|TagName))\s*\()"};
    static const std::regex kDirectOpt{R"(\b(?:querySelector|getElementById)\s*\([^)\n]*\)\s*\?\.\s*(?:click|submit|dispatchEvent)\s*\()"};
    static const std::regex kIfVar{R"(\bif\s*\(\s*([A-Za-z_$][A-Za-z0-9_$]*)\s*\))"};
    static const std::regex kOptVar{R"(\b([A-Za-z_$][A-Za-z0-9_$]*)\s*\?\.\s*(click|submit|dispatchEvent)\s*\()"};

    std::vector<Refusal> out;
    std::set<std::pair<int, std::string>> seen;
    const auto add = [&](std::size_t offset, std::string match, std::string msg) {
        Refusal r = refusalAt("skipped-step", path, source, offset, std::move(match), std::move(msg));
        if (seen.insert({r.line, r.match}).second) out.push_back(std::move(r));
    };

    for (const TestBlock& test : testsIn(source)) {
        if (test.from == 0 || test.from > lines.starts.size()) continue;
        const std::size_t base = lines.starts[test.from - 1];
        const std::size_t end = test.to < lines.starts.size() ? lines.starts[test.to] : source.size();
        if (end <= base) continue;
        const std::string block = masked.substr(base, end - base);

        std::set<std::string> domVars;
        for (std::sregex_iterator it(block.begin(), block.end(), kDomAssign), stop; it != stop; ++it) domVars.insert((*it)[1].str());

        for (std::sregex_iterator it(block.begin(), block.end(), kDirectOpt), stop; it != stop; ++it) {
            const std::size_t pos = static_cast<std::size_t>(it->position());
            add(base + pos, it->str(), path + ": a test silently skips an interaction via optional chaining when no element matches; assert the element exists (or use page.click / page.clickRequired) so a missing control fails the test instead of continuing");
        }

        const auto varAsserted = [&](const std::string& var) {
            const std::regex kAssert{"\\b(?:assert(?:\\.[A-Za-z_$]+)?|expect)\\s*\\(\\s*" + var + "\\b"};
            const std::regex kThrow{"\\bif\\s*\\(\\s*!\\s*" + var + "\\b[^\\n;]*\\bthrow\\b"};
            return std::regex_search(block, kAssert) || std::regex_search(block, kThrow);
        };

        for (std::sregex_iterator it(block.begin(), block.end(), kOptVar), stop; it != stop; ++it) {
            const std::string var = (*it)[1].str();
            if (!domVars.contains(var) || varAsserted(var)) continue;
            const std::size_t pos = static_cast<std::size_t>(it->position());
            add(base + pos, var + "?." + (*it)[2].str(), path + ": a test silently skips '" + var + "." + (*it)[2].str() + "()' via optional chaining when nothing matches; assert '" + var + "' exists (or use page.click / page.clickRequired)");
        }

        for (std::sregex_iterator it(block.begin(), block.end(), kIfVar), stop; it != stop; ++it) {
            const std::string var = (*it)[1].str();
            if (!domVars.contains(var) || varAsserted(var)) continue;
            const std::size_t pos = static_cast<std::size_t>(it->position());
            const std::size_t bodyStart = pos + static_cast<std::size_t>(it->length());
            if (hasElseAfter(block, bodyStart)) continue;
            // Inspect only this `if` statement's own body for `<var>.(click|submit|dispatchEvent)(`.
            const std::size_t at = skipWs(block, bodyStart);
            std::size_t bodyEnd = std::string::npos;
            if (at < block.size() && block[at] == '{') bodyEnd = balanced(block, at, '{', '}');
            else {
                int parens = 0;
                for (std::size_t i = at; i < block.size();) {
                    if (block[i] == '\'' || block[i] == '"' || block[i] == '`') { i = endOfString(block, i); continue; }
                    if (block[i] == '(') ++parens;
                    else if (block[i] == ')' && parens > 0) --parens;
                    else if (parens == 0 && (block[i] == ';' || block[i] == '\n')) { bodyEnd = i + 1; break; }
                    ++i;
                }
            }
            if (bodyEnd == std::string::npos || bodyEnd <= at) continue;
            const std::string body = block.substr(at, bodyEnd - at);
            const std::regex kAction{"\\b" + var + "\\s*\\.\\s*(click|submit|dispatchEvent)\\s*\\("};
            std::smatch m;
            if (std::regex_search(body, m, kAction)) {
                add(base + pos, "if (" + var + ") " + var + "." + m[1].str(), path + ": a test guards '" + var + "." + m[1].str() + "()' with 'if (" + var + ")' and no 'else', silently skipping the step when nothing matches; assert '" + var + "' exists (or use page.click / page.clickRequired)");
            }
        }
    }
    return out;
}

}  // namespace sub0squad
