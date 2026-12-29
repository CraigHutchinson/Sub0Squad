#include "sub0squad/worker_contract.hpp"

#include "json_util.hpp"

namespace sub0squad {

namespace {

void writeStrArray(json::Writer& w, std::string_view key, const std::vector<std::string>& items)
{
    w.key(key).beginArray();
    for (const auto& item : items) w.str(item);
    w.endArray();
}

void writeOptInt(json::Writer& w, std::string_view key, const std::optional<std::int64_t>& value)
{
    w.key(key);
    if (value.has_value()) w.num(*value);
    else w.null();
}

void writeOptDouble(json::Writer& w, std::string_view key, const std::optional<double>& value)
{
    w.key(key);
    if (value.has_value()) w.num(*value);
    else w.null();
}

std::optional<std::int64_t> readOptInt(simdjson::simdjson_result<simdjson::ondemand::value> v)
{
    if (v.type().value() == simdjson::ondemand::json_type::null) return std::nullopt;
    return v.get_int64();
}

std::optional<double> readOptDouble(simdjson::simdjson_result<simdjson::ondemand::value> v)
{
    if (v.type().value() == simdjson::ondemand::json_type::null) return std::nullopt;
    return v.get_double();
}

}  // namespace

std::string AdapterProbe::toJson() const
{
    json::Writer w;
    w.beginObject()
        .kv("schema", "adapter-probe-1")
        .kv("vendor", vendor)
        .kvBool("ready", ready)
        .key("version");
    if (version.has_value()) w.str(*version);
    else w.null();
    w.key("capabilities").beginObject();
    for (const auto& [k, v] : capabilities) w.kvBool(k, v);
    w.endObject();
    writeStrArray(w, "missingPrereqs", missingPrereqs);
    w.endObject();
    return w.take();
}

std::expected<AdapterProbe, std::string> AdapterProbe::fromJson(std::string_view text)
{
    AdapterProbe out;
    std::string schema;
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto field : obj) {
                const std::string_view key = field.unescaped_key();
                auto val = field.value();
                if (key == "schema") schema = json::toString(val);
                else if (key == "vendor") out.vendor = json::toString(val);
                else if (key == "ready") out.ready = val.get_bool();
                else if (key == "version") {
                    if (val.type().value() != simdjson::ondemand::json_type::null) out.version = json::toString(val);
                } else if (key == "capabilities") {
                    for (auto cf : val.get_object()) {
                        std::string ck{std::string_view{cf.unescaped_key()}};
                        out.capabilities[ck] = cf.value().get_bool();
                    }
                } else if (key == "missingPrereqs") {
                    for (auto elem : val.get_array()) out.missingPrereqs.push_back(json::toString(elem.value()));
                }
            }
        });
    } catch (const simdjson::simdjson_error& e) {
        return std::unexpected(std::string{"malformed adapter-probe-1 JSON: "} + e.what());
    }
    if (schema != "adapter-probe-1") return std::unexpected("probe schema must equal 'adapter-probe-1'");
    if (out.vendor.empty()) return std::unexpected("probe vendor must not be empty");
    return out;
}

std::string WorkerTask::toJson() const
{
    json::Writer w;
    w.beginObject()
        .kv("schema", "agent-task-1")
        .kv("workspaceDir", workspaceDir)
        .kv("artifactsDir", artifactsDir)
        .kv("promptText", promptText)
        .kv("timeoutSec", timeoutSec);
    if (!currentFiles.empty()) {
        w.key("currentFiles").beginObject();
        for (const auto& [path, text] : currentFiles) w.kv(path, text);
        w.endObject();
    }
    if (!earlierWork.empty()) writeStrArray(w, "earlierWork", earlierWork);
    if (!model.empty()) w.kv("model", model);
    if (offMachine) w.kvBool("offMachine", true);
    writeStrArray(w, "allowedWritePaths", allowedWritePaths);
    if (!readOnlyPaths.empty()) writeStrArray(w, "readOnlyPaths", readOnlyPaths);
    if (!env.empty()) {
        w.key("env").beginObject();
        for (const auto& [k, v] : env) w.kv(k, v);
        w.endObject();
    }
    w.endObject();
    return w.take();
}

std::expected<WorkerTask, std::string> WorkerTask::fromJson(std::string_view text)
{
    WorkerTask out;
    std::string schema;
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto field : obj) {
                const std::string_view key = field.unescaped_key();
                auto val = field.value();
                if (key == "schema") schema = json::toString(val);
                else if (key == "workspaceDir") out.workspaceDir = json::toString(val);
                else if (key == "artifactsDir") out.artifactsDir = json::toString(val);
                else if (key == "promptText") out.promptText = json::toString(val);
                else if (key == "currentFiles") {
                    auto files = val.get_object();
                    for (auto file : files) {
                        const std::string path{json::keyOf(file)};
                        out.currentFiles[path] = json::toString(file.value());
                    }
                }
                else if (key == "model") out.model = json::toString(val);
                else if (key == "timeoutSec") out.timeoutSec = static_cast<int>(val.get_int64());
                else if (key == "offMachine") out.offMachine = val.get_bool();
                else if (key == "allowedWritePaths") {
                    for (auto elem : val.get_array()) out.allowedWritePaths.push_back(json::toString(elem.value()));
                } else if (key == "earlierWork") {
                    for (auto elem : val.get_array()) out.earlierWork.push_back(json::toString(elem.value()));
                } else if (key == "readOnlyPaths") {
                    for (auto elem : val.get_array()) out.readOnlyPaths.push_back(json::toString(elem.value()));
                } else if (key == "env") {
                    for (auto ef : val.get_object()) {
                        std::string ek{std::string_view{ef.unescaped_key()}};
                        out.env[ek] = json::toString(ef.value());
                    }
                }
            }
        });
    } catch (const simdjson::simdjson_error& e) {
        return std::unexpected(std::string{"malformed agent-task-1 JSON: "} + e.what());
    }
    if (schema != "agent-task-1") return std::unexpected("task schema must equal 'agent-task-1'");
    if (out.workspaceDir.empty() || out.artifactsDir.empty() || out.promptText.empty()) {
        return std::unexpected("task workspaceDir, artifactsDir, and promptText must not be empty");
    }
    if (out.timeoutSec <= 0) return std::unexpected("task timeoutSec must be > 0");
    return out;
}

std::string WorkerOutcome::toJson() const
{
    json::Writer w;
    w.beginObject()
        .kv("schema", "agent-outcome-1")
        .kv("status", ok ? "ok" : "failed")
        .key("failureClass");
    if (failureClass.has_value()) w.str(toString(*failureClass));
    else w.null();
    writeOptDouble(w, "retryAfterSec", retryAfterSec);

    w.key("identity")
        .beginObject()
        .kv("vendor", identity.vendor)
        .kv("adapterVersion", identity.adapterVersion)
        .kv("cliVersion", identity.cliVersion)
        .kv("model", identity.model)
        .kv("settingsFingerprint", identity.settingsFingerprint)
        .endObject();

    w.key("usage").beginObject();
    writeOptInt(w, "promptTokens", usage.promptTokens);
    writeOptInt(w, "completionTokens", usage.completionTokens);
    writeOptInt(w, "cachedTokens", usage.cachedTokens);
    writeOptInt(w, "cacheWriteTokens", usage.cacheWriteTokens);
    writeOptInt(w, "reasoningTokens", usage.reasoningTokens);
    writeOptInt(w, "reviewerTokens", usage.reviewerTokens);
    writeOptInt(w, "wallMs", usage.wallMs);
    writeOptDouble(w, "costUsd", usage.costUsd);
    if (!usage.finish.empty()) w.kv("finish", usage.finish);
    w.endObject();

    w.key("toolCalls").beginArray();
    for (const auto& tc : toolCalls) {
        w.beginObject().kv("kind", tc.kind).kv("name", tc.name).kv("target", tc.target).kvBool("ok", tc.ok).endObject();
    }
    w.endArray();
    writeStrArray(w, "nativeArtifacts", nativeArtifacts);
    if (!concerns.empty()) {
        w.key("concerns").beginArray();
        for (const auto& concern : concerns) w.beginObject().kv("kind", concern.kind).kv("text", concern.text).endObject();
        w.endArray();
    }
    if (!errorDetail.empty()) w.kv("errorDetail", errorDetail);
    w.endObject();
    return w.take();
}

std::expected<WorkerOutcome, std::string> WorkerOutcome::fromJson(std::string_view text)
{
    WorkerOutcome out;
    std::string schema;
    std::string status;
    std::optional<std::string> fcRaw;
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto field : obj) {
                const std::string_view key = field.unescaped_key();
                auto val = field.value();
                if (key == "schema") schema = json::toString(val);
                else if (key == "status") status = json::toString(val);
                else if (key == "failureClass") {
                    if (val.type().value() != simdjson::ondemand::json_type::null) fcRaw = json::toString(val);
                } else if (key == "retryAfterSec") {
                    out.retryAfterSec = readOptDouble(val);
                } else if (key == "errorDetail") {
                    if (val.type().value() != simdjson::ondemand::json_type::null) out.errorDetail = json::toString(val);
                } else if (key == "identity") {
                    for (auto idf : val.get_object()) {
                        const std::string_view ik = idf.unescaped_key();
                        auto iv = idf.value();
                        if (ik == "vendor") out.identity.vendor = json::toString(iv);
                        else if (ik == "adapterVersion") out.identity.adapterVersion = json::toString(iv);
                        else if (ik == "cliVersion") out.identity.cliVersion = json::toString(iv);
                        else if (ik == "model") out.identity.model = json::toString(iv);
                        else if (ik == "settingsFingerprint") out.identity.settingsFingerprint = json::toString(iv);
                    }
                } else if (key == "usage") {
                    for (auto uf : val.get_object()) {
                        const std::string_view uk = uf.unescaped_key();
                        auto uv = uf.value();
                        if (uk == "promptTokens") out.usage.promptTokens = readOptInt(uv);
                        else if (uk == "completionTokens") out.usage.completionTokens = readOptInt(uv);
                        else if (uk == "cachedTokens") out.usage.cachedTokens = readOptInt(uv);
                        else if (uk == "cacheWriteTokens") out.usage.cacheWriteTokens = readOptInt(uv);
                        else if (uk == "reasoningTokens") out.usage.reasoningTokens = readOptInt(uv);
                        else if (uk == "reviewerTokens") out.usage.reviewerTokens = readOptInt(uv);
                        else if (uk == "wallMs") out.usage.wallMs = readOptInt(uv);
                        else if (uk == "costUsd") out.usage.costUsd = readOptDouble(uv);
                        else if (uk == "finish") out.usage.finish = json::toString(uv);
                    }
                } else if (key == "toolCalls") {
                    for (auto elem : val.get_array()) {
                        WorkerToolCall tc;
                        for (auto tf : elem.get_object()) {
                            const std::string_view tk = tf.unescaped_key();
                            auto tv = tf.value();
                            if (tk == "kind") tc.kind = json::toString(tv);
                            else if (tk == "name") tc.name = json::toString(tv);
                            else if (tk == "target") tc.target = json::toString(tv);
                            else if (tk == "ok") tc.ok = tv.get_bool();
                        }
                        out.toolCalls.push_back(std::move(tc));
                    }
                } else if (key == "nativeArtifacts") {
                    for (auto elem : val.get_array()) out.nativeArtifacts.push_back(json::toString(elem.value()));
                } else if (key == "concerns") {
                    for (auto elem : val.get_array()) {
                        Concern concern;
                        for (auto field : elem.get_object()) {
                            const std::string_view name = field.unescaped_key();
                            if (name == "kind") concern.kind = json::toString(field.value());
                            else if (name == "text") concern.text = json::toString(field.value());
                        }
                        if (!concern.kind.empty() && !saysNothing(concern.text)) out.concerns.push_back(std::move(concern));
                    }
                }
            }
        });
    } catch (const simdjson::simdjson_error& e) {
        return std::unexpected(std::string{"malformed agent-outcome-1 JSON: "} + e.what());
    }
    if (schema != "agent-outcome-1") return std::unexpected("outcome schema must equal 'agent-outcome-1'");
    if (status != "ok" && status != "failed") return std::unexpected("outcome status must be 'ok' or 'failed'");
    out.ok = status == "ok";
    if (out.ok && fcRaw.has_value()) return std::unexpected("failureClass must be null when status is 'ok'");
    if (!out.ok) {
        if (!fcRaw.has_value()) return std::unexpected("failureClass must be set when status is 'failed'");
        const auto parsed = parseFailureClass(*fcRaw);
        if (!parsed) return std::unexpected("unknown failureClass '" + *fcRaw + "'");
        out.failureClass = *parsed;
    }
    if (out.identity.vendor.empty() || out.identity.model.empty()) {
        return std::unexpected("outcome identity.vendor and identity.model must not be empty");
    }
    return out;
}

}  // namespace sub0squad
