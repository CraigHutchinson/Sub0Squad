// Streaming completions (docs/PORTAL transcript follow): a fake engine sends server-sent events in chunked pieces, one event split across two chunks, with pauses.
// The sink must see the pieces as they arrive (before the server has finished), the result must equal the non-streaming one, and an error status must be reported.
#include "sub0squad/call_usage.hpp"
#include "check.hpp"
#include "fake_engine.hpp"
#include "sub0squad/engine.hpp"
#include "sub0squad/machine_paths.hpp"

#include "sub0platform/net.hpp"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <thread>

using namespace sub0squad;
using Clock = std::chrono::steady_clock;

static void setEnv(const char* name, const std::string& value)
{
#ifdef _WIN32
    _putenv_s(name, value.c_str());
#else
    setenv(name, value.c_str(), 1);
#endif
}

static void sendAll(sub0platform::SocketStream& fd, const std::string& s) { (void)fd.writeAll(s); }
static std::string chunk(const std::string& s) { char h[32]; std::snprintf(h, sizeof h, "%zx\r\n", s.size()); return std::string(h) + s + "\r\n"; }

/// A one-connection fake engine on an ephemeral port. `mode`: 0 streaming 200, 1 an error status.
struct Fake
{
    sub0platform::SocketListener listener;
    int port = 0;
    std::atomic<long long> finishedAtMs{0};
    std::thread th;
    Clock::time_point t0 = Clock::now();
    explicit Fake(int mode)
    {
        auto l = sub0platform::listenLoopback(0);
        CHECK(l.has_value());
        if (l) { listener = std::move(*l); port = listener.port(); }
        th = std::thread([this, mode] {
            auto accepted = listener.accept(std::chrono::seconds(30));
            if (!accepted || !*accepted) return;
            sub0platform::SocketStream fd = std::move(**accepted);
            char buf[16384];
            std::string req;
            while (req.find("\r\n\r\n") == std::string::npos) { const auto n = fd.readSome(buf, sizeof buf, std::chrono::seconds(10)); if (!n || !*n || **n == 0) break; req.append(buf, **n); }
            // the request body is not needed; but a streaming request must say stream:true
            streamRequested = req.find("\"stream\":true") != std::string::npos;
            if (mode == 1) { sendAll(fd, "HTTP/1.1 500 Internal Server Error\r\nContent-Length: 17\r\nConnection: close\r\n\r\n{\"error\":\"boom\"}\n"); return; }
            if (mode == 2) {
                const std::string big(420, 'x');
                const std::string body = "{\"error\":\"" + big + "\"}";
                sendAll(fd, "HTTP/1.1 502 Bad Gateway\r\nContent-Length: " + std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
                return;
            }
            sendAll(fd, "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nTransfer-Encoding: chunked\r\nConnection: close\r\n\r\n");
            const auto pause = [] { std::this_thread::sleep_for(std::chrono::milliseconds(300)); };
            sendAll(fd, chunk("data: {\"choices\":[{\"delta\":{\"reasoning_content\":\"think \"},\"finish_reason\":null}]}\n\n")); pause();
            sendAll(fd, chunk("data: {\"choices\":[{\"delta\":{\"content\":\"Hel\"},\"finish_reason\":null}]}\n\ndata: {\"choices\":[{\"delta\":{\"con")); pause();   // an event split across two chunks
            sendAll(fd, chunk("tent\":\"lo\"},\"finish_reason\":null}]}\n\n")); pause();
            sendAll(fd, chunk("data: {\"choices\":[{\"delta\":{},\"finish_reason\":\"stop\"}],\"usage\":{\"prompt_tokens\":11,\"completion_tokens\":3,\"prompt_tokens_details\":{\"cached_tokens\":2,\"cache_write_tokens\":5},\"cost_usd\":0.0125},\"timings\":{\"prompt_ms\":12.5,\"predicted_ms\":300.0,\"cache_n\":4}}\n\ndata: [DONE]\n\n"));
            finishedAtMs = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t0).count();
            sendAll(fd, "0\r\n\r\n");
        });
    }
    std::atomic<bool> streamRequested{false};
    ~Fake() { if (th.joinable()) th.join(); }
};

int main()
{
    {   // A stream: pieces arrive while the server is still sending, and the result is the whole.
        Fake fake(0);
        auto e = EngineProfile::parse("fake=http://127.0.0.1:" + std::to_string(fake.port) + "/v1,model=m");
        CHECK(e.has_value());
        std::vector<long long> at;
        std::string content, reasoning;
        const DeltaSink sink = [&](std::string_view c, std::string_view r) { at.push_back(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - fake.t0).count()); content += c; reasoning += r; };
        auto r = chatCompleteMessages(*e, {{"user", "hi"}}, 100, 30, sink);
        CHECK(r.has_value());
        CHECK(fake.streamRequested);
        if (r) {
            CHECK_EQ(r->content, std::string("Hello"));
            CHECK_EQ(r->reasoning, std::string("think "));
            CHECK_EQ(r->finishReason, std::string("stop"));
            CHECK_EQ(r->promptTokens, 11L);
            CHECK_EQ(r->completionTokens, 3L);
            CHECK(r->predictedMs == 300.0 && r->promptMs == 12.5 && r->cachedTokens == 4);
            CHECK(r->cacheWriteTokens == 5 && r->costUsd == 0.0125);   // a priced bridge's cache write and cost (validation/engines/claude_bridge.py)
        }
        CHECK_EQ(content, std::string("Hello"));
        CHECK_EQ(reasoning, std::string("think "));
        CHECK(at.size() == 3);                                              // reasoning, "Hel", "lo": the split event arrived whole
        CHECK(!at.empty() && at.front() + 400 < fake.finishedAtMs.load());  // the first piece was seen well before the server finished
    }
    {   // An error status is an error, not an empty answer.
        Fake fake(1);
        auto e = EngineProfile::parse("fake=http://127.0.0.1:" + std::to_string(fake.port) + "/v1,model=m");
        auto r = chatCompleteMessages(*e, {{"user", "hi"}}, 100, 30, [](std::string_view, std::string_view) {});
        CHECK(!r.has_value() && r.error().find("HTTP 500") != std::string::npos);
    }
    {   // 429 is a server that did not take the request (a bridge whose slots are taken): it is asked again, so the job does not fail or drop its part.
        for (const bool streamed : {false, true}) {
            fake::Engine busy({{.content = "all bridge slots busy", .status = 429}, {.content = "Hello"}});
            auto e = EngineProfile::parse(busy.profile());
            const auto r = chatCompleteMessages(*e, {{"user", "hi"}}, 100, 30, streamed ? DeltaSink{[](std::string_view, std::string_view) {}} : DeltaSink{});
            CHECK(r.has_value() && r->content == "Hello");
            CHECK_EQ(busy.requestCount(), std::size_t{2});
        }
        fake::Engine full({{.content = "busy", .status = 429}});   // never free: the waits end within the call's own timeout
        auto e = EngineProfile::parse(full.profile());
        const auto r = chatCompleteMessages(*e, {{"user", "hi"}}, 100, 2);
        CHECK(!r.has_value() && r.error().find("HTTP 429") != std::string::npos);
        CHECK_EQ(full.requestCount(), std::size_t{3});
        fake::Engine spent({{.content = "insufficient_quota", .status = 429}});   // a used-up quota is not waited for
        auto s = EngineProfile::parse(spent.profile());
        CHECK(!chatCompleteMessages(*s, {{"user", "hi"}}, 100, 30).has_value());
        CHECK_EQ(spent.requestCount(), std::size_t{1});
    }
    {   // A hosted engine's passing fault is asked again a little later, so one 503 does not fail a designer or planner job and repay all its calls.
        fake::Engine flaky({{.content = "upstream_unavailable", .status = 503}, {.content = "Hello"}});
        auto e = EngineProfile::parse(flaky.profile() + ",offmachine=1");
        CHECK(e.has_value());
        const auto r = chatCompleteMessages(*e, {{"user", "hi"}}, 100, 30);
        CHECK(r.has_value() && r->content == "Hello");
        CHECK_EQ(flaky.requestCount(), std::size_t{2});
    }
    {   // A reply that ends with no finish reason was dropped on its way: an error, never a shorter answer; a hosted engine is asked again.
        for (const bool streamed : {false, true}) {
            const DeltaSink sink = streamed ? DeltaSink{[](std::string_view, std::string_view) {}} : DeltaSink{};
            fake::Engine cut({{.content = "VERDICT: accept", .finish = ""}});
            const auto r = chatCompleteMessages(*EngineProfile::parse(cut.profile()), {{"user", "hi"}}, 100, 30, sink);
            CHECK(!r.has_value() && r.error().contains("broke off"));
            CHECK_EQ(cut.requestCount(), std::size_t{1});
        }
        fake::Engine once({{.content = "Hel", .finish = ""}, {.content = "Hello"}});
        const auto r = chatCompleteMessages(*EngineProfile::parse(once.profile() + ",offmachine=1"), {{"user", "hi"}}, 100, 30);
        CHECK(r.has_value() && r->content == "Hello");
    }
    {   // One owner of a role's reply limit: the window's rest, bounded by the engine's and the run's limits; a role's own figure is a least, never a cap.
        const std::vector<ChatMessage> asked{{"system", std::string(3000, 'r')}, {"user", "x", {"data:a", "data:b"}}};
        const auto wide = EngineProfile::parse("e=http://127.0.0.1:1/v1,ctx=64000");
        CHECK_EQ(replyBudget(*wide, asked, 0, 2500).tokens, 64000 - 1000 - 2 * 1600 - 2000);   // prompt, two images, margin
        CHECK_EQ(replyBudget(*wide, asked, 9000, 2500).tokens, 9000);
        CHECK_EQ(replyBudget(*EngineProfile::parse("e=http://127.0.0.1:1/v1,ctx=4096"), asked, 0, 2500).tokens, 2500);
        // Where sending costs money, no room for a reply beside the prompt and the margin means it does not fit, whatever the role asks for.
        const ReplyBudget over = replyBudget(*EngineProfile::parse("e=http://127.0.0.1:1/v1,ctx=4096,offmachine=1"), asked, 0, 2500);
        CHECK(!over.fits && over.tokens == 0);
        // A hosted model's tokeniser cannot be asked, so its prompts are estimated denser; a measured `cpt=` holds for either.
        const std::vector<ChatMessage> plain{{"user", std::string(24000, 'r')}};
        CHECK_EQ(replyBudget(*EngineProfile::parse("e=http://127.0.0.1:1/v1,ctx=64000"), plain, 0).promptEstimate, 8000);
        CHECK_EQ(replyBudget(*EngineProfile::parse("e=http://127.0.0.1:1/v1,ctx=64000,offmachine=1"), plain, 0).promptEstimate, 10000);
        CHECK_EQ(replyBudget(*EngineProfile::parse("e=http://127.0.0.1:1/v1,ctx=64000,offmachine=1,cpt=4"), plain, 0).promptEstimate, 6000);
        CHECK_EQ(replyBudget(*EngineProfile::parse("e=http://127.0.0.1:1/v1,ctx=64000,reply=8000"), asked, 0, 2500).tokens, 8000);
        // A role that is not a worker may write what its model can in one reply, however small the run's cap; the window and `reply=` still hold.
        const auto longest = [&](const std::string& keys, int runCap) { return longReplyBudget(*EngineProfile::parse("e=http://127.0.0.1:1/v1,ctx=400000" + keys), plain, runCap).tokens; };
        CHECK_EQ(longest(",model=claude-haiku-5-5", 16000), 128000);
        CHECK(longest(",model=m", 16000) == 48000 && longest(",model=m", 64000) == 64000 && longest(",model=m,reply=90000", 16000) == 90000);
        CHECK(longest(",model=m", 0) > 300000);
        // A verdict stands in a whole reply; in one continued past its limit only when it asks for work; never in one cut off.
        CHECK(verdictStands("stop", true) && verdictStands("stop", false) && !verdictStands("continued", true) && verdictStands("continued", false));
        for (const char* unread : {"length", "aborted", "content_filter", "refusal"}) CHECK(!verdictStands(unread, true) && !verdictStands(unread, false));
        // What each finish serves: an unbroken answer, one that came to its end, parts that stand alone.
        struct { const char* finish; bool unbroken, ended, parts; const char* says; } const ends[] = {
            {"stop", true, true, true, ""}, {"continued", false, true, true, "joined from several turns"}, {"length", false, false, true, "cut off at its limit of 2500 tokens"},
            {"aborted", false, false, true, "stopped before its end"}, {"content_filter", false, false, false, "declined"}};
        for (const auto& e : ends) {
            const auto needs = [&](ReplyNeeds what) { return readReply(e.finish, what, 2500); };
            CHECK(needs(ReplyNeeds::unbroken).usable() == e.unbroken && needs(ReplyNeeds::ended).usable() == e.ended && needs(ReplyNeeds::parts).usable() == e.parts);
            CHECK(needs(ReplyNeeds::unbroken).refusal.contains(e.says));
            CHECK_EQ(needs(ReplyNeeds::parts).cut(), std::string_view{e.finish} == "length");
            CallUsage used;
            used.add(1, 1, 0, 0, 0, e.finish);
            CHECK(used.cutOff == (std::string_view{e.finish} == "length" || std::string_view{e.finish} == "continued") && used.refused == (std::string_view{e.finish} == "content_filter"));
        }
        // One JSON reader, slips mended (what each architect mode and the planner reads by).
        CHECK_EQ(jsonObject("Here: ```json\n{\"a\": {\"b\": 1}}\n``` done"), "{\"a\": {\"b\": 1}}");
        CHECK_EQ(jsonObject("{\"a\": \"say \"hi\" now\", \"b\": [1, 2,],}"), "{\"a\": \"say \\\"hi\\\" now\", \"b\": [1, 2]}");
        CHECK_EQ(jsonObject("{\"a\": [1, 2"), "{\"a\": [1, 2]}");
        CHECK_EQ(jsonObject("{\"a\": 1} and {then} some"), "{\"a\": 1}");
        CHECK(jsonObject("no object here").empty() && jsonObject("} {").starts_with("{"));
        ChatResult said;
        said.finishReason = "length";
        const auto cut = wholeReply(said, 2500);
        said.finishReason = "continued";   // stitched from turns past the limit: no role that needs a whole reply takes it
        CHECK(!wholeReply(said, 2500).has_value());
        CHECK(!cut.has_value() && cut.error().contains("cut off at its limit of 2500 tokens"));
        said.finishReason = "stop";
        CHECK(wholeReply(said, 2500).has_value());
    }
    {   // Capture: a job's every request leaves one record with the body as sent, its seed, its label and what came back, a failure included.
        const auto dir = std::filesystem::temp_directory_path() / ("s0q-capture-" + std::to_string(Clock::now().time_since_epoch().count()));
        std::filesystem::create_directories(dir);
        setEnv("SUB0SQUAD_RUN_DIR", dir.string());
        setEnv("SUB0SQUAD_CAPTURE_RAW", "1");
        for (const int mode : {0, 1, 2}) {
            Fake fake(mode);
            auto e = EngineProfile::parse("fake=http://127.0.0.1:" + std::to_string(fake.port) + "/v1,model=m");
            e->label = "section-a";
            (void)chatCompleteMessages(*e, {{"user", "say \"hi\""}}, 100, 30, [](std::string_view, std::string_view) {});
        }
        setEnv("SUB0SQUAD_CAPTURE_RAW", "");
        setEnv("SUB0SQUAD_RUN_DIR", "");
        std::ifstream in(dir / "model-calls.ndjson", std::ios::binary);
        std::string first, second, third;
        std::getline(in, first);
        std::getline(in, second);
        std::getline(in, third);
        CHECK(first.find("\"schema\":\"model-call-1\"") != std::string::npos && first.find("\"label\":\"section-a\"") != std::string::npos);
        CHECK(first.find("say \\\"hi\\\"") != std::string::npos && first.find("\"seed\":") != std::string::npos && first.find("\"content\":\"Hello\"") != std::string::npos);
        CHECK(second.find("\"error\":\"engine returned HTTP 500") != std::string::npos && second.find("\"request\":{") != std::string::npos);
        CHECK(third.find("\"errorBody\":\"{\\\"error\\\":\\\"" + std::string(420, 'x')) != std::string::npos);
        in.close();
        std::ifstream rawIn(dir / "raw-http.ndjson", std::ios::binary);
        std::string rawFirst;
        std::getline(rawIn, rawFirst);
        CHECK(rawFirst.find("\"schema\":\"raw-http-1\"") != std::string::npos && rawFirst.find("\"status\":200") != std::string::npos);
        rawIn.close();
        std::filesystem::remove_all(dir);
    }
    {   // A prompt that leaves the machine does not say where things are on it: neither the run's directory nor the user's home, in a message or in a token
        // count, whatever wrote it (calc-haiku-qt-2: a compiler's errors). A local engine is sent the text as it is.
        namespace fs = std::filesystem;
        const char* before = std::getenv("HOME");
        const std::string home = before ? before : "";
        setEnv("HOME", "/home/some-user");
        const std::string here = fs::current_path().generic_string();
        const std::string text = here + "/ws/a.cpp:1: error; -I" + here + "/ws; in " + here + "; /home/some-user/kits/b.hpp, /home/some-user. But /home/some-users and " + here + "-2 are others.";
        const std::string told = "ws/a.cpp:1: error; -Iws; in .; ~/kits/b.hpp, ~. But /home/some-users and " + here + "-2 are others.";
        CHECK_EQ(promptLeavingMachine(text), told);
        CHECK_EQ(promptLeavingMachine(told), told);
        CHECK_EQ(withoutMachinePaths("/srv/run/plan.json, /srv/run/ and /srv/run", "/srv/run/"), std::string{"plan.json, ./ and ."});
        fake::Engine engine({{"ok"}});
        engine.census = false;
        engine.tokenizes = 1;   // a token for every character sent
        const auto local = *EngineProfile::parse(engine.profile()), hosted = *EngineProfile::parse(engine.profile() + ",offmachine=1");
        for (const auto& profile : {local, hosted}) {
            CHECK(chatCompleteMessages(profile, {{"system", text}, {"user", text, {"data:image/png;base64,AAAA"}}}, 100, 30).has_value());
            CHECK(chatComplete(profile, text, text, 100, -1, 30).has_value());
        }
        const auto sent = engine.requests();
        CHECK_EQ(sent.size(), std::size_t{4});
        for (std::size_t i = 0; i < sent.size(); ++i)
            for (const auto& [role, content] : sent[i].messages) CHECK_EQ(content, i < 2 ? text : told);
        bool estimated = false;
        const long localCount = countTokens(local, text, estimated), hostedCount = countTokens(hosted, text, estimated);
        CHECK(!estimated);
        CHECK_EQ(localCount - hostedCount, static_cast<long>(text.size() - told.size()));
        setEnv("HOME", home);
    }
    return finish();
}
