#pragma once
/// @file code_names.hpp
/// Where a file writes a name as code, read from its syntax tree: what every rule that reads code from a test or a module uses, so none of them guesses
/// where a comment, a string or a regular expression starts.

#include "sub0canvas/names.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace sub0squad {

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
        std::string qualifier;    ///< what it is written after (`globalThis` in `globalThis.document`): a member, not the name itself; "" when nothing is
        bool import = false;      ///< in an import
        std::string within;       ///< the declaration that holds it (a function, a `test('...')` callback), "" at the top of the file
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
        const auto put = [&](int line, std::size_t column, std::string qualifier, bool import, std::string within) {
            if (line < 1 || static_cast<std::size_t>(line) > starts_.size()) return;
            const std::size_t at = starts_[static_cast<std::size_t>(line - 1)] + column;
            if (text_.compare(at, name.size(), name) != 0 || std::ranges::any_of(out, [&](const Site& s) { return s.at == at; })) return;
            out.push_back({at, std::move(qualifier), import, std::move(within)});
        };
        for (const sub0canvas::NameUse& use : sub0canvas::usesOf(path_, text_, name).sites)
            put(use.line, static_cast<std::size_t>(std::max(use.column - 1, 0)), use.qualifier, use.kind == sub0canvas::NameUse::Kind::import, use.within);
        // A declaration's own name is not a use of it, so it is found on its line: the first place the line writes it as a word.
        for (const sub0canvas::Declaration& d : decls_) {
            if (d.name != name || d.nameLine < 1 || static_cast<std::size_t>(d.nameLine) > starts_.size()) continue;
            const std::size_t from = starts_[static_cast<std::size_t>(d.nameLine - 1)];
            const std::string_view line = text_.substr(from, text_.find('\n', from) - from);
            for (std::size_t at = line.find(name); at != std::string_view::npos; at = line.find(name, at + 1))
                if ((at == 0 || !word(line[at - 1])) && (at + name.size() >= line.size() || !word(line[at + name.size()]))) {
                    put(d.nameLine, at, {}, false, d.qualifiedName.ends_with("." + name) ? d.qualifiedName.substr(0, d.qualifiedName.size() - name.size() - 1) : std::string{});
                    break;
                }
        }
        std::ranges::sort(out, {}, &Site::at);
        return sites_.emplace(name, std::move(out)).first->second;
    }

    /// Whether the site of `name` at `at` gives it a value (`name = ...`, `const name = ...`, `let name;`): where a binding starts.
    [[nodiscard]] bool binds(const std::string& name, const Site& site) const
    {
        const std::size_t next = text_.find_first_not_of(" \t\r\n", site.at + name.size());
        if (next != std::string_view::npos && text_[next] == '=' && (next + 1 >= text_.size() || (text_[next + 1] != '=' && text_[next + 1] != '>'))) return true;
        const std::size_t before = text_.find_last_not_of(" \t\r\n", site.at == 0 ? 0 : site.at - 1);
        if (site.at == 0 || before == std::string_view::npos) return false;
        for (const std::string_view keyword : {"const", "let", "var"})
            if (before + 1 >= keyword.size() && text_.substr(before + 1 - keyword.size(), keyword.size()) == keyword &&
                (before + 1 == keyword.size() || !word(text_[before - keyword.size()])))
                return true;
        return false;
    }

    /// The functions and types the file declares, from its tree.
    [[nodiscard]] const std::vector<sub0canvas::Declaration>& declarations() const { return decls_; }

    /// Where line `line` (1-based) starts; the text's end past its last line.
    [[nodiscard]] std::size_t lineStart(int line) const
    {
        return line >= 1 && static_cast<std::size_t>(line) <= starts_.size() ? starts_[static_cast<std::size_t>(line - 1)] : text_.size();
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

    /// The text between the parentheses that open after `end` (spaces allowed before them), as a call or a parameter list writes it; nullopt when no
    /// parenthesis opens there.
    [[nodiscard]] std::optional<std::string_view> argumentsAfter(std::size_t end) const
    {
        const std::size_t open = text_.find_first_not_of(" \t\r\n", end);
        if (open == std::string_view::npos || text_[open] != '(') return std::nullopt;
        int depth = 0;
        for (std::size_t at = open; at < text_.size(); ++at) {
            if (text_[at] == '(' || text_[at] == '[' || text_[at] == '{') ++depth;
            else if ((text_[at] == ')' || text_[at] == ']' || text_[at] == '}') && --depth == 0) return text_.substr(open + 1, at - open - 1);
        }
        return std::nullopt;
    }

    /// Whether `c` can be part of a script's name.
    [[nodiscard]] static bool word(char c) { return c == '_' || c == '$' || std::isalnum(static_cast<unsigned char>(c)) || static_cast<unsigned char>(c) >= 0x80; }

private:
    std::string path_;
    std::string_view text_;
    std::vector<sub0canvas::Declaration> decls_;
    std::vector<std::size_t> starts_;   // where each line starts
    std::map<std::string, std::vector<Site>> sites_;
};

}  // namespace sub0squad
