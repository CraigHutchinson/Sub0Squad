#pragma once
/// @file model_calls.hpp
/// Private to the agents layer: the model calls of one job, made and recorded one way. A call streams into a live feed, lands in the run store as a transcript
/// (or, when the engine fails, as a verdict saying so), and its tokens are added to what the job reports.

#include "sub0squad/engine.hpp"
#include "sub0squad/run_store.hpp"

#include <expected>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace sub0squad::agent {

/// Where one call stands: the live feed it streams into and the transcript it is recorded as.
struct ModelCall
{
    std::string key;                 ///< `call/<node>/...`: the feed's name, unique in the run
    std::string title;               ///< what a watcher reads above the feed
    std::string part, section;       ///< the transcript's document part and section
    std::string role = "agent";
    int attempt = 1, turn = 0;
};

/// Every member may be called from several threads at once.
class ModelCalls
{
public:
    /// `workflowDir` holds the run's `store/`; `writerName` names this job's segment in it.
    ModelCalls(const std::filesystem::path& workflowDir, const std::string& writerName);

    /// One completion. `also` sees the stream beside the live feed; `guard` may cancel it.
    [[nodiscard]] std::expected<ChatResult, std::string> ask(const EngineProfile& engine, const std::vector<ChatMessage>& messages, const ModelCall& call, int maxTokens,
                                                             int timeoutSec, const DeltaSink& also = {}, const StreamGuard& guard = {});
    /// What the harness decided about a call.
    void verdict(const ModelCall& call, const std::string& text);
    /// A reply the harness would not take, kept with the reason.
    void refused(const ModelCall& call, const std::string& kind, const std::string& reason, const std::string& reply);

    [[nodiscard]] RunStoreWriter* store() { return writer_.get(); }
    [[nodiscard]] const std::filesystem::path& storeDir() const { return storeDir_; }
    [[nodiscard]] const std::string& document() const { return document_; }
    [[nodiscard]] long promptTokens() const;
    [[nodiscard]] long completionTokens() const;

private:
    std::filesystem::path storeDir_;
    std::string document_;
    std::unique_ptr<RunStoreWriter> writer_;
    mutable std::mutex mutex_;
    long in_ = 0, out_ = 0;
};

}  // namespace sub0squad::agent
