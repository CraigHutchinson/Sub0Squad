#pragma once
/// @file briefing.hpp
/// The harness-expert's output: a compact briefing that collates what a decider (the owner, an architect or project-manager model, or a frontier
/// model reached by a file handoff) needs to decide quickly: the situation, the node's card, how the harness behaves here, the evidence, what
/// was already tried, the overseer's analysis and the choices. Markdown, written next to the node's files and shown in the portal.

#include "sub0squad/review.hpp"

#include <string>
#include <vector>

namespace sub0squad {

struct BriefingInput
{
    std::string workflow, request, kind, title;     ///< ids and what is being asked
    std::string task;                                ///< the owner's words
    std::string item, work, itemTitle, goal;   ///< `work`: the old word for the node's work kind (tester, developer, integrator)
    std::vector<std::string> files;
    std::string contract;
    std::vector<std::string> acceptance;
    std::string harnessFacts;                        ///< how the harness behaves (scaffold, stubs, gates, thresholds, formats)
    std::vector<std::string> gates;                  ///< recent gate outputs, oldest first
    std::string agentNote;
    std::string lastConversation;                    ///< the tail of the node's latest conversation trace (what the worker was last sent and answered)
    std::vector<std::string> history;                ///< what the ladder did, one line per decision
    std::string triage, analysis;                    ///< the overseer's verdict
    std::vector<std::string> options;
};

[[nodiscard]] std::string buildBriefing(const BriefingInput& in);

/// What an author is told at the start of the pass after a review (docs/architecture/loop-core.md section 4.2): the findings the reviewer proposed to take now, most
/// valuable first, each with the question it answers, what it traces to and where it was found. "" when the review has none. The text is one block the executors
/// append after their gate text; it names the reviewer's findings only, never the review's other fields.
[[nodiscard]] std::string findingsGuidance(const Review& review);

}  // namespace sub0squad
