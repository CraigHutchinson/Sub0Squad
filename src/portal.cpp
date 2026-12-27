// The portal's HTTP server: Sub0Canvas shell, embedded viewer assets, generated site origin, /healthz, and POST /rpc (`canvas-event-provider-1`).
#include "portal_impl.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "portal_provider.hpp"

#include "sub0platform/file.hpp"
#include "sub0platform/net.hpp"

#include <optional>
#include <print>

namespace sub0squad {

using namespace portal;

namespace {

constexpr const char* kViewerCsp =
    "Content-Security-Policy: default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline'; "
    "connect-src 'self'; object-src 'none'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'; "
    // The one frame the viewer may hold: the hand-answered inbox on its own port (scripts/human_engine.py, web/squad-boot.js).
    "frame-src http://127.0.0.1:8790\r\n"
    "X-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\n";

constexpr const char* kArtifactDataCsp =
    "Content-Security-Policy: default-src 'none'; img-src 'self'; style-src 'none'; script-src 'none'; "
    "connect-src 'none'; object-src 'none'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'\r\n"
    "X-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\n";

constexpr const char* kArtifactHtmlCsp =
    "Content-Security-Policy: sandbox allow-scripts; default-src 'none'; script-src 'unsafe-inline' 'self'; "
    "style-src 'unsafe-inline' 'self'; img-src 'self' data: blob:; font-src 'self' data:; "
    "connect-src 'none'; object-src 'none'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'\r\n"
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

std::string toLowerAscii(std::string_view s)
{
    std::string out{s};
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

std::string urlHost(std::string_view host)
{
    if (host.find(':') != std::string_view::npos && !host.starts_with('[')) return "[" + std::string{host} + "]";
    return std::string{host};
}

bool validHostHeader(std::string_view host, int port)
{
    if (host.empty() || port <= 0 || port > 65535) return false;
    for (unsigned char c : host)
        if (c <= 0x20 || c >= 0x7f || c == '/' || c == '\\' || c == '@' || c == '?' || c == '#') return false;
    const std::string portText = std::to_string(port);
    if (host.front() == '[') {
        const auto close = host.find(']');
        if (close == std::string_view::npos || close <= 1) return false;
        const std::string_view inside = host.substr(1, close - 1);
        if (inside.find(':') == std::string_view::npos || inside.find('[') != std::string_view::npos) return false;
        const std::string_view after = host.substr(close + 1);
        if (after.empty()) return port == 80;
        return after.starts_with(':') && after.substr(1) == portText;
    }
    const auto colon = host.find(':');
    if (colon == std::string_view::npos) return port == 80;
    if (colon == 0 || host.find(':', colon + 1) != std::string_view::npos) return false;
    return host.substr(colon + 1) == portText;
}

bool isValidArtifactWorkflowId(std::string_view wf)
{
    if (wf.empty() || wf.size() > 64) return false;
    return std::ranges::all_of(wf, [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-';
    });
}

bool isValidArtifactFilename(std::string_view name)
{
    if (name.empty() || name.size() > 128) return false;
    if (name.find("..") != std::string_view::npos) return false;
    for (unsigned char c : name) {
        if (c <= 0x20 || c >= 0x7f || c == '/' || c == '\\') return false;
    }
    return true;
}

/// The artefact of the run's record a name asks the artefacts route for; nullptr when it names a file of the product.
const ArtefactKind* recordedArtifact(std::string_view filename)
{
    for (const ArtefactKind& kind : artefact::all)
        if (kind.scope == ArtefactScope::workflow && kind.file == filename) return &kind;
    return nullptr;
}

const char* artifactContentType(std::string_view filename)
{
    const auto dot = filename.rfind('.');
    if (dot == std::string_view::npos) return nullptr;
    const std::string ext = toLowerAscii(filename.substr(dot));
    if (ext == ".png") return "image/png";
    if (ext == ".txt") return "text/plain; charset=utf-8";
    if (ext == ".md") return "text/markdown; charset=utf-8";
    if (ext == ".json") return "application/json";
    if (ext == ".html") return "text/html; charset=utf-8";
    return nullptr;
}

}  // namespace

namespace portal {

bool isLoopbackBindHost(std::string_view host)
{
    const std::string lower = toLowerAscii(host);
    return lower == "127.0.0.1" || lower == "localhost" || lower == "::1" || lower == "[::1]";
}

bool isPortalSameOrigin(std::string_view hostHeader, std::string_view originHeader, int port, std::string_view bindHost,
                        std::string_view secFetchSite)
{
    const std::string fetchSite = toLowerAscii(secFetchSite);
    if (fetchSite == "cross-site") return false;
    const std::string host = toLowerAscii(hostHeader);
    const std::string origin = toLowerAscii(originHeader);
    if (!validHostHeader(host, port)) return false;
    if (isLoopbackBindHost(bindHost)) {
        const std::string p = std::to_string(port);
        const bool hostOk = host == "127.0.0.1:" + p || host == "localhost:" + p || host == "[::1]:" + p ||
                            (port == 80 && (host == "127.0.0.1" || host == "localhost" || host == "[::1]"));
        if (!hostOk) return false;
        return origin.empty() || origin == "http://127.0.0.1:" + p || origin == "http://localhost:" + p ||
               origin == "http://[::1]:" + p ||
               (port == 80 && (origin == "http://127.0.0.1" || origin == "http://localhost" || origin == "http://[::1]"));
    }
    return origin.empty() || origin == "http://" + host;
}

}  // namespace portal

int servePortal(int port, const std::function<std::string()>& state, const std::vector<std::string>& extraEngines,
                const PortalAct& act, const std::filesystem::path& portFile, const std::filesystem::path& /*workRegistry*/,
                const std::string& bindHost)
{
    if (port < 0 || port >= 65535) {
        std::println(stderr, "portal: invalid port {} (must be 0 or 1..65534; port + 1 serves generated sites)", port);
        return 1;
    }
    const std::string host = bindHost.empty() ? std::string{"127.0.0.1"} : bindHost;
    const bool loopbackOnly = isLoopbackBindHost(host);
    // Generated sites are served from a second port (port + 1) on the same interface,
    // a distinct origin with strict CSP and no access to the viewer's /rpc route.
    std::optional<sub0platform::SocketListener> srv, siteSrv;
    if (port == 0) {
        for (int attempt = 0; attempt < 32 && !siteSrv; ++attempt) {
            auto first = sub0platform::listenTcp(host, 0);
            if (!first) { std::println(stderr, "portal: {}", first.error().message); return 1; }
            if (first->port() == 65535) continue;
            if (auto next = sub0platform::listenTcp(host, static_cast<std::uint16_t>(first->port() + 1))) {
                srv = std::move(*first);
                siteSrv = std::move(*next);
            }
        }
        if (!siteSrv) { std::println(stderr, "portal: no two adjacent free ports on {} after 32 tries", host); return 1; }
        port = srv->port();
    } else {
        auto main = sub0platform::listenTcp(host, static_cast<std::uint16_t>(port));
        if (!main) { std::println(stderr, "portal: {}", main.error().message); return 1; }
        auto site = sub0platform::listenTcp(host, static_cast<std::uint16_t>(port + 1));
        if (!site) { std::println(stderr, "portal: site port: {}", site.error().message); return 1; }
        srv = std::move(*main);
        siteSrv = std::move(*site);
    }
    if (!portFile.empty() && !sub0platform::writeFileAtomic(portFile, std::to_string(port) + "\n")) {
        std::println(stderr, "portal: cannot write the port file {}", portFile.string());
        return 1;
    }

    const sub0platform::SocketListener* listeners[] = {&*srv, &*siteSrv};
    Live live;
    for (const auto& b : extraEngines) live.bases.insert(b);
    {
        std::string initial = state();
        discover(live, initial);
        const std::uint64_t sHash = stateSnapshotHash(initial);
        const std::uint64_t fHash = storeStampHash(initial);
        std::lock_guard lock(live.m);
        live.stateJson = std::move(initial);
        live.lastStateHash = sHash;
        live.lastStoreHash = fHash;
    }

    std::jthread stateSampler([&live, &state](std::stop_token st) {
        double prevBusy = 0, prevTotal = 0;
        int tick = 0;
        while (!st.stop_requested()) {
            if (tick++ % 2 == 0) sampleSystem(live, prevBusy, prevTotal);
            std::string fresh = state();
            if (fresh.empty()) {
                // Keep the last sampled timestamp and data on a transient IPC timeout.
                std::unique_lock wlk(live.wakeM);
                live.wakeCv.wait_for(wlk, st, std::chrono::milliseconds(500), [&] { return live.wakeState; });
                live.wakeState = false;
                continue;
            }
            discover(live, fresh);
            const std::uint64_t sHash = stateSnapshotHash(fresh);
            const std::uint64_t fHash = storeStampHash(fresh);
            bool changed = false;
            {
                std::lock_guard lock(live.m);
                live.stateJson = std::move(fresh);
                if (sHash != live.lastStateHash || fHash != live.lastStoreHash) {
                    live.lastStateHash = sHash;
                    live.lastStoreHash = fHash;
                    ++live.revision;
                    changed = true;
                }
            }
            if (changed) live.cv.notify_all();
            std::unique_lock wlk(live.wakeM);
            // A slow status read must leave time for the daemon to progress before the next poll.
            const auto next = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
            live.wakeCv.wait_until(wlk, st, next, [&] { return live.wakeState; });
            live.wakeState = false;
        }
    });

    std::jthread engineSampler([&live](std::stop_token st) {
        while (!st.stop_requested()) {
            const auto next = std::chrono::steady_clock::now() + std::chrono::seconds(1);
            std::set<std::string> bases;
            { std::lock_guard lock(live.m); bases = live.bases; }
            for (const auto& b : bases) {
                if (st.stop_requested()) break;
                bool need = false;
                { std::lock_guard lock(live.m); const auto& m = live.engines[b].model; need = !m.have || nowSec() - m.fetchedAt > 60; }
                if (need) fetchModel(live, b);
                sampleEngine(live, b);
            }
            std::unique_lock wlk(live.wakeM);
            live.wakeCv.wait_until(wlk, st, next, [] { return false; });
        }
    });

    struct SseWorker
    {
        std::shared_ptr<std::atomic<bool>> done;
        std::jthread thread;
    };
    constexpr std::size_t kMaxSseClients = 16;
    std::vector<SseWorker> sseClients;
    auto reapSse = [&]() {
        std::erase_if(sseClients, [](const SseWorker& w) { return w.done->load(std::memory_order_acquire); });
    };
    auto startSse = [&](sub0platform::SocketStream client) {
        reapSse();
        if (sseClients.size() >= kMaxSseClients) {
            respond(client, 503, "text/plain", "too many event streams\n");
            return;
        }
        auto done = std::make_shared<std::atomic<bool>>(false);
        std::jthread worker([&live, done, sock = std::move(client)](std::stop_token st) mutable {
            struct DoneGuard
            {
                std::shared_ptr<std::atomic<bool>> flag;
                ~DoneGuard() { flag->store(true, std::memory_order_release); }
            } guard{done};

            std::string head = "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream; charset=utf-8\r\nCache-Control: no-store\r\n"
                               "X-Content-Type-Options: nosniff\r\n";
            head += kViewerCsp;
            head += "Connection: close\r\n\r\n";
            if (!sock.writeAll(head)) return;

            std::uint64_t lastRev = 0;
            {
                std::lock_guard lock(live.m);
                lastRev = live.revision;
            }
            auto sendRev = [&](std::uint64_t rev) -> bool {
                return sock.writeAll("event: revision\ndata: {\"revision\":" + std::to_string(rev) + "}\n\n").has_value();
            };
            if (!sendRev(lastRev)) return;

            while (!st.stop_requested()) {
                char probe[1];
                const auto rd = sock.readSome(probe, sizeof probe, std::chrono::milliseconds(0));
                if (!rd || (rd->has_value() && **rd == 0)) break;

                std::uint64_t curRev = lastRev;
                bool wokeForRev = false;
                {
                    std::unique_lock lock(live.m);
                    wokeForRev = live.cv.wait_until(lock, st, std::chrono::steady_clock::now() + std::chrono::seconds(15),
                                                    [&] { return live.revision != lastRev; });
                    curRev = live.revision;
                }
                if (st.stop_requested()) break;
                if (wokeForRev && curRev != lastRev) {
                    lastRev = curRev;
                    if (!sendRev(lastRev)) break;
                } else {
                    if (!sock.writeAll(": keepalive\n\n")) break;
                }
            }
        });
        sseClients.push_back({std::move(done), std::move(worker)});
    };

    if (loopbackOnly)
        std::println(stderr, "portal: http://{}:{}/  (Sub0Canvas Front Door, loopback only; Ctrl-C to stop)", urlHost(host), port);
    else if (host == "0.0.0.0" || host == "::" || host == "[::]")
        std::println(stderr, "portal: http://127.0.0.1:{}/  (Sub0Canvas Front Door, bound to {}, LAN-accessible; Ctrl-C to stop)", port, host);
    else
        std::println(stderr, "portal: http://{}:{}/  (Sub0Canvas Front Door, LAN-accessible; Ctrl-C to stop)", urlHost(host), port);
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
            const std::string clRaw = headerValue(req, "content-length");
            char* clEnd = nullptr;
            const long clVal = clRaw.empty() ? 0L : std::strtol(clRaw.c_str(), &clEnd, 10);
            while (clEnd && (*clEnd == ' ' || *clEnd == '\t')) ++clEnd;
            const bool clInvalid = !clRaw.empty() && (clEnd == clRaw.c_str() || *clEnd != '\0' || clVal < 0);
            const bool clTooBig = !clInvalid && clVal > static_cast<long>(kPortalRequestBytes);
            const std::size_t want = (clInvalid || clTooBig) ? 0u : static_cast<std::size_t>(clVal);
            while (!clInvalid && !clTooBig && headEnd != std::string::npos && req.size() < headEnd + 4 + want) {
                const std::size_t n = readMore(buf, sizeof buf);
                if (n == 0) break;
                req.append(buf, n);
            }
            if (onSite || path != "/rpc") {
                respond(c, 404, "text/plain", "not found\n");
            } else if (!isPortalSameOrigin(headerValue(req, "host"), headerValue(req, "origin"), port, host, headerValue(req, "sec-fetch-site"))) {
                respond(c, 403, "application/json",
                        loopbackOnly ? "{\"ok\":false,\"error\":{\"code\":\"forbidden\",\"field\":\"origin\",\"message\":\"loopback same-origin only\"}}"
                                     : "{\"ok\":false,\"error\":{\"code\":\"forbidden\",\"field\":\"origin\",\"message\":\"same-origin only\"}}");
            } else if (headEnd == std::string::npos || clInvalid) {
                respond(c, 400, "application/json", "{\"ok\":false,\"error\":{\"code\":\"bad-request\",\"field\":\"\",\"message\":\"incomplete request\"}}");
            } else if (clTooBig) {
                respond(c, 413, "application/json", "{\"ok\":false,\"error\":{\"code\":\"payload-too-large\",\"field\":\"content-length\",\"message\":\"request body exceeds limit\"}}");
            } else {
                std::string cached;
                { std::lock_guard lock(live.m); cached = live.stateJson; }
                const std::size_t avail = req.size() - (headEnd + 4);
                const std::string_view body = std::string_view{req}.substr(headEnd + 4, clRaw.empty() ? avail : std::min(avail, want));
                const std::string reply = handlePortalRpc(body, cached, live, 120, nullptr, &act);
                respond(c, 200, "application/json", reply, kViewerCsp);
                if (reply.find("\"op\":\"run\"") != std::string::npos && reply.find("\"ok\":true") != std::string::npos) {
                    {
                        std::lock_guard wlk(live.wakeM);
                        live.wakeState = true;
                    }
                    live.wakeCv.notify_all();
                }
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
                    const std::string csp = "Content-Security-Policy: default-src 'self' 'unsafe-inline'; connect-src 'none'\r\n";
                    respond(c, 200, mimeOf(full.string()), slurp(full), csp.c_str());
                }
            } else if (path == "/healthz") {
                respond(c, 200, "text/plain", "ok\n");
            } else if (path == "/events") {
                if (!isPortalSameOrigin(headerValue(req, "host"), headerValue(req, "origin"), port, host, headerValue(req, "sec-fetch-site"))) {
                    respond(c, 403, "text/plain", "forbidden\n");
                } else {
                    startSse(std::move(c));
                }
            } else if (path.starts_with("/artifacts/")) {
                const std::string rawRest = path.substr(11);
                const auto slash = rawRest.find('/');
                if (slash == std::string::npos || rawRest.find('/', slash + 1) != std::string::npos) {
                    respond(c, 404, "text/plain", "not found\n");
                } else {
                    const std::string wf = urlDecode(rawRest.substr(0, slash));
                    const std::string filename = urlDecode(rawRest.substr(slash + 1));
                    const char* contentType = artifactContentType(filename);
                    if (!isValidArtifactWorkflowId(wf) || !isValidArtifactFilename(filename) || !contentType) {
                        respond(c, 400, "text/plain", "invalid artifact path\n");
                    } else {
                        std::string cached;
                        { std::lock_guard lock(live.m); cached = live.stateJson; }
                        const fs::path wfDir{sandboxOf(cached, wf)};
                        fs::path full;
                        std::error_code ec;
                        std::string body;
                        bool found = false;
                        if (!wfDir.empty()) {
                            // One place per artefact: what the run recorded from its record, everything else from the product.
                            if (const ArtefactKind* kind = recordedArtifact(filename)) {
                                const auto held = RunArtefacts::load(wfDir, {}).latest(*kind, {});
                                found = held.has_value();
                                if (held) body = withoutMachinePaths(held->text, wfDir);
                            } else if (insideSandbox(WorkflowLayout{wfDir}.productDir(), filename, full) && fs::is_regular_file(full, ec)) {
                                found = true;
                                body = slurp(full);
                            }
                        }
                        if (!found) {
                            respond(c, 404, "text/plain", "not found\n");
                        } else {
                            const bool isHtml = std::string_view{contentType}.starts_with("text/html");
                            respond(c, 200, contentType, body, isHtml ? kArtifactHtmlCsp : kArtifactDataCsp);
                        }
                    }
                }
            } else if (portalAsset(path, mime, assetBody)) {
                respond(c, 200, mime, assetBody, kViewerCsp);
            } else {
                respond(c, 404, "text/plain", "not found\n");
            }
        }
    }
}

}  // namespace sub0squad
