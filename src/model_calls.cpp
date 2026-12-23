#include "model_calls.hpp"

#include "agent_impl.hpp"
#include "sub0squad/event_channel.hpp"

#include <cstdlib>

namespace sub0squad::agent {

ModelCalls::ModelCalls(const std::filesystem::path& workflowDir, const std::string& writerName)
    : storeDir_(workflowDir / "store"), document_(workflowDir.filename().string()),
      writer_(std::make_unique<RunStoreWriter>(RunStoreWriter::segmentPath(storeDir_, writerName), document_, writerName))
{
    // The slot of the job's lease, so the portal can show a slot's activity on the node that raised it.
    if (const char* slot = std::getenv("SUB0SQUAD_LEASE_INDEX"); slot && *slot) events::metric("engine.slot", static_cast<double>(std::atoi(slot)));
}

std::expected<ChatResult, std::string> ModelCalls::ask(const EngineProfile& engine, const std::vector<ChatMessage>& messages, const ModelCall& call, int maxTokens,
                                                       int timeoutSec, const DeltaSink& also, const StreamGuard& guard)
{
    std::unique_ptr<LiveFeedWriter> feed;
    {
        const std::scoped_lock lock(mutex_);
        feed = std::make_unique<LiveFeedWriter>(storeDir_, call.key, call.title, "control/" + call.key, maxTokens);
    }
    auto reply = chatCompleteMessages(engine, messages, maxTokens, timeoutSec, combineDeltaSinks(also, feed->deltaSink()), guard);

    const std::scoped_lock lock(mutex_);
    feed->finish(document_, "control", call.key, reply ? reply->promptTokens + reply->completionTokens : 0);
    if (!reply) {
        recordVerdictInStore(writer_.get(), storeDir_, call.part, call.section, call.attempt, call.turn, "the engine call failed: " + reply.error());
        return reply;
    }
    recordTurnInStore(writer_.get(), storeDir_,
                      {document_, call.part, call.section, "", call.role, call.attempt, call.turn, engine, engine.seed, formatMessagesForStore(messages), *reply,
                       reply->finishReason, ""});
    in_ += reply->promptTokens;
    out_ += reply->completionTokens;
    // Said after every call, so a job that is killed has still reported what it spent.
    events::metric("tokens.in", static_cast<double>(in_));
    events::metric("tokens.out", static_cast<double>(out_));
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
    return in_;
}

long ModelCalls::completionTokens() const
{
    const std::scoped_lock lock(mutex_);
    return out_;
}

}  // namespace sub0squad::agent
