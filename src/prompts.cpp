// The prompt renderer (include/sub0squad/prompts.hpp, docs/architecture/prompt-sources.md section 3).
#include "sub0squad/prompts.hpp"
#include "sub0canvas/reply_forms.hpp"

#include <algorithm>
#include <cctype>
#include <format>
#include <memory>
#include <mutex>
#include <set>

namespace sub0squad {

namespace {

struct Node
{
    enum class Kind { text, var, dot, join, partial, section, inverted } kind = Kind::text;
    std::string text;   ///< the text, the value name, the partial id or the join separator
    std::string name;   ///< the value name of a join; for a partial "ownline" when its tag stood alone on a line that goes on (the line break is kept after the partial)
    std::vector<Node> children;
};

using Template = std::vector<Node>;

bool isNameChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-' || c == '.'; }

std::string trim(std::string_view s)
{
    while (!s.empty() && s.front() == ' ') s.remove_prefix(1);
    while (!s.empty() && s.back() == ' ') s.remove_suffix(1);
    return std::string{s};
}

std::string unescapeSeparator(std::string_view quoted, std::string_view id)
{
    if (quoted.size() < 2 || quoted.front() != '"' || quoted.back() != '"') throw PromptError{std::format("{}: a join separator is a quoted string", id)};
    std::string out;
    for (std::size_t i = 1; i + 1 < quoted.size(); ++i) {
        if (quoted[i] == '\\' && i + 2 < quoted.size()) {
            ++i;
            out += quoted[i] == 'n' ? '\n' : quoted[i] == 't' ? '\t' : quoted[i];
        } else out += quoted[i];
    }
    return out;
}

Template parse(std::string_view source, std::string_view id)
{
    if (source.ends_with('\n')) source.remove_suffix(1);
    Template root;
    std::vector<Template*> stack{&root};
    std::vector<std::pair<std::string, Node::Kind>> open;
    std::string text;
    const auto flush = [&] {
        if (!text.empty()) stack.back()->push_back({Node::Kind::text, text, {}, {}});
        text.clear();
    };
    std::size_t pos = 0;
    while (pos < source.size()) {
        const std::size_t at = source.find("{{", pos);
        if (at == std::string_view::npos) { text += source.substr(pos); break; }
        text += source.substr(pos, at - pos);
        if (source.substr(at).starts_with("{{{{}}")) { text += "{{"; pos = at + 6; continue; }
        const std::size_t end = source.find("}}", at + 2);
        if (end == std::string_view::npos) throw PromptError{std::format("{}: a tag is not closed", id)};
        const std::string inner = trim(source.substr(at + 2, end - at - 2));
        pos = end + 2;
        const char lead = inner.empty() ? ' ' : inner.front();
        const bool structural = lead == '#' || lead == '^' || lead == '/' || lead == '>' || lead == '!';
        bool ownLine = false;   // a standalone tag whose line is followed by another line
        if (structural) {   // a standalone tag takes its whole line with it
            std::size_t back = at;
            while (back > 0 && (source[back - 1] == ' ' || source[back - 1] == '\t')) --back;
            std::size_t after = pos;
            while (after < source.size() && (source[after] == ' ' || source[after] == '\t')) ++after;
            if ((back == 0 || source[back - 1] == '\n') && (after == source.size() || source[after] == '\n')) {
                text.resize(text.size() - (at - back));
                ownLine = after < source.size();
                pos = ownLine ? after + 1 : after;
            }
        }
        const std::string name = inner.substr(structural ? 1 : 0);
        switch (lead) {
        case '!': break;
        case '>': flush(); stack.back()->push_back({Node::Kind::partial, trim(name), ownLine ? "ownline" : "", {}}); break;
        case '#':
        case '^': {
            flush();
            const std::string key = trim(name);
            stack.back()->push_back({lead == '#' ? Node::Kind::section : Node::Kind::inverted, key, {}, {}});
            open.push_back({key, stack.back()->back().kind});
            stack.push_back(&stack.back()->back().children);
            break;
        }
        case '/': {
            flush();
            if (open.empty() || open.back().first != trim(name)) throw PromptError{std::format("{}: {{{{/{}}}}} closes nothing that is open", id, trim(name))};
            open.pop_back();
            stack.pop_back();
            break;
        }
        default: {
            flush();
            if (inner == ".") { stack.back()->push_back({Node::Kind::dot, {}, {}, {}}); break; }
            const auto slash = inner.find("/join");
            if (slash != std::string::npos) {
                stack.back()->push_back({Node::Kind::join, unescapeSeparator(trim(std::string_view{inner}.substr(slash + 5)), id), inner.substr(0, slash), {}});
                break;
            }
            if (!std::ranges::all_of(inner, isNameChar)) throw PromptError{std::format("{}: '{}' is not a value name", id, inner)};
            stack.back()->push_back({Node::Kind::var, inner, {}, {}});
        }
        }
    }
    flush();
    if (!open.empty()) throw PromptError{std::format("{}: section '{}' is never closed", id, open.back().first)};
    return root;
}

class Renderer
{
public:
    Renderer(std::span<const EmbeddedFile> files, const PromptValues& values) : files_(files), values_(values) {}

    std::string render(std::string_view id)
    {
        std::string out;
        renderPrompt(id, out);
        return out;
    }

    static void collect(std::span<const EmbeddedFile> files, std::string_view id, std::set<std::string>& names, std::vector<std::string>& stack)
    {
        if (std::ranges::find(stack, std::string{id}) != stack.end()) throw PromptError{std::format("{}: partial cycle", id)};
        stack.emplace_back(id);
        const Template tpl = parse(source(files, id), id);
        walk(tpl, [&](const Node& n) {
            if (n.kind == Node::Kind::partial) collect(files, n.text, names, stack);
            else if (n.kind == Node::Kind::var || n.kind == Node::Kind::section || n.kind == Node::Kind::inverted) names.insert(n.text);
            else if (n.kind == Node::Kind::join) names.insert(n.name);
        });
        stack.pop_back();
    }

private:
    template <class F> static void walk(const Template& tpl, const F& f)
    {
        for (const Node& n : tpl) { f(n); walk(n.children, f); }
    }

    static std::string_view source(std::span<const EmbeddedFile> files, std::string_view id)
    {
        // `forms/*` are the reply forms of the parser itself (sub0canvas/reply_forms.hpp): one source for what a model is taught and what is read
        namespace forms = sub0canvas::reply_forms;
        if (id == "forms/search-replace") return forms::kSearchReplace;
        if (id == "forms/symbol") return forms::kSymbol;
        if (id == "forms/file") return forms::kFile;
        if (id == "forms/file-until") return forms::kFileUntil;
        const std::string path = std::format("prompts/{}.md", id);
        for (const EmbeddedFile& f : files) if (f.path == path) return f.content;
        throw PromptError{std::format("there is no prompt '{}'", id)};
    }

    const PromptValue& lookup(const std::string& name, std::string_view id)
    {
        const auto it = values_.find(name);
        if (it == values_.end()) throw PromptError{std::format("{}: no value '{}' was passed", id, name)};
        used_.insert(name);
        return it->second;
    }

    void renderPrompt(std::string_view id, std::string& out)
    {
        if (std::ranges::find(stack_, std::string{id}) != stack_.end()) throw PromptError{std::format("{}: partial cycle", id)};
        stack_.emplace_back(id);
        const Template tpl = parse(source(files_, id), id);
        renderNodes(tpl, id, nullptr, out);
        stack_.pop_back();
    }

    void renderNodes(const Template& nodes, std::string_view id, const std::string* item, std::string& out)
    {
        for (const Node& n : nodes) {
            switch (n.kind) {
            case Node::Kind::text: out += n.text; break;
            case Node::Kind::dot:
                if (!item) throw PromptError{std::format("{}: {{{{.}}}} outside a list section", id)};
                out += *item;
                break;
            case Node::Kind::var: {
                const PromptValue& v = lookup(n.text, id);
                const auto* s = std::get_if<std::string>(&v);
                if (!s) throw PromptError{std::format("{}: '{}' is not a text value (use a section or /join)", id, n.text)};
                out += *s;
                break;
            }
            case Node::Kind::join: {
                const PromptValue& v = lookup(n.name, id);
                const auto* l = std::get_if<std::vector<std::string>>(&v);
                if (!l) throw PromptError{std::format("{}: '{}' is not a list", id, n.name)};
                for (std::size_t i = 0; i < l->size(); ++i) out += (i ? n.text : std::string{}) + (*l)[i];
                break;
            }
            case Node::Kind::partial:
                renderPrompt(n.text, out);
                // a file's final newline is dropped when it is read, so a partial on a line of its own would run into the next line: keep the break (unless the partial ends in one already)
                if (n.name == "ownline" && !out.empty() && out.back() != '\n') out += '\n';
                break;
            case Node::Kind::section:
            case Node::Kind::inverted: {
                const PromptValue& v = lookup(n.text, id);
                const bool inverted = n.kind == Node::Kind::inverted;
                if (const auto* l = std::get_if<std::vector<std::string>>(&v)) {
                    if (inverted) { if (l->empty()) renderNodes(n.children, id, item, out); }
                    else for (const std::string& each : *l) renderNodes(n.children, id, &each, out);
                    break;
                }
                const bool truthy = std::holds_alternative<bool>(v) ? std::get<bool>(v) : !std::get<std::string>(v).empty();
                if (truthy != inverted) renderNodes(n.children, id, item, out);
                break;
            }
            }
        }
    }

    std::span<const EmbeddedFile> files_;
    const PromptValues& values_;
    std::set<std::string> used_;
    std::vector<std::string> stack_;
};

std::vector<std::string> promptIds(std::span<const EmbeddedFile> files)
{
    std::vector<std::string> ids;
    for (const EmbeddedFile& f : files)
        if (f.path.starts_with("prompts/") && f.path.ends_with(".md")) ids.emplace_back(f.path.substr(8, f.path.size() - 11));
    std::ranges::sort(ids);
    return ids;
}

}  // namespace

std::string renderPrompt(std::span<const EmbeddedFile> files, std::string_view id, const PromptValues& values)
{
    // The names the tags read, partials followed: every one must be passed and nothing else may be, whichever branch a render takes.
    std::set<std::string> names;
    std::vector<std::string> stack;
    Renderer::collect(files, id, names, stack);
    for (const std::string& name : names)
        if (!values.contains(name)) throw PromptError{std::format("{}: no value '{}' was passed", id, name)};
    for (const auto& [name, value] : values)
        if (!names.contains(name)) throw PromptError{std::format("{}: the value '{}' is passed but no tag reads it", id, name)};
    Renderer renderer{files, values};
    return renderer.render(id);
}

std::string renderPrompt(std::string_view id, const PromptValues& values) { return renderPrompt(embeddedRegistryFiles(), id, values); }

std::vector<PromptInfo> listPrompts(std::span<const EmbeddedFile> files)
{
    std::vector<PromptInfo> out;
    for (const std::string& id : promptIds(files)) {
        std::set<std::string> names;
        std::vector<std::string> stack;
        Renderer::collect(files, id, names, stack);
        out.push_back({id, {names.begin(), names.end()}});
    }
    return out;
}

std::vector<PromptInfo> listPrompts() { return listPrompts(embeddedRegistryFiles()); }

bool knownScope(std::string_view name) { return name == "asked" || name == "relevant" || name == "ambitious"; }

ScopeLevel scopeLevel(std::string_view name)
{
    const std::string_view level = knownScope(name) ? name : kDefaultScope;
    constexpr int kAll = 1 << 20;   // ambitious leaves the process's own round counts as they are
    const int ideation = level == "asked" ? 0 : level == "relevant" ? 2 : kAll;
    const int design = level == "asked" ? 1 : level == "relevant" ? 3 : kAll;
    const int plan = level == "asked" ? 1 : level == "relevant" ? 2 : kAll;
    const int enhance = level == "asked" ? 0 : level == "relevant" ? 1 : kAll;
    return {std::string{level}, renderPrompt("scope/" + std::string{level}), ideation, design, plan, enhance};
}

bool knownPolish(std::string_view name) { return name == "none" || name == "standard" || name == "high" || name == "max"; }

PolishLevel polishLevel(std::string_view name, std::string_view scopeFallback)
{
    std::string_view level = name;
    if (!knownPolish(level)) {
        const std::string_view scope = knownScope(scopeFallback) ? scopeFallback : kDefaultScope;
        level = scope == "asked" ? "none" : scope == "relevant" ? "standard" : "high";
    }
    if (level == "none") return {"none", 0, 3, 0, false, false};
    if (level == "standard") return {"standard", 1, 2, 3, false, true};
    if (level == "high") return {"high", 3, 2, 3, true, true};
    return {"max", 5, 2, 3, true, true};
}

std::size_t windowRoom(int contextTokens, int share)
{
    return static_cast<std::size_t>(std::max(1500L, static_cast<long>(contextTokens) * 3 / std::max(share, 1)));
}

std::string fitText(std::string_view text, std::size_t room, std::string_view readPath)
{
    if (text.size() <= room) return std::string{text};
    std::vector<std::string> lines;
    for (std::size_t at = 0; at < text.size();) {
        const std::size_t end = std::min(text.find('\n', at), text.size());
        std::string_view line = text.substr(at, end - at);
        while (!line.empty() && (line.back() == ' ' || line.back() == '\t' || line.back() == '\r')) line.remove_suffix(1);
        if (!line.empty() || (!lines.empty() && !lines.back().empty())) lines.emplace_back(line);
        at = end + 1;
    }
    std::size_t size = 0;
    for (const auto& line : lines) size += line.size() + 1;
    const auto joined = [&](std::size_t from, std::size_t to) {
        std::string out;
        for (std::size_t i = from; i < to; ++i) out += lines[i] + "\n";
        return out;
    };
    if (size <= room) return joined(0, lines.size());
    std::size_t head = 0, used = 0;
    while (head < lines.size() && used + lines[head].size() + 1 <= room * 2 / 3) used += lines[head++].size() + 1;
    std::size_t tail = lines.size();
    while (tail > head && used + lines[tail - 1].size() + 1 <= room) used += lines[--tail].size() + 1;
    const std::string more = readPath.empty() ? std::string{} : " — read the rest with === READ: " + std::string{readPath} + " ===";
    if (head == 0 && tail == lines.size()) {   // one line, longer than the room
        std::size_t cut = lines.front().rfind(' ', room);
        if (cut == std::string::npos || cut == 0) for (cut = std::min(room, lines.front().size()); cut > 0 && (static_cast<unsigned char>(lines.front()[cut]) & 0xC0) == 0x80;) --cut;
        return lines.front().substr(0, cut) + " [... the rest of a long line left out" + more + "]";
    }
    return joined(0, head) + "[... " + std::to_string(tail - head) + " lines left out" + more + " ...]\n" + joined(tail, lines.size());
}

}  // namespace sub0squad
