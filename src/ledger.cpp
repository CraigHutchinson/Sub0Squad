#include "sub0squad/ledger.hpp"

#include "json_util.hpp"
#include "sub0squad/run_store.hpp"

#include "sub0platform/file.hpp"

#include <algorithm>
#include <fstream>
#include <optional>
#include <set>

namespace sub0squad {

double notionalCost(const std::string& tier, double tokensIn, double tokensOut)
{
    if (tier != "frontier-stub" && tier != "hosted") return 0.0;
    return (tokensIn * 3.0 + tokensOut * 15.0) / 1000.0;  // notional units per 1000 tokens
}

std::string toJson(const LedgerRecord& r)
{
    json::Writer w;
    w.beginObject().kv("schema", "ledger-1").kv("ts", r.ts).kv("workflow", r.workflow).kv("item", r.item).kv("role", r.role).kv("job", r.job)
        .kv("run", r.run).kv("attempt", r.attempt).kv("tier", r.tier).kvBool("stub", r.stub).kv("outcome", r.outcome)
        .kv("durationSec", r.durationSec).kv("tokensIn", r.tokensIn).kv("tokensOut", r.tokensOut).kv("costUnits", r.costUnits)
        .kv("engine", r.engine).kv("tokensSystem", r.tokensSystem).kv("tokensCard", r.tokensCard).kv("tokensFeedback", r.tokensFeedback)
        .kv("tokensWork", r.tokensWork).kv("harnessBytes", r.harnessBytes).kv("decodeTps", r.decodeTps).kvBool("offMachine", r.offMachine).kvBool("voided", r.voided)
        .kv("tokensCached", r.tokensCached).kv("tokensCacheWrite", r.tokensCacheWrite).kv("costUsd", r.costUsd).kv("calls", r.calls).kv("cutOff", r.cutOff)
        .kv("refused", r.refused).kv("replayed", r.replayed).endObject();
    return w.take();
}

bool appendLedger(const std::filesystem::path& file, const LedgerRecord& r)
{
    std::string line = toJson(r);
    line.push_back('\n');
    return sub0platform::appendToFile(file, line).has_value();
}

namespace {

std::optional<LedgerRecord> parseLedgerJson(std::string_view line, bool requireLedgerSchema)
{
    if (line.empty()) return std::nullopt;
    LedgerRecord r;
    std::string schema;
    try {
        json::withObject(line, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string_view k = f.unescaped_key();
                auto v = f.value();
                if (k == "schema") schema = json::toString(v);
                else if (k == "ts") r.ts = v.get_double();
                else if (k == "workflow") r.workflow = json::toString(v);
                else if (k == "item") r.item = json::toString(v);
                else if (k == "role") r.role = json::toString(v);
                else if (k == "job") r.job = json::toString(v);
                else if (k == "tier") r.tier = json::toString(v);
                else if (k == "outcome") r.outcome = json::toString(v);
                else if (k == "run") r.run = static_cast<int>(v.get_int64());
                else if (k == "attempt") r.attempt = static_cast<int>(v.get_int64());
                else if (k == "stub") r.stub = v.get_bool();
                else if (k == "durationSec") r.durationSec = v.get_double();
                else if (k == "tokensIn") r.tokensIn = v.get_double();
                else if (k == "tokensOut") r.tokensOut = v.get_double();
                else if (k == "costUnits") r.costUnits = v.get_double();
                else if (k == "engine") r.engine = json::toString(v);
                else if (k == "tokensSystem") r.tokensSystem = v.get_double();
                else if (k == "tokensCard") r.tokensCard = v.get_double();
                else if (k == "tokensFeedback") r.tokensFeedback = v.get_double();
                else if (k == "tokensWork") r.tokensWork = v.get_double();
                else if (k == "harnessBytes") r.harnessBytes = v.get_double();
                else if (k == "decodeTps") r.decodeTps = v.get_double();
                else if (k == "offMachine") r.offMachine = v.get_bool();
                else if (k == "voided") r.voided = v.get_bool();
                else if (k == "tokensCached") r.tokensCached = v.get_double();
                else if (k == "tokensCacheWrite") r.tokensCacheWrite = v.get_double();
                else if (k == "costUsd") r.costUsd = v.get_double();
                else if (k == "calls") r.calls = v.get_double();
                else if (k == "cutOff") r.cutOff = v.get_double();
                else if (k == "refused") r.refused = v.get_double();
                else if (k == "replayed") r.replayed = v.get_double();
            }
        });
    } catch (const simdjson::simdjson_error&) {
        return std::nullopt;
    }
    if (requireLedgerSchema && schema != "ledger-1") return std::nullopt;
    return r;
}

}  // namespace

std::vector<LedgerRecord> readStoreLedger(const std::filesystem::path& storeDir)
{
    std::vector<LedgerRecord> out;
    std::error_code ec;
    if (!std::filesystem::is_directory(storeDir, ec)) return out;
    // The daemon owns this independent writer segment. Reading its records does not
    // need the orchestration projection or the model transcripts.
    const LoadedRunStore loaded = loadRunStoreFiles({RunStoreWriter::segmentPath(storeDir, "ledger")});
    sub0canvas::Query q;
    q.layers.insert("bench");
    for (const auto* item : loaded.store.items(q)) {
        if (item->item.kind != "ledger" && !item->item.key.starts_with("ledger/")) continue;
        if (auto r = parseLedgerJson(item->data, true)) out.push_back(std::move(*r));
    }
    return out;
}

std::vector<LedgerRecord> readLedger(const std::filesystem::path& file)
{
    std::error_code ec;
    if (std::filesystem::is_directory(file, ec)) return readStoreLedger(file);
    std::vector<LedgerRecord> out;
    std::ifstream in(file);
    std::string line;
    while (std::getline(in, line)) {
        if (auto r = parseLedgerJson(line, false)) out.push_back(std::move(*r));  // a torn last line is ignored
    }
    return out;
}

LedgerSummary summarise(const std::vector<LedgerRecord>& records, const std::string& workflow,
                        const std::set<std::pair<std::string_view, int>>& historicalVoids)
{
    LedgerSummary s;
    double all = 0, frontier = 0;
    std::set<std::string> gatePassed;  // "item#attempt"
    for (const auto& r : records)
        if ((workflow.empty() || r.workflow == workflow) && r.role == "gate" && r.outcome == "succeeded") gatePassed.insert(r.item + "#" + std::to_string(r.attempt));
    for (const auto& r : records) {
        if (!workflow.empty() && r.workflow != workflow) continue;
        auto& t = s.byTier[r.tier];
        const bool voided = r.voided || historicalVoids.contains({r.job, r.run});
        if (voided) ++t.voidedAttempts; else ++t.attempts;
        t.tokensIn += r.tokensIn; t.tokensOut += r.tokensOut; t.costUnits += r.costUnits; t.durationSec += r.durationSec;
        all += r.tokensIn + r.tokensOut;
        if (r.tier == "frontier-stub" || r.tier == "hosted") frontier += r.tokensIn + r.tokensOut;
        if (!r.engine.empty()) {   // what each engine used, whatever the role: a run's cost and cache share
            auto& e = s.byEngine[r.engine];
            e.tokensCached += r.tokensCached; e.tokensCacheWrite += r.tokensCacheWrite; e.costUsd += r.costUsd;
            e.calls += r.calls; e.cutOff += r.cutOff; e.refused += r.refused;
        }
        if (r.role != "agent" && r.role != "decompose" && r.role != "rearchitect" && r.role != "answer" && r.role != "referee") continue;  // architect jobs are overhead in the work ratio
        s.totalTokens += r.tokensIn + r.tokensOut;
        if (r.role != "agent") continue;
        const bool accepted = gatePassed.count(r.item + "#" + std::to_string(r.attempt)) > 0;
        if (!voided) (accepted ? s.acceptedWorkTokens : s.reworkTokens) += r.tokensWork;
        s.promptOverheadTokens += r.tokensSystem + r.tokensFeedback;
        s.harnessBytes = std::max(s.harnessBytes, r.harnessBytes);
        if (!r.engine.empty()) {
            auto& e = s.byEngine[r.engine];
            if (voided) ++e.voidedAttempts; else ++e.attempts;
            e.tokensIn += r.tokensIn; e.tokensOut += r.tokensOut;
            if (r.offMachine) e.offMachine = true;
            if (r.decodeTps > 0) { e.decodeTpsSum += r.decodeTps; ++e.decodeSamples; }
        }
    }
    s.frontierTokenShare = all > 0 ? frontier / all : 0.0;
    s.workRatio = s.totalTokens > 0 ? s.acceptedWorkTokens / s.totalTokens : 0.0;
    return s;
}

}  // namespace sub0squad
