// The portal's HTTP server: Sub0Canvas shell, embedded viewer assets, generated site origin, /healthz, and POST /rpc (`canvas-event-provider-1`).
#include "portal_impl.hpp"
#include "sub0squad/paths.hpp"
#include "portal_provider.hpp"

#include "sub0platform/file.hpp"
#include "sub0platform/net.hpp"

#include <optional>

namespace sub0squad {

using namespace portal;

namespace {

constexpr const char* kViewerCsp =
    "Content-Security-Policy: default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline'; "
    "connect-src 'self'; object-src 'none'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'; "
    // The one frame the viewer may hold: the hand-answered inbox on its own port (scripts/human_engine.py, web/squad-boot.js).
    "frame-src http://127.0.0.1:8790\r\n"
    "X-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\n";

void respond(sub0platform::SocketStream& fd, int code, const std::string& type, std::string_view body, const char* extraHeaders = "")
{
    const char* text = code == 200 ? "OK" : code == 400 ? "Bad Request" : code == 403 ? "Forbidden" : code == 404 ? "Not Found" : "Method Not Allowed";
    std::string head = "HTTP/1.1 " + std::to_string(code) + " " + text + "\r\nContent-Type: " + type + "\r\nContent-Length: " +
                       std::to_string(body.size()) + "\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n" +
                       extraHeaders + "Connection: close\r\n\r\n";
    std::string frame;
    frame.reserve(head.size() + body.size());
    frame += head;
    frame.append(body);
    (void)fd.writeAll(frame);
}

std::string headerValue(const std::string& req, const std::string& name)  // case-insensitive, first occurrence
{
    std::string lower = req;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const std::string key = "\r\n" + name + ":";
    const auto p = lower.find(key);
    if (p == std::string::npos) return {};
    auto s = p + key.size();
    while (s < req.size() && req[s] == ' ') ++s;
    const auto end = req.find("\r\n", s);
    return end == std::string::npos ? req.substr(s) : req.substr(s, end - s);
}

bool sameLoopbackOrigin(const std::string& req, int port)
{
    const std::string origin = headerValue(req, "origin");
    const std::string host = headerValue(req, "host");
    const std::string self1 = "127.0.0.1:" + std::to_string(port);
    const std::string self2 = "localhost:" + std::to_string(port);
    return (origin.empty() || origin == "http://" + self1 || origin == "http://" + self2) && (host == self1 || host == self2);
}

}  // namespace

int servePortal(int port, const std::function<std::string()>& state, const std::vector<std::string>& extraEngines,
                const PortalAct& act, const std::filesystem::path& portFile, const std::filesystem::path& /*workRegistry*/)
{
    // Loopback only: the viewer is never reachable from another machine. Generated sites are served from a second loopback port (port + 1),
    // a distinct origin with strict CSP and no access to the viewer's /rpc route.
    std::optional<sub0platform::SocketListener> srv, siteSrv;
    if (port == 0) {
        for (int attempt = 0; attempt < 32 && !siteSrv; ++attempt) {
            auto first = sub0platform::listenLoopback(0);
            if (!first) { std::fprintf(stderr, "portal: %s\n", first.error().message.c_str()); return 1; }
            if (first->port() == 65535) continue;
            if (auto next = sub0platform::listenLoopback(static_cast<std::uint16_t>(first->port() + 1))) {
                srv = std::move(*first);
                siteSrv = std::move(*next);
            }
        }
        if (!siteSrv) { std::fprintf(stderr, "portal: no two adjacent free loopback ports after 32 tries\n"); return 1; }
        port = srv->port();
    } else {
        auto main = sub0platform::listenLoopback(static_cast<std::uint16_t>(port));
        if (!main) { std::fprintf(stderr, "portal: %s\n", main.error().message.c_str()); return 1; }
        auto site = sub0platform::listenLoopback(static_cast<std::uint16_t>(port + 1));
        if (!site) { std::fprintf(stderr, "portal: site port: %s\n", site.error().message.c_str()); return 1; }
        srv = std::move(*main);
        siteSrv = std::move(*site);
    }
    if (!portFile.empty() && !sub0platform::writeFileAtomic(portFile, std::to_string(port) + "\n")) {
        std::fprintf(stderr, "portal: cannot write the port file %s\n", portFile.string().c_str());
        return 1;
    }

    const sub0platform::SocketListener* listeners[] = {&*srv, &*siteSrv};
    Live live;
    for (const auto& b : extraEngines) live.bases.insert(b);
    std::jthread sampler([&live, &state](std::stop_token st) {
        double prevBusy = 0, prevTotal = 0;
        int tick = 0;
        while (!st.stop_requested()) {
            const auto next = std::chrono::steady_clock::now() + std::chrono::seconds(1);
            sampleSystem(live, prevBusy, prevTotal);
            if (tick++ % 2 == 0) {
                std::string fresh = state();
                discover(live, fresh);
                std::lock_guard lock(live.m);
                live.stateJson = std::move(fresh);
            }
            std::set<std::string> bases;
            { std::lock_guard lock(live.m); bases = live.bases; }
            for (const auto& b : bases) {
                bool need = false;
                { std::lock_guard lock(live.m); const auto& m = live.engines[b].model; need = !m.have || nowSec() - m.fetchedAt > 60; }
                if (need) fetchModel(live, b);
                sampleEngine(live, b);
            }
            std::this_thread::sleep_until(next);
        }
    });

    std::fprintf(stderr, "portal: http://127.0.0.1:%d/  (Sub0Canvas Front Door, loopback only; Ctrl-C to stop)\n", port);
    for (;;) {
        const auto ready = sub0platform::waitForConnection(listeners);
        if (!ready) continue;
        const bool onSite = *ready == 1;
        auto accepted = (onSite ? *siteSrv : *srv).accept(std::chrono::milliseconds(0));
        if (!accepted || !*accepted) continue;
        sub0platform::SocketStream c = std::move(**accepted);

        const auto readDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        const auto readMore = [&](char* b, std::size_t size) -> std::size_t {
            const auto left = std::max(std::chrono::milliseconds(0),
                                       std::chrono::duration_cast<std::chrono::milliseconds>(readDeadline - std::chrono::steady_clock::now()));
            auto n = c.readSome(b, size, left);
            return n && *n ? **n : 0;
        };

        std::string req;
        char buf[4096];
        while (req.find("\r\n\r\n") == std::string::npos && req.size() < 16384) {
            const std::size_t n = readMore(buf, sizeof buf);
            if (n == 0) break;
            req.append(buf, n);
        }

        if (req.rfind("POST ", 0) == 0) {
            const auto sp = req.find(' ', 5);
            const std::string target = sp == std::string::npos ? "" : req.substr(5, sp - 5);
            const std::string path = target.substr(0, target.find('?'));
            const auto headEnd = req.find("\r\n\r\n");
            const std::size_t want = static_cast<std::size_t>(
                std::clamp<long>(std::atol(headerValue(req, "content-length").c_str()), 0, 2L * 1024L * 1024L));
            while (headEnd != std::string::npos && req.size() < headEnd + 4 + want) {
                const std::size_t n = readMore(buf, sizeof buf);
                if (n == 0) break;
                req.append(buf, n);
            }
            if (onSite || path != "/rpc") {
                respond(c, 404, "text/plain", "not found\n");
            } else if (!sameLoopbackOrigin(req, port)) {
                respond(c, 403, "application/json", "{\"ok\":false,\"error\":{\"code\":\"forbidden\",\"field\":\"origin\",\"message\":\"loopback same-origin only\"}}");
            } else if (headEnd == std::string::npos) {
                respond(c, 400, "application/json", "{\"ok\":false,\"error\":{\"code\":\"bad-request\",\"field\":\"\",\"message\":\"incomplete request\"}}");
            } else {
                std::string cached;
                { std::lock_guard lock(live.m); cached = live.stateJson; }
                const std::string_view body = std::string_view{req}.substr(headEnd + 4);
                const std::string reply = handlePortalRpc(body, cached, live, 120, nullptr, &act);
                respond(c, 200, "application/json", reply, kViewerCsp);
            }
        } else if (req.rfind("GET ", 0) != 0) {
            respond(c, 405, "text/plain", "GET and POST /rpc only\n");
        } else {
            const auto sp = req.find(' ', 4);
            const std::string target = sp == std::string::npos ? "" : req.substr(4, sp - 4);
            const std::string path = target.substr(0, target.find('?'));
            std::string mime;
            std::string_view assetBody;
            if (onSite && !path.starts_with("/site/")) {
                respond(c, 404, "text/plain", "this port serves /site/<workflow>/ only\n");
            } else if (onSite) {
                std::string cached;
                { std::lock_guard lock(live.m); cached = live.stateJson; }
                const std::string rest = urlDecode(path.substr(6));
                const auto slash = rest.find('/');
                const std::string wf = rest.substr(0, slash);
                std::string rel = slash == std::string::npos ? "" : rest.substr(slash + 1);
                if (rel.empty() || rel.back() == '/') rel += "index.html";
                const std::string root = sandboxOf(cached, wf);
                fs::path full;
                if (root.empty() || !insideSandbox(WorkflowLayout{fs::path(root)}.productDir(), rel, full) || !fs::is_regular_file(full)) {
                    respond(c, 404, "text/plain", "not found\n");
                } else {
                    const std::string csp = "Content-Security-Policy: default-src http://127.0.0.1:" + std::to_string(port + 1) +
                                            " 'unsafe-inline'; connect-src 'none'\r\n";
                    respond(c, 200, mimeOf(full.string()), slurp(full), csp.c_str());
                }
            } else if (path == "/healthz") {
                respond(c, 200, "text/plain", "ok\n");
            } else if (portalAsset(path, mime, assetBody)) {
                respond(c, 200, mime, assetBody, kViewerCsp);
            } else {
                respond(c, 404, "text/plain", "not found\n");
            }
        }
    }
}

}  // namespace sub0squad
