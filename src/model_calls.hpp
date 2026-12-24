#pragma once
/// @file model_calls.hpp
/// Private to the agents layer: the model calls of one job, made and recorded one way. A call streams into a live feed, lands in the run store as a transcript
/// (or, when the engine fails, as a verdict saying so), and its tokens are added to what the job reports.

#include "sub0squad/call_usage.hpp"
#include "sub0squad/engine.hpp"
#include "sub0squad/run_store.hpp"

#include <expected>
#include <filesystem>
#include <memory>
#include <mutex>
#include <set>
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

    /// One completion. After a job of the same writer lost a call to the engine, a request identical to one already answered gets that answer without a call.
    /// `also` sees the stream beside the live feed; `guard` may cancel it.
    [[nodiscard]] std::expected<ChatResult, std::string> ask(const EngineProfile& engine, const std::vector<ChatMessage>& messages, const ModelCall& call, int maxTokens,
                                                             int timeoutSec, const DeltaSink& also = {}, const StreamGuard& guard = {});
    /// Whether this job repeats one that lost a call, and so is given that job's replies.
    [[nodiscard]] bool resuming() const { return !lost_.empty(); }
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
    /// Replies kept per request, so a job run again after an engine fault (a used-up cap, a timeout) is not charged twice for what it already had.
    std::filesystem::path replies_;
    std::set<std::filesystem::path> earlier_;   ///< the replies a job before this one left when a call failed, each given once
    std::set<std::filesystem::path> lost_;      ///< the markers of the calls it lost
    mutable std::mutex mutex_;
    CallUsage usage_;
};

}  // namespace sub0squad::agent
