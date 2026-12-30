#include "model_calls.hpp"

#include "agent_impl.hpp"
#include "json_util.hpp"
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
/// A reply of a step that is finished once answered (`ModelCall::keep`).
constexpr const char* kPassed = "passed-";
/// Stands from a job's first hosted call until its role returns (`~ModelCalls`): a job that finds it follows one that was killed, so lost every call it had not kept.
constexpr const char* kOpen = "open";

/// What makes two requests the same one; the seed is not part of it.
std::string requestKey(const EngineProfile& engine, const std::vector<ChatMessage>& messages, int maxTokens)
{
    std::string all = engine.name + '\0' + engine.model + '\0' + (engine.thinking ? "t" : "") + '\0' + engine.reasoningEffort + '\0' + std::to_string(maxTokens);
    for (const ChatMessage& m : messages) {
        all += '\0' + m.role + '\0' + m.content;
        for (const std::string& image : m.images) all += '\0' + image;
    }
    return std::format("{:016x}-{}", std::hash<std::string>{}(all), all.size());
}

/// A refusal as the run store keeps it: the reason, and the reply as a body.
void recordRefusal(RunStoreWriter& writer, const std::filesystem::path& storeDir, const ModelCall& call, const RefusedReply& refusal)
{
    const std::string where = call.part + (call.section.empty() ? "" : "/" + call.section);
    const std::string key = std::format("refusal/{}/a{}/t{}/{}", where, call.attempt, call.turn, refusal.kind);
    json::Writer w;
    w.beginObject().kv("part", call.part).kv("attempt", call.attempt).kv("turn", call.turn).kv("kind", refusal.kind).kv("reason", refusal.reason);
    if (!call.section.empty()) w.kv("section", call.section);
    if (!refusal.path.empty()) w.kv("path", refusal.path);
    if (!refusal.reply.empty()) w.kv("attemptedTextId", storeBody(storeDir, refusal.reply));
    w.endObject();

    sub0canvas::ItemInput item;
    item.item = {"control", 0, "refused-edit", where + ": " + refusal.kind, refusal.reason, {}, key};
    if (!refusal.path.empty()) item.item.anchors.push_back({{}, refusal.path, 0, sub0canvas::Anchor::Confidence::none, 0, 0, 0});
    item.data = w.take();
    (void)writer.putItem("control", "squad-agent", item);
    recordActivityTouch(&writer, "harness", "squad-harness", "harness", call.part, call.section, call.attempt, key,
                        "refused", "refused", refusal.path, "", 0, 0, refusal.path.empty() ? call.part : "", refusal.reason);
}

/// The file of the `n`th time a job is answered one request: a question asked again in a later round has its own reply.
std::string nthName(const std::string& key, int n) { return n == 1 ? key : key + "." + std::to_string(n); }

std::string runOf(const ModelCall& call) { return call.part + "\n" + call.section; }

}  // namespace

int RefusalRuns::refused(RunStoreWriter& writer, const ModelCall& call, const RefusedReply& refusal)
{
    const std::scoped_lock lock(mutex_);
    recordRefusal(writer, workflowDir_ / "store", call, refusal);
    auto& [last, times] = last_[runOf(call)];
    const std::string now = refusal.kind + "\n" + (refusal.same.empty() ? refusal.reason : refusal.same);
    times = last == now ? times + 1 : 1;
    last = now;
    // Nothing the model was told let it change, so the refusal itself is worth a look.
    if (times > 1 && harnessDiagnosticsOn())
        (void)publishHarnessReports(writer, workflowDir_, {call.role, call.key, ""},
                                   {{"harness", "repeated-refusal", refusal.kind, "the same refusal again on the next reply: " + refusal.reason}});
    return times;
}

void RefusalRuns::accepted(const ModelCall& call)
{
    const std::scoped_lock lock(mutex_);
    last_.erase(runOf(call));
}

namespace {
std::mutex stopMutex;
std::string stopError;   // the first error that ended this job's calls (providerStop), or empty
std::string stopCall;    // ... and the title of the call that met it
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

void noteEngineError(const std::string& error, const std::string& call)
{
    const std::scoped_lock lock(stopMutex);
    if (!stopError.empty() || !providerStop(error)) return;
    stopError = error;
    stopCall = call;
}

int providerBound(const std::function<int()>& role)
{
    {
        const std::scoped_lock lock(stopMutex);
        stopError.clear();
        stopCall.clear();
    }
    const int code = role();
    const auto stopped = providerStopped();
    if (!stopped) return code;
    std::println(stderr, "{}, so this job judged nothing: {}",
                 *stopped == FailureClass::providerRefused ? "the provider refused a request under its usage policy, which is not asked again" : "the provider stopped answering",
                 providerStopError());
    json::Writer w;
    w.beginObject().kv("failureClass", toString(*stopped));
    {
        const std::scoped_lock lock(stopMutex);
        if (!stopCall.empty()) w.kv("stoppedCall", stopCall);
    }
    w.endObject();
    (void)publishResult(w.take());
    return 2;
}

ModelCalls::ModelCalls(const std::filesystem::path& workflowDir, const std::string& writerName)
    : storeDir_(workflowDir / "store"), document_(workflowDir.filename().string()),
      writer_(std::make_unique<RunStoreWriter>(RunStoreWriter::segmentPath(storeDir_, writerName), document_, writerName)), replies_(workflowDir / "replies" / writerName),
      workflowDir_(workflowDir), refusals_(workflowDir)
{
    std::error_code ec;
    std::set<std::filesystem::path> replies;
    for (std::filesystem::directory_iterator it(replies_, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        if (name == kOpen) open_ = killed_ = true;
        else (name.starts_with(kLost) ? lost_ : replies).insert(it->path());
    }
    if (resuming()) earlier_ = std::move(replies);
    // The slot of the job's lease, so the portal can show a slot's activity on the node that raised it.
    if (const char* slot = std::getenv("SUB0SQUAD_LEASE_INDEX"); slot && *slot) events::metric("engine.slot", static_cast<double>(std::atoi(slot)));
}

ModelCalls::~ModelCalls()
{
    std::error_code ec;
    if (open_) std::filesystem::remove(replies_ / kOpen, ec);
}

void ModelCalls::open()
{
    if (open_) return;
    std::error_code ec;
    std::filesystem::create_directories(replies_, ec);
    // The job before this one ended by itself: what it was answered is not this job's, should this one be killed. A step it finished stays (`ModelCall::keep`).
    if (lost_.empty()) {
        std::vector<std::filesystem::path> old;
        for (std::filesystem::directory_iterator it(replies_, ec), end; !ec && it != end; it.increment(ec))
            if (!it->path().filename().string().starts_with(kPassed)) old.push_back(it->path());
        for (const auto& file : old) std::filesystem::remove(file, ec);
    }
    open_ = sub0platform::writeFile(replies_ / kOpen, "").has_value();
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
    std::filesystem::path kept, lost;
    const std::filesystem::path passed = replies_ / (kPassed + key);
    std::unique_ptr<LiveFeedWriter> feed;
    {
        const std::scoped_lock lock(mutex_);
        // The first line of a kept reply is how the model ended; the rest is what it said.
        const auto again = [&](const std::filesystem::path& file) {
            const std::string text = sub0platform::readFileText(file);
            const auto at = text.find('\n');
            ChatResult before;
            before.replayed = true;
            before.finishReason = text.substr(0, at);
            before.content = at == std::string::npos ? std::string{} : text.substr(at + 1);
            if (diagnostics) (void)takeHarnessReports(before.content);   // recorded by the job that was answered; the caller never sees them
            ++usage_.replayed;
            usage_.report();
            return before;
        };
        if (std::error_code ec; call.keep && std::filesystem::exists(passed, ec)) return again(passed);
        const std::string name = nthName(key, ++answered_[key]);   // given back below if the call gets no answer
        kept = replies_ / name;
        lost = replies_ / (kLost + name);
        if (std::error_code ec; paid && !earlier_.empty()) {
            if (earlier_.erase(kept) != 0) return again(kept);
            // The run is past what was lost: what fails from here on is not replayed by the next job.
            for (const auto& marker : lost_) std::filesystem::remove(marker, ec);
        }
        feed = std::make_unique<LiveFeedWriter>(storeDir_, call.key, call.title, "control/" + call.key, maxTokens);
    }
    // What cannot fit is never sent: a provider would take the money for a reply with no room to be one.
    if (const ReplyBudget fit = replyBudget(engine, sent, 0); !fit.fits) {
        std::string why = std::format("the request does not fit engine '{}': about {} prompt tokens and a margin of {} in a window of {}; nothing was sent",
                                      engine.name, fit.promptEstimate, fit.margin, engine.contextTokens);
        const std::scoped_lock lock(mutex_);
        --answered_[key];
        recordVerdictInStore(writer_.get(), storeDir_, call.part, call.section, call.attempt, call.turn, why);
        return std::unexpected(std::move(why));
    }
    if (paid) {
        const std::scoped_lock lock(mutex_);
        open();
    }
    ChatResult spent;
    auto reply = transport_ ? transport_(engine, sent, maxTokens, timeoutSec, guard)
                            : chatCompleteMessages(engine, sent, maxTokens, timeoutSec, combineDeltaSinks(also, feed->deltaSink()), guard, &spent);

    const std::scoped_lock lock(mutex_);
    feed->finish(document_, "control", call.key, reply ? reply->promptTokens + reply->completionTokens : 0);
    std::error_code ec;
    if (paid || call.keep) std::filesystem::create_directories(replies_, ec);
    if (!reply) {
        --answered_[key];
        if (paid) (void)sub0platform::writeFile(lost, reply.error() + "\n");
        noteEngineError(reply.error(), call.title);
        if (providerStop(reply.error()) == FailureClass::providerRefused) {   // declined, and paid for: counted with what it says it cost
            usage_.add(static_cast<double>(spent.promptTokens), static_cast<double>(spent.completionTokens), static_cast<double>(spent.cachedTokens),
                       static_cast<double>(spent.cacheWriteTokens), spent.costUsd, "content_filter");
            usage_.report();
        }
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
    if (call.keep && readReply(reply->finishReason, ReplyNeeds::unbroken).usable() && !reply->content.empty()) (void)sub0platform::writeFile(passed, reply->finishReason + "\n" + reply->content);
    if (diagnostics) {
        // The transcript above keeps the reply as the model wrote it; the caller is given it without the reports, which no reader parses or acts on.
        std::vector<HarnessReport> reports = takeHarnessReports(reply->content);
        if (!readReply(reply->finishReason, ReplyNeeds::unbroken).usable() && replyEnd(reply->finishReason) != ReplyEnd::declined)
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

std::string ModelCalls::requestName(const EngineProfile& engine, const std::vector<ChatMessage>& messages, int maxTokens) const
{
    return requestKey(engine, harnessDiagnosticsOn() ? withHarnessDiagnostics(messages) : messages, maxTokens);
}

void ModelCalls::askAgain(const std::vector<std::string>& requests)
{
    const std::scoped_lock lock(mutex_);
    std::error_code ec;
    bool marked = false;   // one marker: it goes when its request, the first the next job has no reply to, is answered
    for (const std::string& request : requests)
        for (int n = 1; std::filesystem::exists(replies_ / nthName(request, n), ec); ++n) {
            const std::string name = nthName(request, n);
            if (marked) std::filesystem::remove(replies_ / name, ec);
            else std::filesystem::rename(replies_ / name, replies_ / (kLost + name), ec);
            marked = true;
        }
}

void ModelCalls::verdict(const ModelCall& call, const std::string& text)
{
    const std::scoped_lock lock(mutex_);
    recordVerdictInStore(writer_.get(), storeDir_, call.part, call.section, call.attempt, call.turn, text);
    if (text.starts_with("accepted")) refusals_.accepted(call);
}

int ModelCalls::refused(const ModelCall& call, const RefusedReply& refusal)
{
    const std::scoped_lock lock(mutex_);   // the writer is this job's
    return refusals_.refused(*writer_, call, refusal);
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
