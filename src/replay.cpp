#include "sub0squad/run_record.hpp"
#include "sub0squad/item_checks.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/kit_gate.hpp"
#include "sub0squad/replay.hpp"
#include "sub0squad/part_workflow.hpp"
#include "sub0squad/engine.hpp"

#include "sub0squad/plan.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0platform/process.hpp"
#include "sub0platform/file.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <print>
#include <cstdlib>
#include <fstream>
#include <set>
#include <sstream>

namespace fs = std::filesystem;

namespace sub0squad {

namespace {

// The profile with its seed replaced (and thinking on when asked).
std::string withSeed(const std::string& profile, long seed, bool think)
{
    std::string out;
    std::stringstream ss(profile);
    bool first = true;
    for (std::string part; std::getline(ss, part, ',');) {
        if (!first && (part.starts_with("seed=") || (think && part.starts_with("thinking=")))) continue;
        out += (first ? "" : ",") + part;
        first = false;
    }
    out += ",seed=" + std::to_string(seed);
    if (think) out += ",thinking=1";
    return out;
}

struct Variant
{
    long seed = 0;
    fs::path dir;
    sub0platform::Child child;
    std::chrono::steady_clock::time_point began;
    double seconds = 0;
    int exitCode = -1;
};

}  // namespace

ReplayOptions::AcceptedOverride parseAcceptedOverride(const std::string& value)
{
    const auto colon = value.find(':'), eq = value.find('=');
    if (colon == std::string::npos || eq == std::string::npos || colon == 0 || eq < colon + 2 || eq + 1 >= value.size()) return {};
    return {value.substr(0, colon), value.substr(colon + 1, eq - colon - 1), value.substr(eq + 1)};
}

int runReplay(const ReplayOptions& o)
{
    auto plan = Plan::fromJson(readArtefact(o.sandbox, artefact::plan, {}));
    if (!plan) { std::println(stderr, "replay: cannot read the workflow's plan: {}", plan.error()); return 2; }
    const WorkItem* node = plan->find(o.node);
    const auto parts = resolveParts(o.sandbox, *plan);
    if (!parts) { std::println(stderr, "replay: {}", parts.error()); return 2; }
    if (usesParts(*plan) || fs::exists(o.sandbox / "parts" / "catalogue.id")) {
        auto engine = EngineProfile::parse(o.engineProfile);
        if (!engine || !localPartsEngine(*engine)) { std::println(stderr, "replay of parts requires a local engine"); return 2; }
        for (const auto& ov : o.accepted)
            if (!plan->find(ov.item) || !std::ranges::contains(plan->find(ov.item)->files, ov.file)) {
                std::println(stderr, "replay: a part is read only, override only owned files");
                return 2;
            }
    }
    if (!node) { std::println(stderr, "replay: the plan has no node '{}'", o.node); return 2; }
    if (o.engineProfile.empty()) { std::println(stderr, "replay: no engine profile (give --engine NAME=URL,model=..)"); return 2; }
    for (const auto& ov : o.accepted) {
        std::error_code e;
        if (ov.item.empty() || !fs::is_regular_file(ov.from, e)) { std::println(stderr, "replay: --accepted needs ITEM:FILE=PATH with an existing PATH ('{}')", ov.from.string()); return 2; }
        if (!plan->dependencyClosure(o.node).count(ov.item)) { std::println(stderr, "replay: --accepted names '{}', which '{}' does not depend on", ov.item, o.node); return 2; }
    }
    const auto stamp = std::to_string(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
    const fs::path base = o.sandbox / "replays" / (o.node + "-" + stamp);
    std::error_code ec;
    std::vector<Variant> vs;
    for (const long seed : o.seeds) {
        Variant v;
        v.seed = seed;
        v.dir = base / ("s" + std::to_string(seed));
        fs::create_directories(WorkflowLayout{v.dir}.nodeDir(o.node), ec);
        if (const auto written = writeArtefact(v.dir, artefact::plan, {}, plan->toJson(), "replay"); !written) { std::println(stderr, "replay: {}", written.error()); return 1; }
        if (fs::is_directory(kitSnapshotDir(o.sandbox), ec))   // the variant is judged by the same kits
            fs::copy(kitSnapshotDir(o.sandbox), kitSnapshotDir(v.dir), fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
        if (usesParts(*plan)) {
            fs::copy(o.sandbox / "parts", v.dir / "parts", fs::copy_options::recursive, ec);
            if (ec || !sub0platform::writeFile(v.dir / "parts.lock.json", parts->lock)) {
                std::println(stderr, "replay: cannot retain the selected modules");
                return 1;
            }
        }
        for (const auto& dep : plan->dependencyClosure(o.node)) {   // what the node is given: the accepted outputs of everything it depends on
            if (hasAccepted(o.sandbox, dep)) (void)accept(v.dir, dep, acceptedTexts(o.sandbox, dep), "replay");
        }
        for (const auto& ov : o.accepted) {   // the case under test: a dependency's accepted file replaced (validated above)
            (void)amendAccepted(v.dir, ov.item, ov.file, sub0platform::readFileText(ov.from), "replay");
        }
        const RunArtefacts record = RunArtefacts::load(o.sandbox, o.node);
        for (const int pass : record.passes(artefact::gateText, o.node))   // earlier failures: a division is asked with them in view
            (void)writeArtefact(v.dir, artefact::gateText, {o.node, pass}, record.text(artefact::gateText, {o.node, pass}), "replay");
        std::vector<std::string> argv{o.exe.string()};
        const std::string profile = withSeed(o.engineProfile, seed, o.think);
        if (o.fork) argv.insert(argv.end(), {"llm-fork", "--workflow-dir", v.dir.string(), "--item", o.node, "--attempt", "1", "--engine", profile, "--max-tokens", std::to_string(o.maxTokens), "--timeout", "3600", "--repair-turns", std::to_string(o.repairTurns)});
        if (o.fork && o.parallel > 0) argv.insert(argv.end(), {"--parallel", std::to_string(o.parallel)});
        if (o.fork && !o.sequentialReason.empty()) argv.insert(argv.end(), {"--sequential-reason", o.sequentialReason});
        if (o.fork) argv.insert(argv.end(), {"--fresh", "1"});   // a replay compares like with like: every variant starts from its own skeleton
        if (o.fork && o.stance != "baseline") argv.insert(argv.end(), {"--stance", o.stance});
        else if (o.decompose) argv.insert(argv.end(), {"llm-architect", "--mode", "decompose", "--workflow-dir", v.dir.string(), "--item", o.node, "--attempt", "9", "--engine", profile, "--timeout", "3600"});
        else argv.insert(argv.end(), {"llm-agent", "--workflow-dir", v.dir.string(), "--item", o.node, "--tier", "local", "--attempt", "1", "--engine", profile, "--max-tokens", std::to_string(o.think ? std::max(o.maxTokens, 6000) : o.maxTokens),
                                      "--timeout", "3600", "--treatment", o.treatment, "--stance", o.stance, "--repair-turns", std::to_string(o.repairTurns), "--size-budget", "0"});
        v.began = std::chrono::steady_clock::now();
        auto child = sub0platform::spawn({.argv = std::move(argv), .stdinFrom = sub0platform::Inherit{}, .stdoutTo = sub0platform::ToFile{v.dir / "replay.log"}, .stderrTo = sub0platform::WithStdout{}});
        if (!child) { std::println(stderr, "replay: cannot start a variant: {}", child.error().message); return 2; }
        v.child = std::move(*child);
        vs.push_back(std::move(v));
    }
    std::println("replaying '{}' ({}) with {} variant(s) in {}", o.node, o.decompose ? "the division" : "the worker", vs.size(), base.string());
    std::fflush(stdout);
    for (auto& v : vs) {
        const auto status = v.child.wait().value_or(sub0platform::ExitStatus{});
        v.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - v.began).count();
        v.exitCode = status.shellCode();
    }
    int passed = 0;
    std::println("{:<6} {:<8} {:>5} {:>12} {:>7} {:>8}  {}", "seed", "result", "turns", "completion", "wall s", "concerns", "first failure / note");
    for (const auto& v : vs) {
        const std::string log = sub0platform::readFileText(v.dir / "replay.log");
        int turns = 0;
        const std::string storePrefix = "call/" + o.node + "/a" + std::to_string(o.decompose ? 9 : 1) + "/";
        const LoadedRunStore loaded = loadRunStore(v.dir / "store");
        sub0canvas::Query cq;
        cq.layers.insert("control");
        for (const auto* item : loaded.store.items(cq)) {
            if (item->item.kind == "transcript" && item->item.key.starts_with(storePrefix)) ++turns;
        }
        long completion = 0;
        for (std::size_t at = 0; (at = log.find(" completion tokens", at)) != std::string::npos; at += 18) {
            std::size_t b = at;
            while (b > 0 && std::isdigit(static_cast<unsigned char>(log[b - 1]))) --b;
            completion += std::atol(log.c_str() + b);
        }
        std::string result, note;
        if (o.decompose) {
            const bool ok = !readArtefact(v.dir, artefact::fragment, {o.node, 9}).empty();
            result = ok ? "PASS" : "FAIL";
            const auto d = log.find("DECLINED:");
            note = ok ? "a valid division was proposed" : d != std::string::npos ? log.substr(d, log.find('\n', d) - d).substr(0, 140) : "no division";
        } else {
            const std::string gate = readArtefact(v.dir, artefact::gateText, {o.node, 1});
            const bool ok = gate.starts_with("GATE PASS");
            result = ok ? "PASS" : (v.exitCode == 0 || v.exitCode == 3 || v.exitCode == 5 || v.exitCode == 7 ? "FAIL" : "ERROR");
            note = ok ? "" : gate.substr(0, gate.find('\n')).substr(0, 140);
            if (note.empty()) note = "exit " + std::to_string(v.exitCode);
        }
        if (result == "PASS") ++passed;
        int concerns = 0;   // CONCERN blocks the worker raised (stance.hpp): recorded one heading each in concerns.md
        const std::string raised = readArtefact(v.dir, artefact::concerns, {o.node, o.decompose ? 9 : 1});
        for (std::size_t at = raised.find("## CONCERN:"); at != std::string::npos; at = raised.find("## CONCERN:", at + 1)) ++concerns;
        std::println("{:<6} {:<8} {:5} {:12} {:7.0f} {:8}  {}", v.seed, result, turns, completion, v.seconds, concerns, note);
        if (concerns > 0) std::println("       concerns: {}", (v.dir / artefactPath(artefact::concerns, {o.node, o.decompose ? 9 : 1})).string());
        std::println("       trace: {}", (v.dir / "store").string());
    }
    std::println("{} of {} variant(s) passed", passed, vs.size());
    return passed > 0 ? 0 : 1;
}

}  // namespace sub0squad
