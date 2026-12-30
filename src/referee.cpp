#include "text_util.hpp"
#include "sub0squad/referee.hpp"

#include "file_util.hpp"
#include "json_util.hpp"
#include "sub0canvas/content_id.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/review.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0squad/stance.hpp"
#include "sub0squad/supplied.hpp"
#include "sub0squad/verdict.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <format>
#include <iterator>
#include <map>
#include <regex>
#include <sstream>

namespace sub0squad {
namespace {

namespace fs = std::filesystem;


[[nodiscard]] std::string trimmedValue(std::string_view v)
{
    v = text::trimmedBlock(v);
    if (v.size() >= 2 && v.front() == v.back() && (v.front() == '\'' || v.front() == '"' || v.front() == '`')) v = v.substr(1, v.size() - 2);
    return std::string{v};
}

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

[[nodiscard]] std::string spaceless(std::string_view text)
{
    std::string out;
    std::ranges::copy_if(text, std::back_inserter(out), [](char c) { return !text::isSpace(c); });
    return out;
}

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

/// A top-level statement of a file: its lines, and the names it binds.
struct Statement
{
    std::size_t from = 0, to = 0;
    std::vector<std::string> names;
    std::string text;
    bool import = false;
};

[[nodiscard]] std::vector<Statement> statementsOf(const Lines& source)
{
    static const std::regex kBinds{R"(^(?:export\s+)?(?:async\s+)?(?:const|let|var|function\*?|class|def|static|inline|constexpr)\s+(.*))"};
    static const std::regex kImports{R"(^(?:import\s+([^]*?)\s+from\b|from\s+\S+\s+import\s+([^]*)|(?:import|using)\s+([^]*)))"};
    const auto& lines = source.text;
    std::vector<Statement> out;
    for (std::size_t i = 0; i < lines.size();) {
        if (source.quoted[i] || lines[i].empty() || text::isSpace(lines[i].front()) || whatItDoes(lines[i]).empty()) { ++i; continue; }
        const bool python = lines[i].ends_with(":") && (lines[i].starts_with("def ") || lines[i].starts_with("async def ") || lines[i].starts_with("class "));
        Statement s{i, endOfStatement(source, i, python), {}, {}, false};
        s.text = joined(lines, s.from, s.to);
        std::smatch m;
        std::string bound;
        if (std::regex_search(s.text, m, kImports)) { bound = m[1].str() + m[2].str() + m[3].str(); s.import = true; }
        else if (std::regex_search(lines[i], m, kBinds)) { bound = m[1].str(); bound.resize(std::min(bound.find_first_of("=("), bound.size())); }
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

[[nodiscard]] bool usesWord(std::string_view text, std::string_view word)
{
    for (auto at = text.find(word); at != std::string_view::npos; at = text.find(word, at + 1))
        if ((at == 0 || !text::isIdentifier(text[at - 1])) && (at + word.size() >= text.size() || !text::isIdentifier(text[at + word.size()]))) return true;
    return false;
}

/// What `text` uses of the file's own top-level statements, in the file's order; its imports only `withImports`.
[[nodiscard]] std::string helpersOf(const std::string& text, std::size_t from, std::size_t to, const std::vector<Statement>& statements, bool withImports)
{
    std::set<std::size_t> used;
    std::vector<const std::string*> readers{&text};
    for (std::size_t r = 0; r < readers.size(); ++r)
        for (std::size_t i = 0; i < statements.size(); ++i) {
            const Statement& s = statements[i];
            if (used.contains(i) || (s.import && !withImports) || (s.from < to && s.to > from) || !std::ranges::any_of(s.names, [&](const std::string& name) { return usesWord(*readers[r], name); })) continue;
            used.insert(i);
            readers.push_back(&s.text);
        }
    std::string out;
    for (const std::size_t i : used) out += statements[i].text;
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
    const std::vector<Statement> statements = statementsOf(lines);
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
        const std::string uses = body + " " + std::string{callee};   // a wrapper of the file's own is part of what the test does
        test.helpers = helpersOf(uses, i, end, statements, true);
        test.id = sub0canvas::contentId(whatItDoes(body) + "\n" + whatItDoes(helpersOf(uses, i, end, statements, false))).substr(0, 16);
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

std::vector<FailedTest> failedTestsIn(std::string_view verdictJson)
{
    std::vector<FailedTest> out;
    try {
        json::withObject(verdictJson, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                if (json::keyOf(f) != "findings") continue;
                for (auto element : f.value().get_array()) {
                    simdjson::ondemand::object finding = element.get_object().value();
                    FailedTest test;
                    for (auto g : finding) {
                        const std::string_view k = json::keyOf(g);
                        if (k == "test") test.name = json::toString(g.value());
                        else if (k == "file") test.file = json::toString(g.value());
                        else if (k == "line") test.line = static_cast<int>(g.value().get_int64().value());
                        else if (k == "expected") test.expected = json::toString(g.value());
                        else if (k == "actual") test.actual = json::toString(g.value());
                        else if (k == "message") test.message = json::toString(g.value());
                    }
                    if (!test.file.empty() && !test.name.empty()) out.push_back(std::move(test));
                }
            }
        });
    } catch (const simdjson::simdjson_error&) { return {}; }
    return out;
}

std::vector<std::pair<std::string, std::string>> failingTestsIn(std::string_view verdictJson)
{
    std::vector<std::pair<std::string, std::string>> out;
    for (FailedTest& test : failedTestsIn(verdictJson)) out.emplace_back(std::move(test.file), std::move(test.name));
    return out;
}

bool onlyRounding(const FailedTest& test)
{
    if (test.message.contains('\'') || test.message.contains('"') || trimmedValue(test.expected) == trimmedValue(test.actual)) return false;
    char *pEnd = nullptr, *qEnd = nullptr;
    const double p = std::strtod(test.expected.c_str(), &pEnd), q = std::strtod(test.actual.c_str(), &qEnd);
    return p != q && !test.expected.empty() && !test.actual.empty() && *pEnd == '\0' && *qEnd == '\0' && std::fabs(p - q) <= 1e-9 * std::max(1.0, std::fabs(p));
}

bool asksTheImpossible(const FailedTest& test) { return test.message.contains(kMisuseMarker); }

bool mostlyPassing(std::string_view verdictJson, const JudgeRules& rules)
{
    std::int64_t tests = 0, failed = 0;
    try {
        json::withObject(verdictJson, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string_view key = json::keyOf(f);
                if (key == "tests") tests = f.value().get_int64().value();
                else if (key == "failed") failed = f.value().get_int64().value();
            }
        });
    } catch (const simdjson::simdjson_error&) { return false; }
    return rules.nearPass(tests, failed);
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

std::string replaceTest(std::string_view source, std::string_view name, std::string_view text)
{
    std::string out{source};
    const auto test = testNamed(source, name);
    if (!test) return out;
    const auto starts = Lines{source}.starts;
    const std::size_t from = starts[test->from - 1], to = test->to < starts.size() ? starts[test->to] : source.size();
    return out.replace(from, to - from, std::string{text} + (text.ends_with('\n') ? "" : "\n"));
}

bool SetAside::meantBy(std::string_view text, bool ofItsFile) const
{
    if (text.contains(name)) return true;
    const auto saysNumber = [&](std::string_view before, auto&& holds) {
        for (auto at = text.find(before); at != std::string_view::npos; at = text.find(before, at + 1)) {
            if (at > 0 && text::isIdentifier(text[at - 1])) continue;
            std::size_t digit = at + before.size();
            while (digit < text.size() && (text[digit] == ' ' || text[digit] == '#')) ++digit;
            std::size_t value = 0, end = digit;
            for (; end < text.size() && end - digit < 9 && std::isdigit(static_cast<unsigned char>(text[end])); ++end) value = value * 10 + static_cast<std::size_t>(text[end] - '0');
            if (end > digit && holds(value)) return true;
        }
        return false;
    };
    const std::string base = fs::path{file}.filename().string();
    const bool itsFile = ofItsFile || text.contains(base);
    const auto within = [&](std::size_t line) { return from > 0 && line >= from && line <= to; };
    return (number > 0 && itsFile && saysNumber("test", [&](std::size_t said) { return said == static_cast<std::size_t>(number); })) ||
           (itsFile && saysNumber("line", within)) || saysNumber(base + ":", within);
}

std::string setAsideJson(const std::vector<SetAside>& tests)
{
    json::Writer w;
    w.beginObject().key("setAside").beginArray();
    for (const SetAside& t : tests) {
        w.beginObject().kv("file", t.file).kv("name", t.name).kv("id", t.id);
        if (t.number > 0) w.kv("number", t.number);
        if (t.from > 0) w.kv("from", static_cast<std::int64_t>(t.from)).kv("to", static_cast<std::int64_t>(t.to));
        w.kv("why", t.why).endObject();
    }
    w.endArray().endObject();
    return w.take();
}

std::vector<SetAside> setAsideIn(std::string_view text)
{
    std::vector<SetAside> out;
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                if (json::keyOf(f) != "setAside") continue;
                for (auto element : f.value().get_array()) {
                    simdjson::ondemand::object entry = element.get_object().value();
                    SetAside test;
                    for (auto g : entry) {
                        const std::string_view k = json::keyOf(g);
                        if (k == "file") test.file = json::toString(g.value());
                        else if (k == "name") test.name = json::toString(g.value());
                        else if (k == "id") test.id = json::toString(g.value());
                        else if (k == "why") test.why = json::toString(g.value());
                        else if (k == "number") test.number = static_cast<int>(g.value().get_int64().value());
                        else if (k == "from") test.from = static_cast<std::size_t>(g.value().get_int64().value());
                        else if (k == "to") test.to = static_cast<std::size_t>(g.value().get_int64().value());
                    }
                    out.push_back(std::move(test));
                }
            }
        });
    } catch (const simdjson::simdjson_error&) { return {}; }
    return out;
}

namespace {

[[nodiscard]] fs::path draftOf(const fs::path& dir, const std::string& item, int pass, const std::string& file) { return WorkflowLayout{dir}.passDir(item, pass) / "out" / file; }
/// A test file of `testsItem` as pass `pass` of `item` is judged by it: the pass's own draft when `item` writes it, else the accepted one.
[[nodiscard]] std::optional<std::string> testsAt(const fs::path& dir, const std::string& testsItem, const std::string& item, int pass, const std::string& file)
{
    if (testsItem != item) return acceptedText(dir, testsItem, file);
    std::string text = files::slurp(draftOf(dir, item, pass, file));
    return text.empty() ? std::nullopt : std::optional{std::move(text)};
}
/// Puts `text` in the place `testsAt` reads.
[[nodiscard]] std::expected<void, std::string> keepTests(const fs::path& dir, const std::string& testsItem, const std::string& item, int pass, const std::string& file,
                                                         const std::string& text, const std::string& by)
{
    if (testsItem != item) return amendAccepted(dir, testsItem, file, text, by);
    if (const auto written = sub0platform::writeFile(draftOf(dir, item, pass, file), text); !written) return std::unexpected("'" + file + "' could not be written");
    return {};
}

}  // namespace

std::vector<std::string> applySetAside(const fs::path& workflowDir, const std::string& testsItem, const std::string& item, int pass, std::string_view tests)
{
    std::vector<std::string> said;
    std::vector<SetAside> gaps = setAsideIn(readArtefact(workflowDir, artefact::gaps, {item, pass}));   // a pass can be judged, and lose a test, more than once
    for (SetAside& gap : setAsideIn(tests)) {
        if (const auto text = testsAt(workflowDir, testsItem, item, pass, gap.file))
            if (const auto kept = keepTests(workflowDir, testsItem, item, pass, gap.file, skipTest(*text, gap.name), "harness"); !kept) said.push_back(kept.error());
        said.push_back(std::format("test '{}' of '{}' set aside for '{}': {}", gap.name, testsItem, item, gap.why));
        gaps.push_back(std::move(gap));
    }
    if (const auto kept = writeArtefact(workflowDir, artefact::gaps, {item, pass}, setAsideJson(gaps), "harness"); !kept) said.push_back(kept.error());
    return said;
}

std::vector<std::string> applyRulings(const fs::path& workflowDir, const std::string& testsItem, const std::string& item, int pass)
{
    std::vector<std::string> said;
    const auto judged = judgementFromJson(readArtefact(workflowDir, artefact::referee, {item, pass}));
    if (!judged) return {judged.error()};
    for (const TestRuling& r : judged->rulings) {
        if (r.testsItem != testsItem || r.test.empty()) continue;
        if (const auto text = testsAt(workflowDir, testsItem, item, pass, r.file))
            if (const auto kept = keepTests(workflowDir, testsItem, item, pass, r.file, replaceTest(*text, r.name, r.test), "architect"); !kept) said.push_back(kept.error());
        said.push_back(std::format("test '{}' of '{}' put right, the {} at fault: {}", r.name, testsItem, r.ruling, r.why));
    }
    return said;
}

std::vector<SetAside> openGaps(const fs::path& workflowDir, const Plan& plan, std::string_view item)
{
    std::vector<SetAside> out;
    const RunArtefacts record = RunArtefacts::load(workflowDir, item);
    for (const int pass : record.passes(artefact::gaps, item))
        for (SetAside& gap : setAsideIn(record.text(artefact::gaps, {std::string{item}, pass}))) {
            if (std::ranges::any_of(out, [&](const SetAside& had) { return had.file == gap.file && had.name == gap.name; })) continue;
            const auto owner = std::ranges::find_if(plan.items, [&](const WorkItem& i) { return std::ranges::contains(i.files, gap.file); });
            const auto text = owner == plan.items.end() ? std::nullopt : acceptedText(workflowDir, owner->id, gap.file);
            const auto now = text ? testNamed(*text, gap.name) : std::nullopt;
            if (!now || now->skipped) out.push_back(std::move(gap));   // one that cannot be read is still said
        }
    return out;
}

std::vector<std::string> Judgement::amends() const
{
    std::vector<std::string> out;
    for (const TestRuling& r : rulings)
        for (const std::string& edit : r.amends)
            if (!std::ranges::contains(out, edit)) out.push_back(edit);
    return out;
}

std::string toJson(const Judgement& judgement)
{
    json::Writer w;
    w.beginObject().key("rulings").beginArray();
    for (const TestRuling& r : judgement.rulings) {
        w.beginObject().kv("item", r.testsItem).kv("file", r.file).kv("name", r.name).kv("id", r.id).kv("ruling", r.ruling).kv("quote", r.quote).kv("why", r.why);
        if (!r.test.empty()) w.kv("test", r.test).kv("amendedId", r.amendedId);
        if (r.passes) w.kvBool("passes", true);
        if (!r.amends.empty()) {
            w.key("amend").beginArray();
            for (const auto& edit : r.amends) w.str(edit);
            w.endArray();
        }
        w.endObject();
    }
    w.endArray();
    if (!judgement.settles.empty()) {
        w.key("settles").beginArray();
        for (const auto& claim : judgement.settles) w.str(claim);
        w.endArray();
    }
    w.endObject();
    return w.take();
}

namespace {

/// The rulings a judgement or a judge's reply holds; `each(key, value, ruling)` reads what only one of the two has.
template <class Each>
[[nodiscard]] std::expected<Judgement, std::string> readJudgement(std::string_view text, Each&& each)
{
    Judgement out;
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string_view key = json::keyOf(f);
                if (key == "settles") for (auto claim : f.value().get_array()) out.settles.push_back(json::toString(claim.value()));
                else if (key == "rulings")
                    for (auto element : f.value().get_array()) {
                        simdjson::ondemand::object entry = element.get_object().value();
                        TestRuling r;
                        const std::size_t index = out.rulings.size();
                        for (auto g : entry) {
                            const std::string k{json::keyOf(g)};
                            auto v = g.value();
                            if (k == "ruling") r.ruling = json::toString(v);
                            else if (k == "quote") r.quote = json::toString(v);
                            else if (k == "why") r.why = json::toString(v);
                            else if (k == "test") { if (v.type().value() == simdjson::ondemand::json_type::string) r.test = json::toString(v); }
                            else if (k == "amend") {
                                simdjson::ondemand::array edits;
                                std::string_view edit;
                                if (v.get_array().get(edits)) continue;
                                for (auto one : edits) r.amends.emplace_back(one.get_string().get(edit) ? std::string_view{} : edit);   // what is no text is no edit, and refused as one
                            }
                            else each(k, v, r, index);
                        }
                        out.rulings.push_back(std::move(r));
                    }
            }
        });
    } catch (const simdjson::simdjson_error& e) { return std::unexpected(std::string{"it cannot be read: "} + e.what()); }
    return out;
}

}  // namespace

std::expected<Judgement, std::string> judgementFromJson(std::string_view json)
{
    return readJudgement(json, [](const std::string& k, auto& v, TestRuling& r, std::size_t) {
        if (k == "item") r.testsItem = json::toString(v);
        else if (k == "file") r.file = json::toString(v);
        else if (k == "name") r.name = json::toString(v);
        else if (k == "id") r.id = json::toString(v);
        else if (k == "amendedId") r.amendedId = json::toString(v);
        else if (k == "passes") r.passes = v.get_bool().value();
    });
}

namespace {

/// `r` as the ruling on `on` it is, or why it does not hold (`rulingsFromReply`); `held`: the evidence without spaces.
[[nodiscard]] std::expected<TestRuling, std::string> rulingOn(const TrialCase& on, TestRuling r, const std::string& held)
{
    const auto refuse = [](const char* why) { return std::unexpected(std::string{why}); };
    const bool cardLine = r.ruling == "card line";
    if (r.ruling != "product" && r.ruling != "test" && !cardLine) return refuse("\"ruling\" must be \"product\", \"test\" or \"card line\"");
    const std::string quote = spaceless(trimmedValue(r.quote));
    // A test that takes a wrong step shows it in its own words. They never show that the product or a card is at fault: that would be the test proving itself.
    const bool found = held.contains(quote) || (r.ruling == "test" && spaceless(on.test.helpers + "\n" + on.test.text).contains(quote));
    if (quote.empty() || !found)
        return refuse("\"quote\" must hold the words that settle it, exactly as a card, the kit facts, the request, the observed failure or an accepted module has them, or the test itself when it is at fault");
    if (r.why.empty()) return refuse("\"why\" is missing");
    if (cardLine && (r.amends.empty() || !std::ranges::all_of(r.amends, [](const std::string& edit) { return edit.contains(" | "); })))
        return refuse("a card line at fault needs its own \"amend\", a list of texts: \"<the words as they stand> | <the words that hold>\"");
    if (!cardLine && !r.amends.empty()) return refuse("\"amend\" goes with a ruling \"card line\" only");
    r.testsItem = on.testsItem;
    r.file = on.failure.file;
    r.name = on.failure.name;
    r.id = on.test.id;
    r.passes = on.passes;
    if (r.ruling == "product" || (cardLine && (on.passes || spaceless(r.test).empty()))) {
        r.test.clear();
        return r;
    }
    const auto tests = testsIn(replaceTest(on.source, r.name, r.test));
    const auto at = std::ranges::find(tests, on.test.from, &TestBlock::from);
    static const std::regex kAsserts{R"(assert|expect|check|raise|throw)", std::regex::icase};
    if (at == tests.end() || tests.size() != testsIn(on.source).size()) return refuse("\"test\" must hold the whole corrected test, declared as the one shown is, and nothing else");
    const TestBlock& given = *at;
    if (given.id == on.test.id) {
        if (!cardLine) return refuse("the corrected test is the test as it was");
        r.test.clear();
        return r;
    }
    const bool byItself = std::regex_search(on.test.text, kAsserts);   // a test whose checks are all in a helper may go on so
    if (given.skipped || !std::regex_search(byItself ? given.text : given.text + given.helpers, kAsserts)) return refuse("the corrected test checks nothing: what the request asks for may not be dropped");
    r.amendedId = given.id;
    return r;
}

}  // namespace

std::expected<std::vector<std::expected<TestRuling, std::string>>, std::string> rulingsFromReply(std::string_view reply, const std::vector<TrialCase>& cases, std::string_view evidence)
{
    std::map<std::size_t, std::int64_t> number;
    auto said = readJudgement(reply, [&](const std::string& k, auto& v, TestRuling&, std::size_t index) {
        std::int64_t n = 0;
        if (k == "case" && !v.get_int64().get(n)) number[index] = n;
    });
    if (!said) return std::unexpected(said.error());
    const std::string held = spaceless(evidence);
    std::vector<std::expected<TestRuling, std::string>> out(cases.size(), std::unexpected(std::string{"no ruling gives its number as \"case\""}));
    std::set<std::size_t> ruled;
    for (std::size_t i = 0; i < said->rulings.size(); ++i) {
        const auto of = number.find(i);
        if (of == number.end() || of->second < 1 || of->second > static_cast<std::int64_t>(cases.size())) continue;
        const std::size_t n = static_cast<std::size_t>(of->second) - 1;
        if (ruled.insert(n).second) out[n] = rulingOn(cases[n], std::move(said->rulings[i]), held);
        else out[n] = std::unexpected(std::string{"it is ruled on twice"});
    }
    return out;
}

namespace {

/// The failing tests of `item` at `pass` that can be put on trial and the test files declare, each as its file declared it then: those its testers wrote, and
/// its own that ask the impossible.
[[nodiscard]] std::vector<TrialCase> failedOf(const RunArtefacts& record, const fs::path& dir, const Plan& plan, const WorkItem& item, int pass)
{
    std::vector<TrialCase> out;
    const std::string gateText = record.text(artefact::gateText, {item.id, pass});
    std::vector<std::string> writers = item.deps;
    writers.push_back(item.id);
    for (FailedTest& failure : failedTestsIn(record.text(artefact::verdict, {item.id, pass})))
        for (const std::string& writer : writers) {
            const WorkItem* tests = plan.find(writer);
            if (!tests || !std::ranges::contains(tests->files, failure.file)) continue;
            if (writer == item.id ? !asksTheImpossible(failure) : workOf(*tests) != Work::tests) continue;
            std::string source = files::slurp(WorkflowLayout{dir}.passDir(item.id, pass) / "ws" / failure.file);
            if (source.empty()) source = testsAt(dir, writer, item.id, pass, failure.file).value_or(std::string{});
            auto test = testNamed(source, failure.name);
            if (!test || test->skipped) break;
            int number = 0;   // `FAIL 19 - name: ..`
            for (auto at = gateText.find("FAIL "); at != std::string::npos; at = gateText.find("FAIL ", at + 1)) {
                const std::string_view line = std::string_view{gateText}.substr(at + 5, gateText.find('\n', at) - at - 5);
                const auto dash = line.find(" - ");
                if (dash != std::string_view::npos && line.substr(dash + 3).starts_with(failure.name)) { number = std::atoi(std::string{line.substr(0, dash)}.c_str()); break; }
            }
            out.push_back({writer, std::move(failure), std::move(*test), number, std::move(source)});
            break;
        }
    return out;
}

/// `test` as it is set aside; nullopt when it cannot be: nothing marks it, or `names`, set aside together, are the only cover of an
/// obligation of the request (`R<n>`; with `everyStatement`, of any statement).
[[nodiscard]] std::optional<std::pair<std::string, SetAside>> asideOf(const fs::path& dir, const Plan& plan, const std::string& item, int pass, const TrialCase& test,
                                                                      const std::vector<std::string>& names, const std::string& why, bool everyStatement)
{
    std::vector<std::string> sources;
    if (const WorkItem* tests = plan.find(test.testsItem))
        for (const auto& file : tests->files) sources.push_back(testsAt(dir, test.testsItem, item, pass, file).value_or(std::string{}));
    const auto alone = onlyCoveredBy(sources, names);
    if (!test.test.skippable || std::ranges::any_of(alone, [&](const std::string& id) { return everyStatement || id.starts_with('R'); })) return std::nullopt;
    return std::pair{test.testsItem, SetAside{test.failure.file, test.failure.name, test.test.id, test.number, test.test.from, test.test.to, why}};
}

/// Every ruling and claim put right on `item` up to `pass`, each judgement with its pass: a pass can be judged more than once.
[[nodiscard]] std::vector<std::pair<int, Judgement>> judgementsOf(const RunArtefacts& record, const std::string& item, int pass)
{
    std::vector<std::pair<int, Judgement>> out;
    for (int at = 1; at <= pass; ++at)
        for (const ArtefactRevision& held : record.history(artefact::referee, {item, at}))
            if (auto judgement = judgementFromJson(held.text)) out.emplace_back(at, std::move(*judgement));
    return out;
}

/// The code `text` quotes between backticks, without spaces: a call, a member, an index. A bare word or value says nothing of where it stands.
[[nodiscard]] std::vector<std::string> codeQuotedIn(const std::string& text)
{
    static const std::regex kQuoted{R"(`([^`\n]+)`)"};
    std::vector<std::string> out;
    for (std::sregex_token_iterator at{text.begin(), text.end(), kQuoted, 1}, end; at != end; ++at) {
        std::string code = spaceless(at->str());
        if (std::ranges::any_of(code, text::isIdentifier) && code.find_first_of("([.") != std::string::npos) out.push_back(std::move(code));
    }
    return out;
}

/// The trial of a pass whose tests pass (`Trial::contradiction`).
[[nodiscard]] Trial contradictionOf(const RunArtefacts& record, const fs::path& dir, const Plan& plan, const WorkItem& item, int pass)
{
    Trial out;
    std::set<std::string> judged;
    for (const auto& [at, judgement] : judgementsOf(record, item.id, pass)) {
        out.settled.insert(judgement.settles.begin(), judgement.settles.end());
        for (const TestRuling& r : judgement.rulings) judged.insert({r.id, r.amendedId});
    }
    const ArtefactPlace here{item.id, pass};
    const auto verdict = verdictFromJson(record.text(artefact::verdict, here));
    const auto review = reviewFromJson(record.text(artefact::review, here));
    if (!verdict || verdict->outcome != Outcome::pass || !review) return out;
    static const std::regex kOfTests{R"(\btests?\b)", std::regex::icase};
    std::string said;
    const auto claims = [&](const std::string& text, const std::string& fingerprint) {
        if (out.settled.contains(fingerprint) || !std::regex_search(text, kOfTests)) return false;
        out.contradiction.push_back(fingerprint);
        said += text + "\n";
        return true;
    };
    bool reviewer = false, author = false;
    for (const Finding& f : review->findings)
        if (f.question == Question::wrong && f.trace == "contract" && claims(f.text, f.fingerprint.empty() ? fingerprintOf(f.text, f.anchor) : f.fingerprint)) reviewer = true;
    for (const Concern& c : recordedConcerns(record.text(artefact::concerns, here)))
        if ((c.kind == "wrong" || c.kind == "contradictory") && claims(c.text, fingerprintOf(c.text, ""))) author = true;
    if (!reviewer || !author) { out.contradiction.clear(); return out; }
    std::vector<TrialCase> named, quoted;
    const std::vector<std::string> code = codeQuotedIn(said);
    for (const std::string& writer : item.deps) {
        const WorkItem* tests = plan.find(writer);
        if (!tests || workOf(*tests) != Work::tests) continue;
        for (const std::string& file : tests->files) {
            std::string source = files::slurp(WorkflowLayout{dir}.passDir(item.id, pass) / "ws" / file);
            if (source.empty()) source = testsAt(dir, writer, item.id, pass, file).value_or(std::string{});
            for (TestBlock& test : testsIn(source)) {
                const auto passing = std::ranges::find_if(verdict->passing, [&](const std::string& name) { return test.named(name); });
                if (test.skipped || passing == verdict->passing.end() || judged.contains(test.id)) continue;
                const bool byTitle = std::ranges::any_of(std::string_view{"`'\""}, [&](char q) { return said.contains(q + *passing + q); });
                const std::string text = spaceless(test.text);
                if (!byTitle && std::ranges::none_of(code, [&](const std::string& part) { return text.contains(part); })) continue;
                FailedTest seen{*passing, file, static_cast<int>(test.from), {}, {}, "the test passes with this draft"};
                (byTitle ? named : quoted).push_back({writer, std::move(seen), std::move(test), 0, source, true});
            }
        }
    }
    out.unjudged = named.empty() ? std::move(quoted) : std::move(named);
    return out;
}

}  // namespace

Trial trialOf(const fs::path& workflowDir, const Plan& plan, const WorkItem& item, int pass, const std::set<int>& sentBack, bool noJudge)
{
    Trial out;
    const RunArtefacts record = RunArtefacts::load(workflowDir, item.id);
    std::vector<TrialCase> failing = failedOf(record, workflowDir, plan, item, pass);
    if (failing.empty()) return contradictionOf(record, workflowDir, plan, item, pass);
    std::set<std::string> passed, judged, judgedBefore, upheld, aside, here, returned;
    for (const auto& [at, judgement] : judgementsOf(record, item.id, pass))
        for (const TestRuling& r : judgement.rulings) {
            if (r.ruling == "product") upheld.insert(r.id);
            for (const std::string& id : {r.id, r.amendedId}) {
                if (id.empty()) continue;
                judged.insert(id);
                if (at < pass) judgedBefore.insert(id);
            }
        }
    for (int before = 1; before <= pass; ++before) {
        const ArtefactPlace at{item.id, before};
        for (const SetAside& gap : setAsideIn(record.text(artefact::gaps, at))) (before == pass ? here : aside).insert(gap.id);
        if (before == pass) break;
        if (std::ranges::any_of(sentBack, [&](int sent) { return sent >= before && sent < pass; }))
            for (const TrialCase& test : failedOf(record, workflowDir, plan, item, before)) returned.insert(test.test.id);
        const auto verdict = verdictFromJson(record.text(artefact::verdict, at));
        if (!verdict || verdict->passing.empty()) continue;
        for (const TrialCase& test : failing)
            if (std::ranges::contains(verdict->passing, test.failure.name))
                if (const auto then = testNamed(files::slurp(WorkflowLayout{workflowDir}.passDir(item.id, before) / "ws" / test.failure.file), test.failure.name); then && then->id == test.test.id)
                    passed.insert(test.test.id);
    }
    for (TrialCase& test : failing) {
        const std::string& id = test.test.id;
        if (passed.contains(id) || here.contains(id)) continue;
        const bool own = test.testsItem == item.id;   // its author has not been told yet when it was ruled on at this pass
        const bool impossible = asksTheImpossible(test.failure) && (own ? judgedBefore.contains(id) : noJudge || judged.contains(id));
        const std::string why = aside.contains(id)                  ? "it was set aside before and came back as it was"
                                : returned.contains(id) && !upheld.contains(id) ? "its author was sent it back and handed it over as it was"
                                : impossible                        ? "it asks what nobody can do"
                                : onlyRounding(test.failure)        ? "it asks for more digits than arithmetic gives"
                                                                    : "";
        if (!why.empty())
            if (auto gap = asideOf(workflowDir, plan, item.id, pass, test, {test.failure.name}, why, false)) { out.aside.push_back(std::move(*gap)); continue; }
        if (!judged.contains(id) && std::ranges::none_of(out.unjudged, [&](const TrialCase& had) { return had.test.id == id; })) out.unjudged.push_back(std::move(test));
    }
    return out;
}

std::optional<std::vector<std::pair<std::string, SetAside>>> gapsOf(const fs::path& workflowDir, const Plan& plan, const WorkItem& item, int pass, const std::string& why)
{
    const RunArtefacts record = RunArtefacts::load(workflowDir, item.id);
    const auto failing = failedOf(record, workflowDir, plan, item, pass);
    if (failing.empty() || failing.size() != failedTestsIn(record.text(artefact::verdict, {item.id, pass})).size()) return std::nullopt;
    std::vector<std::string> names;
    for (const TrialCase& test : failing) names.push_back(test.failure.name);
    std::vector<std::pair<std::string, SetAside>> out;
    for (const TrialCase& test : failing) {
        auto gap = asideOf(workflowDir, plan, item.id, pass, test, names, why, true);
        if (!gap) return std::nullopt;
        out.push_back(std::move(*gap));
    }
    return out;
}

}  // namespace sub0squad
