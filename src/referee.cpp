#include "sub0squad/referee.hpp"

#include "json_util.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <regex>
#include <sstream>

namespace sub0squad {
namespace {

constexpr std::size_t kMostDisputed = 2;
constexpr int kFewestTests = 5;
constexpr std::size_t kSetupChars = 1500;

[[nodiscard]] std::string trimmedValue(std::string_view v)
{
    const auto from = v.find_first_not_of(" \t\r\n"), to = v.find_last_not_of(" \t\r\n");
    v = from == std::string_view::npos ? std::string_view{} : v.substr(from, to - from + 1);
    if (v.size() >= 2 && v.front() == v.back() && (v.front() == '\'' || v.front() == '"' || v.front() == '`')) v = v.substr(1, v.size() - 2);
    return std::string{v};
}

[[nodiscard]] std::string escaped(std::string_view text)
{
    std::string out;
    for (const char c : text) {
        if (std::string_view{R"(\^$.|?*+()[]{})"}.find(c) != std::string_view::npos) out += '\\';
        out += c;
    }
    return out;
}

/// `test(` or `it(` with its title, at the start of a line.
[[nodiscard]] const std::regex& testLine()
{
    static const std::regex re{R"(^(\s*(?:test|it))(\s*\(\s*)('(?:\\.|[^'\\])*'|"(?:\\.|[^"\\])*"|`(?:\\.|[^`\\])*`))"};
    return re;
}

[[nodiscard]] std::vector<std::string> linesOf(std::string_view source)
{
    std::vector<std::string> out;
    std::istringstream in{std::string{source}};
    for (std::string line; std::getline(in, line);) out.push_back(line);
    return out;
}

[[nodiscard]] bool isComment(const std::string& line)
{
    const auto at = line.find_first_not_of(" \t");
    return at != std::string::npos && line.compare(at, 2, "//") == 0;
}

}  // namespace

std::vector<DisputedValue> disputedValues(std::string_view verdictJson, const std::vector<std::string>& testFiles)
{
    std::vector<DisputedValue> found;
    int tests = 0, failed = 0;
    try {
        json::withObject(verdictJson, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string_view key = json::keyOf(f);
                if (key == "tests") tests = static_cast<int>(f.value().get_int64().value());
                else if (key == "failed") failed = static_cast<int>(f.value().get_int64().value());
                else if (key == "findings") {
                    for (auto element : f.value().get_array()) {
                        simdjson::ondemand::object finding = element.get_object().value();
                        DisputedValue v;
                        for (auto g : finding) {
                            const std::string_view k = json::keyOf(g);
                            if (k == "test") v.name = json::toString(g.value());
                            else if (k == "file") v.file = json::toString(g.value());
                            else if (k == "line") v.line = static_cast<int>(g.value().get_int64().value());
                            else if (k == "expected") v.expected = json::toString(g.value());
                            else if (k == "actual") v.actual = json::toString(g.value());
                            else if (k == "message") v.message = json::toString(g.value());
                        }
                        found.push_back(std::move(v));
                    }
                }
            }
        });
    } catch (const simdjson::simdjson_error&) { return {}; }
    static const std::regex msgPair{R"(expected\s+([+-]?\d+(?:\.\d+)?(?:[eE][+-]?\d+)?)\s*,\s*got\s+([+-]?\d+(?:\.\d+)?(?:[eE][+-]?\d+)?))"};
    for (auto& v : found) {
        if ((v.expected == "true" && v.actual == "false") || (v.expected == "false" && v.actual == "true")) {
            std::smatch m;
            if (std::regex_search(v.message, m, msgPair)) {
                v.expected = m[1].str();
                v.actual = m[2].str();
            }
        }
    }
    const bool allRounding = !found.empty() && std::ranges::all_of(found, onlyRounding);
    if (failed < 1 || static_cast<std::size_t>(failed) > kMostDisputed || (!allRounding && tests < kFewestTests) || found.size() != static_cast<std::size_t>(failed)) return {};
    // One failure with no value to compare (an exception where an answer was due) does not keep the other from being asked about.
    std::erase_if(found, [&](const DisputedValue& v) {
        return v.name.empty() || v.expected.empty() || v.actual.empty() || std::ranges::find(testFiles, v.file) == testFiles.end();
    });
    return found;
}

std::vector<std::pair<std::string, std::string>> failingTestsIn(std::string_view verdictJson)
{
    std::vector<std::pair<std::string, std::string>> out;
    try {
        json::withObject(verdictJson, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                if (json::keyOf(f) != "findings") continue;
                for (auto element : f.value().get_array()) {
                    simdjson::ondemand::object finding = element.get_object().value();
                    std::pair<std::string, std::string> test;
                    for (auto g : finding) {
                        const std::string_view k = json::keyOf(g);
                        if (k == "file") test.first = json::toString(g.value());
                        else if (k == "test") test.second = json::toString(g.value());
                    }
                    if (!test.first.empty() && !test.second.empty()) out.push_back(std::move(test));
                }
            }
        });
    } catch (const simdjson::simdjson_error&) { return {}; }
    return out;
}

bool onlyRounding(const DisputedValue& value)
{
    if (value.message.find('\'') != std::string::npos || value.message.find('"') != std::string::npos || trimmedValue(value.expected) == trimmedValue(value.actual)) return false;
    char *pEnd = nullptr, *qEnd = nullptr;
    const double p = std::strtod(value.expected.c_str(), &pEnd), q = std::strtod(value.actual.c_str(), &qEnd);
    return !value.expected.empty() && !value.actual.empty() && *pEnd == '\0' && *qEnd == '\0' && std::fabs(p - q) <= 1e-9 * std::max(1.0, std::fabs(p));
}

bool mostlyPassing(std::string_view verdictJson)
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
    return tests >= 10 && failed >= 1 && failed * 100 <= tests * 15;
}

std::string blindCase(std::string_view source, const DisputedValue& value)
{
    const std::vector<std::string> lines = linesOf(source);
    if (value.line < 1 || static_cast<std::size_t>(value.line) > lines.size()) return {};
    const std::size_t at = static_cast<std::size_t>(value.line) - 1;
    std::size_t first = 0, start = lines.size();
    while (first < lines.size() && !std::regex_search(lines[first], testLine())) ++first;   // what precedes the first test is the file's setup
    for (std::size_t i = at + 1; i-- > 0 && start == lines.size();)
        if (std::regex_search(lines[i], testLine())) start = i;
    if (start == lines.size()) return {};

    std::string setup, block, before;
    for (std::size_t i = 0; i < first; ++i) if (!isComment(lines[i])) setup += lines[i] + "\n";
    if (setup.size() > kSetupChars) setup.resize(kSetupChars);
    for (std::size_t i = start; i < lines.size(); ++i) {
        if (i > start && std::regex_search(lines[i], testLine())) break;
        if (isComment(lines[i])) continue;
        const std::string line = i == start ? std::regex_replace(lines[i], testLine(), "$1$2'case'") : lines[i];
        (i < at ? before : block) += line + "\n";
        if (i >= at && (lines[i] == "});" || lines[i] == "  });")) break;
    }
    // The answer is the last argument of the assertion that failed, its message (which may spell the value out) with it.
    const std::regex answer{R"(,\s*(['"`]?))" + escaped(trimmedValue(value.expected)) + R"(\1\s*(,\s*('(?:\\.|[^'\\])*'|"(?:\\.|[^"\\])*"|`(?:\\.|[^`\\])*`)\s*)?,?\s*\))"};
    std::smatch m;
    if (!std::regex_search(block, m, answer)) return {};
    block = m.prefix().str() + ", __VALUE__)" + m.suffix().str();
    return setup + before + block;
}

bool sameValue(std::string_view a, std::string_view b)
{
    const std::string x = trimmedValue(a), y = trimmedValue(b);
    if (x == y) return true;
    char *xEnd = nullptr, *yEnd = nullptr;
    const double p = std::strtod(x.c_str(), &xEnd), q = std::strtod(y.c_str(), &yEnd);
    return !x.empty() && !y.empty() && *xEnd == '\0' && *yEnd == '\0' && std::fabs(p - q) < 1e-9;
}

std::string skipTest(std::string source, std::string_view name)
{
    std::string out;
    bool done = false;
    for (const std::string& line : linesOf(source)) {
        std::smatch m;
        if (!done && std::regex_search(line, m, testLine())) {
            std::string title = m[3].str().substr(1, m[3].str().size() - 2);
            title = std::regex_replace(title, std::regex{R"(\\(.))"}, "$1");
            if (title == name) {
                out += m[1].str() + ".skip" + line.substr(m[1].str().size()) + "\n";
                done = true;
                continue;
            }
        }
        out += line + "\n";
    }
    return done ? out : source;
}

std::string setAsideJson(const std::vector<std::pair<std::string, std::string>>& tests)
{
    json::Writer w;
    w.beginObject().key("setAside").beginArray();
    for (const auto& [file, name] : tests) w.beginObject().kv("file", file).kv("name", name).endObject();
    w.endArray().endObject();
    return w.take();
}

std::vector<std::pair<std::string, std::string>> setAsideIn(std::string_view text)
{
    std::vector<std::pair<std::string, std::string>> out;
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                if (json::keyOf(f) != "setAside") continue;
                for (auto element : f.value().get_array()) {
                    simdjson::ondemand::object entry = element.get_object().value();
                    std::pair<std::string, std::string> test;
                    for (auto g : entry) {
                        const std::string_view k = json::keyOf(g);
                        if (k == "file") test.first = json::toString(g.value());
                        else if (k == "name") test.second = json::toString(g.value());
                    }
                    out.push_back(std::move(test));
                }
            }
        });
    } catch (const simdjson::simdjson_error&) { return {}; }
    return out;
}

}  // namespace sub0squad
