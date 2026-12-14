#pragma once
// The commands of the README's "First use" section, as test_readme runs them and test_kit_parity runs them again.
#include <sstream>
#include <string>
#include <vector>

/// Words of a shell-like line; double quotes group, a `#` outside quotes starts a comment.
inline std::vector<std::string> words(const std::string& line)
{
    std::vector<std::string> out;
    std::string cur;
    bool quoted = false, have = false;
    for (const char c : line) {
        if (c == '"') { quoted = !quoted; have = true; continue; }
        if (!quoted && c == '#') break;
        if (!quoted && (c == ' ' || c == '\t')) { if (have) out.push_back(cur); cur.clear(); have = false; continue; }
        cur.push_back(c);
        have = true;
    }
    if (have) out.push_back(cur);
    return out;
}

/// Every line of the code blocks between the first-use markers that starts with `sub0squad`, with that word replaced by `exe`; empty when the markers
/// are not there.
inline std::vector<std::vector<std::string>> firstUseCommands(const std::string& readme, const std::string& exe)
{
    const auto begin = readme.find("<!-- first-use:begin -->"), end = readme.find("<!-- first-use:end -->");
    std::vector<std::vector<std::string>> commands;
    if (begin == std::string::npos || end == std::string::npos || begin >= end) return commands;
    std::istringstream lines(readme.substr(begin, end - begin));
    bool code = false;
    for (std::string line; std::getline(lines, line);) {
        const auto first = line.find_first_not_of(' ');   // a code block inside a list item is indented
        if (first != std::string::npos && line.compare(first, 3, "```") == 0) { code = !code; continue; }
        if (!code) continue;
        auto w = words(line);
        if (w.empty() || w[0] != "sub0squad") continue;
        w[0] = exe;
        commands.push_back(std::move(w));
    }
    return commands;
}
