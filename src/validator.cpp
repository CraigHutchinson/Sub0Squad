#include "sub0squad/validator.hpp"

#include "sub0squad/engine.hpp"
#include "sub0squad/event_channel.hpp"
#include "sub0squad/kit.hpp"
#include "sub0squad/kit_gate.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0squad/runner.hpp"
#include "sub0squad/test_report.hpp"
#include "agent_impl.hpp"
#include "file_util.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace sub0squad {

namespace {

namespace fs = std::filesystem;
using std::chrono::milliseconds;
using std::chrono::seconds;

[[nodiscard]] std::string arg(const std::vector<std::string>& a, const std::string& key, const std::string& d = {})
{
    for (std::size_t i = 0; i + 1 < a.size(); ++i)
        if (a[i] == "--" + key) return a[i + 1];
    return d;
}

[[nodiscard]] bool safeRelPath(const std::string& rel)
{
    if (rel.empty() || rel.front() == '/' || rel.front() == '\\' || rel.find("..") != std::string::npos) return false;
    return true;
}

struct ParsedFile
{
    std::string path;
    std::string content;
};

[[nodiscard]] std::vector<ParsedFile> extractFileBlocks(const std::string& text)
{
    std::vector<ParsedFile> out;
    std::size_t pos = 0;
    const std::string startMark = "=== FILE: ";
    const std::string endMark = "=== END FILE ===";
    while ((pos = text.find(startMark, pos)) != std::string::npos) {
        const std::size_t nameStart = pos + startMark.size();
        const std::size_t headerEnd = text.find(" ===", nameStart);
        if (headerEnd == std::string::npos) break;
        std::string path = text.substr(nameStart, headerEnd - nameStart);
        while (!path.empty() && (path.front() == ' ' || path.front() == '\t')) path.erase(0, 1);
        while (!path.empty() && (path.back() == ' ' || path.back() == '\t' || path.back() == '\r')) path.pop_back();
        std::size_t bodyStart = headerEnd + 4;
        if (bodyStart < text.size() && text[bodyStart] == '\r') ++bodyStart;
        if (bodyStart < text.size() && text[bodyStart] == '\n') ++bodyStart;
        const std::size_t bodyEnd = text.find(endMark, bodyStart);
        if (bodyEnd == std::string::npos) break;
        std::string body = text.substr(bodyStart, bodyEnd - bodyStart);
        if (safeRelPath(path)) out.push_back({std::move(path), std::move(body)});
        pos = bodyEnd + endMark.size();
    }
    return out;
}

[[nodiscard]] std::vector<std::string> listTests(const fs::path& project, const std::string& suffix)
{
    std::vector<std::string> out;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(project, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        const std::string rel = fs::relative(it->path(), project, ec).generic_string();
        if (rel.starts_with(".s0q/") || rel.starts_with("node_modules/")) continue;
        if (!suffix.empty() && rel.ends_with(suffix)) out.push_back(rel);
    }
    std::ranges::sort(out);
    return out;
}

[[nodiscard]] std::map<std::string, std::string> readProductSources(const fs::path& project, const std::string& testSuffix)
{
    std::map<std::string, std::string> out;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(project, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        const std::string rel = fs::relative(it->path(), project, ec).generic_string();
        if (rel.starts_with(".s0q/") || rel.starts_with("node_modules/") || rel == "standalone.html" || rel == "drive.png") continue;
        if (rel.starts_with("tests/helpers/") || (!testSuffix.empty() && rel.ends_with(testSuffix))) continue;
        const std::string ext = it->path().extension().string();
        if (ext == ".js" || ext == ".mjs" || ext == ".html" || ext == ".css" || ext == ".py" || ext == ".cpp" || ext == ".hpp" || ext == ".h" || ext == ".c") {
            out[rel] = files::slurp(it->path());
        }
    }
    return out;
}

/// Prioritize files mentioned in diagnostics/drive output plus entry/orchestration/UI/rendering modules so the most relevant sources always fit within budget.
[[nodiscard]] std::vector<std::pair<std::string, std::string>> prioritizedSources(const std::map<std::string, std::string>& sources, const std::string& hint)
{
    auto score = [&](const std::string& path) {
        int s = 0;
        const std::string base = fs::path(path).filename().string();
        if (!hint.empty() && (hint.find(path) != std::string::npos || hint.find(base) != std::string::npos)) s += 100;
        if (path == "index.html" || base.find("orchestrator") != std::string::npos || base.find("main") != std::string::npos) s += 50;
        if (base.find("renderer") != std::string::npos || base.find("menu") != std::string::npos || base.find("hud") != std::string::npos ||
            base.find("core") != std::string::npos || base.find("state") != std::string::npos)
            s += 25;
        return s;
    };
    std::vector<std::pair<std::string, std::string>> ordered(sources.begin(), sources.end());
    std::stable_sort(ordered.begin(), ordered.end(), [&](const auto& a, const auto& b) { return score(a.first) > score(b.first); });
    return ordered;
}

[[nodiscard]] std::string formatFailureSummary(const RunReport& report)
{
    std::ostringstream os;
    os << report.leafFailed() << " of " << report.leafCount() << " tests failed";
    if (!report.complete) os << " (incomplete run)";
    os << "\n";
    for (const auto& e : report.loadErrors) os << "- LOAD ERROR: " << e.file << ": " << e.message << "\n";
    for (const auto& e : report.buildErrors) os << "- BUILD ERROR: " << e.file << ": " << e.message << "\n";
    int shown = 0;
    for (const auto* t : report.leaves()) {
        if (t->outcome != TestOutcome::failed) continue;
        if (++shown > 25) break;
        os << "- FAIL: " << t->name;
        if (!t->file.empty()) os << " (" << t->file << (t->line > 0 ? ":" + std::to_string(t->line) : std::string{}) << ")";
        if (!t->message.empty()) os << "\n  " << t->message;
        os << "\n";
    }
    if (shown == 0 && !report.note.empty()) {
        os << report.note.substr(0, std::min<std::size_t>(report.note.size(), 2500)) << "\n";
    }
    return os.str();
}

[[nodiscard]] std::vector<std::string> checkDriveDefects(const std::string& driven)
{
    std::vector<std::string> defects;
    if (driven.empty() || driven.find("drive: not checked:") != std::string::npos) return defects;
    if (const auto pos = driven.find("drive: errors: "); pos != std::string::npos) {
        const int errs = std::atoi(driven.c_str() + pos + 15);
        if (errs > 0) defects.push_back(std::format("{} runtime browser error(s)", errs));
    }
    if (driven.find("WARNING: low-resolution") != std::string::npos)
        defects.push_back("visible <canvas> rendered at low backing-buffer resolution relative to CSS layout");
    if (driven.find("WARNING: canvas obscured") != std::string::npos)
        defects.push_back("visible <canvas> remains obscured by an interactive overlay after clicking start/mode buttons");
    const bool anyChanged = driven.find(": changed") != std::string::npos;
    const bool anyNeverChanged = driven.find(": never changed") != std::string::npos;
    const bool domUnchanged = driven.find("domChanged: false") != std::string::npos;
    if (anyNeverChanged && !anyChanged && domUnchanged)
        defects.push_back("interactive page remained completely static (no post-start canvas pixel change and no DOM text change after driving buttons/keys)");
    return defects;
}

}  // namespace

int runLlmValidator(const std::vector<std::string>& args)
{
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    const fs::path dir = arg(args, "workflow-dir");
    const std::string request = arg(args, "request");
    if (dir.empty() || request.empty()) {
        std::fprintf(stderr, "llm-validate: --workflow-dir and --request are required\n");
        return 64;
    }
    auto engine = EngineProfile::parse(arg(args, "engine"));
    if (!engine) {
        std::fprintf(stderr, "llm-validate: %s\n", engine.error().c_str());
        return 64;
    }
    const int validationRounds = std::max(0, std::atoi(arg(args, "validation-rounds", "2").c_str()));
    const int repairAttempts = std::max(1, std::atoi(arg(args, "repair-attempts", "3").c_str()));
    const int maxTokens = std::atoi(arg(args, "max-tokens", "0").c_str()) > 0 ? std::atoi(arg(args, "max-tokens", "0").c_str()) : 12000;
    const int timeoutSec = std::atoi(arg(args, "timeout", "1800").c_str());
    const bool driveStrict = arg(args, "drive-strict", "1") == "1";

    if (validationRounds == 0) {
        std::printf("llm-validate: validation-rounds=0, skipped\n");
        return 0;
    }

    const fs::path project = WorkflowLayout{dir}.productDir();
    std::error_code ec;
    if (!fs::exists(project, ec)) {
        std::fprintf(stderr, "llm-validate: %s does not exist (run kit:integrate first)\n", project.string().c_str());
        return 1;
    }

    const std::string planText = files::slurp(dir / "plan.json");
    const auto plan = Plan::fromJson(planText);
    if (!plan) {
        std::fprintf(stderr, "llm-validate: cannot load plan.json: %s\n", plan.error().c_str());
        return 1;
    }
    const KitManifest kit = builtinKit(plan->kit);
    const IRunner* runner = findRunner(kit.runner);
    if (!runner) {
        std::fprintf(stderr, "llm-validate: no runner registered for '%s'\n", kit.runner.c_str());
        return 1;
    }

    const fs::path storeDir = dir / "store";
    const std::string docName = dir.filename().string();
    auto runStore = std::make_unique<RunStoreWriter>(RunStoreWriter::segmentPath(storeDir, "validator"), docName, "validator");

    struct Spent
    {
        long in = 0, out = 0;
        ~Spent()
        {
            events::metric("tokens.in", static_cast<double>(in));
            events::metric("tokens.out", static_cast<double>(out));
        }
    } spent;

    // Record L1 unit tests before validation begins: these are strictly protected from modification.
    const std::vector<std::string> l1List = listTests(project, kit.testSuffix);
    const std::set<std::string> l1Tests(l1List.begin(), l1List.end());

    const auto runSuite = [&](const std::vector<std::string>& tests) -> RunReport {
        RunRequest req;
        req.kit = &kit;
        req.ws.root = project;
        req.tests = tests;
        req.deadline = Deadline{seconds{300}};
        req.perStep = seconds{180};
        req.perTest = seconds{45};
        req.perCheck = seconds{30};
        req.network = false;
        return runner->run(req);
    };

    const std::string vision = files::slurp(dir / "design-vision.md");
    const std::string brief = files::slurp(dir / "design-brief.md");
    std::string driveText = files::slurp(dir / "drive.txt");

    std::ostringstream reportMd;
    reportMd << "# Post-Build Integration & System Validation Report\n\n";
    reportMd << "- Kit: `" << kit.id.str() << "`\n";
    reportMd << "- Protected L1 unit test files: " << l1Tests.size() << "\n";
    reportMd << "- Validation rounds configured: " << validationRounds << " (max " << repairAttempts << " repair attempts/round)\n\n";

    int calls = 0;
    int unresolvedCount = 0;
    std::vector<std::string> sysTestsCreated;

    for (int round = 1; round <= validationRounds; ++round) {
        events::progress(round - 1, validationRounds + 1, std::format("integration/system test audit (round {})", round));
        const auto sources = readProductSources(project, kit.testSuffix);
        const auto allTestsNow = listTests(project, kit.testSuffix);

        const auto orderedSources = prioritizedSources(sources, driveText);
        std::expected<ChatResult, std::string> auditReply = std::unexpected(std::string{"not run"});
        constexpr std::size_t kAuditBudgets[3] = {120000, 80000, 50000};
        for (int netTry = 0; netTry < 3; ++netTry) {
            if (netTry > 0) std::this_thread::sleep_for(seconds{3 * netTry});
            std::ostringstream auditUser;
            auditUser << "# Request\n" << request << "\n\n";
            auditUser << "# Kit\n" << kit.id.str() << " (testSuffix: " << kit.testSuffix << ")\n" << kit.brief << "\n\n";
            if (!vision.empty()) auditUser << "# Feature Vision\n" << vision.substr(0, std::min<std::size_t>(vision.size(), 6000)) << "\n\n";
            if (!brief.empty()) auditUser << "# Design Brief\n" << brief.substr(0, std::min<std::size_t>(brief.size(), 6000)) << "\n\n";
            if (!driveText.empty()) auditUser << "# Browser Drive Report (drive.txt)\n" << driveText << "\n\n";
            auditUser << "# Existing Test Files\n";
            for (const auto& t : allTestsNow) auditUser << "- " << t << "\n";
            auditUser << "\n# Assembled Product Sources\n";
            std::size_t budget = kAuditBudgets[netTry];
            for (const auto& [path, body] : orderedSources) {
                if (body.size() <= budget) {
                    auditUser << "=== FILE: " << path << " ===\n" << body << "\n=== END FILE ===\n\n";
                    budget -= body.size();
                } else {
                    auditUser << "=== FILE (omitted, over budget): " << path << " (" << body.size() << " bytes) ===\n\n";
                }
            }
            auditUser << "# Validation Round " << round << "\n";
            ++calls;
            const std::vector<ChatMessage> auditMsgs{{"system", renderPrompt("validator/test-audit-system")}, {"user", auditUser.str()}};
            const std::string auditKey = std::format("call/validator/audit/r{}", round);
            auto feed = std::make_unique<LiveFeedWriter>(storeDir, auditKey, std::format("validator audit r{}", round), "control/" + auditKey, maxTokens);
            auditReply = chatCompleteMessages(*engine, auditMsgs, maxTokens, timeoutSec, feed->deltaSink());
            feed->finish(docName, "control", auditKey, auditReply ? auditReply->promptTokens + auditReply->completionTokens : 0);
            if (auditReply) {
                spent.in += auditReply->promptTokens;
                spent.out += auditReply->completionTokens;
                agent::recordTurnInStore(runStore.get(), storeDir,
                                         {docName, "validator", std::format("audit-r{}", round), "", "validator", 1, calls, *engine, engine->seed,
                                          agent::formatMessagesForStore(auditMsgs), *auditReply, auditReply->finishReason, ""});
                break;
            }
        }
        if (!auditReply) {
            std::fprintf(stderr, "llm-validate: audit round %d: %s\n", round, auditReply.error().c_str());
            return 2;
        }

        if (runStore) {
            const std::string bodyId = storeBody(storeDir, auditReply->content + "\n");
            sub0canvas::ItemInput in;
            in.item = {"planning", 0, std::format("validation-audit-r{}", round), std::format("Integration/system test audit (round {})", round),
                       "validation-report.md", {}, std::format("planning/validation-audit@r{}", round)};
            in.data = std::format("{{\"kind\":\"validation-audit\",\"round\":{},\"bodyId\":\"{}\",\"bytes\":{}}}", round, bodyId, auditReply->content.size());
            (void)runStore->putItem("planning", "validator", in);
        }

        if (round > 1 && auditReply->content.find("CONVERGED") == 0) {
            reportMd << "## Round " << round << "\n- Status: **CONVERGED** (no further integration/system blind spots).\n\n";
            break;
        }

        const auto blocks = extractFileBlocks(auditReply->content);
        std::vector<std::string> roundNewTests;
        for (const auto& b : blocks) {
            if (l1Tests.contains(b.path)) continue;   // never overwrite L1 unit tests
            if (!kit.testSuffix.empty() && !b.path.ends_with(kit.testSuffix)) continue;
            if (b.path.find("sys-") == std::string::npos) continue;
            files::writeFile(project / b.path, b.content);
            roundNewTests.push_back(b.path);
            if (std::ranges::find(sysTestsCreated, b.path) == sysTestsCreated.end()) sysTestsCreated.push_back(b.path);
        }

        if (roundNewTests.empty()) {
            reportMd << "## Round " << round << "\n- Status: No new `sys-*` tests authored.\n\n";
            continue;
        }

        const RunReport rep = runSuite(listTests(project, kit.testSuffix));
        const bool passedInitial = rep.complete && rep.leafFailed() == 0 && rep.loadErrors.empty() && rep.buildErrors.empty() && rep.leafCount() > 0;
        reportMd << "## Round " << round << "\n";
        reportMd << "- Authored tests: ";
        for (std::size_t i = 0; i < roundNewTests.size(); ++i) reportMd << (i ? ", " : "") << "`" << roundNewTests[i] << "`";
        reportMd << "\n- Initial run: " << (passedInitial ? "PASS" : "FAIL") << " (" << rep.leafCount() << " tests, " << rep.leafFailed() << " failed)\n";

        if (passedInitial) {
            reportMd << "\n";
            continue;
        }

        // Open a Canvas issue for the integration/system failures found in this round.
        const std::string issueKey = std::format("issues/val-r{}", round);
        std::string lastSummary = formatFailureSummary(rep);
        if (runStore) {
            sub0canvas::ItemInput iss;
            iss.item = {"issues", 0, std::format("val-r{}", round), std::format("Integration/system validation failure (round {})", round),
                        "validation-report.md", {}, issueKey};
            iss.data = std::format("{{\"round\":{},\"failed\":{},\"tests\":{}}}", round, rep.leafFailed(), rep.leafCount());
            (void)runStore->putItem("issues", "validator", iss);
            (void)runStore->setState(issueKey, sub0canvas::ItemState::open, "validator", "integration/system validation failure");
        }

        bool fixed = false;
        std::string extraNote;
        // Keep a clean pre-round snapshot and a best-progress ratchet so L1-safe partial fixes are preserved across rounds.
        const auto preRoundSources = readProductSources(project, kit.testSuffix);
        auto bestSources = preRoundSources;
        const int initialFailed = rep.leafFailed() + static_cast<int>(rep.loadErrors.size() + rep.buildErrors.size());
        int bestFailed = initialFailed;
        for (int attempt = 1; attempt <= repairAttempts && !fixed; ++attempt) {
            events::progress(round - 1, validationRounds + 1, std::format("repairing integration defects (round {}, attempt {})", round, attempt));
            const auto curSources = readProductSources(project, kit.testSuffix);
            const auto orderedCur = prioritizedSources(curSources, driveText + "\n" + lastSummary);
            std::expected<ChatResult, std::string> repReply = std::unexpected(std::string{"not run"});
            constexpr std::size_t kRepairBudgets[3] = {120000, 80000, 50000};
            for (int netTry = 0; netTry < 3; ++netTry) {
                if (netTry > 0) std::this_thread::sleep_for(seconds{3 * netTry});
                std::ostringstream repUser;
                repUser << "# Request\n" << request << "\n\n";
                if (!driveText.empty()) repUser << "# Browser Drive Report (drive.txt)\n" << driveText << "\n\n";
                repUser << "# Failing Tests\n" << lastSummary << "\n";
                if (!extraNote.empty()) repUser << "# Previous Attempt Note\n" << extraNote << "\n\n";
                repUser << "# Newly Authored Validation Test Files\n";
                for (const auto& t : roundNewTests) {
                    repUser << "=== FILE: " << t << " ===\n" << files::slurp(project / t) << "\n=== END FILE ===\n\n";
                }
                repUser << "# Product Source Files\n";
                std::size_t rBudget = kRepairBudgets[netTry];
                for (const auto& [path, body] : orderedCur) {
                    if (body.size() <= rBudget) {
                        repUser << "=== FILE: " << path << " ===\n" << body << "\n=== END FILE ===\n\n";
                        rBudget -= body.size();
                    } else {
                        repUser << "=== FILE (omitted, over budget): " << path << " (" << body.size() << " bytes) ===\n\n";
                    }
                }
                ++calls;
                const std::vector<ChatMessage> repMsgs{{"system", renderPrompt("validator/repair-system")}, {"user", repUser.str()}};
                const std::string repKey = std::format("call/validator/repair/r{}-a{}", round, attempt);
                auto rFeed = std::make_unique<LiveFeedWriter>(storeDir, repKey, std::format("validator repair r{} a{}", round, attempt), "control/" + repKey, maxTokens);
                repReply = chatCompleteMessages(*engine, repMsgs, maxTokens, timeoutSec, rFeed->deltaSink());
                rFeed->finish(docName, "control", repKey, repReply ? repReply->promptTokens + repReply->completionTokens : 0);
                if (repReply) {
                    spent.in += repReply->promptTokens;
                    spent.out += repReply->completionTokens;
                    agent::recordTurnInStore(runStore.get(), storeDir,
                                             {docName, "validator", std::format("repair-r{}-a{}", round, attempt), "", "validator", attempt, calls, *engine, engine->seed,
                                              agent::formatMessagesForStore(repMsgs), *repReply, repReply->finishReason, ""});
                    break;
                }
            }
            if (!repReply) {
                std::fprintf(stderr, "llm-validate: repair r%d a%d: %s\n", round, attempt, repReply.error().c_str());
                for (const auto& [path, body] : preRoundSources) files::writeFile(project / path, body);
                return 2;
            }

            const auto edits = extractFileBlocks(repReply->content);
            if (edits.empty()) {
                extraNote = "Reply contained no === FILE: ... === blocks.";
                continue;
            }

            // Snapshot modified files so we can roll back cleanly on L1 regression.
            std::map<std::string, std::optional<std::string>> snapshot;
            bool touchedL1 = false;
            std::vector<ParsedFile> acceptedEdits;
            for (const auto& e : edits) {
                if (l1Tests.contains(e.path)) { touchedL1 = true; continue; }
                acceptedEdits.push_back(e);
            }
            if (acceptedEdits.empty()) {
                extraNote = touchedL1 ? "Refused: edits only modified protected L1 unit tests." : "No valid file edits provided.";
                continue;
            }
            for (const auto& e : acceptedEdits) {
                const fs::path target = project / e.path;
                snapshot[e.path] = fs::exists(target, ec) ? std::optional<std::string>{files::slurp(target)} : std::nullopt;
                files::writeFile(target, e.content);
            }

            // Ratchet: verify L1 unit tests still pass 100% first.
            const RunReport l1Rep = runSuite(l1List);
            if (!l1Rep.complete || l1Rep.leafFailed() > 0 || !l1Rep.loadErrors.empty() || !l1Rep.buildErrors.empty()) {
                for (const auto& [path, prev] : snapshot) {
                    if (prev) files::writeFile(project / path, *prev);
                    else fs::remove(project / path, ec);
                }
                extraNote = "Rolled back: edit regressed protected L1 unit tests:\n" + formatFailureSummary(l1Rep);
                continue;
            }

            // Now run full suite (L1 + L2 + L3).
            const RunReport fullRep = runSuite(listTests(project, kit.testSuffix));
            lastSummary = formatFailureSummary(fullRep);
            extraNote.clear();
            const int curFailed = fullRep.leafFailed() + static_cast<int>(fullRep.loadErrors.size() + fullRep.buildErrors.size());
            if (fullRep.complete && curFailed < bestFailed) {
                bestFailed = curFailed;
                bestSources = readProductSources(project, kit.testSuffix);
            }
            if (fullRep.complete && fullRep.leafFailed() == 0 && fullRep.loadErrors.empty() && fullRep.buildErrors.empty() && fullRep.leafCount() > 0) {
                fixed = true;
                unresolvedCount = 0;   // full suite (all prior + current rounds) is now 100% green
                reportMd << "- Repaired on attempt " << attempt << " (" << fullRep.leafCount() << " total tests passing, 0 failed).\n\n";
                if (runStore) {
                    (void)runStore->setState(issueKey, sub0canvas::ItemState::verified, "validator",
                                             std::format("resolved on attempt {} ({} tests passing)", attempt, fullRep.leafCount()));
                }
            }
        }

        if (!fixed) {
            for (const auto& [path, body] : bestSources) files::writeFile(project / path, body);
            ++unresolvedCount;
            reportMd << "- **UNRESOLVED** after " << repairAttempts << " repair attempt(s) (best: " << bestFailed << " failed, down from " << initialFailed << "):\n```\n" << lastSummary << "```\n\n";
        }
        if (fixed || bestFailed < initialFailed) {
            // Refresh drive.txt whenever this round improved product/ so subsequent rounds audit fresh Chrome evidence.
            RunRequest midDeliv;
            midDeliv.kit = &kit;
            midDeliv.ws.root = project;
            midDeliv.tests = l1List;   // L1 is already verified green; run deliver so kAssemble + kDrive refresh on the repaired product
            midDeliv.deadline = Deadline{seconds{240}};
            midDeliv.perStep = seconds{150};
            midDeliv.perTest = seconds{45};
            midDeliv.perCheck = seconds{30};
            midDeliv.network = false;
            midDeliv.drive = true;
            const Delivery midDone = runner->deliver(midDeliv);
            if (!midDone.driven.empty()) {
                driveText = midDone.driven;
                files::writeFile(dir / "drive.txt", driveText);
            }
        }
    }

    // Re-deliver (re-assemble standalone.html + fresh Chrome drive check + updated report.md).
    events::progress(validationRounds, validationRounds + 1, "re-delivering validated product");
    RunRequest delivReq;
    delivReq.kit = &kit;
    delivReq.ws.root = project;
    delivReq.tests = (unresolvedCount == 0) ? listTests(project, kit.testSuffix) : l1List;
    delivReq.deadline = Deadline{seconds{300}};
    delivReq.perStep = seconds{180};
    delivReq.perTest = seconds{60};
    delivReq.perCheck = seconds{30};
    delivReq.network = false;
    delivReq.drive = true;
    const Delivery done = runner->deliver(delivReq);
    if (!done.driven.empty()) {
        driveText = done.driven;
        files::writeFile(dir / "drive.txt", driveText);
    }
    if (done.ok) writeReport(*plan, kit, done, dir);

    const auto driveDefects = driveStrict ? checkDriveDefects(driveText) : std::vector<std::string>{};
    if (!driveDefects.empty()) {
        ++unresolvedCount;
        reportMd << "## Final Chrome Drive Validation\n- **FAIL**:\n";
        for (const auto& d : driveDefects) reportMd << "  - " << d << "\n";
        reportMd << "```\n" << driveText << "```\n\n";
    } else if (!driveText.empty()) {
        reportMd << "## Final Chrome Drive Validation\n- **PASS**:\n```\n" << driveText << "```\n\n";
    }

    files::writeFile(dir / "validation-report.md", reportMd.str());

    if (!done.ok || unresolvedCount > 0) {
        std::fprintf(stderr, "VALIDATION FAIL: %d unresolved integration/system issue(s) (see validation-report.md)\n", unresolvedCount + (done.ok ? 0 : 1));
        return 1;
    }
    std::printf("VALIDATION PASS: %zu sys-* test file(s) added, %d total tests passed, %d model call(s)\n",
                sysTestsCreated.size(), done.passed, calls);
    return 0;
}

}  // namespace sub0squad
