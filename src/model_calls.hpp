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
#include <utility>
#include <vector>

namespace sub0squad::agent {

/// Where one call stands: the live feed it streams into and the transcript it is recorded as.
struct ModelCall
{
    std::string key = {};            ///< `call/<node>/...`: the feed's name, unique in the run
    std::string title = {};          ///< what a watcher reads above the feed
    std::string part = {}, section = {};   ///< the transcript's document part and section
    std::string role = "agent";
    int attempt = 1, turn = 0;
    /// A step that is finished once it is answered whole (what a later step of the same job builds on): the reply is kept with the run, and a later job of
    /// the same writer that asks exactly this again is given it without a call, so a job that failed further on does not make it anew.
    bool keep = false;
};

/// A provider that stopped answering this job (`providerStop`: a used-up cap, quota or subscription limit, a refused key, or a request refused under its
/// usage policy) is the end of the job, whatever
/// the role made of it: a reviewer's "not reviewed", a loop's "no corrections" or a file kept from an earlier turn is not a judgement. One owner for every
/// role: `noteEngineError` remembers the first such error, no call is made after it, and `providerBound`, around each role's whole run, ends the job as
/// stopped (exit 2, the class in its result), so the workflow pauses and the resumed job runs again with the replies it had
/// (calc-haiku-10, calc-haiku-full-2: a spent 5-hour limit failed two runs).
[[nodiscard]] std::optional<FailureClass> providerStopped();
/// The error the calls of a stopped job get without being made; empty while none is stopped.
[[nodiscard]] std::string providerStopError();
/// `call` is the title of the call that met `error`, said in the job's result (`stoppedCall`).
void noteEngineError(const std::string& error, const std::string& call = {});
[[nodiscard]] int providerBound(const std::function<int()>& role);

/// The same refusal this often in a row ends a loop: its author has twice answered the same way, so asking again changes nothing.
inline constexpr int kRefusalsToStop = 2;

/// A reply the harness would not take.
struct RefusedReply
{
    std::string kind = {};     ///< what refused it, e.g. `plan-refused`
    std::string reason = {};   ///< as its author is told
    std::string reply = {};    ///< what was refused
    std::string same = {};     ///< what makes two refusals the same one, where the reason holds more than that (line numbers); empty: the reason
    std::string path = {};     ///< the file it was about, when it is one
};

/// The one owner of "a reply was refused": it records the refusal and counts how often in a row its author has had it. Nothing else records a refusal, so
/// no loop that asks again can miss the count, and the count is not to be dropped unread. With harness diagnostics on (harness_diagnostics.hpp), a repeat
/// is also a harness signal. Every member may be called from several threads at once.
class RefusalRuns
{
public:
    explicit RefusalRuns(std::filesystem::path workflowDir) : workflowDir_(std::move(workflowDir)) {}

    /// Returns how many replies in a row of this part and section have now had this same refusal, across rounds, until one is accepted. A loop stops at
    /// `kRefusalsToStop`, or says why it does not. `writer` is the caller's own segment of the run store.
    [[nodiscard]] int refused(RunStoreWriter& writer, const ModelCall& call, const RefusedReply& refusal);
    /// A reply of this part and section was taken: its run of refusals ends. An edit is taken once it has been judged, not when it could be applied.
    void accepted(const ModelCall& call);

private:
    std::filesystem::path workflowDir_;
    std::mutex mutex_;
    std::map<std::string, std::pair<std::string, int>> last_;   ///< part and section: its last refusal, and how many in a row
};

/// Every member may be called from several threads at once.
class ModelCalls
{
public:
    /// `workflowDir` holds the run's `store/`; `writerName` names this job's segment in it.
    ModelCalls(const std::filesystem::path& workflowDir, const std::string& writerName);
    /// The role has returned: a job run after it asks afresh, unless a call was lost.
    ~ModelCalls();

    /// How a request reaches an engine; empty: over HTTP. For a role that is run against an engine of its own (`ForkOptions::chat`): set before the first call.
    using Transport = std::function<std::expected<ChatResult, std::string>(const EngineProfile&, const std::vector<ChatMessage>&, int maxTokens, int timeoutSec, const StreamGuard& guard)>;
    void through(Transport transport) { transport_ = std::move(transport); }

    /// One completion. With harness diagnostics on (harness_diagnostics.hpp), the call is asked for harness reports, which are taken out of the reply
    /// before it is returned and recorded with the run, as is a reply cut off at its limit. After a job of the same writer lost a call to the engine, or was killed with a hosted call made, a request identical to one already answered gets that answer without a call.
    /// `also` sees the stream beside the live feed; `guard` may cancel it.
    [[nodiscard]] std::expected<ChatResult, std::string> ask(const EngineProfile& engine, const std::vector<ChatMessage>& messages, const ModelCall& call, int maxTokens,
                                                             int timeoutSec, const DeltaSink& also = {}, const StreamGuard& guard = {});
    /// Whether this job repeats one that lost a call or was killed, and so is given that job's replies.
    [[nodiscard]] bool resuming() const { return killed_ || !lost_.empty(); }
    /// The name a request is kept under, for `askAgain`.
    [[nodiscard]] std::string requestName(const EngineProfile& engine, const std::vector<ChatMessage>& messages, int maxTokens) const;
    /// The job ends because the replies to `requests` (`requestName`), in the order asked, judged nothing. To the next job they are what a lost call is: it is
    /// given every other reply this one had, and asks these again. For a hosted engine, whose replies are kept.
    void askAgain(const std::vector<std::string>& requests);
    /// What the harness decided about a call. A verdict that starts `accepted` ends the part and section's run of refusals (`refused`).
    void verdict(const ModelCall& call, const std::string& text);
    /// `RefusalRuns::refused` and `accepted`, for this job's calls (calc-haiku-full-1: 16 repeats, and the rounds went on).
    [[nodiscard]] int refused(const ModelCall& call, const RefusedReply& refusal);
    void accepted(const ModelCall& call) { refusals_.accepted(call); }

    [[nodiscard]] RunStoreWriter* store() { return writer_.get(); }
    /// Keeps the job's other threads from writing to `store()` while the caller does. No member of this class may be called while it is held.
    [[nodiscard]] std::unique_lock<std::mutex> hold() { return std::unique_lock{mutex_}; }
    [[nodiscard]] const std::filesystem::path& storeDir() const { return storeDir_; }
    [[nodiscard]] const std::string& document() const { return document_; }
    [[nodiscard]] long promptTokens() const;
    [[nodiscard]] long completionTokens() const;

private:
    /// Marks the job open before its first hosted call; under `mutex_`.
    void open();

    Transport transport_;
    std::filesystem::path storeDir_;
    std::string document_;
    std::unique_ptr<RunStoreWriter> writer_;
    /// Replies kept per request, so a job run again after an engine fault (a used-up cap, a timeout) or a kill is not charged twice for what it already had.
    std::filesystem::path replies_;
    std::set<std::filesystem::path> earlier_;   ///< the replies a job before this one left when a call failed or it was killed, each given once
    std::set<std::filesystem::path> lost_;      ///< the markers of the calls it lost
    bool killed_ = false;                       ///< the job before this one never returned
    bool open_ = false;                         ///< the marker of an unreturned job stands
    std::map<std::string, int> answered_;       ///< how often this job has been answered each request
    mutable std::mutex mutex_;
    CallUsage usage_;
    std::filesystem::path workflowDir_;
    RefusalRuns refusals_;
};

}  // namespace sub0squad::agent
