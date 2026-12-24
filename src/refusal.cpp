#include "sub0squad/refusal.hpp"

#include "json_util.hpp"

#include <algorithm>
#include <cctype>
#include <format>
#include <iterator>

namespace sub0squad {

namespace {

[[nodiscard]] bool wordAt(std::string_view text, std::size_t at, std::size_t size)
{
    const auto word = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '-'; };
    return (at == 0 || !word(text[at - 1])) && (at + size >= text.size() || !word(text[at + size]));
}

}  // namespace

Refusal refusalAt(std::string rule, std::string path, std::string_view source, std::size_t offset, std::string match, std::string message)
{
    offset = std::min(offset, source.size());
    const std::size_t begin = offset == 0 ? 0 : source.rfind('\n', offset - 1) + 1;   // npos + 1 is 0: the first line
    const std::size_t newline = source.find('\n', offset);
    std::string_view line = source.substr(begin, newline == std::string_view::npos ? std::string_view::npos : newline - begin);
    while (!line.empty() && std::isspace(static_cast<unsigned char>(line.front()))) line.remove_prefix(1);
    while (!line.empty() && std::isspace(static_cast<unsigned char>(line.back()))) line.remove_suffix(1);
    const int number = static_cast<int>(std::count(source.begin(), source.begin() + static_cast<std::ptrdiff_t>(begin), '\n')) + 1;
    return {std::move(rule), std::move(path), number, std::move(match), std::string{line}, std::move(message)};
}

std::string describe(const Refusal& r)
{
    const std::string where = r.line > 0 ? std::format("\n  line {}: {}", r.line, r.excerpt) : std::string{};
    return std::format("{}{}\n  (rule {})", r.message, where, r.rule);
}

std::string toJson(const RefusedPass& pass)
{
    json::Writer w;
    w.beginObject().kv("schema", "refusals-1").kv("attempt", pass.attempt).kv("filesId", pass.filesId).key("refusals").beginArray();
    for (const Refusal& r : pass.refusals)
        w.beginObject().kv("rule", r.rule).kv("path", r.path).kv("line", r.line).kv("match", r.match).kv("excerpt", r.excerpt).kv("message", r.message).endObject();
    w.endArray().key("disputed").beginArray();
    for (const auto& rule : pass.disputed) w.str(rule);
    w.endArray().endObject();
    return w.take() + "\n";
}

std::optional<RefusedPass> refusedPassFromJson(std::string_view text)
{
    if (text.empty()) return std::nullopt;
    RefusedPass pass;
    std::string schema;
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string_view key = json::keyOf(f);
                if (key == "schema") schema = json::toString(f.value());
                else if (key == "attempt") pass.attempt = static_cast<int>(f.value().get_int64());
                else if (key == "filesId") pass.filesId = json::toString(f.value());
                else if (key == "disputed") for (auto rule : f.value().get_array()) pass.disputed.push_back(json::toString(rule.value()));
                else if (key == "refusals")
                    for (auto entry : f.value().get_array()) {
                        Refusal r;
                        for (auto g : entry.get_object()) {
                            const std::string_view k = json::keyOf(g);
                            if (k == "rule") r.rule = json::toString(g.value());
                            else if (k == "path") r.path = json::toString(g.value());
                            else if (k == "line") r.line = static_cast<int>(g.value().get_int64());
                            else if (k == "match") r.match = json::toString(g.value());
                            else if (k == "excerpt") r.excerpt = json::toString(g.value());
                            else if (k == "message") r.message = json::toString(g.value());
                            else throw simdjson::simdjson_error{simdjson::INCORRECT_TYPE};   // a field nobody reads is refused, not dropped
                        }
                        pass.refusals.push_back(std::move(r));
                    }
                else throw simdjson::simdjson_error{simdjson::INCORRECT_TYPE};
            }
        });
    } catch (const simdjson::simdjson_error&) { return std::nullopt; }
    if (schema != "refusals-1") return std::nullopt;
    return pass;
}

std::string toJson(const RuleOnTrial& trial)
{
    json::Writer w;
    w.beginObject().kv("rule", trial.rule).key("attempts").beginArray();
    for (const int attempt : trial.attempts) w.num(static_cast<std::int64_t>(attempt));
    w.endArray().endObject();
    return w.take();
}

std::optional<RuleOnTrial> ruleOnTrialFromJson(std::string_view text)
{
    RuleOnTrial trial;
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string_view key = json::keyOf(f);
                if (key == "rule") trial.rule = json::toString(f.value());
                else if (key == "attempts") for (auto a : f.value().get_array()) trial.attempts.push_back(static_cast<int>(a.value().get_int64()));
                else throw simdjson::simdjson_error{simdjson::INCORRECT_TYPE};
            }
        });
    } catch (const simdjson::simdjson_error&) { return std::nullopt; }
    if (trial.rule.empty()) return std::nullopt;
    return trial;
}

bool disputes(std::string_view concerns, std::string_view rule)
{
    if (rule.empty()) return false;
    static constexpr std::string_view head = "## CONCERN: ";
    for (std::size_t at = concerns.find(head); at != std::string_view::npos;) {
        const std::size_t next = concerns.find(head, at + head.size());
        const std::string_view block = concerns.substr(at + head.size(), next == std::string_view::npos ? std::string_view::npos : next - at - head.size());
        if (block.starts_with("wrong") || block.starts_with("contradictory"))
            for (auto found = block.find(rule); found != std::string_view::npos; found = block.find(rule, found + 1))
                if (wordAt(block, found, rule.size())) return true;
        at = next;
    }
    return false;
}

std::optional<SuspectRefusal> suspectRefusal(const RefusedPass& now, const std::vector<RefusedPass>& before)
{
    std::vector<const RefusedPass*> earlier;
    for (const RefusedPass& p : before)
        if (p.attempt < now.attempt) earlier.push_back(&p);
    std::ranges::sort(earlier, std::ranges::greater{}, &RefusedPass::attempt);
    for (const Refusal& r : now.refusals) {
        if (std::ranges::find(now.disputed, r.rule) == now.disputed.end()) continue;
        SuspectRefusal suspect{r, {now.attempt}};
        const RefusedPass* next = &now;
        for (const RefusedPass* p : earlier) {
            if (p->filesId == next->filesId) break;   // the same work sent again: that repeat is the worker's
            const bool same = std::ranges::any_of(p->refusals, [&](const Refusal& q) { return q.rule == r.rule && q.path == r.path && q.match == r.match; });
            if (!same) break;
            suspect.attempts.push_back(p->attempt);
            next = p;
        }
        if (suspect.attempts.size() < 2) continue;
        std::ranges::reverse(suspect.attempts);
        return suspect;
    }
    return std::nullopt;
}

}  // namespace sub0squad
