#include "sub0squad/engine_ladder.hpp"
#include "sub0squad/part.hpp"

#include "json_util.hpp"

#include <algorithm>
#include <charconv>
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
    const std::string ctx = "roles." + std::string{role} + "[" + std::to_string(idx) + "]";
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
        } else if (key == "maxTaskAttempts") {
            rung.maxTaskAttempts = static_cast<int>(val.get_int64());
        } else {
            return std::unexpected(ctx + " has no field '" + std::string{key} + "' (level, name, requiresOffMachine, candidates, maxTaskAttempts)");
        }
    }
    if (!hasLevel || rung.level < 0) return std::unexpected(ctx + ".level must be an integer >= 0");
    if (rung.candidates.empty()) return std::unexpected(ctx + ".candidates must not be empty");
    for (const auto& c : rung.candidates) {
        if (c.empty()) return std::unexpected(ctx + ".candidates must not contain empty engine ids");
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

std::expected<OffMachineAuthorization, std::string> parseOffMachineConsent(const std::vector<std::string>& args)
{
    OffMachineAuthorization auth{OffMachinePolicy::stub, {}, {}, 0};
    bool approvals = false;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& name = args[i];
        const bool approval = name.starts_with("--approve-");
        if (!approval && name != "--frontier") continue;
        if (i + 1 >= args.size()) return std::unexpected(name + " takes a value");
        const std::string& value = args[++i];
        approvals = approvals || approval;
        if (name == "--frontier") {
            const auto policy = parseOffMachinePolicy(value);
            if (!policy) return std::unexpected("--frontier takes off, stub or owner_approved_run");
            auth.policy = *policy;
        }
        else if (name == "--approve-workflow") auth.workflowId = value;
        else if (name == "--approve-engine") {
            const auto equals = value.find('=');
            if (equals == std::string::npos || equals == 0 || equals + 1 == value.size()) return std::unexpected("--approve-engine takes NAME=PROGRAM or NAME=URL");
            auth.allowedEngines.push_back(value.substr(0, equals));
            auth.engineEndpoints[value.substr(0, equals)] = value.substr(equals + 1);
        }
        else if (name == "--approve-part") {
            const auto colon = value.find(':');
            const auto equals = value.find('=');
            if (colon == value.npos || !colon || equals == value.npos || equals <= colon + 1)
                return std::unexpected("--approve-part takes PROJECT:OWNER/NAME@VERSION=SHA256");
            const auto project = value.substr(0, colon);
            const auto ref = value.substr(colon + 1, equals - colon - 1);
            const auto pin = value.substr(equals + 1);
            try {
                (void)LocalParts({}, project); // validate the scope including platform path restrictions
                if (PartRef::parse(ref).str() != ref)
                    return std::unexpected("expected a project and canonical part reference");
            } catch (const std::exception& e) { return std::unexpected(e.what()); }
            if (pin.size() != 64 || pin.find_first_not_of("0123456789abcdef") != pin.npos)
                return std::unexpected("expected a lowercase SHA-256 digest for --approve-part");
            if ((!auth.partProject.empty() && auth.partProject != project) || !auth.partPins.emplace(ref, pin).second)
                return std::unexpected("approve unique part revisions from one project");
            auth.partProject = project;
        }
        else if (name == "--approve-data") {
            if (value != "public" && value != "synthetic") return std::unexpected("--approve-data takes public or synthetic; private data stays on this machine");
            auth.allowedDataClasses.push_back(value);
        }
        else if (name == "--approve-calls") {
            const auto end = value.data() + value.size();
            if (const auto parsed = std::from_chars(value.data(), end, auth.maxCalls); parsed.ec != std::errc{} || parsed.ptr != end || auth.maxCalls <= 0)
                return std::unexpected("--approve-calls takes a positive number");
        }
        else return std::unexpected("unknown approval: " + name);
    }
    const bool live = auth.policy == OffMachinePolicy::ownerApprovedRun;
    if (live && (auth.workflowId.empty() || auth.allowedEngines.empty() || auth.allowedDataClasses.empty() || auth.maxCalls <= 0))
        return std::unexpected("owner_approved_run needs --approve-workflow, --approve-engine, --approve-data and --approve-calls");
    if (!live && approvals) return std::unexpected("--approve-* needs --frontier owner_approved_run");
    return auth;
}

OffMachineAuthorization OffMachineAuthorization::forWorkflow(std::string_view id) const
{
    if (policy == OffMachinePolicy::ownerApprovedRun && (id.empty() || id != workflowId)) return {};
    return *this;
}

bool OffMachineAuthorization::bindsTo(std::string_view engineId, std::string_view endpoint) const
{
    const auto found = engineEndpoints.find(engineId);
    return found != engineEndpoints.end() && found->second == endpoint;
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

bool completesChat(std::string_view role) noexcept
{
    return role == "designer" || role == "planner" || role == "validator" || role == "architect" || role == "arbitrator" || role == "reviewer" ||
           role == "enhancer";
}

const std::vector<LadderRung>* LadderSpec::rungsFor(std::string_view role) const noexcept
{
    const auto it = roles.find(std::string{role});
    return it == roles.end() ? nullptr : &it->second;
}

const std::vector<LadderRung>* LadderSpec::rungsOf(std::string_view role) const noexcept
{
    if (const auto* own = rungsFor(role)) return own;
    if (completesChat(role))
        if (const auto* planner = rungsFor("planner")) return planner;
    return rungsFor("default");
}

std::size_t LadderSpec::rungAfter(const std::vector<LadderRung>& rungs, int taskAttempts) noexcept
{
    std::size_t at = 0;
    for (int spent = std::max(0, taskAttempts); at + 1 < rungs.size() && spent >= rungs[at].maxTaskAttempts; ++at) spent -= rungs[at].maxTaskAttempts;
    return at;
}

std::string LadderSpec::toJson() const
{
    json::Writer w;
    w.beginObject().kv("schema", "ladder-1");
    w.key("defaults")
        .beginObject()
        .kv("maxProviderHopsPerAttempt", maxProviderHopsPerAttempt)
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
            w.kv("maxTaskAttempts", r.maxTaskAttempts).endObject();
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
                        else if (dk == "allowDegradeOnExhaustion") spec.allowDegradeOnExhaustion = dv.get_bool();
                        else if (dk == "pauseWhenAllExhausted") spec.pauseWhenAllExhausted = dv.get_bool();
                        else {
                            parseError = "defaults has no field '" + std::string{dk} + "' (maxProviderHopsPerAttempt, allowDegradeOnExhaustion, pauseWhenAllExhausted)";
                            return;
                        }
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
                } else {
                    parseError = "a ladder has no field '" + std::string{key} + "' (schema, defaults, roles)";
                    return;
                }
            }
        });
    } catch (const simdjson::simdjson_error& e) {
        return std::unexpected(std::string{"malformed ladder-1 JSON: "} + e.what());
    }
    if (!parseError.empty()) return std::unexpected(parseError);
    if (schema != "ladder-1") return std::unexpected("ladder schema must equal 'ladder-1'");
    if (spec.maxProviderHopsPerAttempt < 0) return std::unexpected("maxProviderHopsPerAttempt must be >= 0");
    if (spec.roles.empty()) return std::unexpected("ladder roles must not be empty");
    return spec;
}

}  // namespace sub0squad
