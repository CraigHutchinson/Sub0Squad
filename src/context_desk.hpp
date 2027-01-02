#pragma once
/// @file context_desk.hpp
/// Asking for more of the run, one way for every role (docs/architecture/context-access.md): a reply's READ requests are answered from the reader's scope
/// (context_scope.hpp) within the room the next turn has, what they cost is told by whether they showed anything new, and each is recorded with the answer it
/// got, so that a job run again after a kill asks what it asked before, word for word.

#include "context_scope.hpp"
#include "sub0squad/engine.hpp"
#include "sub0squad/run_store.hpp"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace sub0squad::agent {

/// The most replies of reads alone that cost a reader nothing while they show something new: a runaway guard, not an allowance.
inline constexpr int kReadCeiling = 16;
/// What a reader's READs have shown it, and what they cost: free while they show something new, free once when they only repeat, then a turn each.
struct ReadAllowance
{
    std::map<std::string, std::set<int>> lines;   ///< lines shown, per file (by a view or a read)
    std::set<std::string> others;                 ///< reads that show no line to keep (an outline, a notice), as asked
    int replies = 0, redundant = 0;
    /// Records what `request` was answered with and says whether any of it is new.
    bool note(const ReadRequest& request, const Found& shown);
    /// Counts one reply of reads alone and says whether it costs a turn.
    bool spend(bool showedNew);
};

/// The characters the answers may take: one alone, and all of a reply's together.
struct ReadRoom { std::size_t each = 0, all = 0; };
/// The room of a role whose answers are appended to `messages`, which leave `reply` tokens for what it writes next: what is left of the turn (`turnBudget`),
/// so under the engine's price step; a conversation that is already over the step may use the window. Half of what the window has left may be read,
/// however long a reply is reckoned with, but never the last of it: the next call must still fit.
[[nodiscard]] ReadRoom roomAfter(const EngineProfile& engine, const std::vector<ChatMessage>& messages, int reply);
/// The room of a role whose prompt is composed anew around the answers: at most half of what a turn holds, so that the work keeps the rest.
[[nodiscard]] ReadRoom roomWithin(const EngineProfile& engine, int reply);

/// The reply that asks.
struct Asking
{
    std::string call;         ///< the key of the call it answered (`ModelCall::key`)
    const ChatResult& reply;
};

/// The answers to one reply's requests, in the order asked.
struct ContextAnswer
{
    struct Part { ReadRequest request; Found found; bool fresh = false; };   ///< `fresh`: it showed something not shown before
    std::vector<Part> parts;
    bool fresh = false;      ///< any part did
    bool costs = false;      ///< the reply counts as a turn (`ReadAllowance::spend`)
    [[nodiscard]] std::string text() const;
    [[nodiscard]] std::vector<std::string> images() const;
    [[nodiscard]] std::size_t notFound() const;
};

/// What one job has asked for. Not for use from several threads at once.
class ContextDesk
{
public:
    /// `writer` is the job's own segment of the run store, which also holds what the job before this one was answered.
    ContextDesk(ContextScope scope, RunStoreWriter& writer, std::filesystem::path storeDir) : scope_(std::move(scope)), writer_(writer), storeDir_(std::move(storeDir)) {}

    /// Answers a reply that only asks. An answer that does not fit is folded, and refused with how to ask for less when even that is too much. When the reply was
    /// given again (`ChatResult::replayed`), so is each answer that is on record for it: what was accepted since must not change what the job says next.
    /// `alsoNew`: the reply asked for something new by another way too (an issue of the canvas).
    [[nodiscard]] ContextAnswer answer(const std::vector<ReadRequest>& requests, const ProjectTexts& own, ReadRoom room, const Asking& asking, bool alsoNew = false);
    /// The same for requests that came beside work, by a role whose next prompt is made anew: that reply is a turn already, so nothing is counted.
    [[nodiscard]] ContextAnswer beside(const std::vector<ReadRequest>& requests, const ProjectTexts& own, ReadRoom room, const Asking& asking);
    /// Records requests that stand beside work or a verdict, which are not answered.
    void unserved(const std::vector<ReadRequest>& requests, const Asking& asking);
    /// Records that a worker that opens files itself opened `path`, during `call`.
    void opened(const std::string& path, const std::string& call);
    /// These lines of `path` are before the reader now: a read of them shows nothing new.
    void shown(const std::string& path, const std::set<int>& lines) { allowance_.lines[path].insert(lines.begin(), lines.end()); }

    /// What was shown is no longer before the reader (its prompt is made anew without it): asking for it again is no repeat.
    void forget();

    [[nodiscard]] const ContextScope& scope() const { return scope_; }
    [[nodiscard]] const ReadAllowance& allowance() const { return allowance_; }

private:
    [[nodiscard]] std::string recordKey(const Asking& asking, std::size_t n) const;
    [[nodiscard]] std::optional<Found> recorded(const std::string& key, const ReadRequest& request) const;
    void record(const std::string& key, const Asking& asking, const ReadRequest& request, std::string_view how, const Found* found);

    ContextScope scope_;
    RunStoreWriter& writer_;
    std::filesystem::path storeDir_;
    ReadAllowance allowance_;
};

}  // namespace sub0squad::agent
