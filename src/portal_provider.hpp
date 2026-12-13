#pragma once
/// @file portal_provider.hpp
/// Server-side `canvas-event-provider-1` RPC handler (`POST /rpc`) backed by unified workflow run stores, live streaming feeds, and host/engine telemetry.

#include "portal_impl.hpp"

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

/// Handles one `canvas-event-provider-1` `POST /rpc` JSON request against `stateJson`, `live`, and (optionally) explicit `sources`.
[[nodiscard]] std::string handlePortalRpc(std::string_view requestBody, const std::string& stateJson, Live& live,
                                          std::size_t liveSamples = 120,
                                          const std::vector<WorkflowSource>* overrideSources = nullptr);

}  // namespace sub0squad::portal
