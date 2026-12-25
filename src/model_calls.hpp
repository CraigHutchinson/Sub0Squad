#pragma once
/// @file model_calls.hpp
/// Private to the agents layer: the model calls of one job, made and recorded one way. A call streams into a live feed, lands in the run store as a transcript
/// (or, when the engine fails, as a verdict saying so), and its tokens are added to what the job reports.

#include "sub0squad/call_usage.hpp"
#include "sub0squad/engine.hpp"
#include "sub0squad/failure_class.hpp"
#include "sub0squad/run_store.hpp"

#include <expected>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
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

/// A provider that stopped answering this job (`providerStop`: a used-up cap, quota or subscription limit, a refused key) is the end of the job, whatever
/// the role made of it: a reviewer's "not reviewed", a loop's "no corrections" or a file kept from an earlier turn is not a judgement. One owner for every
/// role: `noteEngineError` remembers the first such error, no call is made after it, and `providerBound`, around each role's whole run, ends the job as
/// stopped (exit 2, the class in its result), so the workflow pauses and the resumed job runs again with the replies it had
/// (calc-haiku-10, calc-haiku-full-2: a spent 5-hour limit failed two runs).
[[nodiscard]] std::optional<FailureClass> providerStopped();
/// The error the calls of a stopped job get without being made; empty while none is stopped.
[[nodiscard]] std::string providerStopError();
void noteEngineError(const std::string& error);
[[nodiscard]] int providerBound(const std::function<int()>& role);

/// Every member may be called from several threads at once.
class ModelCalls
{
public:
    /// `workflowDir` holds the run's `store/`; `writerName` names this job's segment in it.
    ModelCalls(const std::filesystem::path& workflowDir, const std::string& writerName);

    /// One completion. With harness diagnostics on (harness_diagnostics.hpp), the call is asked for harness reports, which are taken out of the reply
    /// before it is returned and recorded with the run, as is a reply cut off at its limit. After a job of the same writer lost a call to the engine, a request identical to one already answered gets that answer without a call.
    /// `also` sees the stream beside the live feed; `guard` may cancel it.
    [[nodiscard]] std::expected<ChatResult, std::string> ask(const EngineProfile& engine, const std::vector<ChatMessage>& messages, const ModelCall& call, int maxTokens,
                                                             int timeoutSec, const DeltaSink& also = {}, const StreamGuard& guard = {});
    /// Whether this job repeats one that lost a call, and so is given that job's replies.
    [[nodiscard]] bool resuming() const { return !lost_.empty(); }
    /// What the harness decided about a call. A verdict that starts `accepted` ends the part and section's run of refusals (`refused`).
    void verdict(const ModelCall& call, const std::string& text);
    /// A reply the harness would not take, kept with the reason. Returns how many replies in a row of this part and section have now had this same
    /// refusal (kind and reason), across rounds, until one is accepted (`accepted`): the one count of "a refusal repeated" every role's retry reads, so
    /// none spends on asking again what its author has twice answered the same way (calc-haiku-full-1: 16 repeats, and the rounds went on). With
    /// harness diagnostics on (harness_diagnostics.hpp), a repeat is also recorded as a harness signal.
    int refused(const ModelCall& call, const std::string& kind, const std::string& reason, const std::string& reply);
    /// A reply of this part and section was taken: its run of refusals ends.
    void accepted(const ModelCall& call);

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
    std::filesystem::path workflowDir_;
    std::map<std::string, std::pair<std::string, int>> lastRefusal_;   ///< part and section: the kind and reason of its last refusal, and how many in a row
};

}  // namespace sub0squad::agent
