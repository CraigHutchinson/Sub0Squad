#pragma once
/// @file portal_provider.hpp
/// Server-side `canvas-event-provider-1` RPC handler (`POST /rpc`) backed by unified workflow run stores, live streaming feeds, and host/engine telemetry.

#include "portal_impl.hpp"
#include "sub0squad/portal.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad::portal {

struct WorkflowSource
{
    std::string id;
    std::filesystem::path sandbox;
};

/// Extracts `{id, sandbox}` entries from portal `stateJson` (`workflows.workflows` and `workSources`).
[[nodiscard]] std::vector<WorkflowSource> workflowSourcesFromState(std::string_view stateJson);

/// Computes a canonical FNV-1a fingerprint of live workflow/stage/node/job/overview state (ignoring volatile `asOf` wall-clock timestamps).
[[nodiscard]] std::uint64_t stateSnapshotHash(std::string_view stateJson);

/// Computes a fast stat-based fingerprint across workflow `store/` and `feeds/` directories so store/feed writes wake SSE subscribers immediately.
[[nodiscard]] std::uint64_t storeStampHash(std::string_view stateJson);

/// `commands` / `prepare` / `run` (Front Door F3) are the controls: a prepared, confirmed command (`run.start`, `run.cancel`, `inbox.answer`) is forwarded to `act`,
/// the daemon's control socket; with no `act` none is offered.
/// Handles one `canvas-event-provider-1` `POST /rpc` JSON request against `stateJson`, `live`, and (optionally) explicit `sources`.
[[nodiscard]] std::string handlePortalRpc(std::string_view requestBody, const std::string& stateJson, Live& live,
                                          std::size_t liveSamples = 120,
                                          const std::vector<WorkflowSource>* overrideSources = nullptr,
                                          const PortalAct* act = nullptr);

}  // namespace sub0squad::portal
