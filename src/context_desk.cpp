#include "context_desk.hpp"

#include "json_util.hpp"
#include "sub0squad/composer.hpp"
#include "sub0squad/machine_paths.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0canvas/content_id.hpp"

#include <algorithm>
#include <print>

namespace sub0squad::agent {

namespace {

constexpr const char* kLayer = "context";
/// Tokens that reading never takes from the reply: with less, a hosted engine is not asked at all (`ReplyBudget::fits`), and the job would end by having read.
constexpr std::size_t kReplyKept = 1024;

std::size_t charsOf(const EngineProfile& engine, std::size_t tokens) { return static_cast<std::size_t>(static_cast<double>(tokens) * promptCharsPerToken(engine)); }

std::string lookedFor(const ReadRequest& r) { return r.path + " " + r.symbol + " " + std::to_string(r.from) + "-" + std::to_string(r.to); }

}  // namespace

bool ReadAllowance::note(const ReadRequest& request, const Found& shown)
{
    if (shown.from <= 0) return others.insert(lookedFor(request)).second;
    bool fresh = false;
    for (int line = shown.from; line <= std::max(shown.from, shown.to); ++line) fresh = lines[request.path].insert(line).second || fresh;
    return fresh;
}

bool ReadAllowance::spend(bool showedNew)
{
    ++replies;
    if (!showedNew) ++redundant;
    return (!showedNew && redundant > 1) || replies > kReadCeiling;
}

ReadRoom roomAfter(const EngineProfile& engine, const std::vector<ChatMessage>& messages, int reply)
{
    const ReplyBudget now = replyBudget(engine, messages, 0);
    const auto after = [&](std::size_t turn) { return turn - std::min(turn, static_cast<std::size_t>(now.promptEstimate)); };
    std::size_t left = after(turnBudget(engine, reply));
    // What is kept for the reply is a guess of its length, which gives way: half of what the window has left may be read. The step does not give way.
    if (engine.priceStepTokens <= 0 || left == 0) {
        const std::size_t window = after(static_cast<std::size_t>(std::max(0, engine.contextTokens - now.margin)));
        left = std::max(after(turnBudget(engine.contextTokens, reply)), window - std::min(window, std::max(window / 2, kReplyKept)));
    }
    const std::size_t each = projectReadRoom(engine.contextTokens, reply);
    // The estimate is high, and a server of this machine refuses what does not fit at no cost: one answer is always worth trying there (as `replyBudget` does).
    return {each, engine.leavesMachine() || engine.priceStepTokens > 0 ? charsOf(engine, left) : std::max(each, charsOf(engine, left))};
}

ReadRoom roomWithin(const EngineProfile& engine, int reply)
{
    return {projectReadRoom(engine.contextTokens, reply), charsOf(engine, turnBudget(engine, reply) / 2)};
}

std::string ContextAnswer::text() const
{
    std::string out;
    for (const Part& part : parts) out += part.found.text;
    return out;
}

std::vector<std::string> ContextAnswer::images() const
{
    std::vector<std::string> out;
    for (const Part& part : parts)
        if (!part.found.image.empty()) out.push_back(part.found.image);
    return out;
}

std::size_t ContextAnswer::notFound() const
{
    return static_cast<std::size_t>(std::ranges::count_if(parts, [](const Part& part) { return !part.found.found(); }));
}

ContextAnswer ContextDesk::answer(const std::vector<ReadRequest>& requests, const ProjectTexts& own, ReadRoom room, const Asking& asking, bool alsoNew)
{
    ContextAnswer out = beside(requests, own, room, asking);
    out.fresh = out.fresh || alsoNew;
    out.costs = allowance_.spend(out.fresh);
    return out;
}

ContextAnswer ContextDesk::beside(const std::vector<ReadRequest>& requests, const ProjectTexts& own, ReadRoom room, const Asking& asking)
{
    ContextAnswer out;
    std::size_t left = room.all;
    for (const ReadRequest& request : requests) {
        const std::string key = recordKey(asking, out.parts.size());
        std::optional<Found> found = asking.reply.replayed ? recorded(key, request) : std::nullopt;
        if (!found) {
            found = scope_.find(request, own, std::min(room.each, left));
            if (found->text.size() > left)
                *found = {"=== " + request.path + ": there is no room left to show this. " +
                              (out.parts.empty() ? "Ask for less, by LINES or by one SYMBOL, or answer with what you have and say what you could not check"
                                                 : "Ask for it alone, by LINES or by one SYMBOL, or answer with what you have") + ". ===\n", 0, 0, Answered::noRoom};
            record(key, asking, request, toString(found->how), &*found);
        }
        left -= std::min(left, found->text.size());
        const bool fresh = allowance_.note(request, *found);
        out.fresh = out.fresh || fresh;
        out.parts.push_back({request, *std::move(found), fresh});
    }
    return out;
}

void ContextDesk::forget()
{
    allowance_.lines.clear();
    allowance_.others.clear();
    allowance_.redundant = 0;
}

void ContextDesk::unserved(const std::vector<ReadRequest>& requests, const Asking& asking)
{
    for (std::size_t n = 0; n < requests.size(); ++n) record(recordKey(asking, n), asking, requests[n], "unserved", nullptr);
}

void ContextDesk::opened(const std::string& path, const std::string& call)
{
    const ChatResult none;
    record(std::string{kLayer} + "/" + call + "/opened/" + path, {call, none}, {path, 0, 0, {}}, "opened", nullptr);
}

std::string ContextDesk::recordKey(const Asking& asking, std::size_t n) const
{
    // The reply is part of it: a role may answer the same call twice in different words, and only the reply that was given again gets the same answers.
    return std::string{kLayer} + "/" + asking.call + "/" + sub0canvas::contentId(asking.reply.content).substr(0, 12) + "/" + std::to_string(n + 1);
}

std::optional<Found> ContextDesk::recorded(const std::string& key, const ReadRequest& request) const
{
    const auto* item = writer_.store().item(key);
    if (!item) return std::nullopt;
    std::string asked, answered, bodyId, imageBodyId;
    std::int64_t from = 0, to = 0;
    try {
        json::withObject(item->data, [&](simdjson::ondemand::object& obj) {
            for (auto field : obj) {
                const std::string_view name = json::keyOf(field);
                if (name == "asked") asked = json::toString(field.value());
                else if (name == "answered") answered = json::toString(field.value());
                else if (name == "bodyId") bodyId = json::toString(field.value());
                else if (name == "imageBodyId") imageBodyId = json::toString(field.value());
                else if (name == "from") from = field.value().get_int64();
                else if (name == "to") to = field.value().get_int64();
            }
        });
    } catch (const simdjson::simdjson_error&) {
        return std::nullopt;
    }
    const auto how = std::ranges::find(kAnswered, answered, [](Answered one) { return toString(one); });
    auto text = readBody(storeDir_, bodyId);
    if (asked != lookedFor(request) || how == std::end(kAnswered) || !text) return std::nullopt;
    std::string image;
    if (!imageBodyId.empty()) {
        auto raw = readBody(storeDir_, imageBodyId);
        if (!raw) return std::nullopt;
        image = encodeImageBytes(*raw, imageMimeOf(request.path));
        if (image.empty()) return std::nullopt;
    }
    return Found{*std::move(text), static_cast<int>(from), static_cast<int>(to), *how, std::move(image), std::move(imageBodyId)};
}

void ContextDesk::record(const std::string& key, const Asking& asking, const ReadRequest& request, std::string_view how, const Found* found)
{
    const ContextReader& reader = scope_.reader();
    const std::string role{askerOf(reader.role).name};
    json::Writer w;
    w.beginObject().kv("role", role).kv("item", reader.item).kv("pass", static_cast<std::int64_t>(reader.pass)).kv("path", request.path).kv("asked", lookedFor(request)).kv("answered", how);
    if (found) {
        w.kv("from", static_cast<std::int64_t>(found->from)).kv("to", static_cast<std::int64_t>(found->to)).kv("chars", static_cast<std::int64_t>(found->text.size())).kv("bodyId", storeBody(storeDir_, found->text));
        if (!found->imageBodyId.empty()) w.kv("imageBodyId", found->imageBodyId);
    }
    w.endObject();
    sub0canvas::ItemInput item;
    item.item = {kLayer, 0, "read", role + " asks for " + request.path + ": " + std::string{how}, "", {}, key};
    item.data = w.take();
    if (const auto put = writer_.putItem(kLayer, "squad-context", item); !put) std::println(stderr, "context: a request could not be recorded: {}", put.error());
    if (found && withoutMachinePaths(found->text, storeDir_.parent_path()) != found->text) (void)writer_.store().tag(key, kMachinePathTag, "squad-context");
    (void)writer_.link(key, "askedBy", asking.call, "squad-context");   // a call that failed to be recorded has nothing to link to
}

}  // namespace sub0squad::agent
