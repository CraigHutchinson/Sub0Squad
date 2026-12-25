#include "model_calls.hpp"

#include "agent_impl.hpp"
#include "sub0squad/event_channel.hpp"
#include "sub0squad/harness_diagnostics.hpp"
#include "sub0squad/sandbox.hpp"
#include "sub0platform/file.hpp"

#include <cstdlib>
#include <format>
#include <functional>
#include <print>

namespace sub0squad::agent {

namespace {

/// A request that was paid for, or may have been, and got no answer: a marker file per request, gone again once that request is answered.
constexpr const char* kLost = "lost-";

/// What makes two requests the same one; the seed is not part of it.
std::string requestKey(const EngineProfile& engine, const std::vector<ChatMessage>& messages, int maxTokens)
{
    std::string all = engine.name + '\0' + engine.model + '\0' + (engine.thinking ? "t" : "") + '\0' + std::to_string(maxTokens);
    for (const ChatMessage& m : messages) {
        all += '\0' + m.role + '\0' + m.content;
        for (const std::string& image : m.images) all += '\0' + image;
    }
    return std::format("{:016x}-{}", std::hash<std::string>{}(all), all.size());
}

}  // namespace

namespace {
std::mutex stopMutex;
std::string stopError;   // the first error that ended this job's calls (providerStop), or empty
}  // namespace

std::string providerStopError()
{
    const std::scoped_lock lock(stopMutex);
    return stopError;
}

std::optional<FailureClass> providerStopped()
{
    return providerStop(providerStopError());
}

void noteEngineError(const std::string& error)
{
    const std::scoped_lock lock(stopMutex);
    if (stopError.empty() && providerStop(error)) stopError = error;
}

int providerBound(const std::function<int()>& role)
{
    {
        const std::scoped_lock lock(stopMutex);
        stopError.clear();
    }
    const int code = role();
    const auto stopped = providerStopped();
    if (!stopped) return code;
    std::println(stderr, "the provider stopped answering, so this job judged nothing: {}", providerStopError());
    (void)publishResult(std::format("{{\"failureClass\":\"{}\"}}", toString(*stopped)));
    return 2;
}

ModelCalls::ModelCalls(const std::filesystem::path& workflowDir, const std::string& writerName)
    : storeDir_(workflowDir / "store"), document_(workflowDir.filename().string()),
      writer_(std::make_unique<RunStoreWriter>(RunStoreWriter::segmentPath(storeDir_, writerName), document_, writerName)), replies_(workflowDir / "replies" / writerName),
      workflowDir_(workflowDir)
{
    std::error_code ec;
    std::set<std::filesystem::path> replies;
    for (std::filesystem::directory_iterator it(replies_, ec), end; !ec && it != end; it.increment(ec))
        (it->path().filename().string().starts_with(kLost) ? lost_ : replies).insert(it->path());
    if (!lost_.empty()) earlier_ = std::move(replies);
    // The slot of the job's lease, so the portal can show a slot's activity on the node that raised it.
    if (const char* slot = std::getenv("SUB0SQUAD_LEASE_INDEX"); slot && *slot) events::metric("engine.slot", static_cast<double>(std::atoi(slot)));
}

std::expected<ChatResult, std::string> ModelCalls::ask(const EngineProfile& engine, const std::vector<ChatMessage>& messages, const ModelCall& call, int maxTokens,
                                                       int timeoutSec, const DeltaSink& also, const StreamGuard& guard)
{
    if (std::string stopped = providerStopError(); !stopped.empty()) return std::unexpected(std::move(stopped));   // the provider answers nobody: nothing more is asked
    const bool paid = engine.leavesMachine();
    // The developer option: the call is asked for harness reports (harness_diagnostics.hpp). Off, `sent` is the caller's messages, untouched.
    const bool diagnostics = harnessDiagnosticsOn();
    std::vector<ChatMessage> asked;
    if (diagnostics) asked = withHarnessDiagnostics(messages);
    const std::vector<ChatMessage>& sent = diagnostics ? asked : messages;
    const std::string key = requestKey(engine, sent, maxTokens);
    const std::filesystem::path kept = replies_ / key, lost = replies_ / (kLost + key);
    std::unique_ptr<LiveFeedWriter> feed;
    {
        const std::scoped_lock lock(mutex_);
        if (std::error_code ec; paid && !earlier_.empty()) {
            if (earlier_.erase(kept) != 0) {
                // The first line is how the model ended; the rest is what it said.
                const std::string text = sub0platform::readFileText(kept);
                const auto at = text.find('\n');
                ChatResult before;
                before.finishReason = text.substr(0, at);
                before.content = at == std::string::npos ? std::string{} : text.substr(at + 1);
                if (diagnostics) (void)takeHarnessReports(before.content);   // recorded by the job that was answered; the caller never sees them
                ++usage_.replayed;
                usage_.report();
                return before;
            }
            // The run is past what was lost: what fails from here on is not replayed by the next job.
            for (const auto& marker : lost_) std::filesystem::remove(marker, ec);
        }
        feed = std::make_unique<LiveFeedWriter>(storeDir_, call.key, call.title, "control/" + call.key, maxTokens);
    }
    auto reply = chatCompleteMessages(engine, sent, maxTokens, timeoutSec, combineDeltaSinks(also, feed->deltaSink()), guard);

    const std::scoped_lock lock(mutex_);
    feed->finish(document_, "control", call.key, reply ? reply->promptTokens + reply->completionTokens : 0);
    std::error_code ec;
    if (paid) std::filesystem::create_directories(replies_, ec);
    if (!reply) {
        if (paid) (void)sub0platform::writeFile(lost, reply.error() + "\n");
        noteEngineError(reply.error());
        recordVerdictInStore(writer_.get(), storeDir_, call.part, call.section, call.attempt, call.turn, "the engine call failed: " + reply.error());
        return reply;
    }
    recordTurnInStore(writer_.get(), storeDir_,
                      {document_, call.part, call.section, "", call.role, call.attempt, call.turn, engine, engine.seed, formatMessagesForStore(sent), *reply,
                       reply->finishReason, ""});
    if (paid) {
        std::filesystem::remove(lost, ec);   // asked again and answered: nothing was lost, and a job that fails later for its content asks afresh
        (void)sub0platform::writeFile(kept, reply->finishReason + "\n" + reply->content);
    }
    if (diagnostics) {
        // The transcript above keeps the reply as the model wrote it; the caller is given it without the reports, which no reader parses or acts on.
        std::vector<HarnessReport> reports = takeHarnessReports(reply->content);
        if (reply->finishReason == "length")
            reports.push_back({"harness", "cut-off", call.role,
                               std::format("the reply reached its limit of {} tokens and was cut off ({})", maxTokens, call.title)});
        (void)publishHarnessReports(*writer_, workflowDir_, {call.role, call.key, engine.name}, reports);
    }
    usage_.add(static_cast<double>(reply->promptTokens), static_cast<double>(reply->completionTokens), static_cast<double>(reply->cachedTokens),
               static_cast<double>(reply->cacheWriteTokens), reply->costUsd, reply->finishReason);
    usage_.report();
    if (reply->predictedMs > 0) events::metric("engine.decode_tps", static_cast<double>(reply->completionTokens) / (reply->predictedMs / 1000.0));
    return reply;
}

void ModelCalls::verdict(const ModelCall& call, const std::string& text)
{
    const std::scoped_lock lock(mutex_);
    recordVerdictInStore(writer_.get(), storeDir_, call.part, call.section, call.attempt, call.turn, text);
    if (text.starts_with("accepted")) lastRefusal_.erase(call.part + "\n" + call.section);
}

void ModelCalls::accepted(const ModelCall& call)
{
    const std::scoped_lock lock(mutex_);
    lastRefusal_.erase(call.part + "\n" + call.section);
}

int ModelCalls::refused(const ModelCall& call, const std::string& kind, const std::string& reason, const std::string& reply)
{
    const std::scoped_lock lock(mutex_);
    recordRefusalInStore(writer_.get(), storeDir_, document_, call.part, call.section, call.attempt, call.turn, kind, reason, reply);
    // The same reply refused for the same reason twice in a row: nothing the model was told let it change, so the refusal itself is worth a look.
    auto& [last, times] = lastRefusal_[call.part + "\n" + call.section];
    const std::string now = kind + "\n" + reason;
    times = last == now ? times + 1 : 1;
    last = now;
    if (times > 1 && harnessDiagnosticsOn())
        (void)publishHarnessReports(*writer_, workflowDir_, {call.role, call.key, ""},
                                   {{"harness", "repeated-refusal", kind, "the same refusal again on the next reply: " + reason}});
    return times;
}

long ModelCalls::promptTokens() const
{
    const std::scoped_lock lock(mutex_);
    return static_cast<long>(usage_.tokensIn);
}

long ModelCalls::completionTokens() const
{
    const std::scoped_lock lock(mutex_);
    return static_cast<long>(usage_.tokensOut);
}

}  // namespace sub0squad::agent
