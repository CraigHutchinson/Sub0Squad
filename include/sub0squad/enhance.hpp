#pragma once
/// @file enhance.hpp
/// The enhancement stage (`enhance`): after the whole is validated, what reviewers proposed to keep for later (`register`) is taken up. The tool picks the
/// findings not yet taken, one guidance text per accepted node, and writes them to `<sandbox>/enhancement.json` (`enhancement-1`); the daemon re-opens those
/// nodes with that guidance, which also re-runs integration and validation. Each finding is taken once, so the rounds converge: a round that finds nothing new
/// ends the stage. No model is called here.

#include <cstddef>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace sub0squad {

/// A finding a reviewer registered, with the node that is to act on it: the node it was found on, or the owner of the files it needs (`findingOwner`), the
/// node it was found on then in `from`. `node` is empty when no node owns those files: it is reported, and no round takes it.
struct RegisteredFinding
{
    std::string node, key, text, anchor;
    int value = 1;
    std::string from{};
};

/// What `enhancement.json` holds: the rounds taken, every finding registered so far, the keys already taken up and the guidance still to apply.
struct Enhancement
{
    int round = 0;
    std::vector<RegisteredFinding> registered;
    std::set<std::string> taken;
    std::map<std::string, std::string> pending;   ///< node id to guidance
    std::set<std::string> latest;                 ///< the keys the latest round took
    std::set<std::string> rolledBack;             ///< taken keys whose round was taken back: not tried again, and reported as that

    [[nodiscard]] std::string toJson() const;
    /// An empty record when `text` is not one.
    [[nodiscard]] static Enhancement fromJson(const std::string& text);
};

/// The findings reviewers registered on the accepted nodes under `<sandbox>/nodes`, each once, the most valuable first; with the plan (`<sandbox>/plan.json`),
/// also each finding another node's files are needed for, whatever its reviewer proposed, registered for that node; and each concern a worker raised on an
/// accepted node (its passes' `concerns.md`), for the node whose file it names, else for the node it was raised on. So nothing a worker said is lost once its
/// node is accepted: the report lists it, and an enhancement round (none at scope `asked`) gives it to that node, one guidance line of at most half its room.
[[nodiscard]] std::vector<RegisteredFinding> registeredFindings(const std::filesystem::path& sandbox);

/// The next round after `previous`: guidance per node for the findings not yet taken whose value is at least `minValue`; nothing once `rounds` have been
/// taken. A node's guidance stays within `limit` characters (the retry guidance limit); what does not fit waits for a later round.
[[nodiscard]] Enhancement nextRound(const Enhancement& previous, const std::vector<RegisteredFinding>& found, int rounds, int minValue, std::size_t limit = 4000);

/// The report's section on enhancements: every registered finding and whether it was taken up. Replaces an earlier section of the same report.
[[nodiscard]] std::string withEnhancementSection(const std::string& report, const Enhancement& record);

/// The latest round was taken back (it did not integrate or validate): records that and says so in the report.
void noteEnhancementRolledBack(const std::filesystem::path& sandbox);

/// `sub0squad enhance --workflow-dir DIR [--rounds N] [--min-value N]`: exit 0 with `enhancement.json` written, 64 on usage error.
[[nodiscard]] int runEnhance(const std::vector<std::string>& args);

}  // namespace sub0squad
