// `optimize-job`: take ONE job in isolation (its inputs fixed: the accepted outputs of its dependencies) and spin on the input. Each prompt
// treatment is tried for a number of rounds; every attempt goes through the same trusted gate (without publishing), and the report compares
// pass rate, failing tests, tokens and time, so the input that works best on the current weak model is chosen from data (OPTIMIZATION.md (archived: docs/archive.md)).
#include "job_args.hpp"
#include "json_util.hpp"
#include "sub0squad/kit_gate.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/verdict.hpp"
#include "sub0squad/sandbox.hpp"
#include "sub0platform/file.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <print>

namespace sub0squad {

namespace fs = std::filesystem;

namespace {
double numberAfter(const std::string& text, const char* key)
{
    const auto p = text.find(key);
    return p == std::string::npos ? 0.0 : std::atof(text.c_str() + p + std::string{key}.size());
}
struct Row { std::string treatment; int attempt = 0; bool generated = false, passed = false; int failing = -1, tests = -1; double tokensIn = 0, tokensOut = 0, seconds = 0; };
}  // namespace

int runOptimizeJob(const std::vector<std::string>& args)
{
    const fs::path dir = jobArg(args, "workflow-dir");
    const std::string item = jobArg(args, "item"), engine = jobArg(args, "engine");
    const int rounds = std::max(1, std::atoi(jobArg(args, "rounds", "1").c_str()));
    const std::string maxTokens = jobArg(args, "max-tokens", "3500");
    const std::string repairTurns = jobArg(args, "repair-turns", "0");
    const std::string timeoutSec = jobArg(args, "timeout", "1700");
    std::vector<std::string> treatments;
    {
        std::stringstream ss(jobArg(args, "treatments", "baseline,index,planfirst"));
        std::string t;
        while (std::getline(ss, t, ',')) if (!t.empty()) treatments.push_back(t);
    }
    if (dir.empty() || item.empty() || engine.empty()) { std::println(stderr, "optimize-job: --workflow-dir, --item and --engine are required"); return 64; }
    std::vector<Row> rows;
    int attempt = 200;  // far from real attempts; stepping by 2 keeps attempts from reading each other's gate output as feedback
    for (const auto& t : treatments) {
        for (int r = 1; r <= rounds; ++r, attempt += 2) {
            Row row;
            row.treatment = t;
            row.attempt = attempt;
            const auto began = std::chrono::steady_clock::now();
            const int rc = runLlmAgent({"--workflow-dir", dir.string(), "--item", item, "--tier", "local", "--attempt", std::to_string(attempt), "--engine", engine,
                                        "--max-tokens", maxTokens, "--treatment", t, "--repair-turns", repairTurns, "--timeout", timeoutSec});
            row.generated = rc == 0;
            if (rc == 0) {
                const int g = runKitGate({"--workflow-dir", dir.string(), "--item", item, "--attempt", std::to_string(attempt), "--no-publish", "1"});
                row.passed = g == 0;
                const std::string gate = readArtefact(dir, artefact::gateText, {item, attempt});
                if (const auto [failed, total] = gateTestCounts(gate); failed >= 0) { row.failing = failed; row.tests = total; }
                else if (row.passed) { row.failing = 0; }
            }
            const std::string metrics = sub0platform::readFileText(WorkflowLayout{dir}.passDir(item, attempt) / "agent.json");
            row.tokensIn = numberAfter(metrics, "\"tokensIn\":");
            row.tokensOut = numberAfter(metrics, "\"tokensOut\":");
            row.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
            std::println("RESULT treatment={} attempt={} generated={} passed={} failing={}/{} tokens_in={:.0f} tokens_out={:.0f} seconds={:.0f}", t, attempt, row.generated, row.passed, row.failing, row.tests, row.tokensIn, row.tokensOut, row.seconds);
            std::fflush(stdout);
            rows.push_back(row);
        }
    }
    json::Writer w;
    w.beginObject().kv("schema", "optimization-1").kv("item", item).kv("engine", engine).key("rows").beginArray();
    for (const auto& r : rows)
        w.beginObject().kv("treatment", r.treatment).kv("attempt", r.attempt).kvBool("generated", r.generated).kvBool("passed", r.passed).kv("failing", r.failing).kv("tests", r.tests)
            .kv("tokensIn", r.tokensIn).kv("tokensOut", r.tokensOut).kv("seconds", r.seconds).endObject();
    w.endArray().endObject();
    (void)sub0platform::writeFile(WorkflowLayout{dir}.nodeDir(item) / "optimization.json", w.take());
    std::println("\n{:<10} {:>7} {:>7} {:>12} {:>10} {:>10} {:>8}", "treatment", "rounds", "passed", "fail(avg)", "tokens in", "tokens out", "seconds");
    for (const auto& t : treatments) {
        int n = 0, ok = 0, failN = 0; double fail = 0, tin = 0, tout = 0, secs = 0;
        for (const auto& r : rows) if (r.treatment == t) { ++n; ok += r.passed; if (r.failing >= 0) { fail += r.failing; ++failN; } tin += r.tokensIn; tout += r.tokensOut; secs += r.seconds; }
        std::println("{:<10} {:7} {:7} {:12.1f} {:10.0f} {:10.0f} {:8.0f}", t, n, ok, failN ? fail / failN : -1.0, n ? tin / n : 0.0, n ? tout / n : 0.0, n ? secs / n : 0.0);
    }
    return 0;
}

}  // namespace sub0squad
