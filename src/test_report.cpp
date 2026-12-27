#include "sub0squad/test_report.hpp"

#include "report_json.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <format>
#include <map>

namespace sub0squad {

namespace {

constexpr std::size_t kMessageMax = 300, kValueMax = 120, kDiffMax = 2000, kNoteMax = 700, kPageMax = 1000;
constexpr std::string_view kInfra = "S0Q-INFRA:";
constexpr std::string_view kCancelled = "test did not finish before its parent and was cancelled";

[[nodiscard]] std::string_view trimmed(std::string_view text)
{
    const auto from = text.find_first_not_of(" \t\r");
    if (from == std::string_view::npos) return {};
    return text.substr(from, text.find_last_not_of(" \t\r") - from + 1);
}

/// At most `max` bytes of `text`, never ending inside a UTF-8 character.
[[nodiscard]] std::string clip(std::string_view text, std::size_t max)
{
    if (text.size() <= max) return std::string{text};
    while (max > 0 && (static_cast<unsigned char>(text[max]) & 0xC0) == 0x80) --max;
    return std::string{text.substr(0, max)};
}

[[nodiscard]] std::vector<std::string_view> splitLines(std::string_view text)
{
    std::vector<std::string_view> lines;
    for (std::size_t from = 0; from < text.size();) {
        const auto end = std::min(text.find('\n', from), text.size());
        std::string_view line = text.substr(from, end - from);
        if (line.ends_with('\r')) line.remove_suffix(1);
        lines.push_back(line);
        from = end + 1;
    }
    return lines;
}

[[nodiscard]] std::size_t indentOf(std::string_view line)
{
    const auto at = line.find_first_not_of(' ');
    return at == std::string_view::npos ? line.size() : at;
}

/// A file path or URL as the workspace knows it: generic separators, relative to `root`, or to the last tests/ or src/ directory.
[[nodiscard]] std::string relativePath(std::string_view path, std::string_view root)
{
    const auto generic = [](std::string_view text) {
        std::string out;
        for (std::size_t i = 0; i < text.size(); ++i) {
            char c = text[i] == '\\' ? '/' : text[i];
            if (c == '%' && i + 2 < text.size()) {
                int code = 0;
                if (std::from_chars(text.data() + i + 1, text.data() + i + 3, code, 16).ec == std::errc{}) { c = static_cast<char>(code); i += 2; }
            }
            if (c == '/' && out.ends_with('/')) continue;
            out += c;
        }
        return out;
    };
    const bool url = path.starts_with("file://");
    std::string p = generic(url ? path.substr(7) : path);
    if (p.size() > 2 && p[0] == '/' && p[2] == ':') p.erase(0, 1);  // file:///D:/...
    std::string base = generic(root);
    while (base.ends_with('/')) base.pop_back();
    if (!base.empty() && p.starts_with(base + "/")) return p.substr(base.size() + 1);
    if (!p.starts_with('/') && !(p.size() > 1 && p[1] == ':')) return p;
    std::size_t at = std::string::npos;
    for (const std::string_view dir : {"/tests/", "/src/"})
        if (const auto found = p.rfind(dir); found != std::string::npos && (at == std::string::npos || found > at)) at = found;
    if (at == std::string::npos) at = p.rfind('/');
    return p.substr(at + 1);
}

struct Place
{
    std::string file;
    int line = 0, column = 0;
};

/// `path:line` or `path:line:column`.
[[nodiscard]] Place placeOf(std::string_view text, std::string_view root)
{
    text = trimmed(text);
    int numbers[2] = {0, 0};
    int found = 0;
    while (found < 2) {
        const auto colon = text.rfind(':');
        if (colon == std::string_view::npos) break;
        const std::string_view digits = text.substr(colon + 1);
        int value = 0;
        const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), value);
        if (digits.empty() || error != std::errc{} || end != digits.data() + digits.size()) break;
        numbers[found++] = value;
        text = text.substr(0, colon);
    }
    Place p{relativePath(text, root), 0, 0};
    if (found == 1) p.line = numbers[0];
    if (found == 2) { p.line = numbers[1]; p.column = numbers[0]; }
    return p;
}

/// A CHECK_EQ failure whose values span lines (`X is <got> but Y is <want>`, newlines escaped as `\n`) laid out line by line, each line quoted so
/// its spaces show, with the first difference named: a model cannot count columns inside an escaped one-line string. Empty when the message is not
/// of that shape.
[[nodiscard]] std::string multilineDiff(const std::string& error)
{
    constexpr std::string_view kHead = "CHECK_EQ failed: ";
    const auto head = error.find(kHead);
    if (head == std::string::npos || !error.contains("\\n")) return {};
    const auto is1 = error.find(" is ", head + kHead.size());
    const auto but = is1 == std::string::npos ? std::string::npos : error.find(" but ", is1 + 4);
    const auto is2 = but == std::string::npos ? std::string::npos : error.find(" is ", but + 5);
    if (is2 == std::string::npos) return {};
    const auto lines = [](const std::string& v) {
        std::vector<std::string> out(1);
        for (std::size_t i = 0; i < v.size(); ++i) {
            if (v[i] == '\\' && i + 1 < v.size() && v[i + 1] == 'n') { out.emplace_back(); ++i; }
            else out.back() += v[i];
        }
        if (out.size() > 1 && out.back().empty()) out.pop_back();   // the newline that ends the last line
        return out;
    };
    const auto got = lines(error.substr(is1 + 4, but - is1 - 4)), want = lines(error.substr(is2 + 4));
    if (got.size() < 2 && want.size() < 2) return {};   // one-line values (a `\n` in the test's expression is not one)
    constexpr std::size_t kMaxLines = 12;
    const auto show = [&](std::string_view title, const std::vector<std::string>& v) {
        std::string s = std::format("  {}:\n", title);
        for (std::size_t i = 0; i < v.size() && i < kMaxLines; ++i) s += std::format("    \"{}\"\n", v[i]);
        if (v.size() > kMaxLines) s += std::format("    ... ({} more lines)\n", v.size() - kMaxLines);
        return s;
    };
    std::string where;
    for (std::size_t i = 0; i < std::max(got.size(), want.size()) && where.empty(); ++i) {
        if (i >= got.size()) { where = std::format("line {} is missing from what the code gave", i + 1); break; }
        if (i >= want.size()) { where = std::format("line {} is extra: the test expects only {} lines", i + 1, want.size()); break; }
        if (got[i] == want[i]) continue;
        std::size_t c = 0;
        while (c < got[i].size() && c < want[i].size() && got[i][c] == want[i][c]) ++c;
        where = std::format("line {}, column {}: the code's line is {} characters, the expected one {}", i + 1, c + 1, got[i].size(), want[i].size());
        if (got[i].size() < want[i].size()) where += std::format(" ({} short)", want[i].size() - got[i].size());
        else if (got[i].size() > want[i].size()) where += std::format(" ({} too long)", got[i].size() - want[i].size());
    }
    return show("the code gave", got) + show("the test expected", want) + (where.empty() ? std::string{} : std::format("  first difference: {}\n", where));
}

/// The YAML diagnostic block of one test point, flattened: each top-level key to its text (block text by lines, a nested value by "; ").
using Yaml = std::map<std::string, std::string, std::less<>>;

[[nodiscard]] std::string unquoted(std::string_view v)
{
    if (v.size() < 2 || (v.front() != '\'' && v.front() != '"') || v.back() != v.front()) return std::string{v};
    const char quote = v.front();
    v = v.substr(1, v.size() - 2);
    std::string out;
    for (std::size_t i = 0; i < v.size(); ++i) {
        out += v[i];
        if (quote == '\'' && v[i] == '\'' && i + 1 < v.size() && v[i + 1] == '\'') ++i;
    }
    return out;
}

/// Read the block that opens at `lines[at]` ("---"); leaves `at` on the closing "..." (or past the end of a truncated report).
[[nodiscard]] Yaml readYaml(const std::vector<std::string_view>& lines, std::size_t& at)
{
    Yaml out;
    const std::size_t base = indentOf(lines[at]);
    std::string key;
    bool block = false;
    for (++at; at < lines.size(); ++at) {
        const std::string_view line = lines[at];
        const std::size_t indent = indentOf(line);
        const std::string_view text = trimmed(line);
        if (indent == base && text == "...") break;
        if (indent <= base && !text.empty()) {
            if (indent < base) { --at; break; }   // the block was never closed
            const auto colon = text.find(':');
            if (colon == std::string_view::npos) continue;
            key = std::string{text.substr(0, colon)};
            const std::string_view value = trimmed(text.substr(colon + 1));
            block = value == "|-" || value == "|" || value == "|+" || value == ">-" || value == ">";
            out[key] = block ? std::string{} : unquoted(value);
        } else if (!key.empty() && !text.empty()) {
            std::string& value = out[key];
            value += value.empty() ? std::string{} : std::string{block ? "\n" : "; "};
            value += text;
        }
    }
    return out;
}

/// The message a worker reads: the line diff of a multi-line CHECK_EQ, else the first four lines of the error, and its page line (`kPageLine`), " | " between them.
[[nodiscard]] std::string messageOf(const std::string& error)
{
    if (const std::string diff = multilineDiff(error); !diff.empty()) return clip("CHECK_EQ failed\n" + diff, kDiffMax);
    std::string out, page;
    int kept = 0;
    for (const auto line : splitLines(error)) {
        const std::string_view text = trimmed(line);
        if (text.starts_with(kPageLine)) { page = " | " + clip(text, kPageMax); continue; }
        if (text.empty() || kept == 4) continue;
        if (kept++) out += " | ";
        out += text;
    }
    return clip(out, kMessageMax) + page;
}

/// The line of `lines` that states an error (`SyntaxError: ...`, `Error [CODE]: ...`, `error: ...`), empty when none does.
[[nodiscard]] std::string errorLine(const std::vector<std::string_view>& lines)
{
    for (const auto line : lines) {
        const std::string_view text = trimmed(line);
        if (text.starts_with("at ") || text.starts_with("throw ")) continue;
        const auto at = text.find("Error");
        const auto colon = text.find(": ");
        if (text.starts_with("error:") || (at != std::string_view::npos && colon != std::string_view::npos && at < colon)) return std::string{text};
    }
    return {};
}

/// The load error of a `node --test` file that never ran a test: what it printed says why and where.
[[nodiscard]] Diagnostic nodeLoadError(const std::vector<std::string_view>& comments, const std::string& testFile, const std::string& fallback, std::string_view root)
{
    Diagnostic d;
    d.test = testFile;
    d.file = testFile;
    d.message = clip(errorLine(comments), kMessageMax);
    if (d.message.empty()) d.message = clip(std::format("{} (the file failed while loading)", fallback), kMessageMax);
    for (const auto line : comments) {   // the first place in the project: "file:///.../src/x.js:3", or a frame "at file:///...:2:7"
        const auto at = line.find("file://");
        if (at == std::string_view::npos || line.substr(0, at).contains("url:") || line.contains("imported from")) continue;
        const Place p = placeOf(line.substr(at, line.find_first_of(" )", at) - at), root);
        if (p.line == 0) continue;
        d.file = p.file;
        d.line = p.line;
        d.column = p.column;
        break;
    }
    return d;
}

/// What an incomplete report says about itself: the error and the place, when the output names one (a Python traceback).
[[nodiscard]] std::string tailOf(std::string_view output)
{
    std::string_view text = output;
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) text.remove_suffix(1);
    if (text.size() <= kNoteMax) return std::string{text};
    std::size_t from = text.size() - kNoteMax;
    while (from < text.size() && (static_cast<unsigned char>(text[from]) & 0xC0) == 0x80) ++from;
    return std::string{text.substr(from)};
}

[[nodiscard]] bool isScriptFile(std::string_view name)
{
    return name.ends_with(".js") || name.ends_with(".mjs") || name.ends_with(".cjs");
}

/// The `N` of `ok N - name`, and the name with its directive read and its escapes undone.
struct Point
{
    bool ok = false;
    int number = 0;
    std::string name;
    TestOutcome outcome = TestOutcome::passed;
};

[[nodiscard]] std::string unescaped(std::string_view name)
{
    std::string out;
    for (std::size_t i = 0; i < name.size(); ++i) {
        if (name[i] == '\\' && i + 1 < name.size() && (name[i + 1] == '#' || name[i + 1] == '\\')) ++i;
        out += name[i];
    }
    return out;
}

[[nodiscard]] std::optional<Point> pointOf(std::string_view text)
{
    Point p;
    if (text.starts_with("ok ")) { p.ok = true; text.remove_prefix(3); }
    else if (text.starts_with("not ok ")) text.remove_prefix(7);
    else return std::nullopt;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), p.number);
    if (error != std::errc{}) return std::nullopt;
    text.remove_prefix(static_cast<std::size_t>(end - text.data()));
    text = trimmed(text);
    if (text.starts_with("- ")) text.remove_prefix(2);
    p.outcome = p.ok ? TestOutcome::passed : TestOutcome::failed;
    for (std::size_t at = text.find(" # "); at != std::string_view::npos; at = text.find(" # ", at + 1)) {
        std::string word{text.substr(at + 3, 4)};
        std::ranges::transform(word, word.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
        if (word != "SKIP" && word != "TODO") continue;
        p.outcome = word == "SKIP" ? TestOutcome::skipped : TestOutcome::todo;
        text = text.substr(0, at);
        break;
    }
    p.name = unescaped(trimmed(text));
    return p;
}

[[nodiscard]] bool isSubtestSummary(std::string_view message)
{
    return message.contains("subtest") && message.contains("failed");
}

}  // namespace

int RunReport::leafCount() const
{
    return static_cast<int>(std::ranges::count_if(tests, [](const TestResult& t) { return t.leaf && (t.outcome == TestOutcome::passed || t.outcome == TestOutcome::failed); }));
}

int RunReport::leafFailed() const
{
    return static_cast<int>(std::ranges::count_if(tests, [](const TestResult& t) { return t.leaf && t.outcome == TestOutcome::failed; }));
}

std::vector<const TestResult*> RunReport::leaves() const
{
    std::vector<const TestResult*> out;
    for (const auto& t : tests)
        if (t.leaf) out.push_back(&t);
    return out;
}

RunReport parseTap(std::string_view output, std::string_view root, std::span<const std::string> pointFiles)
{
    std::size_t points = 0;   // test points read, load failures among them: the index into pointFiles
    RunReport report;
    const std::vector<std::string_view> lines = splitLines(output);
    struct Open { std::size_t index, indent; };
    std::vector<Open> orphans;                  // tests whose parent has not been reported yet (a parent follows its subtests)
    std::vector<std::string_view> comments;     // unindented "# ..." lines since the last test point
    std::vector<std::string> running;           // "# Subtest: x" without its result yet
    bool summary = false;
    for (std::size_t at = 0; at < lines.size(); ++at) {
        const std::size_t indent = indentOf(lines[at]);
        const std::string_view text = lines[at].substr(indent);
        if (text.starts_with("# Subtest: ")) {
            running.push_back(unescaped(trimmed(text.substr(11))));
            continue;
        }
        if (indent == 0 && (text.starts_with("# tests ") || (text.starts_with("1..") && text.size() > 3))) { summary = true; continue; }
        if (indent == 0 && text.starts_with("#")) { comments.push_back(text.substr(1)); continue; }
        const auto point = pointOf(text);
        if (!point) continue;
        const std::string_view pointFile = points < pointFiles.size() ? std::string_view{pointFiles[points]} : std::string_view{};
        ++points;
        if (const auto it = std::find(running.rbegin(), running.rend(), point->name); it != running.rend()) running.erase(std::next(it).base());
        Yaml yaml;
        if (at + 1 < lines.size() && trimmed(lines[at + 1]) == "---" && indentOf(lines[at + 1]) > indent) {
            ++at;
            yaml = readYaml(lines, at);
        }
        const auto value = [&](std::string_view key) {
            const auto it = yaml.find(key);
            return it == yaml.end() ? std::string{} : it->second;
        };

        // A file that node could not load is reported as one failed test named after the file, with the process's exit code.
        if (!point->ok && yaml.contains("exitCode") && isScriptFile(point->name)) {
            Diagnostic d = nodeLoadError(comments, relativePath(point->name, root), value("error"), root);
            if (d.message.contains(kInfra)) {
                Diagnostic infra = d;
                infra.message = d.message.substr(d.message.find(kInfra));
                report.infra = std::move(infra);
            }
            report.loadErrors.push_back(std::move(d));
            comments.clear();
            continue;
        }
        comments.clear();

        TestResult test;
        test.name = point->name;
        test.number = point->number;
        test.outcome = point->outcome;
        const bool failed = point->outcome == TestOutcome::failed;
        if (failed) {
            test.message = messageOf(value("error"));
            test.expected = clip(value("expected"), kValueMax);
            test.actual = clip(value("actual"), kValueMax);
        }
        if (const std::string location = value("location"); !location.empty()) {
            const Place p = placeOf(location, root);
            test.file = p.file;
            test.line = p.line;
        } else if (!pointFile.empty())
            test.file = relativePath(pointFile, root);
        test.took = std::chrono::milliseconds{std::llround(std::strtod(value("duration_ms").c_str(), nullptr))};
        test.infra = test.message.starts_with(kInfra);

        bool hasChildren = false, childFailed = false;
        while (!orphans.empty() && orphans.back().indent > indent) {
            TestResult& child = report.tests[orphans.back().index];
            orphans.pop_back();
            child.parent = test.name;
            hasChildren = true;
            childFailed = childFailed || child.outcome == TestOutcome::failed;
            // A hook that broke: the runner only says the children were cancelled, the parent says why.
            if (failed && !isSubtestSummary(test.message) && child.message == kCancelled) child.message = clip(std::format("{} (cancelled: {})", test.message, kCancelled), kMessageMax);
        }
        const bool ownFailure = failed && !childFailed && !isSubtestSummary(test.message);
        test.leaf = (!hasChildren && value("type") != "suite") || ownFailure;
        orphans.push_back({report.tests.size(), indent});
        report.tests.push_back(std::move(test));
    }
    if (!summary) {
        report.complete = false;
        report.note = tailOf(output);
        if (!running.empty()) report.slowest = running.back();
    }
    return report;
}

namespace {

[[nodiscard]] std::string_view nameOf(TestOutcome outcome)
{
    switch (outcome) {
    case TestOutcome::passed: return "passed";
    case TestOutcome::failed: return "failed";
    case TestOutcome::skipped: return "skipped";
    case TestOutcome::todo: return "todo";
    }
    return "failed";
}

[[nodiscard]] TestOutcome outcomeNamed(std::string_view name)
{
    for (const auto o : {TestOutcome::passed, TestOutcome::skipped, TestOutcome::todo})
        if (nameOf(o) == name) return o;
    return TestOutcome::failed;
}

void writeServed(json::Writer& w, const std::vector<ServedPage>& pages)
{
    if (pages.empty()) return;
    w.key("served").beginArray();
    for (const ServedPage& page : pages) {
        w.beginObject().kv("test", page.test).key("files").beginArray();
        for (const auto& file : page.files) w.str(file);
        w.endArray().endObject();
    }
    w.endArray();
}

[[nodiscard]] std::vector<ServedPage> readServed(simdjson::ondemand::array pages)
{
    std::vector<ServedPage> out;
    for (auto entry : pages) {
        ServedPage page;
        for (auto f : entry.get_object()) {
            const std::string key{json::keyOf(f)};
            if (key == "test") page.test = json::toString(f.value());
            else if (key == "files") { for (auto file : f.value().get_array()) page.files.push_back(json::toString(file.value())); }
        }
        out.push_back(std::move(page));
    }
    return out;
}

[[nodiscard]] TestResult readTest(simdjson::ondemand::object object)
{
    TestResult t;
    for (auto f : object) {
        const std::string key{json::keyOf(f)};
        simdjson::ondemand::value v = f.value();
        if (key == "name") t.name = json::toString(v);
        else if (key == "parent") t.parent = json::toString(v);
        else if (key == "number") t.number = static_cast<int>(v.get_int64());
        else if (key == "leaf") t.leaf = v.get_bool();
        else if (key == "outcome") t.outcome = outcomeNamed(json::toString(v));
        else if (key == "message") t.message = json::toString(v);
        else if (key == "expected") t.expected = json::toString(v);
        else if (key == "actual") t.actual = json::toString(v);
        else if (key == "file") t.file = json::toString(v);
        else if (key == "line") t.line = static_cast<int>(v.get_int64());
        else if (key == "tookMs") t.took = std::chrono::milliseconds{v.get_int64().value()};
        else if (key == "infra") t.infra = v.get_bool();
        else if (key == "served") t.served = readServed(v.get_array());
    }
    return t;
}

}  // namespace

namespace json {

void writeDiagnostic(Writer& w, const Diagnostic& d)
{
    w.beginObject().kv("class", toString(d.cls));
    const auto text = [&](std::string_view key, const std::string& v) { if (!v.empty()) w.kv(key, v); };
    text("test", d.test);
    text("file", d.file);
    if (d.line) w.kv("line", d.line);
    if (d.column) w.kv("column", d.column);
    text("message", d.message);
    text("expected", d.expected);
    text("actual", d.actual);
    text("hint", d.hint);
    w.endObject();
}

Diagnostic readDiagnostic(simdjson::ondemand::object object)
{
    Diagnostic d;
    for (auto f : object) {
        const std::string key{keyOf(f)};
        simdjson::ondemand::value v = f.value();
        if (key == "class") d.cls = parseFailureClass(toString(v)).value_or(FailureClass::harnessDefect);
        else if (key == "test") d.test = toString(v);
        else if (key == "file") d.file = toString(v);
        else if (key == "line") d.line = static_cast<int>(v.get_int64());
        else if (key == "column") d.column = static_cast<int>(v.get_int64());
        else if (key == "message") d.message = toString(v);
        else if (key == "expected") d.expected = toString(v);
        else if (key == "actual") d.actual = toString(v);
        else if (key == "hint") d.hint = toString(v);
    }
    return d;
}

}  // namespace json

std::string toJson(const RunReport& report)
{
    json::Writer w;
    w.beginObject().kv("schema", "run-report-1").key("tests").beginArray();
    for (const auto& t : report.tests) {
        w.beginObject().kv("name", t.name).kv("parent", t.parent).kv("number", t.number).kvBool("leaf", t.leaf).kv("outcome", nameOf(t.outcome))
            .kv("message", t.message).kv("expected", t.expected).kv("actual", t.actual).kv("file", t.file).kv("line", t.line)
            .kv("tookMs", static_cast<std::int64_t>(t.took.count())).kvBool("infra", t.infra);
        writeServed(w, t.served);
        w.endObject();
    }
    w.endArray();
    const auto diagnostics = [&](std::string_view key, const std::vector<Diagnostic>& list) {
        w.key(key).beginArray();
        for (const auto& d : list) json::writeDiagnostic(w, d);
        w.endArray();
    };
    diagnostics("loadErrors", report.loadErrors);
    diagnostics("buildErrors", report.buildErrors);
    if (report.infra) {
        w.key("infra");
        json::writeDiagnostic(w, *report.infra);
    }
    writeServed(w, report.served);
    w.kvBool("complete", report.complete).kv("note", report.note).kvBool("timedOut", report.timedOut).kv("slowest", report.slowest)
        .kv("rawId", report.rawId).kv("tookMs", static_cast<std::int64_t>(report.took.count())).endObject();
    return w.take();
}

std::expected<RunReport, std::string> runReportFromJson(std::string_view text)
{
    RunReport report;
    std::string schema;
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string key{json::keyOf(f)};
                simdjson::ondemand::value v = f.value();
                const auto diagnostics = [&](std::vector<Diagnostic>& out) {
                    for (auto entry : v.get_array()) out.push_back(json::readDiagnostic(entry.get_object()));
                };
                if (key == "schema") schema = json::toString(v);
                else if (key == "tests") { for (auto entry : v.get_array()) report.tests.push_back(readTest(entry.get_object())); }
                else if (key == "loadErrors") diagnostics(report.loadErrors);
                else if (key == "buildErrors") diagnostics(report.buildErrors);
                else if (key == "infra") report.infra = json::readDiagnostic(v.get_object());
                else if (key == "served") report.served = readServed(v.get_array());
                else if (key == "complete") report.complete = v.get_bool();
                else if (key == "note") report.note = json::toString(v);
                else if (key == "timedOut") report.timedOut = v.get_bool();
                else if (key == "slowest") report.slowest = json::toString(v);
                else if (key == "rawId") report.rawId = json::toString(v);
                else if (key == "tookMs") report.took = std::chrono::milliseconds{v.get_int64().value()};
            }
        });
    } catch (const simdjson::simdjson_error& e) {
        return std::unexpected(std::format("the run report is not valid JSON of the expected shape: {}", e.what()));
    }
    if (schema != "run-report-1") return std::unexpected(std::format("unsupported run report schema '{}'", schema));
    return report;
}

std::string testFileReading(const RunReport& run, const std::string& file)
{
    if (std::ranges::any_of(run.loadErrors, [&](const Diagnostic& d) { return d.file == file; })) return file + ": did not load";
    int passed = 0, failed = 0;
    for (const TestResult* t : run.leaves()) {
        if (t->file != file) continue;
        if (t->outcome == TestOutcome::passed) ++passed;
        else if (t->outcome == TestOutcome::failed) ++failed;
    }
    if (passed + failed == 0) return file + ": no test ran";
    return failed == 0 ? std::format("{}: {} pass", file, passed) : std::format("{}: {} of {} fail", file, failed, passed + failed);
}

}  // namespace sub0squad
