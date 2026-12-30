#include "text_util.hpp"
#include "sub0squad/brief_amend.hpp"

#include "sub0squad/design.hpp"

#include <ranges>
#include <algorithm>
#include <cctype>
#include <format>
#include <regex>
#include <set>
#include <sstream>
#include <utility>

namespace sub0squad {

namespace {

constexpr std::string_view kDecisions = "## Decisions (binding: they override the brief below)\n";
constexpr std::string_view kOverrides = "## Overrides (each overrides what the brief below says)\n";
constexpr std::string_view kBody = "## Brief\n";

using text::isSpace;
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

/// The edit a `REPLACE` line's `<old> | <new>` asks for. Prefer the longest old quote the documents hold. A new quote that contains every occurrence
/// of that old prefix is evidence of an already-made edit. Otherwise a single space-delimited bar separates the sides; refuse an unresolved split.
Edit editOf(std::string_view said, std::string_view holds, std::string_view other = {})
{
    std::vector<std::size_t> candidates;
    std::vector<std::size_t> separated;
    const auto split = [&](std::size_t bar) { return Edit{trim(said.substr(0, bar)), trim(said.substr(bar + 1))}; };
    const auto held = [&](const std::string& words) { return !placesOf(holds, words).empty() || !placesOf(other, words).empty(); };
    const auto unquote = [&](Edit edit) {
        const auto quoted = [](const std::string& s) { return s.size() > 2 && s.front() == s.back() && (s.front() == '"' || s.front() == '\'' || s.front() == '`'); };
        if (quoted(edit.from) && quoted(edit.to) && !held(edit.from)) {
            Edit bare{edit.from.substr(1, edit.from.size() - 2), edit.to.substr(1, edit.to.size() - 2)};
            if (held(bare.from) || held(bare.to)) return bare;
        }
        return edit;
    };
    for (std::size_t bar = said.rfind('|'); bar != std::string_view::npos; bar = bar == 0 ? std::string_view::npos : said.rfind('|', bar - 1)) {
        if ((bar == 0 || isSpace(said[bar - 1])) && (bar + 1 == said.size() || isSpace(said[bar + 1]))) separated.push_back(bar);
        if (trim(said.substr(0, bar)).empty() || trim(said.substr(bar + 1)).empty()) continue;
        candidates.push_back(bar);
    }
    const Edit framed = separated.size() == 1 ? unquote(split(separated.front())) : Edit{};
    if (separated.size() == 1 && (framed.from.empty() || framed.to.empty())) return {};
    if (candidates.size() == 1) return unquote(split(candidates.front()));
    Edit oldMatch, newMatch;
    for (const std::size_t bar : candidates) {
        const Edit edit = unquote(split(bar));
        if (edit.from.size() > oldMatch.from.size() && held(edit.from)) oldMatch = edit;
        if (edit.to.size() > newMatch.to.size() && held(edit.to) && placesToEdit(holds, edit).empty() && placesToEdit(other, edit).empty()) newMatch = edit;
    }
    if (oldMatch.from.empty()) return separated.size() == 1 ? framed : newMatch;
    // A later replay of a table-row edit may find its shorter unchanged prefix as the old quote. Only prefer the new quote when it accounts
    // for every occurrence of that prefix; another copy of the new text elsewhere must never displace an actual old quote.
    const Edit already{oldMatch.from, newMatch.to};
    if (newMatch.to.size() > oldMatch.from.size() && placesToEdit(holds, already).empty() && placesToEdit(other, already).empty()) return newMatch;
    return oldMatch;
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

/// A rule as an entry above the brief: one line that is never read as the brief's own obligation or kit.
std::string entryOf(const std::string& rule)
{
    std::string line = trim(rule);
    std::ranges::replace(line, '\n', ' ');
    return readByHarness("- " + line).empty() ? line : "About " + line;
}

/// What a finding asks, without its pointer to an edit written beside it in the review: a reader of the brief has no review to look in.
std::string withoutPointer(const std::string& text)
{
    static const std::regex pointer(R"(\s*(?:\bFix:\s*)?\(?\bsee (?:the )?`?REPLACE`? lines?(?: (?:above|below|under this|that follows?))?\)?[.;]?)", std::regex::icase);
    return std::regex_replace(text, pointer, "");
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

/// The names a `Provides:` line offers: the first of each entry and every one that is called. An entry's parameters and result are not among them, so a
/// review may correct a signature or add to what a module offers; renaming or removing an offered name is not an edit's to make.
std::set<std::string, std::less<>> offeredBy(std::string_view line)
{
    std::set<std::string, std::less<>> names;
    std::string word;
    int depth = 0;
    bool entry = true;   // the next word opens an entry
    for (std::size_t i = line.find(':') + 1; i <= line.size(); ++i) {
        const char c = i < line.size() ? line[i] : ';';
        if (std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_') { word += c; continue; }
        if (!word.empty() && (c == '(' || (entry && depth == 0))) names.insert(word);
        if (!word.empty() && depth == 0) entry = false;
        word.clear();
        if (c == '(' || c == '{' || c == '[') ++depth;
        else if (c == ')' || c == '}' || c == ']') --depth;
        else if (depth <= 0 && (c == ';' || c == ',')) entry = true;
    }
    return names;
}

/// What the harness and the rest of the design read of each module by its place in a line, and the request the design opens with: what no edit may change.
std::vector<std::string> factsOf(std::string_view design)
{
    std::vector<std::string> out;
    bool request = false;
    std::istringstream lines{std::string{design}};
    for (std::string line; std::getline(lines, line);) {
        if (line.starts_with('#')) request = line == "## app";
        const auto says = [&](std::string_view key) { return line.starts_with(key); };
        if (request || line.starts_with('#') || says("Needs:") || says("Covers:") || says("Split:") || says("Size:") || says("Directive:")) out.push_back(line);
        else if (says("Provides:")) out.emplace_back("Provides:");
        else if (says("Observable:") || says("Check:")) out.push_back(line.substr(0, line.find(':')));
    }
    return out;
}

/// Whether `next` keeps what `design` states: every fact, every name a module offers where it offers it, and no name offered that another line already does.
bool keepsFacts(std::string_view design, std::string_view next)
{
    if (factsOf(next) != factsOf(design)) return false;
    const auto offers = [](std::string_view text) {
        std::vector<std::set<std::string, std::less<>>> out;
        std::istringstream lines{std::string{text}};
        for (std::string line; std::getline(lines, line);)
            if (line.starts_with("Provides:")) out.push_back(offeredBy(line));
        return out;
    };
    const auto before = offers(design), after = offers(next);
    for (std::size_t at = 0; at < before.size(); ++at) {
        if (!std::ranges::includes(after[at], before[at])) return false;
        for (const std::string& name : after[at])
            if (!before[at].contains(name) && std::ranges::any_of(before, [&](const auto& other) { return other.contains(name); })) return false;
    }
    return true;
}

/// The values `text` states: its numbers, and what it puts in quotation marks or backticks.
std::vector<std::string> valuesOf(const std::string& text)
{
    static const std::regex value(R"re(`([^`\n]+)`|"([^"\n]+)"|(?:^|[^\w])'([^'\n]+)'(?!\w)|(\b\d+(?:\.\d+)?)\b)re");
    std::vector<std::string> out;
    for (std::sregex_iterator it(text.begin(), text.end(), value), end; it != end; ++it)
        for (std::size_t group = 1; group < it->size(); ++group)
            if ((*it)[group].matched) out.push_back((*it)[group].str());
    return out;
}

/// Amend one quote in the design while keeping its module facts and the request intact.
std::string makeDesign(std::string& design, std::string_view brief, const Edit& edit)
{
    if (edit.from.empty()) return "it is not an unambiguous `<old words> | <new words>`";
    const auto places = placesToEdit(design, edit);
    if (places.empty()) return "its quote is not in the design";
    // A whole signature stated in several places is one fact: every statement of it changes together.
    static const std::regex signature(R"(^`?[A-Za-z_]\w*\(.*)");
    if (places.size() > 1 && !std::regex_match(edit.from, signature)) return "its quote is in the design more than once";
    for (const std::string& value : valuesOf(edit.to))
        if (placesOf(brief, value).empty() && placesOf(edit.from, value).empty()) return "the design brief does not state `" + value + "`";
    std::string next = design;
    for (const auto& [at, size] : std::views::reverse(places)) next.replace(at, size, edit.to);
    if (!keepsFacts(design, next)) return "it would change a module's heading or facts, or the request";
    design = std::move(next);
    return {};
}

/// Puts `line` at the end of the section of `body` headed `heading`, as an entry where that section ends in a list. Returns why not; "" when it did.
std::string addTo(std::string& body, std::string_view heading, std::string line)
{
    const auto titleOf = [](std::string_view text) {
        std::string title = trim(text);
        title = trim(title.substr(std::min(title.find_first_not_of('#'), title.size())));
        std::ranges::transform(title, title.begin(), [](char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); });
        return title;
    };
    const std::string wanted = titleOf(heading);
    if (wanted.empty() || line.empty()) return "it is not `<heading> | <line>`";
    if (!placesOf(body, line).empty()) return "the brief says it already";
    std::size_t found = 0, end = 0, last = std::string::npos;   // of the section: whether it is there, the end of its last line with words, and that line
    bool fenced = false, inside = false;
    for (std::size_t at = 0; at < body.size();) {
        const std::size_t stop = std::min(body.find('\n', at), body.size());
        const std::string_view said = std::string_view{body}.substr(at, stop - at);
        if (trim(said).starts_with("```")) fenced = !fenced;
        if (!fenced && said.starts_with('#') && (inside = titleOf(said) == wanted)) ++found;
        if (inside && !trim(said).empty()) { last = at; end = stop; }
        at = stop + 1;
    }
    if (found != 1) return found == 0 ? "the brief has no such heading" : "the brief has that heading more than once";
    const auto entry = [](std::string_view text) { return text.starts_with("- ") || text.starts_with("* "); };
    if (entry(std::string_view{body}.substr(last)) && !entry(line)) line.insert(0, "- ");
    std::string next = body;
    next.insert(end, "\n" + line);
    if (readByHarness(next) != readByHarness(body)) return "it would add a heading, an obligation or the kit";
    body = std::move(next);
    return {};
}

}  // namespace

BriefAmendment polishBrief(std::string_view brief, const std::vector<std::string>& replaced, const std::vector<std::string>& added)
{
    Parts parts = partsOf(brief);
    BriefAmendment out;
    const auto refuse = [&](const std::string& said, const std::string& why) { out.refused.push_back(trim(said) + ": " + why); };
    for (const std::string& said : replaced) {
        const Edit edit = editOf(said, textOf(parts));
        if (edit.from.empty()) { refuse(said, "it is not an unambiguous `<old words> | <new words>`"); continue; }
        Parts next = parts;
        if (const std::string why = make(next, edit); !why.empty()) { refuse(said, why); continue; }
        if (const auto lost = lostFrom(parts.body, textOf(next)); !lost.empty()) { refuse(said, "it would lose " + lost.front()); continue; }
        parts = std::move(next);
    }
    for (const std::string& said : added) {
        const auto bar = std::min(said.find('|'), said.size());
        if (const std::string why = addTo(parts.body, std::string_view{said}.substr(0, bar), trim(std::string_view{said}.substr(std::min(bar + 1, said.size())))); !why.empty()) refuse(said, why);
    }
    out.brief = textOf(parts);
    return out;
}

DesignAmendment amendDesign(std::string_view design, std::string_view brief, const std::vector<std::string>& edits)
{
    DesignAmendment out{.design = std::string{design}, .made = {}, .refused = {}};
    for (const std::string& said : edits) {
        const Edit edit = editOf(said, out.design);
        if (const std::string refused = makeDesign(out.design, brief, edit); refused.empty()) out.made.push_back(edit.to);
        else out.refused.push_back(trim(said) + ": " + refused);
    }
    return out;
}

Ruling amendByRuling(const DesignTexts& held, const std::vector<std::string>& edits, std::string_view elsewhere)
{
    Parts parts = partsOf(held.brief);
    Ruling out{.texts = held, .made = {}, .refused = {}};
    const auto requested = [](std::string_view brief) {
        std::vector<std::string> lines;
        for (const Obligation& one : obligationsOf(brief))
            if (one.id.starts_with('R')) lines.push_back(one.id + " " + one.text);
        return lines;
    };
    for (const std::string& said : edits) {
        const auto refuse = [&](const std::string& why) { out.refused.push_back(trim(said) + ": " + why); };
        const Edit edit = editOf(said, textOf(parts) + "\n" + out.texts.design + "\n" + std::string{elsewhere});
        if (edit.from.empty()) { refuse("it is not an unambiguous `<old words> | <new words>`"); continue; }
        Parts next = parts;
        const bool inBrief = !placesToEdit(textOf(next), edit).empty();
        if (const std::string why = inBrief ? make(next, edit) : std::string{}; !why.empty()) { refuse(why); continue; }
        if (requested(textOf(next)) != requested(textOf(parts))) { refuse("it rewords what the request itself obliges"); continue; }
        const bool inDesign = makeDesign(out.texts.design, textOf(next), edit).empty();
        if (!inBrief && !inDesign && placesToEdit(elsewhere, edit).empty()) { refuse("its quote is in neither the brief, the design nor a card"); continue; }
        parts = std::move(next);
        out.made.push_back(trim(said));
    }
    out.texts.brief = textOf(parts);
    return out;
}

bool amendText(std::string& text, const std::vector<std::string>& edits)
{
    bool changed = false;
    for (const std::string& said : edits) {
        const Edit edit = editOf(said, text);
        if (edit.from.empty()) continue;
        const auto places = placesToEdit(text, edit);
        for (const auto& [at, size] : std::views::reverse(places)) text.replace(at, size, edit.to);
        changed = changed || !places.empty();
    }
    return changed;
}

void amendCards(Plan& plan, const std::vector<std::string>& edits)
{
    for (WorkItem& item : plan.items) {
        WorkCard& card = item.card;
        (void)amendText(card.context, edits);
        (void)amendText(card.contract, edits);
        for (auto* list : {&card.acceptance, &card.notes, &card.examples})
            for (std::string& line : *list) (void)amendText(line, edits);
    }
}

std::vector<std::string> takeEdits(std::string& reply, std::string_view key)
{
    std::vector<std::string> out;
    std::string rest;
    for (std::size_t at = 0; at < reply.size();) {
        const std::size_t end = std::min(reply.find('\n', at), reply.size() - 1) + 1;
        const std::string line = reply.substr(at, end - at);
        at = end;
        const std::string said = trim(line);
        if (const auto bar = said.find('|'); said.starts_with(key) && bar != std::string::npos && said.find_first_not_of(' ', key.size()) == bar) out.push_back(said.substr(bar + 1));
        else rest += line;
    }
    if (!out.empty()) reply = rest.substr(std::min(rest.find_first_not_of(" \t\r\n"), rest.size()));
    return out;
}

DesignTexts amendTexts(const DesignTexts& held, std::vector<PlanFinding>& findings)
{
    Parts parts = partsOf(held.brief);
    std::string design = held.design;
    std::vector<std::string> notes;
    for (PlanFinding& finding : findings) {
        if (finding.severity == "overruled") continue;
        const bool noted = onBrief(finding) && finding.needsWork();
        const auto tell = [&](const std::string& what) { finding.outcome += (finding.outcome.empty() ? "" : "; ") + what; };
        for (const std::string& said : finding.replaces) {
            const Edit edit = editOf(said, textOf(parts), design);
            if (edit.from.empty()) {
                tell("the replacement is ambiguous or lacks one of its sides");
                continue;
            }
            const std::string refused = make(parts, edit);
            if (makeDesign(design, textOf(parts), edit).empty()) {
                tell("the module design now says: " + edit.to);
                if (!refused.empty()) continue;
            }
            if (refused.empty()) tell("the Design Brief now says: " + edit.to);
            else if (!placesOf(textOf(parts), edit.to).empty()) tell("the Design Brief already says: " + edit.to);
            else if (noted) {
                notes.push_back(entryOf(edit.to));
                tell("noted above the Design Brief (" + refused + "): " + edit.to);
            } else tell("the Design Brief is as it was: " + refused);
        }
        if (finding.replaces.empty() && noted) {
            notes.push_back(entryOf(withoutPointer(finding.text)));
            tell("noted above the Design Brief: it quotes no words to replace");
        }
    }
    addRules(parts.overrides, notes);
    return {.brief = textOf(parts), .design = std::move(design)};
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
