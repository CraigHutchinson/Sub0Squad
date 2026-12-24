// The workflow commands of the command line: do, project (submit, plan, status, cancel, wait) and request (the inbox).
#include "cli_impl.hpp"
#include "first_use.hpp"

#include "sub0squad/run_record.hpp"
#include "sub0squad/base_product.hpp"
#include "sub0squad/client.hpp"
#include "cmd_archive.hpp"
#include "cmd_process.hpp"
#include "sub0squad/mends.hpp"
#include "sub0squad/build_id.hpp"
#include "json_util.hpp"
#include "sub0squad/daemon.hpp"
#include "sub0squad/frame.hpp"
#include "sub0squad/plan_lint.hpp"
#include "sub0squad/portal.hpp"
#include "sub0squad/qa.hpp"
#include "sub0squad/recall.hpp"
#include "sub0squad/review.hpp"
#include "sub0squad/replay.hpp"
#include "sub0squad/job_store.hpp"
#include "sub0squad/journal.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0squad/status.hpp"
#include "sub0squad/triage.hpp"
#include "sub0squad/workflow.hpp"
#include "sub0squad/workflow_status.hpp"
#include <chrono>
#include <format>
#include <cstdio>
#include <map>
#include <optional>
#include <set>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <thread>
#include <print>

namespace sub0squad::cli {

std::string workflowStatusAnyway(const RuntimePaths& paths, const std::string& id, bool& offline)
{
    offline = false;
    auto client = ControlClient::connect(paths);
    if (client) {
        auto r = client->request("workflowStatus", id.empty() ? "" : "\"id\":\"" + id + "\"");
        return r ? *r : std::string{};
    }
    offline = true;
    auto replay = Journal::replay(paths.journalDir());
    if (!replay) return {};
    JobStore jobs;
    WorkflowStore wfs;
    for (const auto& rec : replay->records) { jobs.apply(rec); wfs.apply(rec); }
    return workflowStatusJson(paths, wfs, jobs, id, "journal");
}

/// The warnings standing in the daemon's last footprint sample (processes, threads, memory); nothing when there are none or no sample was taken.
void printFootprintWarnings(const RuntimePaths& paths)
{
    std::ifstream in(paths.stateDir / "footprint.json");
    if (!in) return;
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                if (json::keyOf(f) != "warnings") continue;
                for (auto w : f.value().get_array()) {
                    std::string kind, subject, message;
                    for (auto part : w.get_object()) {
                        const std::string key{json::keyOf(part)};
                        if (key == "kind") kind = json::toString(part.value());
                        else if (key == "subject") subject = json::toString(part.value());
                        else if (key == "message") message = json::toString(part.value());
                    }
                    std::println("warning [{}] {}: {}", kind, subject, message);
                }
            }
        });
    } catch (const simdjson::simdjson_error&) {}   // a torn or foreign file says nothing
}

/// `detail` false (the default): per workflow a header, one line of counts and spend, and the last problem; true: the items, decisions and ledger too.
void printWorkflows(const std::string& text, bool detail)
{
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                if (json::keyOf(f) != "workflows") continue;
                for (auto wv : f.value().get_array()) {
                    std::string id, task, state, note, sandbox;
                    std::int64_t jobs = 0, active = 0;
                    double share = 0, workRatio = 0, acceptedWork = 0, rework = 0, totalTok = 0, overhead = 0, harnessBytes = 0;
                    bool offMachine = false;
                    std::vector<std::string> engines;
                    std::vector<std::string> reasons, items, decisions, tiers, nodes;
                    int nodeCount = 0, nodesStale = 0, nodesDeficient = 0, nodesHeld = 0;
                    std::map<std::string, int> itemCounts;
                    std::string lastProblem;
                    int stubBuilt = 0, mockBuilt = 0, acceptedWithRecord = 0, uncheckedAccepted = 0; std::int64_t concernTotal = 0;
                    std::string diagnosticsLine;   // the developer option's count (harness_diagnostics.hpp), when the run has it on
                    for (auto wf : wv.get_object()) {
                        const std::string_view k = wf.unescaped_key();
                        auto v = wf.value();
                        if (k == "id") id = json::toString(v);
                        else if (k == "task") task = json::toString(v);
                        else if (k == "state") state = json::toString(v);
                        else if (k == "note") note = json::toString(v);
                        else if (k == "sandbox") sandbox = json::toString(v);
                        else if (k == "jobs") jobs = v.get_int64();
                        else if (k == "jobsActive") active = v.get_int64();
                        else if (k == "reasons") { for (auto r : v.get_array()) reasons.push_back(json::toString(r.value())); }
                        else if (k == "harnessDiagnostics") {
                            std::int64_t reports = 0, groups = 0;
                            std::string file, recurring;
                            for (auto g : v.get_object()) {
                                const std::string_view gk = g.unescaped_key();
                                if (gk == "reports") reports = g.value().get_int64();
                                else if (gk == "groups") groups = g.value().get_int64();
                                else if (gk == "file") file = json::toString(g.value());
                                else if (gk == "recurring")
                                    for (auto r : g.value().get_array()) {
                                        std::string category, subject; std::int64_t calls = 0;
                                        for (auto rf : r.get_object()) {
                                            const std::string_view rk = rf.unescaped_key();
                                            if (rk == "category") category = json::toString(rf.value()); else if (rk == "subject") subject = json::toString(rf.value());
                                            else if (rk == "calls") calls = rf.value().get_int64();
                                        }
                                        recurring += std::format("\n    {}: {} ({} calls)", category, subject, calls);
                                    }
                            }
                            diagnosticsLine = std::format("  harness diagnostics: {} report(s) in {} group(s){}{}", reports, groups, reports ? ", in " + file : std::string{}, recurring);
                        }
                        else if (k == "items") {
                            for (auto iv : v.get_array()) {
                                std::string iid, title, status, tier, builtBy, whyKind, whyRole, why, forkLine; std::int64_t attempts = 0, whyAttempt = 0;
                                for (auto g : iv.get_object()) {
                                    const std::string_view gk = g.unescaped_key();
                                    auto gv = g.value();
                                    if (gk == "id") iid = json::toString(gv); else if (gk == "title") title = json::toString(gv);
                                    else if (gk == "status") status = json::toString(gv); else if (gk == "tier") tier = json::toString(gv);
                                    else if (gk == "attempts") attempts = gv.get_int64();
                                    else if (gk == "builtBy") builtBy = json::toString(gv);
                                    else if (gk == "fork") {   // a fork attempt's counts (GW26 item 2)
                                        std::int64_t fs = 0, fc = 0, fr = 0, fn = 0;
                                        std::string finishes;
                                        for (auto f : gv.get_object()) {
                                            const std::string_view fk = f.unescaped_key();
                                            if (fk == "sections") fs = f.value().get_int64(); else if (fk == "committed") fc = f.value().get_int64();
                                            else if (fk == "refused") fr = f.value().get_int64(); else if (fk == "concerns") fn = f.value().get_int64();
                                            else if (fk == "skeletonFinishes") finishes = json::toString(f.value());
                                        }
                                        forkLine = "              fork: " + std::to_string(fs) + " section(s), " + std::to_string(fc) + " committed, " + std::to_string(fr) + " refused turn(s), " + std::to_string(fn) + " concern(s)" + (finishes.empty() ? std::string{} : "; outline attempt(s) ended: " + finishes);
                                    }
                                    else if (gk == "concerns") concernTotal += gv.get_int64();
                                    else if (gk == "checkedBy") {   // what checked an accepted item (GW26 item 8)
                                        std::int64_t t = 0;
                                        for (auto f : gv.get_object()) { const std::string_view fk = f.unescaped_key(); if (fk == "tests") t = f.value().get_int64(); }
                                        ++acceptedWithRecord; if (t == 0) ++uncheckedAccepted;
                                    }
                                    else if (gk == "lastFailureAttempt") whyAttempt = gv.get_int64();
                                    else if (gk == "lastFailure") {   // why the latest failed attempt failed (its agent, its gate or the daemon recorded it)
                                        for (auto f : gv.get_object()) {
                                            const std::string_view fk = f.unescaped_key();
                                            if (fk == "role") whyRole = json::toString(f.value()); else if (fk == "kind") whyKind = json::toString(f.value()); else if (fk == "reason") why = json::toString(f.value());
                                        }
                                    }
                                }
                                ++itemCounts[status];
                                if (builtBy == "stub") ++stubBuilt; else if (builtBy == "mock") ++mockBuilt;
                                if (!why.empty()) lastProblem = iid + " attempt " + std::to_string(whyAttempt) + " (" + whyRole + ", " + whyKind + "): " + why.substr(0, why.find('\n')).substr(0, 160);
                                char buf[256];
                                std::snprintf(buf, sizeof buf, "  %-11s %-10s attempts %lld  last tier %-13s %s%s", iid.c_str(), status.c_str(), static_cast<long long>(attempts), tier.empty() ? "-" : tier.c_str(), title.c_str(),
                                              builtBy == "stub" ? "  [NOT model-built: frontier stub]" : builtBy == "mock" ? "  [mock agent]" : "");
                                items.push_back(buf);
                                if (!forkLine.empty()) items.push_back(forkLine);
                                if (!why.empty()) items.push_back("              attempt " + std::to_string(whyAttempt) + " failed in its " + whyRole + " (" + whyKind + "): " + why.substr(0, why.find('\n')).substr(0, 180));
                            }
                        } else if (k == "nodes") {   // the loop core's node tree: the root first (docs/architecture/loop-core.md 4)
                            for (auto nv : v.get_array()) {
                                std::string nid, stage, state, deficient; std::int64_t pass = 0, passBudget = 0, rev = 1; bool stale = false, deficiencies = false;
                                for (auto g : nv.get_object()) {
                                    const std::string_view gk = g.unescaped_key();
                                    auto gv = g.value();
                                    if (gk == "id") nid = json::toString(gv); else if (gk == "stage") stage = json::toString(gv); else if (gk == "state") state = json::toString(gv);
                                    else if (gk == "pass") pass = gv.get_int64(); else if (gk == "passBudget") passBudget = gv.get_int64(); else if (gk == "rev") rev = gv.get_int64();
                                    else if (gk == "stale") stale = gv.get_bool();
                                    else if (gk == "deficiencies") for (auto d : gv.get_array()) { deficient += (deficient.empty() ? "" : ", ") + json::toString(d.value()); deficiencies = true; }
                                }
                                ++nodeCount; nodesStale += stale ? 1 : 0; nodesDeficient += deficiencies ? 1 : 0; nodesHeld += state == "held" ? 1 : 0;
                                char buf[256];
                                std::snprintf(buf, sizeof buf, "  %-11s %-8s pass %lld/%lld  rev %lld  stage %-9s", nid.empty() ? "(root)" : nid.c_str(), state.c_str(), static_cast<long long>(pass), static_cast<long long>(passBudget),
                                              static_cast<long long>(rev), stage.c_str());
                                nodes.push_back(std::string{buf} + (stale ? "  STALE" : "") + (deficiencies ? "  deficiencies: " + deficient : std::string{}));
                            }
                        } else if (k == "decisions") {
                            for (auto dv : v.get_array()) {
                                std::string item, action, tier, why; std::int64_t attempt = 0;
                                for (auto g : dv.get_object()) {
                                    const std::string_view gk = g.unescaped_key();
                                    auto gv = g.value();
                                    if (gk == "action") action = json::toString(gv); else if (gk == "tier") tier = json::toString(gv);
                                    else if (gk == "reasons") { for (auto r : gv.get_array()) why = json::toString(r.value()); }  // the last reason is the deciding one
                                    else if (gk == "inputs") { for (auto h : gv.get_object()) { const std::string_view hk = h.unescaped_key(); if (hk == "item") item = json::toString(h.value()); else if (hk == "attempt") attempt = h.value().get_int64(); } }
                                }
                                decisions.push_back("  " + item + " attempt " + std::to_string(attempt) + ": " + action + (tier.empty() ? "" : " -> " + tier) + "  (" + why + ")");
                            }
                        } else if (k == "ledger") {
                            for (auto lf : v.get_object()) {
                                const std::string_view lk = lf.unescaped_key();
                                if (lk == "frontierTokenShare") share = lf.value().get_double();
                                else if (lk == "workRatio") workRatio = lf.value().get_double();
                                else if (lk == "acceptedWorkTokens") acceptedWork = lf.value().get_double();
                                else if (lk == "reworkTokens") rework = lf.value().get_double();
                                else if (lk == "totalTokens") totalTok = lf.value().get_double();
                                else if (lk == "promptOverheadTokens") overhead = lf.value().get_double();
                                else if (lk == "harnessBytes") harnessBytes = lf.value().get_double();
                                else if (lk == "byEngine") {
                                    for (auto en : lf.value().get_object()) {
                                        std::string name{std::string_view{en.unescaped_key()}};
                                        std::int64_t attempts = 0; double tin = 0, tout = 0, tps = 0, cached = 0, usd = 0; bool away = false;
                                        for (auto m : en.value().get_object()) {
                                            const std::string_view mk = m.unescaped_key();
                                            if (mk == "attempts") attempts = m.value().get_int64(); else if (mk == "tokensIn") tin = m.value().get_double();
                                            else if (mk == "tokensOut") tout = m.value().get_double(); else if (mk == "decodeTps") tps = m.value().get_double();
                                            else if (mk == "tokensCached") cached = m.value().get_double(); else if (mk == "costUsd") usd = m.value().get_double();
                                            else if (mk == "offMachine") away = m.value().get_bool();
                                        }
                                        char buf[240];
                                        offMachine = offMachine || away;
                                        const std::string speed = tps > 0 ? std::format("{:.1f} tok/s", tps) : "not measured";
                                        std::snprintf(buf, sizeof buf, "  engine %-14s %3lld attempt(s)  tokens in %.0f out %.0f  cached %.0f  US$%.4f  decode %s", name.c_str(),
                                                      static_cast<long long>(attempts), tin, tout, cached, usd, speed.c_str());
                                        engines.emplace_back(buf);
                                    }
                                }
                                else if (lk == "byTier") {
                                    for (auto t : lf.value().get_object()) {
                                        std::string name{std::string_view{t.unescaped_key()}};
                                        std::int64_t attempts = 0; double tin = 0, tout = 0, cost = 0;
                                        for (auto m : t.value().get_object()) {
                                            const std::string_view mk = m.unescaped_key();
                                            if (mk == "attempts") attempts = m.value().get_int64(); else if (mk == "tokensIn") tin = m.value().get_double();
                                            else if (mk == "tokensOut") tout = m.value().get_double(); else if (mk == "costUnits") cost = m.value().get_double();
                                        }
                                        char buf[200];
                                        std::snprintf(buf, sizeof buf, "  %-14s %3lld job(s)  tokens in %.0f out %.0f  notional cost %.2f", name.c_str(), static_cast<long long>(attempts), tin, tout, cost);
                                        tiers.emplace_back(buf);
                                    }
                                }
                            }
                        }
                    }
                    std::println("{}  {}  {}{}{}\n  sandbox {}   jobs {} ({} active)", id, task, state, note.empty() ? "" : "  - ", note, sandbox, static_cast<long long>(jobs), static_cast<long long>(active));
                    for (const auto& r : reasons) std::println("  plan: {}", r);
                    if (!diagnosticsLine.empty()) std::println("{}", diagnosticsLine);
                    if (!detail) {
                        std::string counts;
                        for (const auto& [st, n] : itemCounts) counts += (counts.empty() ? "" : ", ") + std::to_string(n) + " " + st;
                        std::println("  items: {}   tokens {:.0f}   (--detail for the items, decisions and ledger)", counts.empty() ? "none yet" : counts, totalTok);
                        if (stubBuilt) std::println("  [NOT model-built: frontier stub] on {} item(s)", stubBuilt);
                        if (uncheckedAccepted) std::println("  {} of {} accepted item(s) had no test run behind their acceptance", uncheckedAccepted, acceptedWithRecord);
                        if (concernTotal) std::println("  workers raised {} concern(s) in the latest attempts (each pass's concerns.md)", static_cast<long long>(concernTotal));
                        if (mockBuilt) std::println("  [mock agent] on {} item(s)", mockBuilt);
                        if (nodesStale || nodesDeficient || nodesHeld)   // the loop core: a node that is not simply accepted or on its way is worth a line (the list is --detail's)
                            std::println("  nodes: {} ({} stale, {} with deficiencies, {} held)", nodeCount, nodesStale, nodesDeficient, nodesHeld);
                        if (!lastProblem.empty()) std::println("  last problem: {}", lastProblem);
                        continue;
                    }
                    if (!nodes.empty()) std::println("nodes:");
                    for (const auto& n : nodes) std::println("{}", n);
                    if (!items.empty()) std::println("items:");
                    for (const auto& i : items) std::println("{}", i);
                    if (!decisions.empty()) std::println("decisions:");
                    for (const auto& d : decisions) std::println("{}", d);
                    if (!tiers.empty()) std::println("ledger ({}): frontier token share {:.1f} %", offMachine ? "prompts left this machine; cost units are notional" : "notional, nothing was sent anywhere", share * 100.0);
                    for (const auto& t : tiers) std::println("{}", t);
                    for (const auto& e : engines) std::println("{}", e);
                    if (totalTok > 0)
                        std::println("work vs harness (estimates): work ratio {} (accepted deliverable tokens {:.0f} of {:.0f} total), rework {:.0f}, prompt overhead {:.0f}, harness supplied {:.0f} bytes",
                                     acceptedWork + rework > 0 ? std::format("{:.1f} %", workRatio * 100.0) : std::string{"not measured"}, acceptedWork, totalTok, rework, overhead, harnessBytes);
                }
            }
        });
    } catch (const simdjson::simdjson_error& e) { std::println(stderr, "cannot read workflow status: {}", e.what()); }
}

bool workflowTerminal(const std::string& statusText, const std::string& id, std::string& state)
{
    state.clear();
    for (const auto& [entry, st] : statusEntries(statusText))
        if (entry == id) { state = st; return !state.empty() && state != "running"; }
    return false;
}


/// The workflow ids a status text names (`"id":"w-000001"`; an item's id never starts `w-` followed by digits), in order, once each.
std::vector<std::string> knownWorkflowIds(const std::string& statusText)
{
    std::vector<std::string> ids;
    const std::string key = "\"id\":\"w-";
    for (auto at = statusText.find(key); at != std::string::npos; at = statusText.find(key, at + key.size())) {
        const auto start = at + 6, end = statusText.find('"', start);
        if (end == std::string::npos) break;
        const std::string id = statusText.substr(start, end - start);
        if (id.size() > 2 && id.find_first_not_of("0123456789", 2) == std::string::npos && std::find(ids.begin(), ids.end(), id) == ids.end()) ids.push_back(id);
    }
    return ids;
}

/// `--engine NAME` (no `=`) names a profile: the file `<state>/engines/NAME.profile` holds the usual `--engine` text (`NAME=http://127.0.0.1:PORT/v1,model=..`) on one
/// line (GW8). Anything with an `=` is that text itself. Empty and `error` set when the name has no file; the error lists the profiles there are.
std::string resolveEngineArg(const std::string& text, const std::filesystem::path& stateDir, std::string& error)
{
    if (text.find('=') != std::string::npos) return text;
    const std::filesystem::path dir = stateDir / "engines";
    std::ifstream in(dir / (text + ".profile"));
    std::string line;
    if (!text.empty() && text.find_first_of("/\\.") == std::string::npos && in && std::getline(in, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (!line.empty()) return line;
    }
    std::string known;
    std::error_code ec;
    for (const auto& e : std::filesystem::directory_iterator(dir, ec))
        if (e.path().extension() == ".profile") known += (known.empty() ? "" : ", ") + e.path().stem().string();
    error = "unknown engine profile '" + text + "' (profiles are files " + (dir / "NAME.profile").string() + "; there are: " + (known.empty() ? std::string{"none"} : known) + "). Or give the whole form NAME=http://127.0.0.1:PORT/v1";
    return {};
}

int parseWorkflowFlags(int argc, char** argv, int from, WorkflowSpec& spec)
{
    std::vector<std::string> offMachine;   // engines whose prompts would leave this machine (GW8): refused unless --allow-off-machine
    bool allowOffMachine = false;
    for (int i = from; i < argc; ++i) if (std::string_view{argv[i]} == "--allow-off-machine") allowOffMachine = true;
    for (int i = from; i < argc; ++i) {
        const std::string a = argv[i];
        auto val = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--task") spec.task = val();
        else if (a == "--sandbox") spec.sandboxDir = val();
        else if (a == "--base") (void)val();   // read at submit, where the sandbox is known
        else if (a == "--inject") spec.inject.push_back(val());
        else if (a == "--max-local") spec.maxLocalAttempts = std::atoi(val().c_str());
        else if (a == "--agent") spec.agent = val();
        else if (a == "--data-class") {
            spec.dataClass = val();
            if (spec.dataClass != "private" && spec.dataClass != "synthetic" && spec.dataClass != "public") return 2;
        }
        else if (a == "--blueprint") spec.useBlueprint = true;
        else if (a == "--engine") {
            std::string why;
            const std::string text = resolveEngineArg(val(), RuntimePaths::fromEnvironment().stateDir, why);
            if (text.empty()) { std::println(stderr, "--engine: {}", why); return 2; }
            auto p = EngineProfile::parse(text);
            if (!p) { std::println(stderr, "--engine: {}", p.error()); return 2; }
            if (p->leavesMachine()) offMachine.push_back(p->name);
            spec.engines.push_back(p->toArg());
        } else if (a == "--engine-for") { std::string kv = val(); const auto eq = kv.find('='); if (eq == std::string::npos) { std::println(stderr, "--engine-for takes ROLE=ENGINE (roles: author, test-author, reviewer, arbitrator, planner, architect, designer, validator)"); return 2; }
            if (const std::string retired = retiredRoleProblem(kv.substr(0, eq)); !retired.empty()) { std::println(stderr, "--engine-for {}", retired); return 2; }
            spec.route[kv.substr(0, eq)] = kv.substr(eq + 1); }
        else if (a == "--size-budget") spec.sizeBudget = std::atoi(val().c_str());
        else if (a == "--ask") spec.ask = true;
        else if (a == "--defaults") spec.defaults = true;
        else if (a == "--ladder") {
            std::ifstream file(val());
            auto ladder = LadderSpec::fromJson(std::string(std::istreambuf_iterator<char>(file), {}));
            if (!ladder) { std::cerr << "--ladder: " << ladder.error() << '\n'; return 2; }
            spec.ladder = std::move(*ladder);
        }
        else if (a == "--max-tokens") { spec.maxTokens = std::atoi(val().c_str()); spec.maxTokensGiven = true; }
        else if (a == "--mends") {
            const std::string file = val();
            std::string text = slurpFile(file);
            while (!text.empty() && (text.back() == '\n' || text.back() == ' ')) text.pop_back();
            if (auto t = parseMends(text); !t) { std::println(stderr, "--mends {}: {}", file, text.empty() ? "cannot read the file" : t.error()); return 2; }
            spec.mends = text;
        }
        else if (a == "--treatment") spec.treatment = val();
        else if (a == "--stance") spec.stance = val();
        else if (a == "--harness-diagnostics") spec.harnessDiagnostics = true;
        else if (a == "--executor") spec.executor = val();
        else if (a == "--scope") spec.scope = val();
        else if (a == "--loop-script") {
            const std::string file = val();
            const std::string text = slurpFile(file);
            const auto script = text.empty() ? std::expected<LoopScript, std::string>{std::unexpected(std::string{"cannot read the file"})} : loopScriptFromJson(text);
            if (!script) { std::println(stderr, "--loop-script {}: {}", file, script.error()); return 2; }
            spec.loopScript = text;
        }
        else if (a == "--budget-tokens" || a == "--budget-cost" || a == "--budget-wall") {
            const std::string v = val();
            char* end = nullptr;
            const double n = std::strtod(v.c_str(), &end);
            if (v.empty() || *end != '\0' || n < 0) { std::println(stderr, "{} takes a number of 0 or more (0: the process's own)", a); return 2; }
            (a == "--budget-tokens" ? spec.rootBudget.tokens : a == "--budget-cost" ? spec.rootBudget.costUnits : spec.rootBudget.wallSeconds) = n;
        }
        else if (a == "--stop-after") spec.stopAfter = val();
        else if (a == "--start-from") spec.startFrom = val();
        else if (a == "--process") {
            auto p = findProcess(val(), RuntimePaths::fromEnvironment().stateDir / "processes");
            if (!p) { std::println(stderr, "--process: {}", p.error()); return 2; }
            spec.process = std::move(*p);
        }
        else if (a == "--repair-turns") spec.repairTurns = std::atoi(val().c_str());
        else if (a == "--allow-off-machine") {}   // read above, before the engines
        else { std::println(stderr, "unknown option {}", a); return 2; }
    }
    if (!offMachine.empty() && !allowOffMachine) {
        std::string names;
        for (const auto& n : offMachine) names += (names.empty() ? "" : ", ") + n;
        std::println(stderr, "--engine {}: its prompts would leave this machine (a hosted model, or an address that is not loopback). Nothing leaves the machine unless you say so: add --allow-off-machine", names);
        return 2;
    }
    return 0;
}

/// `--base DIR`: build on an existing product (base_product.hpp). Its files go into the sandbox, and the request says what is there.
int applyBase(int argc, char** argv, WorkflowSpec& spec)
{
    std::string base;
    for (int i = 1; i + 1 < argc; ++i) if (std::string_view{argv[i]} == "--base") base = argv[i + 1];
    if (base.empty()) return 0;
    if (spec.sandboxDir.empty()) { std::println(stderr, "--base needs --sandbox: the existing files are copied there"); return 2; }
    const auto brief = stageBase(base, spec.sandboxDir);
    if (!brief) { std::println(stderr, "{}", brief.error()); return 2; }
    spec.taskText += *brief;
    return 0;
}

/// `sub0squad do TEXT [flags]`. With `replyOut` set (the portal's start control) nothing is printed and the daemon's reply is returned there instead.
int doRequest(const RuntimePaths& paths, int argc, char** argv, std::string* replyOut)
{
    const bool allowMismatch = takeAllowMismatch(argc, argv);
    if (argc < 1 || argv[0][0] == '-') { std::fputs(kUsage, stderr); return 2; }
    const std::string text = argv[0];
    WorkflowSpec spec;
    if (int rc = parseWorkflowFlags(argc, argv, 1, spec)) return rc;
    // A user's kits can claim the request too; a kit that cannot be read is the daemon's to report at submit.
    const auto userKits = KitCatalogue::load(paths.stateDir / "kits");
    const TriageResult t = triage(text, userKits ? *userKits : builtinKits());
    // A real-model run plans from the request alone (docs/proving/experiments.md): no blueprint, the `full-polish` process, unless the owner asks for a blueprint
    // (`--blueprint`, a machinery test) or names a process of their own.
    const bool modelPlans = spec.agent == "llm" && !spec.useBlueprint && spec.process.name == "standard";
    if (modelPlans) spec.process = builtinProcess("full-polish");   // every polish, review and gap lever on: the loops stop when they converge
    spec.task = t.blueprint.empty() || modelPlans ? "custom" : t.blueprint;
    spec.taskText = text;
    spec.triage = t.toJson();
    if (!replyOut) {
        std::println("triage: {} project, complexity {}, {}, architect: {}", t.projectType, t.complexity, t.split ? "split into items" : "one item", t.architect);
        for (const auto& r : t.reasons) std::println("  - {}", r);
    }
    if (!spec.sandboxDir.empty() && std::filesystem::path(spec.sandboxDir).is_relative()) { std::error_code cwdErr; spec.sandboxDir = (std::filesystem::current_path(cwdErr) / spec.sandboxDir).string(); }
    if (const int rc = applyBase(argc, argv, spec)) return rc;
    auto client = ControlClient::connect(paths);
    if (!client) { std::println(stderr, "{}{}", client.error().message, client.error().noDaemon ? " (is `sub0squad serve` running?)" : ""); return 3; }
    auto reply = client->request("workflowSubmit", submitFields(allowMismatch) + "\"spec\":" + spec.toJson());
    if (!reply) { if (replyOut) { *replyOut = "{\"ok\":false,\"error\":\"" + reply.error() + "\"}"; return 1; } std::println(stderr, "{}", reply.error()); return 1; }
    if (replyOut) { *replyOut = *reply; return parseReply(*reply).ok ? 0 : 1; }
    const Reply r = parseReply(*reply);
    if (!r.ok) { std::println(stderr, "error: {}", r.error); return 1; }
    try { json::withObject(*reply, [&](simdjson::ondemand::object& obj) { for (auto f : obj) if (json::keyOf(f) == "id") std::println("workflow {}", json::toString(f.value())); }); }
    catch (const simdjson::simdjson_error&) { return 1; }
    const RootStep* planStep = spec.process.step("plan");
    if (planStep && planStep->job.tool == "llm-planner") std::println("planning: a model writes the plan from the request (no blueprint); see <sandbox>/planner.json and planner/ for how it went");
    else if (t.blueprint.empty()) std::println("awaiting a plan: see needs-plan.md in the workflow sandbox, then `sub0squad project plan <id> --file plan.json`");
    return 0;
}

int cmdDo(const RuntimePaths& paths, int argc, char** argv) { return doRequest(paths, argc, argv, nullptr); }

// `sub0squad request list|raise|answer`: the inbox of a workflow (questions, clarifications, requirements, blockers, proposals, escalations).
int cmdRequest(const RuntimePaths& paths, int argc, char** argv)
{
    if (argc < 1) { std::fputs(kUsage, stderr); return 2; }
    const std::string sub = argv[0];
    if (sub == "list") {
        bool offline = false;
        const std::string text = workflowStatusAnyway(paths, argc > 1 ? argv[1] : "", offline);
        try {
            json::withObject(text, [&](simdjson::ondemand::object& obj) {
                for (auto f : obj) {
                    if (json::keyOf(f) != "workflows") continue;
                    for (auto w : f.value().get_array()) {
                        for (auto wf : w.get_object()) {
                            if (json::keyOf(wf) != "requests") continue;
                            for (auto r : wf.value().get_array()) {
                                std::string id, kind, from, title, status, answer, detail, choices;
                                bool blocking = false, needs = false;
                                for (auto rf : r.get_object()) {
                                    const auto k = json::keyOf(rf);
                                    if (k == "id") id = json::toString(rf.value());
                                    else if (k == "kind") kind = json::toString(rf.value());
                                    else if (k == "from") from = json::toString(rf.value());
                                    else if (k == "title") title = json::toString(rf.value());
                                    else if (k == "status") status = json::toString(rf.value());
                                    else if (k == "answer") answer = json::toString(rf.value());
                                    else if (k == "blocking") blocking = rf.value().get_bool();
                                    else if (k == "detail") detail = json::toString(rf.value());
                                    else if (k == "needsResolution") needs = rf.value().get_bool();
                                    else if (k == "choices")
                                        for (auto c : rf.value().get_array()) {
                                            std::string option, to;
                                            for (auto cf : c.get_object()) {
                                                const auto ck = json::keyOf(cf);   // an on-demand key is read once
                                                if (ck == "option") option = json::toString(cf.value());
                                                else if (ck == "resolution") to = json::toString(cf.value());
                                            }
                                            choices += std::format("{}{}{}", choices.empty() ? "" : " | ", option, to.empty() ? "" : " (--resolution " + to + ")");
                                        }
                                }
                                std::println("{:<5} {:<8} {:<13} {:<8}{}  {}{}", id, status, kind, from, blocking ? " (blocking)" : "", title, answer.empty() ? "" : ("  => " + answer));
                                // An open request is answered from here: what it says and what it offers, and whether the answer must choose.
                                if (status != "open") continue;
                                for (std::size_t at = 0; !detail.empty() && at != std::string::npos;) {
                                    const std::size_t end = detail.find('\n', at);
                                    std::println("      {}", detail.substr(at, end == std::string::npos ? end : end - at));
                                    at = end == std::string::npos ? end : end + 1;
                                }
                                if (!choices.empty()) std::println("      choices{}: {}", needs ? " (choose one)" : "", choices);
                            }
                        }
                    }
                }
            });
        } catch (const simdjson::simdjson_error&) { std::println(stderr, "cannot read requests"); return 1; }
        return 0;
    }
    if ((sub == "raise" && argc >= 2) || (sub == "answer" && argc >= 3)) {
        const std::string wf = argv[1];
        json::Writer w;
        w.beginObject();
        std::string kind = "question", from = "user", title, detail, answer, resolution;
        std::vector<std::string> scope, options;
        bool blocking = false;
        const int first = sub == "raise" ? 2 : 3;
        for (int i = first; i < argc; ++i) {
            const std::string a = argv[i];
            auto val = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
            if (a == "--kind") kind = val(); else if (a == "--from") from = val(); else if (a == "--title") title = val(); else if (a == "--detail") detail = val();
            else if (a == "--answer") answer = val(); else if (a == "--resolution") resolution = val(); else if (a == "--blocking") blocking = true;
            else if (a == "--option") options.push_back(val());
            else if (a == "--scope") { std::stringstream ss(val()); for (std::string x; std::getline(ss, x, ',');) if (!x.empty()) scope.push_back(x); }
        }
        if (sub == "raise") {
            w.kv("kind", kind).kv("from", from).kv("title", title).kv("detail", detail).kvBool("blocking", blocking);
            w.key("scope").beginArray();
            for (const auto& s : scope) w.str(s);
            w.endArray().key("options").beginArray();
            for (const auto& o : options) w.str(o);
            w.endArray();
        } else w.kv("rid", argv[2]).kv("answer", answer).kv("resolution", resolution).kv("by", "user");
        w.endObject();
        auto client = ControlClient::connect(paths);
        if (!client) { std::println(stderr, "{}", client.error().message); return 3; }
        auto reply = client->request(sub == "raise" ? "requestRaise" : "requestAnswer", "\"id\":\"" + wf + "\",\"spec\":" + w.take());
        if (!reply) { std::println(stderr, "{}", reply.error()); return 1; }
        const Reply r = parseReply(*reply);
        if (!r.ok) { std::println(stderr, "error: {}", r.error); return 1; }
        std::println("{}", reply->c_str());
        return 0;
    }
    std::fputs(kUsage, stderr);
    return 2;
}

namespace {

/// A thing worth telling a supervisor once: `key` goes into the cursor, `text` is what is printed.
struct Milestone
{
    std::string key, text;
};

/// The milestones one workflow's status holds now, and its state. Starts and retries are not milestones. A key carries the attempt, so an item voided and
/// accepted again is told again.
std::vector<Milestone> milestonesOf(const std::string& statusText, const std::string& id, std::string& state)
{
    std::vector<Milestone> items, stages, requests;
    state.clear();
    try {
        json::withObject(statusText, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                if (json::keyOf(f) != "workflows") continue;
                for (auto wv : f.value().get_array()) {
                    std::string wid, wstate;
                    std::vector<Milestone> its, sts, rqs;
                    for (auto wf : wv.get_object()) {
                        const std::string_view k = wf.unescaped_key();
                        auto v = wf.value();
                        if (k == "id") wid = json::toString(v);
                        else if (k == "state") wstate = json::toString(v);
                        else if (k == "requests") {
                            for (auto e : v.get_array()) {
                                std::string rid, status, title;
                                bool blocking = false;
                                for (auto g : e.get_object()) {
                                    const std::string_view gk = g.unescaped_key();
                                    auto gv = g.value();
                                    if (gk == "id") rid = json::toString(gv);
                                    else if (gk == "status") status = json::toString(gv);
                                    else if (gk == "title") title = json::toString(gv);
                                    else if (gk == "blocking") blocking = gv.get_bool();
                                }
                                if (blocking && status == "open") rqs.push_back({"r:" + rid, "request " + rid + " is blocking: " + title.substr(0, title.find('\n'))});
                            }
                        } else if (k == "stages") {
                            for (auto e : v.get_array()) {
                                std::string name, status;
                                for (auto g : e.get_object()) {
                                    const std::string_view gk = g.unescaped_key();
                                    auto gv = g.value();
                                    if (gk == "name") name = json::toString(gv);
                                    else if (gk == "state") status = json::toString(gv);
                                }
                                if (status == "done" || status == "failed") sts.push_back({"s:" + name + ":" + status, "stage " + name + " " + status});
                            }
                        } else if (k == "items") {
                            for (auto e : v.get_array()) {
                                std::string iid, status;
                                std::int64_t attempts = 0;
                                for (auto g : e.get_object()) {
                                    const std::string_view gk = g.unescaped_key();
                                    auto gv = g.value();
                                    if (gk == "id") iid = json::toString(gv);
                                    else if (gk == "status") status = json::toString(gv);
                                    else if (gk == "attempts") attempts = gv.get_int64();
                                }
                                if (status == "accepted" || status == "failed" || status == "dropped") {
                                    const std::string n = std::to_string(attempts);
                                    its.push_back({"i:" + iid + ":" + status + ":" + n, "item " + iid + " " + status + " (attempt " + n + ")"});
                                }
                            }
                        }
                    }
                    if (wid == id) { state = wstate; items = std::move(its); stages = std::move(sts); requests = std::move(rqs); }
                }
            }
        });
    } catch (const simdjson::simdjson_error&) {
        state.clear();
    }
    items.insert(items.end(), stages.begin(), stages.end());
    items.insert(items.end(), requests.begin(), requests.end());
    if (!state.empty() && state != "running") items.push_back({"w:" + state, "run " + state});
    return items;
}

/// `project watch`: returns when there is a milestone the cursor does not hold (0), the run has ended (1), the daemon has been gone for the grace (3) or the
/// timeout passed with nothing new (124). Every return but a refusal prints the cursor for the next call, so nothing is lost between calls.
int watchProject(const RuntimePaths& paths, int argc, char** argv)
{
    std::string id, since;
    int timeout = 0, grace = 300;
    bool jsonOut = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--json") jsonOut = true;
        else if (a == "--since" && i + 1 < argc) since = argv[++i];
        else if (a == "--timeout" && i + 1 < argc) timeout = std::atoi(argv[++i]);
        else if (a == "--grace" && i + 1 < argc) grace = std::atoi(argv[++i]);
        else if (id.empty() && !a.starts_with("--")) id = a;
        else { std::fputs(kUsage, stderr); return 2; }
    }
    if (id.empty()) { std::fputs(kUsage, stderr); return 2; }
    std::set<std::string> seen;
    std::stringstream keys(since);
    for (std::string k; std::getline(keys, k, ',');) if (!k.empty()) seen.insert(k);
    const auto start = std::chrono::steady_clock::now();
    std::optional<std::chrono::steady_clock::time_point> downSince;
    for (;;) {
        bool offline = false;
        const std::string text = workflowStatusAnyway(paths, id, offline);
        std::string state;
        const std::vector<Milestone> now = milestonesOf(text, id, state);
        if (!text.empty() && state.empty() && text.find("\"id\":\"" + id + "\"") == std::string::npos) {
            std::println(stderr, "unknown workflow '{}'", id);
            return 2;
        }
        std::vector<Milestone> fresh;
        for (const auto& m : now) if (!seen.contains(m.key)) fresh.push_back(m);
        const bool ended = state == "succeeded" || state == "failed" || state == "cancelled";
        const auto at = std::chrono::steady_clock::now();
        if (!offline) downSince.reset();
        else if (!downSince) downSince = at;
        int code = -1;
        if (ended) code = 1;
        else if (!fresh.empty()) code = 0;
        else if (downSince && at - *downSince >= std::chrono::seconds(grace)) {
            std::println(stderr, "the daemon is not running: workflow {} cannot move until `sub0squad up`", id);
            code = 3;
        } else if (timeout > 0 && at - start >= std::chrono::seconds(timeout)) code = 124;
        if (code >= 0) {
            for (const auto& m : fresh) seen.insert(m.key);
            std::string cursor;
            for (const auto& k : seen) cursor += (cursor.empty() ? "" : ",") + k;
            if (jsonOut) {
                json::Writer w;
                w.beginObject().kv("id", id).kv("state", state).key("milestones").beginArray();
                for (const auto& m : fresh) w.str(m.text);
                w.endArray().kv("cursor", cursor).endObject();
                std::println("{}", w.take());
            } else {
                for (const auto& m : fresh) std::println("{}", m.text);
                std::println("cursor: {}", cursor);
            }
            return code;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
    }
}

int bundleProject(const RuntimePaths& paths, int argc, char** argv)
{
    std::string target, scope = "plan", outFile;
    for (int i = 1; i < argc; ++i) {
        const std::string_view a{argv[i]};
        if (a == "--scope" && i + 1 < argc) scope = argv[++i];
        else if (a == "--out" && i + 1 < argc) outFile = argv[++i];
        else if (!a.starts_with("--") && target.empty()) target = std::string{a};
        else { std::println(stderr, "project bundle: unknown option '{}'", argv[i]); return 2; }
    }
    if (target.empty()) { std::println(stderr, "usage: sub0squad project bundle WF [--scope plan|node:ID|product|all] [--out FILE]"); return 2; }

    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path wfDir = paths.workflowsDir() / target;
    if (!fs::is_directory(wfDir, ec)) {
        if (fs::is_directory(target, ec)) wfDir = fs::path(target);
        else { std::println(stderr, "project bundle: workflow '{}' not found", target); return 2; }
    }
    const WorkflowLayout layout{wfDir};
    const bool wantPlan = (scope == "plan" || scope == "all");
    const bool wantProduct = (scope == "product" || scope == "all");
    const bool wantNode = scope.starts_with("node:");
    const std::string nodeId = wantNode ? scope.substr(5) : "";
    if (!wantPlan && !wantProduct && !wantNode) {
        std::println(stderr, "project bundle: invalid --scope '{}' (expected plan, node:<id>, product, or all)", scope);
        return 2;
    }

    std::ostringstream out;
    out << "# Workflow Bundle: " << target << " (scope=" << scope << ")\n\n";
    out << "Directory: `" << wfDir.string() << "`\n\n";

    const auto appendText = [&](const std::string& heading, const std::string& text, const std::string& fence) {
        if (text.empty()) return;
        out << "## " << heading << "\n\n";
        if (!fence.empty()) out << "```" << fence << "\n" << text << (text.back() == '\n' ? "" : "\n") << "```\n\n";
        else out << text << (text.back() == '\n' ? "\n" : "\n\n");
    };
    const auto appendFile = [&](const std::string& heading, const fs::path& p, const std::string& fence) {
        if (fs::is_regular_file(p, ec)) appendText(heading, slurpFile(p.string()), fence);
    };

    const fs::path storeDir = wfDir / "store";
    const bool hasStore = fs::is_directory(storeDir, ec);
    std::optional<LoadedRunStore> loaded;
    if (hasStore) loaded = loadRunStore(storeDir);

    if (wantPlan) {
        appendFile("Design Brief (`design-brief.md`)", wfDir / "design-brief.md", "");
        appendFile("Design (`design.md`)", wfDir / "design.md", "");
        appendFile("Held plan: the best one reviewed (`plan.candidate.json`)", wfDir / "plan.candidate.json", "json");
        appendFile("Plan Review (`plan-review.json`)", wfDir / "plan-review.json", "json");
        if (loaded) {
            sub0canvas::Query pq;
            pq.layers.insert("planning");
            const auto planItems = loaded->store.items(pq);
            if (!planItems.empty()) {
                out << "## Canvas `planning` Layer (" << planItems.size() << " item(s))\n\n";
                for (const auto* it : planItems) {
                    out << "- `" << it->item.key << "` (" << it->item.kind << "): " << it->item.title << "\n";
                }
                out << "\n";
            }
            sub0canvas::Query iq;
            iq.layers.insert("issues");
            const auto issueItems = loaded->store.items(iq);
            if (!issueItems.empty()) {
                out << "## Canvas `issues` Layer (" << issueItems.size() << " item(s))\n\n";
                for (const auto* it : issueItems) {
                    out << "- [" << sub0canvas::stateName(it->state) << "] `" << it->item.key << "`: " << it->item.title;
                    if (!it->item.detail.empty()) out << " — " << it->item.detail;
                    out << "\n";
                }
                out << "\n";
            }
            sub0canvas::Query hq;   // the developer option's reports about the harness itself (harness_diagnostics.hpp), with a run that had it on
            hq.layers.insert("harness");
            const auto harnessItems = loaded->store.items(hq);
            if (!harnessItems.empty()) {
                out << "## Canvas `harness` Layer (" << harnessItems.size() << " report(s); grouped in `harness-diagnostics.md`)\n\n";
                for (const auto* it : harnessItems) out << "- `" << it->item.key << "` (" << it->source << "): " << it->item.title << " — " << it->item.detail << "\n";
                out << "\n";
            }
        }
        appendFile("Plan (`plan.json`)", wfDir / "plan.json", "json");
    }

    if (wantNode) {
        const std::string planText = slurpFile((wfDir / "plan.json").string());
        if (auto p = Plan::fromJson(planText)) {
            for (const auto& item : p->items) {
                if (item.id != nodeId) continue;
                out << "## Node `" << item.id << "`\n\n";
                out << "- Title: " << item.title << "\n";
                out << "- Goal: " << item.goal << "\n";
                if (!item.card.contract.empty()) out << "\n### Contract\n\n" << item.card.contract << "\n\n";
                if (!item.card.acceptance.empty()) {
                    out << "### Acceptance\n\n";
                    for (const auto& a : item.card.acceptance) out << "- " << a << "\n";
                    out << "\n";
                }
                break;
            }
        }
        for (const auto& [path, text] : acceptedTexts(wfDir, nodeId)) appendText("Accepted `" + path + "`", text, "");
        if (loaded) {
            sub0canvas::Query iq;
            iq.layers.insert("issues");
            for (const auto* it : loaded->store.items(iq)) {
                if (it->item.key.find(nodeId) != std::string::npos) {
                    out << "- issue [" << sub0canvas::stateName(it->state) << "] `" << it->item.key << "`: " << it->item.detail << "\n";
                }
            }
            out << "\n";
        }
    }

    if (wantProduct) {
        const fs::path prodDir = layout.productDir();
        if (fs::is_directory(prodDir, ec)) {
            std::vector<fs::path> files;
            for (const auto& e : fs::recursive_directory_iterator(prodDir, ec))
                if (e.is_regular_file(ec)) files.push_back(e.path());
            std::sort(files.begin(), files.end());
            out << "## Product Files (" << files.size() << ")\n\n";
            for (const auto& f : files) {
                const std::string rel = fs::relative(f, prodDir, ec).generic_string();
                appendFile("`" + rel + "`", f, "");
            }
        }
        appendFile("Integration Report (`report.md`)", wfDir / "report.md", "");
    }

    const std::string result = out.str();
    if (!outFile.empty()) {
        std::ofstream ofs(outFile, std::ios::binary | std::ios::trunc);
        if (!ofs) { std::println(stderr, "project bundle: cannot write '{}'", outFile); return 1; }
        ofs.write(result.data(), static_cast<std::streamsize>(result.size()));
        std::println("wrote bundle ({} bytes) to {}", result.size(), outFile);
    } else {
        std::fwrite(result.data(), 1, result.size(), stdout);
    }
    return 0;
}

}  // namespace

int cmdProject(const RuntimePaths& paths, int argc, char** argv)
{
    if (argc < 1) { std::fputs(kUsage, stderr); return 2; }
    const std::string sub = argv[0];
    if (sub == "answers") {   // the project's record of answered planning questions: show it, or forget it so they are asked again
        if (argc > 1 && std::string{argv[1]} == "--forget") {
            std::error_code ec;
            std::filesystem::remove(paths.projectAnswersFile(), ec);
            std::puts("forgotten: the planning questions will be asked again");
            return 0;
        }
        const auto answers = parseProjectAnswers(slurpFile(paths.projectAnswersFile().string()));
        if (answers.empty()) std::puts("no answers are remembered");
        for (const auto& [k, v] : answers) std::println("{}={}", k, v);
        return 0;
    }
    if (sub == "submit") {
        const bool allowMismatch = takeAllowMismatch(argc, argv);
        WorkflowSpec spec;
        if (int rc = parseWorkflowFlags(argc, argv, 1, spec)) return rc;
        if (!spec.sandboxDir.empty() && std::filesystem::path(spec.sandboxDir).is_relative()) { std::error_code cwdErr; spec.sandboxDir = (std::filesystem::current_path(cwdErr) / spec.sandboxDir).string(); }
        if (const int rc = applyBase(argc, argv, spec)) return rc;
        auto client = ControlClient::connect(paths);
        if (!client) { std::println(stderr, "{}{}", client.error().message, client.error().noDaemon ? " (is `sub0squad serve` running?)" : ""); return 3; }
        auto reply = client->request("workflowSubmit", submitFields(allowMismatch) + "\"spec\":" + spec.toJson());
        if (!reply) { std::println(stderr, "{}", reply.error()); return 1; }
        const Reply r = parseReply(*reply);
        if (!r.ok) { std::println(stderr, "error: {}", r.error); return 1; }
        try { json::withObject(*reply, [&](simdjson::ondemand::object& obj) { for (auto f : obj) if (json::keyOf(f) == "id") std::println("{}", json::toString(f.value())); }); }
        catch (const simdjson::simdjson_error&) { return 1; }
        return 0;
    }
    if (sub == "status") {
        std::string id;
        bool jsonOut = false, detail = false;
        for (int i = 1; i < argc; ++i) { if (std::string_view{argv[i]} == "--json") jsonOut = true; else if (std::string_view{argv[i]} == "--detail") detail = true; else id = argv[i]; }
        bool offline = false;
        const std::string text = workflowStatusAnyway(paths, id, offline);
        if (text.empty()) { std::println(stderr, "cannot read workflow status"); return 1; }
        if (jsonOut) std::println("{}", text);
        else { if (offline) std::println(stderr, "daemon not running: showing the journal (as of now)"); printWorkflows(text, detail); printFootprintWarnings(paths); }
        return 0;
    }
    if (sub == "cancel") {
        if (argc < 2) { std::fputs(kUsage, stderr); return 2; }
        return simpleCommand(paths, "workflowCancel", argv[1], true);
    }
    if (sub == "pause") {
        if (argc < 2) { std::fputs(kUsage, stderr); return 2; }
        return simpleCommand(paths, "workflowPause", argv[1], true);
    }
    if (sub == "resume") {
        if (argc < 2) { std::fputs(kUsage, stderr); return 2; }
        const std::string id = argv[1];
        std::string stopAfter;
        for (int i = 2; i < argc; ++i) {
            if (std::string_view{argv[i]} == "--stop-after" && i + 1 < argc) stopAfter = argv[++i];
            else { std::println(stderr, "project resume: unknown option '{}'", argv[i]); return 2; }
        }
        auto client = ControlClient::connect(paths);
        if (!client) { std::println(stderr, "{}", client.error().message); return 3; }
        json::Writer sw;
        sw.beginObject().kv("stopAfter", stopAfter).endObject();
        auto reply = client->request("workflowResume", "\"id\":\"" + id + "\",\"spec\":" + sw.take());
        if (!reply) { std::println(stderr, "{}", reply.error()); return 1; }
        const Reply r = parseReply(*reply);
        if (!r.ok) { std::println(stderr, "error: {}", r.error); return 1; }
        std::println("workflow {} resumed{}", id, stopAfter.empty() ? "" : (" (stop-after: " + stopAfter + ")"));
        return 0;
    }
    if (sub == "recheck-engine") {
        if (argc != 3) { std::fputs("usage: project recheck-engine ID ENGINE\n", stderr); return 2; }
        auto client = ControlClient::connect(paths);
        if (!client) { std::println(stderr, "{}", client.error().message); return 3; }
        json::Writer spec;
        spec.beginObject().kv("engine", argv[2]).endObject();
        auto reply = client->request("engine.recheck", "\"id\":\"" + std::string{argv[1]} + "\",\"spec\":" + spec.take());
        if (!reply) { std::println(stderr, "{}", reply.error()); return 1; }
        const Reply result = parseReply(*reply);
        if (!result.ok) { std::println(stderr, "error: {}", result.error); return 1; }
        std::println("{}", reply->c_str());
        return 0;
    }
    if (sub == "retry") {
        if (argc < 2) { std::fputs(kUsage, stderr); return 2; }
        const std::string id = argv[1];
        std::vector<std::string> nodes;
        std::map<std::string, std::string> guidance;
        bool downstream = true;
        std::string stopAfter;
        for (int i = 2; i < argc; ++i) {
            const std::string_view a{argv[i]};
            if (a == "--no-downstream") downstream = false;
            else if (a == "--stop-after" && i + 1 < argc) stopAfter = argv[++i];
            else if (a == "--guide" && i + 2 < argc) {
                const std::string node = argv[++i];
                guidance[node] = argv[++i];
            }
            else if (!a.starts_with("--")) nodes.push_back(std::string{a});
            else { std::println(stderr, "project retry: unknown option '{}'", argv[i]); return 2; }
        }
        auto client = ControlClient::connect(paths);
        if (!client) { std::println(stderr, "{}", client.error().message); return 3; }
        json::Writer sw;
        sw.beginObject().kvBool("downstream", downstream).kv("stopAfter", stopAfter).key("nodes").beginArray();
        for (const auto& n : nodes) sw.str(n);
        sw.endArray().key("guidance").beginObject();
        for (const auto& [node, text] : guidance) sw.kv(node, text);
        sw.endObject().endObject();
        auto reply = client->request("workflowRetry", "\"id\":\"" + id + "\",\"spec\":" + sw.take());
        if (!reply) { std::println(stderr, "{}", reply.error()); return 1; }
        const Reply r = parseReply(*reply);
        if (!r.ok) { std::println(stderr, "error: {}", r.error); return 1; }
        std::println("{}", reply->c_str());
        return 0;
    }
    if (sub == "bundle") return bundleProject(paths, argc, argv);
    if (sub == "plan") {
        std::string id, file;
        for (int i = 1; i < argc; ++i) { if (std::string_view{argv[i]} == "--file" && i + 1 < argc) file = argv[++i]; else id = argv[i]; }
        if (id.empty() || file.empty()) { std::fputs(kUsage, stderr); return 2; }
        const std::string planText = slurpFile(file);
        if (planText.empty()) { std::println(stderr, "cannot read {}", file); return 2; }
        auto client = ControlClient::connect(paths);
        if (!client) { std::println(stderr, "{}", client.error().message); return 3; }
        auto reply = client->request("workflowPlan", "\"id\":\"" + id + "\",\"spec\":" + planText);
        if (!reply) { std::println(stderr, "{}", reply.error()); return 1; }
        const Reply r = parseReply(*reply);
        if (!r.ok) { std::println(stderr, "error: {}", r.error); return 1; }
        std::println("plan accepted");
        return 0;
    }
    if (sub == "watch") return watchProject(paths, argc, argv);
    if (sub == "wait") {
        if (argc < 2) { std::fputs(kUsage, stderr); return 2; }
        const std::string id = argv[1];
        int timeout = 0;
        for (int i = 2; i + 1 < argc; ++i) if (std::string_view{argv[i]} == "--timeout") timeout = std::atoi(argv[i + 1]);
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(timeout > 0 ? timeout : 1 << 20);
        int offlinePolls = 0;
        for (;;) {
            bool offline = false;
            const std::string text = workflowStatusAnyway(paths, id, offline);
            std::string state;
            if (!text.empty() && workflowTerminal(text, id, state)) { printWorkflows(text, false); return state == "succeeded" ? 0 : state == "paused" ? 4 : 1; }   // a paused run waits for someone: neither done nor failed
            if (!text.empty() && text.find("\"id\":\"" + id + "\"") == std::string::npos) {   // GW7a: never wait the whole timeout for a workflow nobody has
                std::string known;
                bool allOffline = false;
                for (const auto& k : knownWorkflowIds(workflowStatusAnyway(paths, "", allOffline))) known += (known.empty() ? "" : ", ") + k;
                std::println(stderr, "unknown workflow '{}': the known ones are {}", id, known.empty() ? "none" : known);
                return 2;
            }
            // Without a daemon nothing moves it. A few polls first, so a daemon being restarted is not reported as gone.
            offlinePolls = offline ? offlinePolls + 1 : 0;
            if (offlinePolls >= 10) {
                std::println(stderr, "the daemon is not running: workflow {} cannot move until `sub0squad up` (its last state is in `project status {}`)", id, id);
                return 3;
            }
            if (std::chrono::steady_clock::now() >= deadline) { std::println(stderr, "timed out waiting for the workflow (it keeps running)"); return 124; }
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
        }
    }
    std::fputs(kUsage, stderr);
    return 2;
}

}  // namespace sub0squad::cli
