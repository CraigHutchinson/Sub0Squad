#include "sub0squad/enhancer.hpp"

#include "file_util.hpp"
#include "job_args.hpp"
#include "model_calls.hpp"
#include "sub0squad/engine.hpp"
#include "sub0squad/enhance.hpp"
#include "sub0squad/gate_records.hpp"
#include "sub0squad/harness_diagnostics.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/run_record.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <print>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace sub0squad {

namespace fs = std::filesystem;

namespace {

std::vector<std::pair<std::string, std::string>> collectProductImages(const fs::path& project)
{
    std::vector<std::pair<std::string, std::string>> out;
    std::error_code ec;
    const auto addPng = [&](const fs::path& p) {
        if (!fs::is_regular_file(p, ec)) return;
        const std::string uri = encodeImageDataUri(p);
        if (!uri.empty()) out.emplace_back(p.filename().string(), uri);
    };
    addPng(project / "drive.png");
    std::vector<fs::path> extras;
    for (fs::directory_iterator it(project, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string fn = it->path().filename().string();
        if (fn.starts_with("drive-") && fn.ends_with(".png")) extras.push_back(it->path());
    }
    std::ranges::sort(extras);
    for (const fs::path& p : extras) addPng(p);
    return out;
}

std::string craftRubricForKit(const std::string& kitId)
{
    if (kitId.starts_with("web/3d")) return renderPrompt("enhancer/rubric-web-3d");
    if (kitId.starts_with("web/app")) return renderPrompt("enhancer/rubric-web-app");
    if (kitId.starts_with("cpp/qt-app")) return renderPrompt("enhancer/rubric-cpp-qt-app");
    return renderPrompt("enhancer/rubric-default");
}

std::string moduleOwnershipTable(const Plan& plan)
{
    std::ostringstream os;
    os << "| node_id | kind | files | summary |\n|---|---|---|---|\n";
    for (const WorkItem& it : plan.items) {
        if (workOf(it) == Work::tests) continue;
        std::string files;
        for (const std::string& f : it.files) files += (files.empty() ? "" : ", ") + f;
        os << "| `" << it.id << "` | " << (workOf(it) == Work::compose ? "compose" : "code") << " | `" << files << "` | " << it.title << " |\n";
    }
    return os.str();
}

}  // namespace

int runEnhancer(const std::vector<std::string>& args)
{
    const fs::path sandbox = jobArg(args, "workflow-dir", "");
    if (sandbox.empty()) {
        std::println(stderr, "usage: enhance --workflow-dir DIR [--engine PROFILE] [--request TEXT] [--scope-level LEVEL] [--polish LEVEL] [--rounds N] [--min-value N] [--max-nodes-per-round N]");
        return 64;
    }
    const std::string engineArg = jobArg(args, "engine", "");
    const PolishLevel polish = polishLevel(jobArg(args, "polish", ""), jobArg(args, "scope-level", ""));
    // Zero-model fallback: mock runs, --polish none, or invocations with no engine keep the pure backlog-drain path.
    if (engineArg.empty() || polish.critiqueRounds == 0) return runEnhance(args);

    auto engine = EngineProfile::parse(engineArg);
    if (!engine) {
        std::println(stderr, "enhance: {}", engine.error());
        return 64;
    }

    const int argRounds = std::max(0, std::atoi(jobArg(args, "rounds", std::to_string(polish.critiqueRounds)).c_str()));
    const int rounds = std::min(polish.critiqueRounds, argRounds);
    const int minValue = std::max(1, std::atoi(jobArg(args, "min-value", std::to_string(polish.minValue)).c_str()));
    const std::size_t maxNodes = static_cast<std::size_t>(std::max(0, std::atoi(jobArg(args, "max-nodes-per-round", std::to_string(polish.maxNodesPerRound)).c_str())));
    const int runCap = std::atoi(jobArg(args, "max-tokens", "0").c_str());
    const int timeoutSec = std::atoi(jobArg(args, "timeout", "300").c_str());
    const std::string request = jobArg(args, "request", "");

    const auto acceptedPass = [&](const std::string& node) { return acceptedPassIn(readArtefact(sandbox, artefact::acceptance, {node})); };
    Enhancement settled = settledRound(Enhancement::fromJson(readArtefact(sandbox, artefact::enhancement, {})), acceptedPass);
    std::vector<RegisteredFinding> found = registeredFindings(sandbox);

    const auto plan = Plan::fromJson(readArtefact(sandbox, artefact::plan, {}));
    const fs::path project = WorkflowLayout{sandbox}.productDir();
    const auto imgs = collectProductImages(project);

    const bool wantCritique = !settled.ended && settled.round < rounds;
    const bool wantFinalAudit = !wantCritique && polish.finalAudit && settled.stillWeak.empty();
    if (plan && (wantCritique || wantFinalAudit)) {
        const std::size_t docRoom = windowRoom(engine->contextTokens, 10);
        const std::string rubric = craftRubricForKit(plan->kit);
        const std::string system = renderPrompt("enhancer/critique-system", {{"rubric", rubric}});

        std::ostringstream user;
        if (!request.empty()) user << "# User Request\n" << request << "\n\n";
        if (const std::string vision = readArtefact(sandbox, artefact::designVision, {}); !vision.empty())
            user << "# Design Vision\n" << fitText(vision, docRoom) << "\n\n";
        user << "# Polish Context\n"
             << "- Polish level: `" << polish.name << "` (round " << (settled.round + 1) << " of " << rounds << (wantFinalAudit ? ", final closing audit" : "") << ")\n"
             << "- Rebuild permission: " << (polish.allowRebuild ? "ENABLED (`rebuild` allowed for weak/primitive components)" : "tweak preferred") << "\n";
        if (!settled.craftScores.empty()) {
            user << "- Previous round CRAFT_SCORE history:";
            for (std::size_t i = 0; i < settled.craftScores.size(); ++i)
                user << (i == 0 ? " " : " -> ") << settled.craftScores[i] << "/10";
            user << "\n";
        }
        if (!settled.latest.empty()) {
            user << "- Targeted in previous round (verify whether visibly improved):\n";
            for (const RegisteredFinding& f : settled.registered)
                if (settled.latest.contains(f.key)) user << "  - `" << f.node << "`: " << f.text << "\n";
        }
        user << "\n# Module Ownership Map (valid target `node_id` values)\n" << moduleOwnershipTable(*plan) << "\n";
        if (const std::string driveText = readArtefact(sandbox, artefact::drive, {}); !driveText.empty())
            user << "# Drive Telemetry (drive.txt)\n" << fitText(driveText, docRoom) << "\n\n";
        if (const std::string measureText = files::slurp(project / "measure.json"); !measureText.empty())
            user << "# Quantitative Scene Measurements (measure.json)\n" << fitText(measureText, docRoom) << "\n\n";
        std::vector<std::string> uris;
        if (!imgs.empty()) {
            user << "# Attached Rendered Screenshots (" << imgs.size() << ")\n";
            for (std::size_t i = 0; i < imgs.size(); ++i) {
                user << "- Image " << (i + 1) << ": `" << imgs[i].first << "`\n";
                uris.push_back(imgs[i].second);
            }
            user << "\n";
        } else {
            user << "# Attached Rendered Screenshots\nNone (non-visual or headless product — judge from telemetry, measurements, and backlog).\n\n";
        }
        if (!found.empty()) {
            user << "# Existing Backlog Findings (per-node reviews / concerns / visual minor)\n";
            for (const RegisteredFinding& f : found)
                if (!f.elsewhere) user << "- `" << f.node << "` (value " << f.value << "): " << f.text << "\n";
            user << "\n";
        }

        agent::ModelCalls model(sandbox, "enhancer");
        const std::vector<ChatMessage> msgs{
            {"system", system},
            {"user", user.str(), std::move(uris)},
        };
        const std::string tag = wantFinalAudit ? "final-audit" : ("r" + std::to_string(settled.round + 1));
        const int budget = replyBudget(*engine, msgs, longReplyCap(runCap), 2048).tokens;
        const auto reply = model.ask(*engine, msgs, {"call/enhancer/critique/" + tag, "craft critic " + tag, "craft-critic", tag, "reviewer", settled.round + 1, 1},
                                     budget, std::min(timeoutSec, 240));
        if (agent::providerStopped()) return 2;
        // A critique that judged nothing leaves the product unexamined: a fault of the harness, on record where its faults are (calc-haiku-full-12 to 14: every
        // call failed for want of a completion engine, and only standard error said so).
        const auto uncritiqued = [&](const std::string& why) {
            std::println(stderr, "enhance: craft critique ({}) skipped: {}", tag, why);
            (void)recordDropped(sandbox, "craft-critic", "call/enhancer/critique/" + tag, "craft critique", "the product was not critiqued: " + why);
        };
        if (reply) {
            const CraftCritique critique = parseCraftCritique(reply->content, &*plan);
            applyCritique(settled, critique);
            if (!critique.judged) uncritiqued("the reply gave no judgement: " + fitText(reply->content, 300));
            if (!wantFinalAudit) {
                std::set<std::string> seenKeys;
                for (const RegisteredFinding& f : found) seenKeys.insert(f.key);
                for (const RegisteredFinding& cf : critique.findings)
                    if (seenKeys.insert(cf.key).second) found.push_back(cf);
                std::ranges::sort(found, [](const RegisteredFinding& a, const RegisteredFinding& b) { return a.value != b.value ? a.value > b.value : a.key < b.key; });
            }
            if (RunStoreWriter* store = model.store()) {
                sub0canvas::ItemInput item;
                item.item = {"reviews", 0, "craft-critique",
                             std::format("Craft critique ({}): score {}/10 ({})", tag, critique.score, critique.converged ? "converged" : "improve"),
                             fitText(reply->content, 1200), {}, "reviews/craft-critique-" + tag};
                item.data = std::format("{{\"tag\":\"{}\",\"score\":{},\"converged\":{},\"findings\":{}}}",
                                        tag, critique.score, critique.converged ? "true" : "false", critique.findings.size());
                (void)store->putItem("reviews", "craft-critic", item);
            }
            std::println("enhance: craft critique ({}) score={}/10 verdict={} findings={} stillWeak={}",
                         tag, critique.score, critique.converged ? "converged" : "improve", critique.findings.size(), critique.stillWeak.size());
        } else uncritiqued(reply.error());
    }

    Enhancement next = nextRound(settled, found, rounds, minValue, 4000, maxNodes, polish.allowRebuild);
    for (const auto& [node, guidance] : next.pending) next.reopened[node] = acceptedPass(node);
    if (!keepArtefact(sandbox, artefact::enhancement, {}, next.toJson(), "enhance")) return 1;
    if (std::error_code ec; fs::exists(sandbox / "report.md", ec))
        files::writeFile(sandbox / "report.md", withEnhancementSection(files::slurp(sandbox / "report.md"), next));
    std::println("enhance: {} registered, {} node(s) to improve (round {} of {}, polish {})",
                 next.registered.size(), next.pending.size(), next.round, rounds, polish.name);
    return 0;
}

}  // namespace sub0squad
