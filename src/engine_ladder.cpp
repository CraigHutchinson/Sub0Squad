#include "sub0squad/engine_ladder.hpp"

#include "json_util.hpp"

#include <algorithm>
#include <utility>

namespace sub0squad {

namespace {

bool containsString(const std::vector<std::string>& list, std::string_view target) noexcept
{
    return std::any_of(list.begin(), list.end(), [target](const std::string& item) { return item == target; });
}

void writeStringArray(json::Writer& w, std::string_view key, const std::vector<std::string>& items)
{
    w.key(key).beginArray();
    for (const auto& item : items) w.str(item);
    w.endArray();
}

std::expected<LadderRung, std::string> parseRung(simdjson::ondemand::object obj, std::string_view role, std::size_t idx)
{
    LadderRung rung;
    bool hasLevel = false;
    for (auto field : obj) {
        const std::string_view key = field.unescaped_key();
        auto val = field.value();
        if (key == "level") {
            rung.level = static_cast<int>(val.get_int64());
            hasLevel = true;
        } else if (key == "name") {
            rung.name = json::toString(val);
        } else if (key == "requiresOffMachine") {
            rung.requiresOffMachine = val.get_bool();
        } else if (key == "candidates") {
            for (auto elem : val.get_array()) rung.candidates.push_back(json::toString(elem.value()));
        } else if (key == "selection") {
            rung.selection = json::toString(val);
        } else if (key == "maxTaskAttempts") {
            rung.maxTaskAttempts = static_cast<int>(val.get_int64());
        } else if (key == "enterOn") {
            for (auto elem : val.get_array()) rung.enterOn.push_back(json::toString(elem.value()));
        }
    }
    const std::string ctx = "roles." + std::string{role} + "[" + std::to_string(idx) + "]";
    if (!hasLevel || rung.level < 0) return std::unexpected(ctx + ".level must be an integer >= 0");
    if (rung.candidates.empty()) return std::unexpected(ctx + ".candidates must not be empty");
    for (const auto& c : rung.candidates) {
        if (c.empty()) return std::unexpected(ctx + ".candidates must not contain empty engine ids");
    }
    if (rung.selection != "ordered" && rung.selection != "round-robin") {
        return std::unexpected(ctx + ".selection must be 'ordered' or 'round-robin'");
    }
    if (rung.maxTaskAttempts < 1) return std::unexpected(ctx + ".maxTaskAttempts must be >= 1");
    return rung;
}

}  // namespace

std::string_view toString(OffMachinePolicy p) noexcept
{
    switch (p) {
    case OffMachinePolicy::off: return "off";
    case OffMachinePolicy::stub: return "stub";
    case OffMachinePolicy::ownerApprovedRun: return "owner_approved_run";
    }
    return "off";
}

std::optional<OffMachinePolicy> parseOffMachinePolicy(std::string_view text) noexcept
{
    if (text == "off") return OffMachinePolicy::off;
    if (text == "stub") return OffMachinePolicy::stub;
    if (text == "owner_approved_run") return OffMachinePolicy::ownerApprovedRun;
    return std::nullopt;
}

OffMachineAuthorization OffMachineAuthorization::forWorkflow(std::string_view id) const
{
    if (policy == OffMachinePolicy::ownerApprovedRun && (id.empty() || id != workflowId)) return {};
    return *this;
}

bool OffMachineAuthorization::permits(std::string_view engineId, bool offMachine, std::string_view dataClass, int callsUsed) const noexcept
{
    if (!offMachine) return true;
    if (policy != OffMachinePolicy::ownerApprovedRun) return false;
    if (!containsString(allowedEngines, engineId)) return false;
    if (!containsString(allowedDataClasses, dataClass)) return false;
    if (maxCalls <= 0 || callsUsed < 0 || callsUsed >= maxCalls) return false;
    return true;
}

const std::vector<LadderRung>* LadderSpec::rungsFor(std::string_view role) const noexcept
{
    const auto it = roles.find(std::string{role});
    return it == roles.end() ? nullptr : &it->second;
}

std::string LadderSpec::toJson() const
{
    json::Writer w;
    w.beginObject().kv("schema", "ladder-1");
    w.key("defaults")
        .beginObject()
        .kv("maxProviderHopsPerAttempt", maxProviderHopsPerAttempt)
        .kv("maxTotalProviderFaultsPerWorkflow", maxTotalProviderFaultsPerWorkflow)
        .kvBool("allowDegradeOnExhaustion", allowDegradeOnExhaustion)
        .kvBool("pauseWhenAllExhausted", pauseWhenAllExhausted)
        .endObject();
    w.key("roles").beginObject();
    for (const auto& [role, rungs] : roles) {
        w.key(role).beginArray();
        for (const auto& r : rungs) {
            w.beginObject()
                .kv("level", r.level)
                .kv("name", r.name)
                .kvBool("requiresOffMachine", r.requiresOffMachine);
            writeStringArray(w, "candidates", r.candidates);
            w.kv("selection", r.selection).kv("maxTaskAttempts", r.maxTaskAttempts);
            if (!r.enterOn.empty()) writeStringArray(w, "enterOn", r.enterOn);
            w.endObject();
        }
        w.endArray();
    }
    w.endObject();
    w.endObject();
    return w.take();
}

std::expected<LadderSpec, std::string> LadderSpec::fromJson(std::string_view text)
{
    LadderSpec spec;
    std::string schema;
    std::string parseError;
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto field : obj) {
                const std::string_view key = field.unescaped_key();
                auto val = field.value();
                if (key == "schema") {
                    schema = json::toString(val);
                } else if (key == "defaults") {
                    for (auto df : val.get_object()) {
                        const std::string_view dk = df.unescaped_key();
                        auto dv = df.value();
                        if (dk == "maxProviderHopsPerAttempt") spec.maxProviderHopsPerAttempt = static_cast<int>(dv.get_int64());
                        else if (dk == "maxTotalProviderFaultsPerWorkflow") spec.maxTotalProviderFaultsPerWorkflow = static_cast<int>(dv.get_int64());
                        else if (dk == "allowDegradeOnExhaustion") spec.allowDegradeOnExhaustion = dv.get_bool();
                        else if (dk == "pauseWhenAllExhausted") spec.pauseWhenAllExhausted = dv.get_bool();
                    }
                } else if (key == "roles") {
                    for (auto rf : val.get_object()) {
                        std::string role{std::string_view{rf.unescaped_key()}};
                        if (role.empty()) {
                            parseError = "role name must not be empty";
                            return;
                        }
                        std::vector<LadderRung> rungs;
                        int prevLevel = -1;
                        std::size_t idx = 0;
                        for (auto elem : rf.value().get_array()) {
                            auto parsed = parseRung(elem.get_object(), role, idx++);
                            if (!parsed) {
                                parseError = parsed.error();
                                return;
                            }
                            if (parsed->level <= prevLevel) {
                                parseError = "roles." + role + " levels must be strictly increasing";
                                return;
                            }
                            prevLevel = parsed->level;
                            rungs.push_back(std::move(*parsed));
                        }
                        if (rungs.empty()) {
                            parseError = "roles." + role + " must not be empty";
                            return;
                        }
                        spec.roles.emplace(std::move(role), std::move(rungs));
                    }
                }
            }
        });
    } catch (const simdjson::simdjson_error& e) {
        return std::unexpected(std::string{"malformed ladder-1 JSON: "} + e.what());
    }
    if (!parseError.empty()) return std::unexpected(parseError);
    if (schema != "ladder-1") return std::unexpected("ladder schema must equal 'ladder-1'");
    if (spec.maxProviderHopsPerAttempt < 0) return std::unexpected("maxProviderHopsPerAttempt must be >= 0");
    if (spec.maxTotalProviderFaultsPerWorkflow < 0) return std::unexpected("maxTotalProviderFaultsPerWorkflow must be >= 0");
    if (spec.roles.empty()) return std::unexpected("ladder roles must not be empty");
    return spec;
}

LadderSpec LadderSpec::defaultLocal(std::string engineName, int maxLocalAttempts)
{
    LadderSpec spec;
    LadderRung rung;
    rung.level = 0;
    rung.name = "local-default";
    rung.requiresOffMachine = false;
    rung.candidates = {std::move(engineName)};
    rung.selection = "ordered";
    rung.maxTaskAttempts = std::max(1, maxLocalAttempts);
    spec.roles["default"] = {std::move(rung)};
    return spec;
}

}  // namespace sub0squad
