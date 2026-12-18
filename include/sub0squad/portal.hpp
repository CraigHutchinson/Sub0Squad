#pragma once
/// @file portal.hpp
/// HTTP server for the Sub0Canvas viewer shell (`/`), embedded assets, generated workflow sites (`/site/<wf>/...` on `port + 1`),
/// `/healthz`, and the `canvas-event-provider-1` `POST /rpc` endpoint (`manifest`, `changes`, `document`, `state`, `live`, `transcript`).

#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// Callback invoked for inbox/control requests if configured (reserved for control RPCs).
using PortalAct = std::function<std::string(const std::string& command, const std::string& workflow, const std::string& specJson)>;

/// Serves the Sub0Canvas viewer shell + `POST /rpc` on `bindHost:port` (default `127.0.0.1`, loopback) and generated sites on `port + 1` until stopped.
/// `port` 0 selects a free adjacent port pair; `portFile` receives `port` once bound.
[[nodiscard]] int servePortal(int port, const std::function<std::string()>& state, const std::vector<std::string>& extraEngines = {},
                              const PortalAct& act = {}, const std::filesystem::path& portFile = {},
                              const std::filesystem::path& workRegistry = {}, const std::string& bindHost = "127.0.0.1");

/// Sub0Canvas viewer shell HTML (`index.html`).
[[nodiscard]] const char* portalPage();

/// Embedded `extension-1` manifest for Sub0Squad (`web/squad-extension.json`).
[[nodiscard]] const char* squadExtensionJson();

/// Embedded viewer bootstrap script (`web/squad-boot.js`, served at `/src/boot.js`).
[[nodiscard]] const char* squadBootScript();

/// Resolves an embedded viewer asset (`/`, `/index.html`, `/src/*`, `/fixtures/demo.js`, `/squad-extension.json`) to its MIME type and body.
/// Returns true if found.
[[nodiscard]] bool portalAsset(std::string_view path, std::string& mimeOut, std::string_view& bodyOut);

}  // namespace sub0squad
