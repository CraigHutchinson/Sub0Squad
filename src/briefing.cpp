#include "sub0squad/briefing.hpp"

#include <algorithm>

namespace sub0squad {

namespace {
std::string clip(const std::string& s, std::size_t n) { return s.size() <= n ? s : s.substr(0, n) + "\n[... cut]"; }
}  // namespace

std::string buildBriefing(const BriefingInput& in)
{
    std::string o = "# Briefing for " + in.request + ": " + in.title + "\n\n";
    o += "You are asked to decide about node `" + in.item + "` (" + in.work + ") of workflow `" + in.workflow + "`. Everything needed is below; nothing else is assumed.\n\n";
    o += "## The request from the owner\n\n" + in.task + "\n\n";
    o += "## The node\n\n**" + in.itemTitle + "**: " + in.goal + "\n\nFiles it must deliver:";
    for (const auto& f : in.files) o += " `" + f + "`";
    o += "\n\nContract:\n\n" + clip(in.contract, 2500) + "\n";
    if (!in.acceptance.empty()) { o += "\nAcceptance:\n"; for (const auto& a : in.acceptance) o += "- " + a + "\n"; }
    o += "\n## How the harness behaves here\n\n" + in.harnessFacts + "\n";
    o += "\n## Evidence (recent gate outputs, oldest first)\n\n";
    if (in.gates.empty()) o += "(none: the attempts never reached the gate)\n";
    for (std::size_t i = 0; i < in.gates.size(); ++i) o += "Attempt output " + std::to_string(i + 1) + " of " + std::to_string(in.gates.size()) + ":\n```\n" + clip(in.gates[i], 900) + "\n```\n";
    if (!in.agentNote.empty()) o += "\nWhat the worker reported:\n```\n" + clip(in.agentNote, 400) + "\n```\n";
    if (!in.lastConversation.empty()) o += "\n## What the worker last saw and answered (tail of its conversation)\n\n" + in.lastConversation + "\n";
    o += "\n## What was already tried\n\n";
    if (in.history.empty()) o += "(nothing recorded)\n";
    for (const auto& h : in.history) o += "- " + h + "\n";
    o += "\n## The overseer's analysis\n\nClass: **" + in.triage + "**. " + in.analysis + "\n";
    o += "\n## The choices\n\n";
    for (const auto& c : in.options) o += "- " + c + "\n";
    o += "- Give guidance in your own words: it becomes the feedback of the node's next attempt.\n- Change the requirement or the node's contract: say what, and which nodes it concerns.\n";
    return o;
}

std::string findingsGuidance(const Review& review)
{
    std::vector<const Finding*> now;
    for (const auto& f : review.findings)
        if (f.proposed == Disposition::now) now.push_back(&f);
    if (now.empty()) return {};
    std::ranges::stable_sort(now, [](const Finding* a, const Finding* b) { return a->value > b->value; });
    std::string out = "A reviewer read your last pass and found " + std::to_string(now.size()) + (now.size() == 1 ? " thing" : " things") +
                      " to fix in this one, the most valuable first. Fix these and change nothing else:\n";
    for (const Finding* f : now) {
        out += "- [" + std::string{toString(f->question)} + (f->trace.empty() ? "" : ", " + f->trace) + "] " + f->text;
        if (!f->anchor.empty()) out += " (at " + f->anchor + ")";
        out += "\n";
    }
    return out;
}

}  // namespace sub0squad
