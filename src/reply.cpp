#include "sub0squad/reply.hpp"

#include "json_util.hpp"

#include <algorithm>
#include <format>
#include <vector>

namespace sub0squad {

namespace {

/// Whether `text` is one well-formed JSON object and nothing else.
bool wellFormed(std::string_view text)
{
    simdjson::dom::parser parser;
    simdjson::dom::element read;
    return parser.parse(simdjson::padded_string{text}).get(read) == simdjson::SUCCESS && read.is_object();
}

/// The object in `reply` with the usual slips mended; "" when it holds none.
std::string mended(std::string_view reply)
{
    const auto first = reply.find('{');
    if (first == std::string::npos) return {};
    std::string out;
    std::vector<char> stack;
    bool inString = false;
    const auto stripTrailingComma = [&]() {
        std::size_t end = out.size();
        while (end > 0 && (out[end - 1] == ' ' || out[end - 1] == '\n' || out[end - 1] == '\t' || out[end - 1] == '\r')) --end;
        if (end > 0 && out[end - 1] == ',') out.erase(end - 1, 1);
    };
    for (std::size_t i = first; i < reply.size(); ++i) {
        const char c = reply[i];
        if (inString) {
            if (c == '\\' && i + 1 < reply.size()) { out += c; out += reply[++i]; continue; }
            if (c == '\n') { out += "\\n"; continue; }
            if (c == '"') {   // a quote closes the string only before , : ] } or the end; any other quote is part of the text
                std::size_t j = i + 1;
                while (j < reply.size() && (reply[j] == ' ' || reply[j] == '\n' || reply[j] == '\t' || reply[j] == '\r')) ++j;
                bool closes = j >= reply.size() || reply[j] == ':' || reply[j] == ']' || reply[j] == '}';
                if (!closes && reply[j] == ',') {   // a comma closes the string only when a JSON value or key follows it: `run("ARG1", ...)` is text
                    std::size_t k = j + 1;
                    while (k < reply.size() && (reply[k] == ' ' || reply[k] == '\n' || reply[k] == '\t' || reply[k] == '\r')) ++k;
                    closes = k >= reply.size() || std::string_view{"\"{[-0123456789tfn]}"}.find(reply[k]) != std::string::npos;
                    if (closes && !stack.empty() && stack.back() == '{' && k < reply.size() && reply[k] == '"') {   // in an object a value is followed by a KEY: a string and then a colon
                        std::size_t e = k + 1;
                        while (e < reply.size() && reply[e] != '"' && reply[e] != '\n') e += reply[e] == '\\' ? 2 : 1;
                        std::size_t after = e + 1;
                        while (after < reply.size() && (reply[after] == ' ' || reply[after] == '\n' || reply[after] == '\t')) ++after;
                        closes = after < reply.size() && reply[after] == ':';
                    }
                }
                if (closes) { inString = false; out += c; } else out += "\\\"";
                continue;
            }
            out += c;
            continue;
        }
        if (c == '"') { inString = true; out += c; continue; }
        if (c == '{' || c == '[') { stack.push_back(c); out += c; continue; }
        if (c == '}' || c == ']') {
            const char want = c == '}' ? '{' : '[';
            if (std::find(stack.begin(), stack.end(), want) == stack.end()) continue;   // a closer nothing opened
            while (stack.back() != want) { stripTrailingComma(); out += stack.back() == '{' ? '}' : ']'; stack.pop_back(); }   // a closer a level too early: close what is open
            stack.pop_back();
            stripTrailingComma();
            out += c;
            if (stack.empty()) return out;   // the object is complete; whatever follows is not part of it
            continue;
        }
        out += c;
    }
    if (inString) out += '"';
    while (!stack.empty()) { out += stack.back() == '{' ? '}' : ']'; stack.pop_back(); }
    return out;
}

}  // namespace

ReplyEnd replyEnd(std::string_view finishReason)
{
    if (finishReason == "length") return ReplyEnd::cut;
    if (finishReason == "continued") return ReplyEnd::continued;
    if (finishReason == "aborted") return ReplyEnd::stopped;
    if (finishReason == "content_filter" || finishReason == "refusal") return ReplyEnd::declined;
    return ReplyEnd::whole;
}

ReadReply readReply(std::string_view finishReason, ReplyNeeds needs, int limit)
{
    const std::string at = limit > 0 ? std::format("its limit of {} tokens", limit) : std::string{"the token limit"};
    ReadReply out{.end = replyEnd(finishReason), .refusal = {}};
    switch (out.end) {
        case ReplyEnd::whole: break;
        case ReplyEnd::declined: out.refusal = "the model declined the request (refusal)"; break;
        case ReplyEnd::stopped: if (needs != ReplyNeeds::parts) out.refusal = "the reply was stopped before its end"; break;
        case ReplyEnd::cut: if (needs != ReplyNeeds::parts) out.refusal = "the reply was cut off at " + at; break;
        case ReplyEnd::continued: if (needs == ReplyNeeds::unbroken) out.refusal = "the reply ran past " + at + " and was joined from several turns"; break;
    }
    return out;
}

bool verdictStands(std::string_view finishReason, bool passes)
{
    const ReplyEnd end = replyEnd(finishReason);
    return end == ReplyEnd::whole || (end == ReplyEnd::continued && !passes);
}

std::string jsonObject(std::string_view reply)
{
    const auto first = reply.find('{'), last = reply.rfind('}');
    if (first == std::string_view::npos) return {};
    if (last != std::string_view::npos && last > first)
        if (const std::string_view whole = reply.substr(first, last - first + 1); wellFormed(whole)) return std::string{whole};
    return mended(reply);
}

}  // namespace sub0squad
