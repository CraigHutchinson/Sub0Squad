#pragma once
/// @file engine.hpp
/// Engine profiles and a blocking OpenAI-compatible chat client (DESIGN.md section 8 (archived: docs/archive.md)). An engine is data: where it listens and
/// what it can do. CLI kinds use an absolute executable path. Server kinds speak HTTP.
///   - `cli-claude` always leaves the machine. `cli-adapter` declares hosted execution with offmachine=1.
///   - `external-server`: already running (for example the Ubuntu `qwen3-6` inference snap on 127.0.0.1:8342);
///   - `spawned-server`: started and torn down by the squad as a process job (llama.cpp `llama-server`).
/// The HTTP client is deliberately tiny (loopback only, Connection: close, no TLS); it sits behind this header so the Boost.Beast
/// stack of DECISIONS 18 can replace it without touching callers.

#include "sub0squad/reply.hpp"

#include <cstddef>
#include <expected>
#include <filesystem>
#include <optional>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// The window taken of a command-line worker's engine whose profile does not state one (`ctx=`): these are hosted models.
inline constexpr int kHostedWindow = 65536;
/// The room kept for such a worker's reply when the profile does not state its limit (`reply=`).
inline constexpr int kHostedReply = 24000;

struct EngineProfile
{
    std::string name;                 ///< e.g. "qwen3-6" or "qwen27-iq1s"
    /// CLI profiles hold an executable path in endpoint.
    [[nodiscard]] bool isCli() const { return kind == "cli-adapter" || kind == "cli-claude"; }
    std::string kind = "external-server";
    std::string endpoint;             ///< base URL ending before /chat/completions, e.g. http://127.0.0.1:8342/v1
    std::string model;                ///< model id sent in requests
    int maxConcurrent = 1;            ///< concurrent requests the engine should be given (EngineCaps.maxConcurrentSequences)
    int contextTokens = 4096;
    bool thinking = false;            ///< allow reasoning output (off: faster and cheaper; on: the model reasons before answering, much slower on CPU)
    double temperature = -1, topP = -1;  ///< -1: the recommended default of the mode (below)
    int topK = -1;
    double minP = 0.0, presencePenalty = 0.0;  ///< card: min_p 0.0 for every mode; presence_penalty 1.5 is suggested for general non-thinking use but 0 for precise coding
    long long seed = -1;                       ///< >= 0: a base seed; the agent derives one per (item, attempt, turn) so a run replays. -1: random (the server default)
    /// Which server slot a request is pinned to. `kLeaseSlot` (the default): the slot of the job's lease (`SUB0SQUAD_LEASE_INDEX`), so the portal can
    /// attribute slot activity to a job. `kAnySlot`: not pinned; the server picks an idle slot (llama.cpp prefers the one whose cached prompt is most
    /// similar). A job that runs SEVERAL requests at once must use `kAnySlot`: pinned to its one lease slot they queue behind each other (run-v9: the
    /// forked sections of one job all ran on one slot; docs/proving/interventions.md row 47). A value >= 0 pins to that slot.
    static constexpr int kLeaseSlot = -1, kAnySlot = -2;
    int slot = kLeaseSlot;
    /// What this request is for (a fork's section and try), written into its capture record only: not sent, not part of the profile's text form.
    std::string label;
    bool cachePrompt = true;                   ///< false in deterministic runs: a cached prefix and a fresh computation can differ in the last digits
    std::string reasoningEffort;               ///< Qwen3.8 and the hosted bridges (xhigh | medium | low): the Qwen3.6 template has no such control; empty = not sent
    // What a call's budget is derived from beside `contextTokens` (docs/sessions/unified-workflow.md 7.1, 11.2). Each is optional and written back only when set.
    int replyTokens = 0;              ///< `reply=`: the server's or provider's limit on one reply, in tokens; 0: not stated
    /// `step=`: the prompt size, in tokens, above which the provider charges the whole call more (`over.promptTokens` of validation/engines/prices.json). A turn
    /// that can be made smaller is kept under it (`turnBudget`); 0: no step, and only the window limits a turn.
    int priceStepTokens = 0;
    std::string reasoningBudget;      ///< `reasoning=`: the server's reasoning budget, in tokens or "auto"; empty: not stated
    bool offMachine = false;          ///< `offmachine=1`: prompts leave this machine (a hosted model or a bridge to one), whatever the endpoint's address says
    bool vision = true;               ///< `vision=0`: engine cannot see pictures (multimodal image attachments are omitted)
    std::string telemetry;            ///< `telemetry=`: the name of the adapter that reports the server's state; empty: the default
    double charsPerToken = 0;         ///< `cpt=`: the measured characters per token of what this engine reads; 0: a view measures it with the tokeniser
    /// Qwen's published recommendation: non-thinking 0.7 / top_p 0.8 / top_k 20, thinking 0.6 / 0.95 / 20. Greedy-like settings (0.2) make a retry
    /// reproduce the same mistake, which wastes the attempt.
    [[nodiscard]] double effectiveTemperature() const { return temperature >= 0 ? temperature : thinking ? 0.6 : 0.7; }
    [[nodiscard]] double effectiveTopP() const { return topP >= 0 ? topP : thinking ? 0.95 : 0.8; }
    [[nodiscard]] int effectiveTopK() const { return topK >= 0 ? topK : 20; }

    /// Whether prompts sent to this engine leave the machine: `offmachine=1`, a Claude or Gemini model (`model=claude-*` or `model=gemini-*`, served only off this
    /// machine whatever local bridge or adapter carries it), the vendor command line (`kind=cli-claude`), or an endpoint whose host is not loopback (127.0.0.1, localhost, ::1). A submit that
    /// names such an engine is refused unless the owner passes `--allow-off-machine` (docs/core/status.md section 5: nothing leaves the machine by default).
    [[nodiscard]] bool leavesMachine() const;

    [[nodiscard]] std::string toJson() const;
    /// The command-line form `name=endpoint,model=..,kind=..,ctx=N,slots=N` (inverse of parse).
    [[nodiscard]] std::string toArg() const;
    /// `name=endpoint[,model=...][,kind=...][,ctx=N][,slots=N]` as given on the command line.
    [[nodiscard]] static std::expected<EngineProfile, std::string> parse(const std::string& text);
};

struct ChatResult
{
    std::string content, finishReason;
    long promptTokens = 0, completionTokens = 0;
    double promptMs = 0, predictedMs = 0;
    long cachedTokens = 0;            ///< prompt tokens the server did not have to process because the slot already held them (timings.cache_n)
    long cacheWriteTokens = 0;        ///< prompt tokens a provider wrote to its prompt cache, priced above plain input (0 where writing is free)
    double costUsd = 0;               ///< what the call cost, when the server says (a priced bridge); 0 for a local engine
    std::size_t reasoningChars = 0;   ///< characters of reasoning_content (thinking), which the completion token count includes
    std::string reasoning;            ///< the reasoning text itself when the server returns it (kept in the conversation trace)
    bool replayed = false;            ///< given again from what the run kept of a job that was stopped, without a call
};

struct ChatMessage { std::string role, content; std::vector<std::string> images{}; };
/// MIME type for a local image path by extension (`image/jpeg`, `image/webp`, or `image/png` by default).
[[nodiscard]] std::string_view imageMimeOf(const std::filesystem::path& path);
/// Base64-encode raw image bytes into a `data:<mime>;base64,...` URI for multimodal `ChatMessage::images` (empty string when empty or over 8 MiB).
[[nodiscard]] std::string encodeImageBytes(std::string_view raw, std::string_view mime = "image/png");
/// Base64-encode a local PNG/JPEG/WebP image into a `data:image/<mime>;base64,...` URI for multimodal `ChatMessage::images` (empty string on failure).
[[nodiscard]] std::string encodeImageDataUri(const std::filesystem::path& path);
/// Receives the text of a streaming completion as it is generated: the answer's new characters and the reasoning's new characters (either may be empty).
using DeltaSink = std::function<void(std::string_view content, std::string_view reasoning)>;
/// Asked after every piece of a streaming completion whether to CANCEL the request (docs/proving/interventions.md row 34, early abort): it sees the answer so
/// far and returns true to close the connection, which stops the server generating. The result then has `finishReason` "aborted" and the text so far.
/// It is asked whenever the reply grows, reasoning included; a guard that judges the reasoning keeps its own count through the `DeltaSink`.
using StreamGuard = std::function<bool(const std::string& contentSoFar)>;
/// One non-streaming chat completion over a whole conversation (the agent's verify-and-repair loop continues the same conversation, so the
/// server can reuse its cache of the shared prefix). Sampling comes from the profile. `timeoutSec` bounds the whole call.
/// `spent` is given the `usage` a failed reply's error body reports (a bridge's refusal is paid for): no answer, and still a cost.
/// With a `sink` the request streams (server-sent events) and the sink sees every piece as it arrives, so a watcher can read the text while it is being
/// generated; the returned ChatResult is the same as without streaming (full text, finish reason, token counts, timings). With a `guard` the request
/// also streams, and is cancelled as soon as the guard says so.
[[nodiscard]] std::expected<ChatResult, std::string> chatCompleteMessages(const EngineProfile& engine, const std::vector<ChatMessage>& messages, int maxTokens, int timeoutSec,
                                                                          const DeltaSink& sink = {}, const StreamGuard& guard = {},
                                                                          ChatResult* spent = nullptr);
/// What one call may write, and which limit decided it.
struct ReplyBudget
{
    int tokens = 0, promptEstimate = 0, margin = 0;
    const char* boundBy = "window";   ///< "window", "reply" (the engine's own limit), "run" (the run's cap) or "least"
    bool fits = true;                 ///< false: a hosted model's window has no room for a reply beside the prompt, so it is not sent; `tokens` is then 0
};
/// The one owner of a role's reply limit, derived from the engine and the run (docs/sessions/unified-workflow.md 7.1): the smallest of what the window has
/// left after the prompt and a margin, the engine's own reply limit and the run's cap (`--max-tokens`; 0: none). A model that reasons before it answers spends
/// the same limit on both, so a role's own guess of its answer's length is no limit (calc-haiku-11: reviews of four times 2500 tokens, all reasoning, cut
/// off); it is `least`, what the role asks for when the window, as stated, seems to leave less. The prompt is not counted by the engine before the call, so
/// it is estimated high (`promptCharsPerToken`, 1600 tokens an image).
[[nodiscard]] ReplyBudget replyBudget(const EngineProfile& engine, const std::vector<ChatMessage>& messages, int runCap, int least = 256);
/// The characters per token a prompt is estimated at before it is sent: the profile's measured `cpt=`, else 3, else for a hosted model, whose tokeniser cannot
/// be asked, 2.4 (measured on a plan of 800,000 characters).
[[nodiscard]] double promptCharsPerToken(const EngineProfile& engine);
/// `replyBudget` for a role that is not a worker. The run's cap (`--max-tokens`) is a worker's: a reply past it means the item is too big and is divided. No
/// other role's work can be divided by its reply's length, and each reasons before it answers, so under a run's cap theirs is the most the model writes in one
/// reply: `reply=` when the profile states it, 128,000 for a Claude model, else 48,000. A failsafe, not a size (calc-8: a check judge that reasoned through
/// all of its 8,000 tokens corrected nothing, and nobody was told; tennis-haiku-full-1: plan reviews of 80,000 tokens).
[[nodiscard]] ReplyBudget longReplyBudget(const EngineProfile& engine, const std::vector<ChatMessage>& messages, int runCap, int least = 256);
/// `engine` for asking again what it did not finish: without reasoning, and at low effort for a model that reasons whatever it is told (the hosted bridges
/// read the effort alone). The same request sent as it was would be cut off the same way.
[[nodiscard]] EngineProfile inBrief(EngineProfile engine);
/// `reply` for a role that needs all of it: one that does not serve `needs` (`readReply`) is an error that says so, never a shorter answer.
[[nodiscard]] std::expected<ChatResult, std::string> wholeReply(std::expected<ChatResult, std::string> reply, int limit, ReplyNeeds needs = ReplyNeeds::unbroken);
/// Single system+user turn. A negative `temperature` means "use the profile's".
[[nodiscard]] std::expected<ChatResult, std::string> chatComplete(const EngineProfile& engine, const std::string& system, const std::string& user,
                                                                  int maxTokens, double temperature, int timeoutSec);
/// The characters per token assumed where an engine cannot be asked.
inline constexpr double kCharsPerToken = 3.5;
/// Token count of `text` using the engine's own tokenizer (`<server root>/tokenize`); falls back to length/`kCharsPerToken` and says so via `estimated`.
[[nodiscard]] long countTokens(const EngineProfile& engine, const std::string& text, bool& estimated);

/// A request whose response body is handed to `onBody` in pieces as it arrives (chunked transfer decoded). Returns the HTTP status; a non-200 body goes to `onBody` too.
/// `stop` (optional) is asked after each piece: true closes the connection at once and the call returns the status as if the body had ended.
[[nodiscard]] std::expected<int, std::string> httpStream(const std::string& method, const std::string& url, const std::string& body, int timeoutSec,
                                                         const std::function<void(std::string_view)>& onBody, const std::function<bool()>& stop = {});

/// Plain HTTP helpers (also used by the web harness smoke check).
/// How many request slots a llama.cpp server has and how many are idle right now (from its `/slots`); nullopt when it cannot be read.
struct SlotCounts { int total = 0, idle = 0; };
[[nodiscard]] std::optional<SlotCounts> engineSlots(const EngineProfile& engine);

struct HttpResponse { int status = 0; std::string body; };
[[nodiscard]] std::expected<HttpResponse, std::string> httpRequest(const std::string& method, const std::string& url, const std::string& body, int timeoutSec);

}  // namespace sub0squad
