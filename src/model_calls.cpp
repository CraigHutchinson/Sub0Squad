#include "model_calls.hpp"

#include "agent_impl.hpp"
#include "sub0squad/event_channel.hpp"
#include "sub0squad/sandbox.hpp"
#include "sub0platform/file.hpp"

#include <cstdlib>
#include <format>
#include <functional>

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

ModelCalls::ModelCalls(const std::filesystem::path& workflowDir, const std::string& writerName)
    : storeDir_(workflowDir / "store"), document_(workflowDir.filename().string()),
      writer_(std::make_unique<RunStoreWriter>(RunStoreWriter::segmentPath(storeDir_, writerName), document_, writerName)), replies_(workflowDir / "replies" / writerName)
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
    const bool paid = engine.leavesMachine();
    const std::string key = requestKey(engine, messages, maxTokens);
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
                ++usage_.replayed;
                usage_.report();
                return before;
            }
            // The run is past what was lost: what fails from here on is not replayed by the next job.
            for (const auto& marker : lost_) std::filesystem::remove(marker, ec);
        }
        feed = std::make_unique<LiveFeedWriter>(storeDir_, call.key, call.title, "control/" + call.key, maxTokens);
    }
    auto reply = chatCompleteMessages(engine, messages, maxTokens, timeoutSec, combineDeltaSinks(also, feed->deltaSink()), guard);

    const std::scoped_lock lock(mutex_);
    feed->finish(document_, "control", call.key, reply ? reply->promptTokens + reply->completionTokens : 0);
    std::error_code ec;
    if (paid) std::filesystem::create_directories(replies_, ec);
    if (!reply) {
        if (paid) (void)sub0platform::writeFile(lost, reply.error() + "\n");
        // A used-up cap or quota, or a refused key: said in the job's result, so the workflow pauses for the owner instead of failing (or retrying at once).
        const std::string& why = reply.error();
        if (why.contains("HTTP 402") || why.contains("quota")) (void)publishResult(R"({"failureClass":"quota_exhausted"})");
        else if (why.contains("HTTP 401") || why.contains("HTTP 403")) (void)publishResult(R"({"failureClass":"auth_required"})");
        recordVerdictInStore(writer_.get(), storeDir_, call.part, call.section, call.attempt, call.turn, "the engine call failed: " + reply.error());
        return reply;
    }
    recordTurnInStore(writer_.get(), storeDir_,
                      {document_, call.part, call.section, "", call.role, call.attempt, call.turn, engine, engine.seed, formatMessagesForStore(messages), *reply,
                       reply->finishReason, ""});
    if (paid) {
        std::filesystem::remove(lost, ec);   // asked again and answered: nothing was lost, and a job that fails later for its content asks afresh
        (void)sub0platform::writeFile(kept, reply->finishReason + "\n" + reply->content);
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
}

void ModelCalls::refused(const ModelCall& call, const std::string& kind, const std::string& reason, const std::string& reply)
{
    const std::scoped_lock lock(mutex_);
    recordRefusalInStore(writer_.get(), storeDir_, document_, call.part, call.section, call.attempt, call.turn, kind, reason, reply);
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
