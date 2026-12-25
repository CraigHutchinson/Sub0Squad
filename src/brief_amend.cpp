#include "sub0squad/brief_amend.hpp"

#include "sub0squad/design.hpp"

#include <algorithm>
#include <cctype>
#include <format>
#include <optional>
#include <set>
#include <sstream>
#include <utility>

namespace sub0squad {

namespace {

constexpr std::string_view kDecisions = "## Decisions (binding: they override the brief below)\n";
constexpr std::string_view kOverrides = "## Overrides (each overrides what the brief below says)\n";
constexpr std::string_view kBody = "## Brief\n";

bool isSpace(char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; }
bool isWord(char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_'; }

std::string trim(std::string_view s)
{
    while (!s.empty() && isSpace(s.front())) s.remove_prefix(1);
    while (!s.empty() && isSpace(s.back())) s.remove_suffix(1);
    return std::string{s};
}

/// A brief in its parts: the two lists above it, each entry without its bullet, and the brief itself.
struct Parts
{
    std::vector<std::string> decisions, overrides;
    std::string body;
};

Parts partsOf(std::string_view brief)
{
    Parts out;
    const auto list = [&](std::string_view heading, std::vector<std::string>& into) {
        if (!brief.starts_with(heading)) return;
        brief.remove_prefix(heading.size());
        while (brief.starts_with("- ")) {
            const auto end = std::min(brief.find('\n'), brief.size());
            into.emplace_back(brief.substr(2, end - 2));
            brief.remove_prefix(std::min(end + 1, brief.size()));
        }
        if (brief.starts_with('\n')) brief.remove_prefix(1);
    };
    list(kDecisions, out.decisions);
    list(kOverrides, out.overrides);
    if ((!out.decisions.empty() || !out.overrides.empty()) && brief.starts_with(kBody)) brief.remove_prefix(kBody.size());
    out.body = brief;
    return out;
}

std::string textOf(std::string_view heading, const std::vector<std::string>& entries)
{
    if (entries.empty()) return {};
    std::string out{heading};
    for (const std::string& entry : entries) out += "- " + entry + "\n";
    return out;
}

std::string textOf(const Parts& parts)
{
    std::string out = textOf(kDecisions, parts.decisions);
    if (const std::string overrides = textOf(kOverrides, parts.overrides); !overrides.empty()) out += (out.empty() ? "" : "\n") + overrides;
    if (out.empty()) return parts.body;
    return parts.body.empty() ? out : out + "\n" + std::string{kBody} + parts.body;
}

/// Where `words` stand in `text`, as offset and length: a run of white space matches any other (a brief wraps its lines), and a word is never cut.
std::vector<std::pair<std::size_t, std::size_t>> placesOf(std::string_view text, std::string_view words)
{
    std::vector<std::pair<std::size_t, std::size_t>> out;
    if (words.empty()) return out;
    for (std::size_t start = 0; start < text.size(); ++start) {
        if (text[start] != words.front() || (start > 0 && isWord(words.front()) && isWord(text[start - 1]))) continue;
        std::size_t at = start, i = 0;
        while (i < words.size() && at < text.size()) {
            if (isSpace(words[i]) && isSpace(text[at])) {
                while (i < words.size() && isSpace(words[i])) ++i;
                while (at < text.size() && isSpace(text[at])) ++at;
            } else if (words[i] == text[at]) { ++i; ++at; }
            else break;
        }
        if (i < words.size() || (at < text.size() && isWord(words.back()) && isWord(text[at]))) continue;
        out.emplace_back(start, at - start);
        start = at - 1;
    }
    return out;
}

struct Edit { std::string from, to; };

/// The places an edit is still to be made: not those that already read as it leaves them (its new words may hold the old ones).
std::vector<std::pair<std::size_t, std::size_t>> placesToEdit(std::string_view text, const Edit& edit)
{
    auto places = placesOf(text, edit.from);
    const auto made = placesOf(text, edit.to);
    std::erase_if(places, [&](const auto& place) {
        return std::ranges::any_of(made, [&](const auto& done) { return place.first >= done.first && place.first + place.second <= done.first + done.second; });
    });
    return places;
}

/// The edit a `REPLACE` line's `<old> | <new>` asks for. Either side may hold a bar of its own (a table's row), so the old words are the most of the line that
/// `holds` them; quotation marks put round both sides are not part of them.
Edit editOf(std::string_view said, const std::string& holds)
{
    std::optional<Edit> first;
    for (std::size_t bar = said.rfind('|'); bar != std::string_view::npos; bar = bar == 0 ? std::string_view::npos : said.rfind('|', bar - 1)) {
        Edit edit{trim(said.substr(0, bar)), trim(said.substr(bar + 1))};
        if (edit.from.empty() || edit.to.empty()) continue;
        if (!placesOf(holds, edit.from).empty()) return edit;
        const auto quoted = [](const std::string& s) { return s.size() > 2 && s.front() == s.back() && (s.front() == '"' || s.front() == '\'' || s.front() == '`'); };
        if (quoted(edit.from) && quoted(edit.to)) {
            Edit bare{edit.from.substr(1, edit.from.size() - 2), edit.to.substr(1, edit.to.size() - 2)};
            if (!placesOf(holds, bare.from).empty() || !placesOf(holds, bare.to).empty()) return bare;
        }
        first = std::move(edit);
    }
    return first.value_or(Edit{});
}

/// What the harness reads in a brief by its place in a line: the headings, the ids of the obligations and the kit.
std::vector<std::string> readByHarness(std::string_view brief)
{
    std::vector<std::string> out;
    std::istringstream lines{std::string{brief}};
    for (std::string line; std::getline(lines, line);) {
        const auto start = line.find_first_not_of(" \t`*-");
        if (start != std::string::npos && (line.starts_with('#') || line.substr(start).starts_with("Kit:") || line.substr(start).starts_with("kit:"))) out.push_back(line);
    }
    for (const Obligation& obligation : obligationsOf(brief)) out.push_back(obligation.id);
    return out;
}

/// Whether two rules are about the same thing: they quote the same names (an item's id only says who is told), or quote none and use mostly the same words.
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

/// A rule as an entry above the brief: one line that is never read as the brief's own obligation or kit.
std::string entryOf(const std::string& rule)
{
    std::string line = trim(rule);
    std::ranges::replace(line, '\n', ' ');
    return readByHarness("- " + line).empty() ? line : "About " + line;
}

/// Adds `rules`, which came together, to `list`: each takes the place of what the list said of the same matter before.
void addRules(std::vector<std::string>& list, const std::vector<std::string>& rules)
{
    std::erase_if(list, [&](const std::string& old) { return std::ranges::any_of(rules, [&](const std::string& rule) { return sameMatter(old, rule); }); });
    for (const std::string& rule : rules)
        if (!std::ranges::contains(list, rule)) list.push_back(rule);
}

/// Makes `edit` in the brief, else in what stands above it. Returns why it was not made; "" when it was.
std::string make(Parts& parts, const Edit& edit)
{
    std::vector<std::string*> held;
    if (!placesToEdit(parts.body, edit).empty()) held.push_back(&parts.body);
    else
        for (auto* list : {&parts.decisions, &parts.overrides})
            for (std::string& entry : *list)
                if (!placesToEdit(entry, edit).empty()) held.push_back(&entry);
    if (held.empty()) return "its quote is not in the brief";
    const auto places = placesToEdit(*held.front(), edit);
    if (held.size() > 1 || places.size() > 1) return "its quote is in the brief more than once";
    std::string next = *held.front();
    next.replace(places[0].first, places[0].second, edit.to);
    if (held.front() != &parts.body) next = entryOf(next);
    else {
        if (readByHarness(next) != readByHarness(parts.body)) return "it would lose a heading, an obligation or the kit";
        std::erase_if(parts.overrides, [&](const std::string& old) { return sameMatter(old, edit.to); });   // only noted before: the brief itself says it now
    }
    *held.front() = std::move(next);
    return {};
}

}  // namespace

bool onBrief(const PlanFinding& finding)
{
    std::string item;
    for (const char c : finding.item)
        if (isWord(c)) item += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return finding.category == "brief-errata" || item == "brief" || item == "designbrief" || item == "designbriefmd";
}

std::string amendBrief(std::string_view brief, std::vector<PlanFinding>& findings)
{
    Parts parts = partsOf(brief);
    std::vector<std::string> notes;
    for (PlanFinding& finding : findings) {
        if (finding.severity == "overruled") continue;
        const bool noted = onBrief(finding) && finding.needsWork();
        const auto tell = [&](const std::string& what) { finding.outcome += (finding.outcome.empty() ? "" : "; ") + what; };
        for (const std::string& said : finding.replaces) {
            const Edit edit = editOf(said, textOf(parts));
            const std::string refused = make(parts, edit);
            if (refused.empty()) tell("the Design Brief now says: " + edit.to);
            else if (!placesOf(textOf(parts), edit.to).empty()) tell("the Design Brief already says: " + edit.to);
            else if (noted) {
                notes.push_back(entryOf(edit.to));
                tell("noted above the Design Brief (" + refused + "): " + edit.to);
            } else tell("the Design Brief is as it was: " + refused);
        }
        if (finding.replaces.empty() && noted) {
            notes.push_back(entryOf(finding.text));
            tell("noted above the Design Brief: it quotes no words to replace");
        }
    }
    addRules(parts.overrides, notes);
    return textOf(parts);
}

std::string decideInBrief(std::string_view brief, const std::vector<std::string>& rules)
{
    Parts parts = partsOf(brief);
    std::vector<std::string> entries;
    for (const std::string& rule : rules) entries.push_back(entryOf(rule));
    addRules(parts.decisions, entries);
    return textOf(parts);
}

std::string decisionsOf(std::string_view brief) { return textOf(kDecisions, partsOf(brief).decisions); }

}  // namespace sub0squad
