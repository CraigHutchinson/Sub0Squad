#pragma once
/// @file evidence.hpp
/// Words quoted as proof. A ruling that something is at fault quotes the thing at fault; whether the quoted words stand there is asked here, one way for every role.

#include "text_util.hpp"

#include <algorithm>
#include <iterator>
#include <string>
#include <string_view>

namespace sub0squad {

/// `text` without its white space: a quote may wrap its lines otherwise than its source.
[[nodiscard]] inline std::string spaceless(std::string_view text)
{
    std::string out;
    std::ranges::copy_if(text, std::back_inserter(out), [](char c) { return !text::isSpace(c); });
    return out;
}

/// `words` without the white space and the pair of quotation marks around them.
[[nodiscard]] inline std::string unquoted(std::string_view words)
{
    words = text::trimmedBlock(words);
    if (words.size() >= 2 && words.front() == words.back() && (words.front() == '\'' || words.front() == '"' || words.front() == '`')) words = words.substr(1, words.size() - 2);
    return std::string{words};
}

/// Whether `words` say where in code they stand: a call, a member, an index, a value given, or several names (`function restart`). One bare name or value
/// stands in too many places to say it, and a bracket in every one.
[[nodiscard]] inline bool quotesCode(std::string_view words)
{
    std::size_t names = 0;
    for (std::size_t i = 0; i < words.size(); ++i) names += text::isIdentifier(words[i]) && (i == 0 || !text::isIdentifier(words[i - 1])) ? 1 : 0;
    return names > 1 || (names == 1 && words.find_first_of("([.=") != std::string_view::npos);
}

/// A text that quotes are looked up in.
class Evidence
{
public:
    explicit Evidence(std::string_view text) : held_{spaceless(text)} {}
    /// Whether it holds the words of `quote`, however either is spaced or the quote is marked. Never for an empty quote.
    [[nodiscard]] bool holds(std::string_view quote) const
    {
        const std::string words = spaceless(unquoted(quote));
        return !words.empty() && held_.contains(words);
    }
    /// Whether there is nothing to quote.
    [[nodiscard]] bool empty() const { return held_.empty(); }

private:
    std::string held_;
};

/// Whether `prose` quotes words that stand in `target`: either the whole text stands there (a concise quote like `metres`), or a span marked in `"..."`, `` `...` ``
/// or `'...'` of at least `minChars` non-space characters does. One rule for A2 (arbitrator overturn), A3 (`PRIOR ... resolved`) and carried-finding closure.
[[nodiscard]] inline bool quotesFrom(std::string_view prose, const Evidence& target, std::size_t minChars = 2)
{
    if (target.empty()) return false;
    if (const std::string whole = spaceless(unquoted(prose)); whole.size() >= minChars && target.holds(prose)) return true;
    for (std::size_t i = 0; i < prose.size(); ++i) {
        const char q = prose[i];
        if (q != '"' && q != '`' && q != '\'') continue;
        if (q == '\'' && i > 0 && text::isIdentifier(prose[i - 1])) continue;   // apostrophe inside a word (don't, card's)
        const auto end = prose.find(q, i + 1);
        if (end == std::string_view::npos) continue;
        const std::string_view span = prose.substr(i + 1, end - i - 1);
        if (spaceless(span).size() >= minChars && target.holds(span)) return true;
        i = end;
    }
    return false;
}

}  // namespace sub0squad
