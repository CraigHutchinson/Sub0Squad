#include "sub0squad/finding_reply.hpp"

#include "model_rows.hpp"

#include <algorithm>
#include <cctype>
#include <regex>
#include <sstream>

namespace sub0squad {

namespace {

std::vector<std::string> idsIn(const std::string& text)
{
    static const std::regex id(R"(\bF\d+\b)");
    std::vector<std::string> out;
    for (std::sregex_iterator it(text.begin(), text.end(), id), end; it != end; ++it) out.push_back(it->str());
    return out;
}

/// A field without the markup a model puts around it.
std::string bare(std::string_view field)
{
    const auto from = field.find_first_not_of(" \t\r`*-");
    return from == std::string_view::npos ? std::string{} : std::string{field.substr(from, field.find_last_not_of(" \t\r`*") - from + 1)};
}

}  // namespace

std::vector<FindingAnswer> answersIn(std::string_view line)
{
    static const std::regex state(R"(\b(resolved|withdrawn|open)\b)", std::regex::icase);
    const auto parts = splitBars(line, 4);
    std::vector<FindingAnswer> out;
    std::smatch said;
    if (parts.size() < 3 || !std::regex_search(parts[2], said, state)) return out;
    std::string word = said[1];
    std::ranges::transform(word, word.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    for (std::string& id : idsIn(parts[1])) out.push_back({std::move(id), word, parts.size() > 3 ? parts[3] : std::string{}});
    return out;
}

std::vector<FindingDispute> disputesIn(std::string_view reply)
{
    static const std::regex item(R"((?:dev|test)-[a-z0-9_-]*[a-z0-9]|brief)", std::regex::icase);
    std::vector<FindingDispute> out;
    std::istringstream in{std::string{reply}};
    for (std::string line; std::getline(in, line);) {
        const std::string text = bare(line);
        if (!text.starts_with("DISPUTE")) continue;
        const auto parts = splitBars(text, 3);
        if (parts.size() < 3) continue;   // no reason, no dispute
        FindingDispute one{.id = {}, .about = bare(parts[1]), .why = bare(parts[2]), .whose = {}};
        if (const auto bar = one.why.rfind('|'); bar != std::string::npos)
            if (std::string last = bare(std::string_view{one.why}.substr(bar + 1)); std::regex_match(last, item)) {
                one.whose = std::move(last);
                one.why = bare(std::string_view{one.why}.substr(0, bar));
            }
        if (one.about.empty() || one.why.empty()) continue;
        const std::vector<std::string> ids = idsIn(parts[1]);
        if (ids.empty()) out.push_back(one);
        for (const std::string& id : ids) { one.id = id; out.push_back(one); }
    }
    return out;
}

std::string takeFindingId(std::string& text)
{
    static const std::regex named(R"(^[\s*`(\[]*(F\d+)[*`)\]]*\s*:(?:`(?=\s))?[*)\]]*\s*)");
    std::smatch m;
    if (!std::regex_search(text, m, named)) return {};
    std::string id = m[1];
    text.erase(0, static_cast<std::size_t>(m.length()));
    return id;
}

}  // namespace sub0squad
