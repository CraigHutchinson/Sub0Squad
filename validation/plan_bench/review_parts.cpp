// The requests a kept review request becomes on another engine profile, without a model: what `step=` or `ctx=` does to a real plan, and the inputs of an A/B
// with review_bench.py (`--parts`).
//
//   review_parts INPUT.txt ENGINE [OUTDIR]     e.g. review_parts review/combat-1.input.txt "plan=http://127.0.0.1:1/v1,model=claude-haiku-5-5,ctx=200000,step=60000,cpt=2.6"
//
// INPUT is the user message of a review of one whole plan (a review/ case, or one kept in model-calls.ndjson). The parts are made by the planner's own
// `reviewParts`; `cpt=` states the characters per token, since no server is asked. OUTDIR gets <case>.partNN.input.txt.
#include "file_util.hpp"
#include "planner_impl.hpp"
#include "sub0squad/prompts.hpp"

#include <algorithm>
#include <filesystem>
#include <format>
#include <print>
#include <string>
#include <vector>

using namespace sub0squad;
namespace fs = std::filesystem;

int main(int argc, char** argv)
{
    const std::vector<std::string> args(argv + 1, argv + argc);
    if (args.size() < 2) { std::println(stderr, "usage: review_parts INPUT.txt ENGINE [OUTDIR]"); return 2; }
    const std::string text = files::slurp(args[0]);
    const auto engine = EngineProfile::parse(args[1]);
    if (!engine) { std::println(stderr, "{}", engine.error()); return 2; }

    const std::string planTitle = "\n# Candidate Plan (plan-4)\n", designTitle = "\n# Module Design (design.md)\n";
    const std::size_t planTitleAt = text.find(planTitle);
    if (planTitleAt == std::string::npos) { std::println(stderr, "{} holds no candidate plan", args[0]); return 1; }
    const std::size_t planFrom = planTitleAt + planTitle.size(), planTo = std::min(text.find("\n# ", planFrom), text.size());   // no line of the JSON opens so
    const auto plan = Plan::read(text.substr(planFrom, planTo - planFrom));
    if (!plan) { std::println(stderr, "{}", plan.error()); return 1; }
    std::string before = text.substr(0, planTitleAt), design, between;   // the request and the brief, on each side of the design
    if (const std::size_t at = before.find(designTitle); at != std::string::npos) {
        const std::size_t from = at + designTitle.size(), to = std::min(before.find("\n# ", from), before.size());
        design = before.substr(from, to - from);
        between = before.substr(to);
        before.resize(at);
    }
    const std::string after = text.substr(planTo);

    const std::string system = renderPrompt("reviewer/plan-review-system") + "\n\n" + renderPrompt("reviewer/plan-fixed-names");
    const agent::TokenScale scale{engine->charsPerToken > 0 ? engine->charsPerToken : promptCharsPerToken(*engine), true};
    const planning::ReviewRoom room = planning::reviewRoom(*engine, system, scale);
    const auto parts = planning::reviewParts(*plan, design, nullptr, true, [&](const Plan& part, const std::string& shown, const std::vector<PlanFinding>*, const std::string& closing) {
        planning::ReviewText out{.user = before + (shown.empty() ? std::string{} : designTitle + shown) + between + planTitle + planning::planForJudges(part) + after + closing};
        room.measure(out, scale.tokens(out.user));
        return out;
    });
    if (!parts) { std::println(stderr, "{}", parts.error()); return 1; }
    const std::string stem = fs::path{args[0]}.filename().string(), name = stem.substr(0, stem.find(".input.txt"));
    const std::size_t fixed = scale.tokens(system);
    for (std::size_t i = 0; i < parts->size(); ++i) {
        const planning::ReviewText& one = (*parts)[i].text;
        std::println("{:<16} {:>7} tokens with the system prompt{}", (*parts)[i].name.empty() ? "whole" : (*parts)[i].name, one.tokens + fixed, one.overStep > 0 ? ", over the price step" : "");
        if (args.size() > 2 && !files::writeFile(fs::path{args[2]} / std::format("{}.part{:02}.input.txt", name, i + 1), one.user)) return 1;
    }
    return 0;
}
