#include "sub0squad/enhancer.hpp"

#include "ask_context.hpp"
#include "context_desk.hpp"
#include "context_scope.hpp"
#include "file_util.hpp"
#include "job_args.hpp"
#include "model_calls.hpp"
#include "sub0squad/context_policy.hpp"
#include "sub0squad/engine.hpp"
#include "sub0squad/enhance.hpp"
#include "sub0squad/gate_records.hpp"
#include "sub0squad/harness_diagnostics.hpp"
#include "sub0squad/judged_shots.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0squad/validator.hpp"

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

/// The product's files that the items `nodes` write, or every item but the testers when there are none, each under its name.
std::string sourceNow(const Plan& plan, const fs::path& project, const std::set<std::string>& nodes)
{
    std::string out;
    std::set<std::string> shown;
    for (const WorkItem& it : plan.items) {
        if (workOf(it) == Work::tests || (!nodes.empty() && !nodes.contains(it.id))) continue;
        for (const std::string& file : it.files)
            if (const std::string text = files::slurp(project / file); !text.empty() && shown.insert(file).second) out += "=== " + file + " ===\n" + text + (text.ends_with('\n') ? "" : "\n");
    }
    return out;
}

std::vector<std::string> collectDriveImageNames(const fs::path& project)
{
    std::vector<std::string> out;
    std::error_code ec;
    if (fs::is_regular_file(project / "drive.png", ec)) out.emplace_back("drive.png");
    std::vector<std::string> extras;
    for (fs::directory_iterator it(project, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string fn = it->path().filename().string();
        if (fn.starts_with("drive-") && fn.ends_with(".png") && it->is_regular_file(ec)) extras.push_back(fn);
    }
    std::ranges::sort(extras);
    for (std::string& fn : extras) out.push_back(std::move(fn));
    return out;
}

}  // namespace

int runEnhancer(const std::vector<std::string>& args)
{
    const fs::path sandbox = jobArg(args, "workflow-dir", "");
    if (sandbox.empty()) {
        std::println(stderr, "usage: enhance --workflow-dir DIR [--engine PROFILE] [--request TEXT] [--scope-level LEVEL] [--polish LEVEL] [--rounds N] [--min-value N] [--max-nodes-per-round N] [--context POLICY]");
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
    const auto context = ContextPolicy::fromArg(jobArg(args, "context"));
    if (!context) {
        std::println(stderr, "enhance: {}", context.error());
        return 64;
    }
    const bool asksAll = context->everyRoleAsks();

    const int argRounds = std::max(0, std::atoi(jobArg(args, "rounds", std::to_string(polish.critiqueRounds)).c_str()));
    const int rounds = std::min(polish.critiqueRounds, argRounds);
    const int minValue = std::max(1, std::atoi(jobArg(args, "min-value", std::to_string(polish.minValue)).c_str()));
    const std::size_t maxNodes = static_cast<std::size_t>(std::max(0, std::atoi(jobArg(args, "max-nodes-per-round", std::to_string(polish.maxNodesPerRound)).c_str())));
    const int runCap = std::atoi(jobArg(args, "max-tokens", "0").c_str());
    const int timeoutSec = std::atoi(jobArg(args, "timeout", "300").c_str());
    const std::string request = jobArg(args, "request", "");

    const auto acceptedPass = [&](const std::string& node) { return acceptedPassIn(readArtefact(sandbox, artefact::acceptance, {node})); };
    Enhancement settled = settledRound(loadEnhancement(sandbox), acceptedPass);
    std::vector<RegisteredFinding> found = registeredFindings(sandbox);

    const auto plan = Plan::fromJson(readArtefact(sandbox, artefact::plan, {}));
    const fs::path project = WorkflowLayout{sandbox}.productDir();

    const bool wantCritique = !settled.ended && settled.round < rounds;
    const bool wantFinalAudit = !wantCritique && polish.finalAudit && settled.stillWeak.empty();
    if (plan && (wantCritique || wantFinalAudit)) {
        const std::size_t docRoom = windowRoom(engine->contextTokens, 10);
        const std::string rubric = craftRubricForKit(plan->kit);
        const std::string system = renderPrompt("enhancer/critique-system", {{"rubric", rubric}});

        std::ostringstream user;
        if (!request.empty()) user << "# User Request\n" << request << "\n\n";
        if (const std::string vision = readArtefact(sandbox, artefact::designVision, {}); !vision.empty())
            user << "# Design Vision\n" << fitText(vision, docRoom, asksAll ? "@brief/vision.md" : "") << "\n\n";
        user << "# Polish Context\n"
             << "- Polish level: `" << polish.name << "` (round " << (settled.round + 1) << " of " << rounds << (wantFinalAudit ? ", final closing audit" : "") << ")\n"
             << "- Rebuild permission: " << (polish.allowRebuild ? "ENABLED (`rebuild` allowed for weak/primitive components)" : "tweak preferred") << "\n";
        if (!settled.craftScores.empty()) {
            user << "- Previous round CRAFT_SCORE history:";
            for (std::size_t i = 0; i < settled.craftScores.size(); ++i)
                user << (i == 0 ? " " : " -> ") << settled.craftScores[i] << "/10";
            user << "\n";
        }
        const std::vector<RegisteredFinding> targeted = targetedFindings(settled);
        if (!targeted.empty()) {   // with what they became: told of the old fault alone, a critic says it again (calc-haiku-full-25: five said again, three of them put right)
            user << "\n# Targeted Findings (worked on since: look at each as it is now)\n";
            std::set<std::string> nodes;
            for (std::size_t i = 0; i < targeted.size(); ++i) {
                user << "- T" << i + 1 << " `" << targeted[i].node << "`: " << targeted[i].text << "\n";
                nodes.insert(targeted[i].node);
            }
            std::string sourceReadPath;
            if (asksAll) {
                std::vector<std::string> files;
                for (const WorkItem& it : plan->items)
                    if (workOf(it) != Work::tests && nodes.contains(it.id))
                        for (const std::string& f : it.files)
                            if (!files::slurp(project / f).empty() && !std::ranges::contains(files, f)) files.push_back(f);
                sourceReadPath = files.size() == 1 ? files.front() : "<file>";
            }
            user << "\n# The Source Of Those Nodes As It Is Now\n" << fitText(sourceNow(*plan, project, nodes), windowRoom(engine->contextTokens, 5), sourceReadPath) << "\n";
        }
        user << "\n# Module Ownership Map (valid target `node_id` values)\n" << moduleOwnershipTable(*plan) << "\n";
        const std::string driveText = readArtefact(sandbox, artefact::drive, {}), measureText = files::slurp(project / "measure.json");
        if (!driveText.empty())
            user << "# Drive Telemetry (drive.txt)\n" << fitText(driveText, docRoom, asksAll ? "@drive/drive.txt" : "") << "\n\n";
        if (!measureText.empty())
            user << "# Quantitative Scene Measurements (measure.json)\n" << fitText(measureText, docRoom, asksAll ? "measure.json" : "") << "\n\n";
        std::vector<std::string> uris;
        if (!engine->vision) {
            const std::vector<std::string> imgNames = collectDriveImageNames(project);
            user << "# Attached Rendered Screenshots\nNone — this engine cannot see pictures (vision=0); judge from telemetry, measurements, source, and backlog.\n";
            if (!imgNames.empty()) {
                user << "Screenshots captured on disk (not attached):\n";
                for (const std::string& name : imgNames)
                    user << "- `" << name << "`: " << shotMoment(name, "product") << "\n";
            }
            user << "\n";
        } else if (const auto imgs = collectDriveImages(project); !imgs.empty()) {
            user << "# Attached Rendered Screenshots (" << imgs.size() << ")\n";
            for (std::size_t i = 0; i < imgs.size(); ++i) {
                user << "- Image " << (i + 1) << ": `" << imgs[i].first << "`: " << shotMoment(imgs[i].first, "product") << "\n";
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

        user << withdrawnSection(sandbox);

        agent::ModelCalls model(sandbox, "enhancer");
        std::optional<agent::ContextDesk> desk;
        std::string systemPrompt = system;
        if (asksAll) {
            desk.emplace(agent::ContextScope::open(sandbox, &*plan, {agent::ContextRole::craftCritic, {}, settled.round + 1, engine->vision}),
                         *model.store(), model.storeDir());
            systemPrompt += "\n" + agent::howToAsk(desk->scope());
        }
        std::vector<ChatMessage> msgs{
            {"system", std::move(systemPrompt)},
            {"user", user.str(), std::move(uris)},
        };
        ProjectTexts ownFiles;
        if (!measureText.empty()) ownFiles["measure.json"] = measureText;
        const std::string tag = wantFinalAudit ? "final-audit" : ("r" + std::to_string(settled.round + 1));
        const auto budgetOf = [&](const std::vector<ChatMessage>& m) { return longReplyBudget(*engine, m, runCap, 2048).tokens; };
        const agent::ModelCall critiqueCall{"call/enhancer/critique/" + tag, "craft critic " + tag, "craft-critic", tag, "reviewer", settled.round + 1, 1};
        std::expected<ChatResult, std::string> reply;
        if (desk) {
            agent::ContextCall asked{
                .engine = *engine,
                .call = critiqueCall,
                .timeoutSec = std::min(timeoutSec, 240),
                .limit = budgetOf,
                .reply = 2048,
                .then = "Now give your craft critique.",
                .answers = [](std::string_view text) { return text.contains("POLISH_VERDICT:") || text.contains("CRAFT_SCORE:"); },
                .holdsPass = [](std::string_view text) {
                    const CraftCritique parsed = parseCraftCritique(text);
                    return parsed.judged && parsed.converged;
                },
            };
            asked.own = &ownFiles;
            reply = agent::askWithContext(model, &*desk, msgs, asked);
        } else {
            reply = model.ask(*engine, msgs, critiqueCall, budgetOf(msgs), std::min(timeoutSec, 240));
        }
        if (agent::providerStopped()) return 2;
        // A critique that judged nothing leaves the product unexamined: a fault of the harness, on record where its faults are (calc-haiku-full-12 to 14: every
        // call failed for want of a completion engine, and only standard error said so).
        const auto uncritiqued = [&](const std::string& why) {
            std::println(stderr, "enhance: craft critique ({}) skipped: {}", tag, why);
            (void)recordDropped(sandbox, "craft-critic", "call/enhancer/critique/" + tag, "craft critique", "the product was not critiqued: " + why);
        };
        if (reply) {
            AcceptedWork accepted;
            for (const WorkItem& item : plan->items) accepted[item.id] = acceptedTexts(sandbox, item.id);
            CraftCritique critique = parseCraftCritique(reply->content, &*plan, accepted);
            if (!verdictStands(reply->finishReason, critique.converged)) critique.judged = critique.converged = false;   // its findings stand as notes
            checkRepeats(critique, targeted, sourceNow(*plan, project, {}) + driveText + "\n" + measureText);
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
    if (const auto saved = saveEnhancement(sandbox, next, "enhance"); !saved) { std::println(stderr, "enhance: {}", saved.error()); return 1; }
    if (std::error_code ec; fs::exists(sandbox / "report.md", ec))
        files::writeFile(sandbox / "report.md", withEnhancementSection(files::slurp(sandbox / "report.md"), next));
    std::println("enhance: {} registered, {} node(s) to improve (round {} of {}, polish {})",
                 next.registered.size(), next.pending.size(), next.round, rounds, polish.name);
    return 0;
}

}  // namespace sub0squad
