#include "sub0squad/engine.hpp"

#include "json_util.hpp"
#include "sub0squad/failure_class.hpp"
#include "sub0squad/machine_paths.hpp"

#include "sub0platform/net.hpp"

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>
#include <chrono>
#include <cstring>

namespace sub0squad {

namespace {
/// `text` as `engine` is sent it.
std::string asSent(const EngineProfile& engine, const std::string& text) { return engine.leavesMachine() ? promptLeavingMachine(text) : text; }
bool wholeNumber(const std::string& v) { return !v.empty() && v.size() <= 9 && v.find_first_not_of("0123456789") == std::string::npos; }
}  // namespace

std::string EngineProfile::toJson() const
{
    json::Writer w;
    w.beginObject().kv("name", name).kv("kind", kind).kv("endpoint", endpoint).kv("model", model).kv("maxConcurrent", maxConcurrent).kv("contextTokens", contextTokens).kvBool("thinking", thinking).endObject();
    return w.take();
}

bool EngineProfile::leavesMachine() const
{
    if (offMachine || model.starts_with("claude") || model.starts_with("gemini")) return true;   // a Claude or Gemini bridge on loopback still sends every prompt off this machine
    if (isCli()) return kind == "cli-claude";
    const auto scheme = endpoint.find("://");
    const std::string rest = endpoint.substr(scheme == std::string::npos ? 0 : scheme + 3);
    const std::string host = rest.rfind('[', 0) == 0 ? rest.substr(0, rest.find(']') + 1) : rest.substr(0, rest.find_first_of(":/"));
    return !(host == "127.0.0.1" || host == "localhost" || host == "[::1]");
}

std::string EngineProfile::toArg() const
{
    return name + "=" + endpoint + ",model=" + model + ",kind=" + kind + ",ctx=" + std::to_string(contextTokens) + ",slots=" + std::to_string(maxConcurrent) + (thinking ? ",thinking=1" : "") + (temperature >= 0 ? ",temp=" + std::to_string(temperature) : "") + (topP >= 0 ? ",top_p=" + std::to_string(topP) : "") + (topK >= 0 ? ",top_k=" + std::to_string(topK) : "") + (presencePenalty != 0 ? ",presence=" + std::to_string(presencePenalty) : "") + (minP != 0 ? ",min_p=" + std::to_string(minP) : "") + (reasoningEffort.empty() ? "" : ",effort=" + reasoningEffort) + (seed >= 0 ? ",seed=" + std::to_string(seed) : "") + (cachePrompt ? "" : ",cache=0") +
           (replyTokens > 0 ? ",reply=" + std::to_string(replyTokens) : "") + (priceStepTokens > 0 ? ",step=" + std::to_string(priceStepTokens) : "") + (reasoningBudget.empty() ? "" : ",reasoning=" + reasoningBudget) + (offMachine ? ",offmachine=1" : "") + (vision ? "" : ",vision=0") + (telemetry.empty() ? "" : ",telemetry=" + telemetry) + (charsPerToken > 0 ? ",cpt=" + std::to_string(charsPerToken) : "");
}

std::expected<EngineProfile, std::string> EngineProfile::parse(const std::string& text)
{
    EngineProfile p;
    const auto eq = text.find('=');
    if (eq == std::string::npos || eq == 0) return std::unexpected("engine must be name=http://host:port/v1[,model=..][,kind=..][,ctx=N][,slots=N]");
    p.name = text.substr(0, eq);
    std::string rest = text.substr(eq + 1);
    std::size_t pos = 0;
    bool first = true, window = false;
    while (pos <= rest.size()) {
        const auto comma = rest.find(',', pos);
        const std::string part = rest.substr(pos, comma == std::string::npos ? std::string::npos : comma - pos);
        if (first) p.endpoint = part;
        else {
            const auto e = part.find('=');
            const std::string k = part.substr(0, e), v = e == std::string::npos ? "" : part.substr(e + 1);
            if (k == "model") p.model = v; else if (k == "kind") p.kind = v; else if (k == "ctx") { p.contextTokens = std::atoi(v.c_str()); window = true; }
            else if (k == "slots") p.maxConcurrent = std::atoi(v.c_str()); else if (k == "thinking") p.thinking = v == "1" || v == "true";
            else if (k == "temp") p.temperature = std::atof(v.c_str()); else if (k == "top_p") p.topP = std::atof(v.c_str()); else if (k == "top_k") p.topK = std::atoi(v.c_str());
            else if (k == "presence") p.presencePenalty = std::atof(v.c_str()); else if (k == "min_p") p.minP = std::atof(v.c_str()); else if (k == "effort") p.reasoningEffort = v;
            else if (k == "seed") p.seed = std::atoll(v.c_str()); else if (k == "cache") p.cachePrompt = !(v == "0" || v == "false");
            else if (k == "reply") {
                if (!wholeNumber(v) || std::atoi(v.c_str()) < 1) return std::unexpected("reply must be a number of tokens above 0");
                p.replyTokens = std::atoi(v.c_str());
            } else if (k == "step") {
                if (!wholeNumber(v) || std::atoi(v.c_str()) < 1) return std::unexpected("step must be a number of tokens above 0");
                p.priceStepTokens = std::atoi(v.c_str());
            } else if (k == "reasoning") {
                if (v != "auto" && !wholeNumber(v)) return std::unexpected("reasoning must be a number of tokens or auto");
                p.reasoningBudget = v;
            } else if (k == "offmachine") {
                if (v != "0" && v != "1" && v != "true" && v != "false") return std::unexpected("offmachine must be 0 or 1");
                p.offMachine = v == "1" || v == "true";
            } else if (k == "vision") {
                if (v != "0" && v != "1" && v != "true" && v != "false") return std::unexpected("vision must be 0 or 1");
                p.vision = v == "1" || v == "true";
            } else if (k == "telemetry") p.telemetry = v;
            else if (k == "cpt") {
                p.charsPerToken = std::atof(v.c_str());
                if (p.charsPerToken <= 0) return std::unexpected("cpt must be a number of characters per token above 0");
            }
            else return std::unexpected("unknown engine option '" + k + "'");
        }
        first = false;
        if (comma == std::string::npos) break;
        pos = comma + 1;
    }
    if (p.isCli() && !std::filesystem::path{p.endpoint}.is_absolute()) return std::unexpected("CLI engines require an absolute executable path");
    if (!p.isCli() && p.endpoint.rfind("http://", 0) != 0) return std::unexpected("only http:// loopback endpoints are supported");
    if (p.isCli() && !window) p.contextTokens = kHostedWindow;
    if (p.model.empty()) p.model = p.name;
    if (p.maxConcurrent < 1) p.maxConcurrent = 1;
    return p;
}

namespace {

struct Url { std::string host, path; int port = 80; };

std::expected<Url, std::string> parseUrl(const std::string& url)
{
    if (url.rfind("http://", 0) != 0) return std::unexpected("only http:// URLs are supported: " + url);
    Url u;
    const std::string rest = url.substr(7);
    const auto slash = rest.find('/');
    std::string hostport = rest.substr(0, slash);
    u.path = slash == std::string::npos ? "/" : rest.substr(slash);
    const auto colon = hostport.find(':');
    u.host = hostport.substr(0, colon);
    if (colon != std::string::npos) u.port = std::atoi(hostport.c_str() + colon + 1);
    if (u.host != "127.0.0.1" && u.host != "localhost" && u.host != "::1") return std::unexpected("engine endpoints must be on loopback (nothing leaves this machine): " + u.host);
    return u;
}

std::string dechunk(const std::string& s)
{
    std::string out;
    std::size_t pos = 0;
    while (pos < s.size()) {
        const auto eol = s.find("\r\n", pos);
        if (eol == std::string::npos) break;
        const std::size_t n = std::strtoul(s.substr(pos, eol - pos).c_str(), nullptr, 16);
        if (n == 0) break;
        out.append(s, eol + 2, n);
        pos = eol + 2 + n + 2;
    }
    return out;
}

/// Connect to the URL's host and send one request; the stream is then read until the server closes it.
std::expected<sub0platform::SocketStream, std::string> sendRequest(const std::string& host, int port, const std::string& path, const std::string& method,
                                                               const std::string& body, const char* accept)
{
    auto s = sub0platform::connectTcp(host, static_cast<std::uint16_t>(port));
    if (!s) return std::unexpected(s.error().message);
    std::string req = method + " " + path + " HTTP/1.1\r\nHost: " + host + "\r\nConnection: close\r\nAccept: " + accept + "\r\n";
    if (!body.empty() || method == "POST") req += "Content-Type: application/json\r\nContent-Length: " + std::to_string(body.size()) + "\r\n";
    req += "\r\n" + body;
    if (!s->writeAll(req)) return std::unexpected("send failed");
    return std::move(*s);
}

/// What is left of the time until `deadline`, never negative.
std::chrono::milliseconds leftUntil(std::chrono::steady_clock::time_point deadline)
{
    return std::max(std::chrono::milliseconds(0), std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()));
}

}  // namespace

std::expected<HttpResponse, std::string> httpRequest(const std::string& method, const std::string& url, const std::string& body, int timeoutSec)
{
    auto u = parseUrl(url);
    if (!u) return std::unexpected(u.error());
    auto s = sendRequest(u->host, u->port, u->path, method, body, "application/json");
    if (!s) return std::unexpected(s.error());
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(timeoutSec);
    std::string raw;
    char buf[8192];
    for (;;) {
        auto n = s->readSome(buf, sizeof buf, leftUntil(deadline));
        if (!n) return std::unexpected("read failed: " + n.error().message);
        if (!*n) return std::unexpected("timed out after " + std::to_string(timeoutSec) + " s");
        if (**n == 0) break;
        raw.append(buf, **n);
    }
    const auto hdrEnd = raw.find("\r\n\r\n");
    if (hdrEnd == std::string::npos || raw.rfind("HTTP/1.", 0) != 0) return std::unexpected("malformed HTTP response");
    HttpResponse out;
    out.status = std::atoi(raw.c_str() + 9);
    std::string headers = raw.substr(0, hdrEnd);
    for (auto& c : headers) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    out.body = raw.substr(hdrEnd + 4);
    if (headers.find("transfer-encoding: chunked") != std::string::npos) out.body = dechunk(out.body);
    return out;
}


namespace {

/// Decodes `Transfer-Encoding: chunked` incrementally: feed bytes as they arrive, take the decoded bytes out.
struct ChunkDecoder
{
    std::string buf;
    std::size_t remaining = 0;
    bool crlfPending = false, done = false;
    void feed(const char* p, std::size_t n, std::string& out)
    {
        buf.append(p, n);
        for (;;) {
            if (done) return;
            if (crlfPending) {
                if (buf.size() < 2) return;
                buf.erase(0, 2);
                crlfPending = false;
            }
            if (remaining == 0) {
                const auto eol = buf.find("\r\n");
                if (eol == std::string::npos) return;
                const std::size_t size = static_cast<std::size_t>(std::strtoul(buf.substr(0, eol).c_str(), nullptr, 16));
                buf.erase(0, eol + 2);
                if (size == 0) { done = true; return; }
                remaining = size;
            }
            const std::size_t take = std::min(remaining, buf.size());
            if (take == 0) return;
            out.append(buf, 0, take);
            buf.erase(0, take);
            remaining -= take;
            if (remaining == 0) crlfPending = true;
        }
    }
};

}  // namespace

std::expected<int, std::string> httpStream(const std::string& method, const std::string& url, const std::string& body, int timeoutSec, const std::function<void(std::string_view)>& onBody, const std::function<bool()>& stop)
{
    auto u = parseUrl(url);
    if (!u) return std::unexpected(u.error());
    auto s = sendRequest(u->host, u->port, u->path, method, body, "text/event-stream, application/json");
    if (!s) return std::unexpected(s.error());
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(timeoutSec);
    std::string head;
    bool inBody = false, chunked = false;
    int status = 0;
    ChunkDecoder dec;
    char buf[8192];
    for (;;) {
        auto got = s->readSome(buf, sizeof buf, leftUntil(deadline));
        if (!got || (*got && **got == 0)) break;
        if (!*got) return std::unexpected("timed out after " + std::to_string(timeoutSec) + " s");
        const std::size_t n = **got;
        std::size_t off = 0;
        if (!inBody) {
            head.append(buf, n);
            const auto hdrEnd = head.find("\r\n\r\n");
            if (hdrEnd == std::string::npos) continue;
            if (head.rfind("HTTP/1.", 0) != 0) return std::unexpected("malformed HTTP response");
            status = std::atoi(head.c_str() + 9);
            std::string headers = head.substr(0, hdrEnd);
            for (auto& c : headers) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            chunked = headers.find("transfer-encoding: chunked") != std::string::npos;
            inBody = true;
            const std::string rest = head.substr(hdrEnd + 4);
            head.clear();
            if (rest.empty()) continue;
            std::string out;
            if (chunked) dec.feed(rest.data(), rest.size(), out); else out = rest;
            if (!out.empty()) onBody(out);
            if (stop && stop()) break;
            continue;
        }
        std::string out;
        if (chunked) dec.feed(buf + off, n - off, out); else out.assign(buf + off, n - off);
        if (!out.empty()) onBody(out);
        if (stop && stop()) break;   // the caller cancels: closing the connection stops the server generating
        if (chunked && dec.done) break;
    }
    if (!inBody) return std::unexpected("malformed HTTP response");
    return status;   // the stream closes here: a cancelled reply stops the server generating
}

std::expected<ChatResult, std::string> chatComplete(const EngineProfile& e, const std::string& system, const std::string& user, int maxTokens, double temperature, int timeoutSec)
{
    EngineProfile p = e;
    if (temperature >= 0) p.temperature = temperature;
    return chatCompleteMessages(p, {{"system", system}, {"user", user}}, maxTokens, timeoutSec);
}

ReplyBudget replyBudget(const EngineProfile& engine, const std::vector<ChatMessage>& messages, int runCap, int least)
{
    constexpr int kLeastMargin = 256, kLeastReply = 256, kImageTokens = 1600;
    std::size_t chars = 0, images = 0;
    for (const auto& m : messages) { chars += m.content.size(); if (engine.vision) images += m.images.size(); }
    ReplyBudget b;
    b.promptEstimate = static_cast<int>(static_cast<double>(chars) / promptCharsPerToken(engine)) + static_cast<int>(images) * kImageTokens;
    b.margin = std::max(kLeastMargin, engine.contextTokens / 32);
    b.tokens = engine.contextTokens - b.promptEstimate - b.margin;
    // Only where sending costs money is the estimate, which is high, acted on: a server of this machine refuses what its window cannot hold, at no cost.
    if (b.tokens < kLeastReply && engine.leavesMachine()) { b.tokens = 0; b.fits = false; return b; }
    if (b.tokens < least) { b.tokens = least; if (least > kLeastReply) b.boundBy = "least"; }
    if (engine.replyTokens > 0 && engine.replyTokens < b.tokens) { b.tokens = engine.replyTokens; b.boundBy = "reply"; }
    if (runCap > 0 && runCap < b.tokens) { b.tokens = runCap; b.boundBy = "run"; }
    return b;
}

double promptCharsPerToken(const EngineProfile& engine)
{
    if (engine.charsPerToken > 0) return engine.charsPerToken;
    return engine.leavesMachine() ? 2.4 : 3.0;
}

ReplyBudget longReplyBudget(const EngineProfile& engine, const std::vector<ChatMessage>& messages, int runCap, int least)
{
    constexpr int kClaudeReply = 128000;   // every model the bridge serves: platform.claude.com/docs/en/models/overview, read 2026-12-29
    const int most = engine.replyTokens > 0 ? engine.replyTokens : engine.model.starts_with("claude") ? kClaudeReply : 48000;
    return replyBudget(engine, messages, runCap > 0 ? std::max(runCap, most) : 0, least);
}

EngineProfile inBrief(EngineProfile engine)
{
    engine.thinking = false;
    engine.reasoningEffort = "low";
    return engine;
}

std::expected<ChatResult, std::string> wholeReply(std::expected<ChatResult, std::string> reply, int limit, ReplyNeeds needs)
{
    if (reply)
        if (const ReadReply read = readReply(reply->finishReason, needs, limit); !read.usable()) return std::unexpected(read.refusal);
    return reply;
}

std::optional<SlotCounts> engineSlots(const EngineProfile& e)
{
    std::string base = e.endpoint;
    if (base.size() > 3 && base.compare(base.size() - 3, 3, "/v1") == 0) base.resize(base.size() - 3);
    const auto resp = httpRequest("GET", base + "/slots", "", 2);
    if (!resp || resp->status != 200) return std::nullopt;
    SlotCounts c;
    try {
        simdjson::ondemand::parser parser;
        simdjson::padded_string text{resp->body};
        auto doc = parser.iterate(text);
        for (auto slot : doc.get_array()) {
            bool processing = false;
            for (auto f : slot.get_object()) if (f.unescaped_key().value() == "is_processing") processing = f.value().get_bool();
            ++c.total;
            if (!processing) ++c.idle;
        }
    } catch (const simdjson::simdjson_error&) { return std::nullopt; }
    return c.total > 0 ? std::optional<SlotCounts>{c} : std::nullopt;
}


namespace {

struct RawCapture
{
    int status = 0;
    bool stream = false, brokeOff = false;
    std::string raw;
    ChatResult spent;   ///< the `usage` of an error body
};

/// Every completion ends with its reason. One that does not was dropped on its way, and what arrived is no answer: taken for one, half a review passed.
constexpr std::string_view kBrokeOff = "the engine's reply broke off: it ended with no finish reason";

std::expected<ChatResult, std::string> wholeChat(const EngineProfile& e, const std::string& body, int timeoutSec, RawCapture& raw);

/// A reply's `usage`: the OpenAI counts, and what a bridge to a provider with a priced prompt cache adds (prompt_tokens_details.cache_write_tokens,
/// cost_usd; validation/engines/claude_bridge.py). A count of another type is left out rather than failing the reply.
void readUsage(simdjson::ondemand::object usage, ChatResult& r)
{
    for (auto uf : usage) {
        const std::string_view uk = uf.unescaped_key();
        auto uv = uf.value();
        simdjson::ondemand::json_type type;
        if (uv.type().get(type)) continue;
        if (type == simdjson::ondemand::json_type::object && uk == "prompt_tokens_details") {
            for (auto df : uv.get_object()) {
                const std::string_view dk = df.unescaped_key();
                auto dv = df.value();
                if (dv.type().value() != simdjson::ondemand::json_type::number) continue;
                if (dk == "cached_tokens") r.cachedTokens = static_cast<long>(dv.get_int64());
                else if (dk == "cache_write_tokens") r.cacheWriteTokens = static_cast<long>(dv.get_int64());
            }
        }
        if (type != simdjson::ondemand::json_type::number) continue;
        if (uk == "prompt_tokens") r.promptTokens = static_cast<long>(uv.get_int64());
        else if (uk == "completion_tokens") r.completionTokens = static_cast<long>(uv.get_int64());
        else if (uk == "cost_usd") r.costUsd = uv.get_double();
    }
}

void readErrorUsage(const std::string& body, ChatResult& r)
{
    try {
        json::withObject(body, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                if (std::string_view{f.unescaped_key()} != "usage") continue;
                simdjson::ondemand::object usage;
                if (!f.value().get_object().get(usage)) readUsage(usage, r);
            }
        });
    } catch (const simdjson::simdjson_error&) {}   // not JSON: it says nothing of a cost
}

/// llama.cpp's `timings`: prefill and decode time, and the prompt tokens its slot already held.
void readTimings(simdjson::ondemand::object timings, ChatResult& r)
{
    for (auto tf : timings) {
        const std::string_view tk = tf.unescaped_key();
        if (tk == "prompt_ms") r.promptMs = tf.value().get_double();
        else if (tk == "predicted_ms") r.predictedMs = tf.value().get_double();
        else if (tk == "cache_n") r.cachedTokens = static_cast<long>(tf.value().get_int64());
    }
}

/// One server-sent event of a streaming completion (the JSON after `data: `), folded into `r`; the new answer and reasoning text goes to `sink`.
void applyStreamEvent(const std::string& json, ChatResult& r, const DeltaSink& sink)
{
    std::string contentDelta, reasoningDelta;
    try {
        json::withObject(json, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string_view k = f.unescaped_key();
                auto v = f.value();
                if (k == "choices") {
                    for (auto ch : v.get_array()) {
                        for (auto cf : ch.get_object()) {
                            const std::string_view ck = cf.unescaped_key();
                            auto cv = cf.value();
                            if (ck == "finish_reason") { if (cv.type().value() == simdjson::ondemand::json_type::string) r.finishReason = json::toString(cv); }
                            else if (ck == "delta") {
                                for (auto df : cv.get_object()) {
                                    const std::string_view dk = df.unescaped_key();
                                    auto dv = df.value();
                                    if (dv.type().value() != simdjson::ondemand::json_type::string) continue;
                                    if (dk == "content") contentDelta = json::toString(dv);
                                    else if (dk == "reasoning_content") reasoningDelta = json::toString(dv);
                                }
                            }
                        }
                        break;
                    }
                } else if (k == "usage" && v.type().value() == simdjson::ondemand::json_type::object) {
                    readUsage(v.get_object(), r);
                } else if (k == "timings" && v.type().value() == simdjson::ondemand::json_type::object) {
                    readTimings(v.get_object(), r);
                }
            }
        });
    } catch (const simdjson::simdjson_error&) { return; }   // a malformed event is skipped; the stream goes on
    r.content += contentDelta;
    r.reasoning += reasoningDelta;
    r.reasoningChars += reasoningDelta.size();
    if (sink && (!contentDelta.empty() || !reasoningDelta.empty())) sink(contentDelta, reasoningDelta);
}

std::expected<ChatResult, std::string> streamChat(const EngineProfile& e, const std::string& body, int timeoutSec, const DeltaSink& sink, const StreamGuard& guard, RawCapture& raw, bool wantRaw)
{
    ChatResult r;
    raw.stream = true;
    std::string pending, errorBody;
    const auto began = std::chrono::steady_clock::now();
    double firstTokenMs = -1;
    bool aborted = false;
    std::size_t judged = 0;
    // Judged after every event of the server's stream, not after every read of this client: how many events one read holds depends on the timing of the
    // network and the host, and a guard's verdict (and what it says: "the line 11 times") must not.
    const auto judge = [&] {
        if (!guard || aborted || r.content.size() + r.reasoning.size() == judged) return;
        judged = r.content.size() + r.reasoning.size();
        aborted = guard(r.content);
    };
    const auto status = httpStream("POST", e.endpoint + "/chat/completions", body, timeoutSec, [&](std::string_view piece) {
        if (wantRaw) raw.raw.append(piece);
        pending.append(piece);
        for (;;) {
            const auto end = pending.find("\n\n");
            if (end == std::string::npos) break;
            const std::string event = pending.substr(0, end);
            pending.erase(0, end + 2);
            std::istringstream lines(event);
            for (std::string line; std::getline(lines, line);) {
                if (line.rfind("data:", 0) != 0) continue;
                std::string data = line.substr(5);
                if (!data.empty() && data.front() == ' ') data.erase(0, 1);
                if (data == "[DONE]") continue;
                if (aborted) break;   // the reply ends at the event that was judged to be wrong, however much arrived with it
                const bool had = !r.content.empty() || !r.reasoning.empty();
                applyStreamEvent(data, r, sink);
                if (!had && (!r.content.empty() || !r.reasoning.empty()) && firstTokenMs < 0)
                    firstTokenMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
                judge();
            }
            if (aborted) break;
        }
        if (errorBody.size() < 1048576 && pending.rfind("data:", 0) != 0 && pending.rfind(":", 0) != 0) errorBody.append(piece);
    }, [&] {
        // judged as the reply grows, reasoning included: a guard can stop a reply that only thinks (the guard reads the reasoning through its own sink)
        judge();
        return aborted;
    });
    if (!status) return std::unexpected(status.error());
    raw.status = *status;
    if (*status != 200) {
        if (!wantRaw) raw.raw = errorBody;
        readErrorUsage(errorBody, raw.spent);
        return std::unexpected("engine returned HTTP " + std::to_string(*status) + ": " + errorBody.substr(0, 300));
    }
    if (aborted) r.finishReason = "aborted";
    else if (r.finishReason.empty()) { raw.brokeOff = true; return std::unexpected(std::string{kBrokeOff}); }
    if (r.promptMs == 0 && firstTokenMs >= 0) r.promptMs = firstTokenMs;   // the server's own timings win; else time to the first token stands in
    if (r.predictedMs == 0 && firstTokenMs >= 0) r.predictedMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count() - firstTokenMs;
    return r;
}

std::int64_t utcMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

/// A seed for a request whose profile states none, so that every captured request names the one it ran with.
long long drawSeed()
{
    static std::atomic<std::uint64_t> drawn{0};
    const auto mixed = static_cast<std::uint64_t>(std::chrono::high_resolution_clock::now().time_since_epoch().count()) + 0x9E3779B97F4A7C15ULL * ++drawn;
    return static_cast<long long>((mixed ^ (mixed >> 29)) & 0x7fffffffULL);
}

/// Capture, on unless SUB0SQUAD_CAPTURE=0: one `model-call-1` line per engine request in `<job run dir>/model-calls.ndjson`, holding the request body as sent
/// and what came back, a failure included (docs/sessions/traceability-f1.md T1 to T4, T9, T10). Written here so no caller can leave a request unrecorded.
/// A process that is not a job (no SUB0SQUAD_RUN_DIR) has nowhere to write. A capture that cannot be written never fails the call.
void captureCall(const EngineProfile& e, const std::string& body, std::int64_t startMs, const std::expected<ChatResult, std::string>& reply,
                 const RawCapture& raw, bool wantRaw)
{
    const char* dir = std::getenv("SUB0SQUAD_RUN_DIR");
    const char* on = std::getenv("SUB0SQUAD_CAPTURE");
    if (!dir || !*dir || (on && std::string_view{on} == "0")) return;
    const std::int64_t endMs = utcMs();
    json::Writer w;
    w.beginObject().kv("schema", "model-call-1").kv("engine", e.name).kv("endpoint", e.endpoint).kv("label", e.label).kv("startMs", startMs).kv("endMs", endMs).kvRaw("request", body);
    if (reply)
        w.kv("finish", reply->finishReason).kv("content", reply->content).kv("reasoning", reply->reasoning).kv("tokensIn", static_cast<std::int64_t>(reply->promptTokens))
            .kv("tokensOut", static_cast<std::int64_t>(reply->completionTokens)).kv("cachedTokens", static_cast<std::int64_t>(reply->cachedTokens))
            .kv("cacheWriteTokens", static_cast<std::int64_t>(reply->cacheWriteTokens)).kv("costUsd", reply->costUsd).kv("promptMs", reply->promptMs).kv("predictedMs", reply->predictedMs);
    else {
        w.kv("error", reply.error());
        if (!raw.raw.empty()) w.kv("errorBody", raw.raw);
    }
    w.endObject();
    const std::string line = w.take() + "\n";
    std::string rawLine;
    if (wantRaw && !raw.raw.empty()) {
        json::Writer rw;
        rw.beginObject().kv("schema", "raw-http-1").kv("engine", e.name).kv("endpoint", e.endpoint).kv("label", e.label)
            .kv("startMs", startMs).kv("endMs", endMs).kv("status", raw.status).kvBool("stream", raw.stream).kv("raw", raw.raw).endObject();
        rawLine = rw.take() + "\n";
    }
    static std::mutex writing;   // a fork's sections call at once
    const std::lock_guard lock{writing};
    std::ofstream out(std::filesystem::path{dir} / "model-calls.ndjson", std::ios::binary | std::ios::app);
    out << line;
    if (!rawLine.empty()) {
        std::ofstream rawOut(std::filesystem::path{dir} / "raw-http.ndjson", std::ios::binary | std::ios::app);
        rawOut << rawLine;
    }
}

}  // namespace

std::string encodeImageBytes(std::string_view raw, std::string_view mime)
{
    if (raw.empty() || raw.size() > 8 * 1024 * 1024) return {};
    static constexpr char kB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string b64;
    b64.reserve(((raw.size() + 2) / 3) * 4);
    std::size_t i = 0;
    while (i + 2 < raw.size()) {
        const unsigned n = (static_cast<unsigned char>(raw[i]) << 16) | (static_cast<unsigned char>(raw[i + 1]) << 8) | static_cast<unsigned char>(raw[i + 2]);
        b64.push_back(kB64[(n >> 18) & 63]);
        b64.push_back(kB64[(n >> 12) & 63]);
        b64.push_back(kB64[(n >> 6) & 63]);
        b64.push_back(kB64[n & 63]);
        i += 3;
    }
    if (i < raw.size()) {
        unsigned n = static_cast<unsigned char>(raw[i]) << 16;
        if (i + 1 < raw.size()) n |= static_cast<unsigned char>(raw[i + 1]) << 8;
        b64.push_back(kB64[(n >> 18) & 63]);
        b64.push_back(kB64[(n >> 12) & 63]);
        b64.push_back(i + 1 < raw.size() ? kB64[(n >> 6) & 63] : '=');
        b64.push_back('=');
    }
    return "data:" + std::string{mime} + ";base64," + b64;
}

std::string_view imageMimeOf(const std::filesystem::path& path)
{
    const std::string ext = path.extension().string();
    if (ext == ".jpg" || ext == ".jpeg") return "image/jpeg";
    if (ext == ".webp") return "image/webp";
    return "image/png";
}

std::string encodeImageDataUri(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    const std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return encodeImageBytes(raw, imageMimeOf(path));
}

std::expected<ChatResult, std::string> chatCompleteMessages(const EngineProfile& e, const std::vector<ChatMessage>& messages, int maxTokens, int timeoutSec, const DeltaSink& sink, const StreamGuard& guard, ChatResult* spent)
{
    json::Writer w;
    w.beginObject().kv("model", e.model).key("messages").beginArray();
    for (const auto& m : messages) {
        w.beginObject().kv("role", m.role);
        if (m.images.empty() || !e.vision) {
            w.kv("content", asSent(e, m.content));
        } else {
            w.key("content").beginArray();
            w.beginObject().kv("type", "text").kv("text", asSent(e, m.content)).endObject();
            for (const auto& uri : m.images) {
                if (uri.empty()) continue;
                w.beginObject().kv("type", "image_url").key("image_url").beginObject().kv("url", uri).endObject().endObject();
            }
            w.endArray();
        }
        w.endObject();
    }
    w.endArray().kv("max_tokens", maxTokens).kv("temperature", e.effectiveTemperature()).kv("top_p", e.effectiveTopP()).kv("top_k", e.effectiveTopK()).kv("min_p", e.minP).kv("presence_penalty", e.presencePenalty).kvBool("stream", sink || guard).kvBool("cache_prompt", e.cachePrompt)
        .key("chat_template_kwargs").beginObject().kvBool("enable_thinking", e.thinking);
    if (!e.reasoningEffort.empty()) w.kv("reasoning_effort", e.reasoningEffort);
    w.endObject();
    w.kv("seed", static_cast<std::int64_t>(e.seed >= 0 ? e.seed : drawSeed()));
    if (e.slot >= 0) w.kv("id_slot", e.slot);
    else if (const char* slot = std::getenv("SUB0SQUAD_LEASE_INDEX"); e.slot == EngineProfile::kLeaseSlot && slot && *slot && std::atoi(slot) < e.maxConcurrent) w.kv("id_slot", std::atoi(slot));
    if (sink || guard) w.key("stream_options").beginObject().kvBool("include_usage", true).endObject();   // a stream reports its token counts only when asked (run-v9: a streamed skeleton counted 0 tokens)  // pin the request to the lease's slot so the portal can attribute live slot activity to this job
    w.endObject();
    const std::string body = w.take();
    const char* rawEnv = std::getenv("SUB0SQUAD_CAPTURE_RAW");
    const bool wantRaw = rawEnv && std::string_view{rawEnv} == "1";
    // HTTP 429 says the server did not take the request (a bridge whose slots other jobs hold): it cost nothing, and is asked again after a doubling wait. The
    // waits of one call add up to at most its own timeout and never more than ten minutes, after which the refusal is the answer. Any `providerStop` error
    // (quota, spent limit, refused key, policy refusal) is not waited for or retried. A hosted engine's passing fault (500, 502, 503, 504: an upstream timeout
    // or outage) may have been paid for, so it is asked only twice more: else one such reply in the designer or the planner fails the job, and every call that
    // job had made is made again.
    const int room = std::clamp(timeoutSec, 0, 600);
    int faults = 0;
    for (int waited = 0, delay = 1;;) {
        RawCapture raw;
        const std::int64_t asked = utcMs();
        auto reply = sink || guard ? streamChat(e, body, timeoutSec, sink, guard, raw, wantRaw) : wholeChat(e, body, timeoutSec, raw);
        captureCall(e, body, asked, reply, raw, wantRaw);
        if (spent) *spent = raw.spent;
        if (reply || providerStop(reply.error())) return reply;
        if (e.leavesMachine() && (raw.brokeOff || raw.status == 500 || raw.status == 502 || raw.status == 503 || raw.status == 504) && faults < 2) {
            std::this_thread::sleep_for(std::chrono::seconds{5 << (2 * faults++)});   // 5 s, then 20 s
            continue;
        }
        const int wait = std::min(delay, room - waited);
        if (raw.status != 429 || wait <= 0) return reply;
        std::this_thread::sleep_for(std::chrono::seconds{wait});
        waited += wait;
        delay = std::min(delay * 2, 30);
    }
}

namespace {

std::expected<ChatResult, std::string> wholeChat(const EngineProfile& e, const std::string& body, int timeoutSec, RawCapture& raw)
{
    auto resp = httpRequest("POST", e.endpoint + "/chat/completions", body, timeoutSec);
    if (!resp) return std::unexpected(resp.error());
    raw.status = resp->status;
    raw.stream = false;
    raw.raw = resp->body;
    if (resp->status != 200) {
        readErrorUsage(resp->body, raw.spent);
        return std::unexpected("engine returned HTTP " + std::to_string(resp->status) + ": " + resp->body.substr(0, 300));
    }
    ChatResult r;
    try {
        json::withObject(resp->body, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string_view k = f.unescaped_key();
                auto v = f.value();
                if (k == "choices") {
                    for (auto ch : v.get_array()) {
                        for (auto cf : ch.get_object()) {
                            const std::string_view ck = cf.unescaped_key();
                            if (ck == "finish_reason") r.finishReason = json::toString(cf.value());
                            else if (ck == "message") for (auto mf : cf.value().get_object()) { const std::string_view mk = mf.unescaped_key(); if (mk == "content") r.content = json::toString(mf.value()); else if (mk == "reasoning_content") { r.reasoning = json::toString(mf.value()); r.reasoningChars = r.reasoning.size(); } }
                        }
                        break;
                    }
                } else if (k == "usage" && v.type().value() == simdjson::ondemand::json_type::object) {
                    readUsage(v.get_object(), r);
                } else if (k == "timings" && v.type().value() == simdjson::ondemand::json_type::object) {
                    readTimings(v.get_object(), r);
                }
            }
        });
    } catch (const simdjson::simdjson_error& ex) { return std::unexpected(std::string{"unreadable engine reply: "} + ex.what()); }
    if (r.finishReason.empty()) { raw.brokeOff = true; return std::unexpected(std::string{kBrokeOff}); }
    return r;
}

}  // namespace

long countTokens(const EngineProfile& e, const std::string& text, bool& estimated)
{
    estimated = false;
    const auto v1 = e.endpoint.rfind("/v1");
    const std::string root = v1 == std::string::npos ? e.endpoint : e.endpoint.substr(0, v1);
    json::Writer w;
    w.beginObject().kv("content", asSent(e, text)).endObject();
    if (auto resp = httpRequest("POST", root + "/tokenize", w.take(), 30); resp && resp->status == 200) {
        try {
            long n = -1;
            json::withObject(resp->body, [&](simdjson::ondemand::object& obj) {
                for (auto f : obj) if (json::keyOf(f) == "tokens") { n = 0; for (auto t : f.value().get_array()) { (void)t; ++n; } }
            });
            if (n >= 0) return n;
        } catch (const simdjson::simdjson_error&) {}
    }
    estimated = true;
    return static_cast<long>(static_cast<double>(text.size()) / kCharsPerToken);
}

}  // namespace sub0squad
