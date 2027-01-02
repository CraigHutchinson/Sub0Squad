#include "sub0squad/judged_shots.hpp"

#include "sub0canvas/content_id.hpp"
#include "sub0squad/drive_report.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <utility>

namespace sub0squad {

namespace {

[[nodiscard]] std::set<std::string> keysOf(const std::vector<DriveShot>& shots)
{
    std::set<std::string> out;
    for (const DriveShot& shot : shots) out.insert(shot.key);
    return out;
}

/// Whether `text` gives the file name `file` as a whole word.
[[nodiscard]] bool names(std::string_view text, std::string_view file)
{
    const auto part = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '-' || c == '.'; };
    for (auto at = text.find(file); at != std::string_view::npos; at = text.find(file, at + 1))
        if (at == 0 || !part(text[at - 1])) return true;
    return false;
}

/// The screenshot field of a `VISUAL_FINDING | severity | screenshot | description` line.
[[nodiscard]] std::string_view shotField(std::string_view line)
{
    const auto severity = line.find('|'), from = severity == std::string_view::npos ? severity : line.find('|', severity + 1);
    return from == std::string_view::npos ? std::string_view{} : line.substr(from + 1, line.find('|', from + 1) - from - 1);
}

[[nodiscard]] bool fails(const std::string& findings) { return visualSeverityScore(findings) > 0; }

}  // namespace

std::vector<DriveShot> driveShots(const std::filesystem::path& project, const std::string& driven, const std::string& judgedBy)
{
    std::vector<DriveShot> out;
    const std::vector<ShotLines> report = linesByShot(driven);
    for (auto& [file, image] : collectDriveImages(project)) {
        std::string told;
        for (const ShotLines& lines : report)
            if (std::ranges::contains(lines.shots, file)) told += lines.text;
        const std::string key = sub0canvas::contentId(file + "\n" + told + "\n" + judgedBy + "\n" + image);
        out.push_back({std::move(file), std::move(image), key});
    }
    return out;
}

JudgedShots::JudgedShots(std::filesystem::path workflowDir) : workflowDir_(std::move(workflowDir))
{
    said_ = loadVisualJudgements(workflowDir_);
}

std::vector<const VisualShotRecord*> JudgedShots::holding(const std::vector<DriveShot>& shown) const
{
    const std::set<std::string> now = keysOf(shown);
    std::vector<const VisualShotRecord*> out;
    for (const VisualShotRecord& one : said_)
        if (std::ranges::includes(now, one.shots)) out.push_back(&one);
    return out;
}

std::vector<DriveShot> JudgedShots::unjudged(const std::vector<DriveShot>& shown) const
{
    const std::set<std::string> now = keysOf(shown);
    std::vector<DriveShot> out;
    for (const DriveShot& shot : shown) {
        bool judged = false, lapsed = false;
        for (const VisualShotRecord& one : said_)
            if (one.shots.contains(shot.key)) (std::ranges::includes(now, one.shots) ? judged : lapsed) = true;
        if (!judged || lapsed) out.push_back(shot);
    }
    return out;
}

void keepWithdrawn(const std::filesystem::path& sandbox, std::string_view before, std::string_view after, std::string_view reason)
{
    const auto shotOf = [](std::string_view line) {
        std::string_view shot = shotField(line);
        const auto from = shot.find_first_not_of(" `"), to = shot.find_last_not_of(" `");
        return from == std::string_view::npos ? std::string_view{} : shot.substr(from, to - from + 1);
    };
    std::set<std::string, std::less<>> still;
    std::istringstream kept{std::string{after}};
    for (std::string line; std::getline(kept, line);) still.emplace(shotOf(line));
    std::istringstream lines{std::string{before}};
    for (std::string line; std::getline(lines, line);)
        if (!line.empty() && !still.contains(shotOf(line))) (void)recordWithdrawnVisual(sandbox, line, reason);
}

std::string withdrawnSection(const std::filesystem::path& sandbox)
{
    const std::vector<WithdrawnVisual> held = withdrawnVisualFindings(sandbox);
    if (held.empty()) return {};
    std::string out = "# Findings Withdrawn On Dispute\nA review dropped these after the answer under them. Raise one again only if what you see shows that answer wrong.\n";
    for (const WithdrawnVisual& w : held) out += w.line + "\nAnswered: " + w.reason + "\n\n";
    return out;
}

std::vector<DriveShot> JudgedShots::found(const std::vector<DriveShot>& shown) const
{
    std::set<std::string> about;
    for (const VisualShotRecord* one : holding(shown))
        if (!one->finding.empty()) about.insert(one->shots.begin(), one->shots.end());
    std::vector<DriveShot> out;
    for (const DriveShot& shot : shown)
        if (about.contains(shot.key)) out.push_back(shot);
    return out;
}

void JudgedShots::judge(const std::vector<DriveShot>& sent, const VisualReading& reading)
{
    const std::set<std::string> now = keysOf(sent);
    std::vector<ShotRef> refs;
    refs.reserve(sent.size());
    for (const DriveShot& shot : sent) refs.push_back({shot.file, shot.key});

    std::vector<VisualShotRecord> newFindings;
    std::istringstream lines(reading.findings);
    for (std::string line; std::getline(lines, line);) {
        if (line.empty()) continue;
        bool named = false;
        for (const DriveShot& shot : sent)
            if (names(shotField(line), shot.file)) {
                newFindings.push_back({{shot.key}, line});
                named = true;
            }
        if (!named && !now.empty()) newFindings.push_back({now, line});
    }
    if (!reading.passed && !fails(reading.findings) && !now.empty())
        newFindings.push_back({now, "- VISUAL_FINDING | major | all | the review failed these screenshots and named no major defect"});

    if (!workflowDir_.empty() && !refs.empty()) {
        if (const auto ok = recordVisualJudgement(workflowDir_, refs, newFindings); ok) {
            said_ = loadVisualJudgements(workflowDir_);
            return;
        }
    }

    for (VisualShotRecord& one : said_) std::erase_if(one.shots, [&](const std::string& key) { return now.contains(key); });   // it still holds of the others it was said of
    std::erase_if(said_, [](const VisualShotRecord& one) { return one.shots.empty(); });
    for (const std::string& key : now) said_.push_back({{key}, {}});
    for (VisualShotRecord& f : newFindings) said_.push_back(std::move(f));
}

VisualReading JudgedShots::standing(const std::vector<DriveShot>& shown) const
{
    VisualReading out;
    out.judged = unjudged(shown).empty();
    std::set<std::string> given;   // a finding on two screenshots is one finding
    for (const VisualShotRecord* one : holding(shown))
        if (!one->finding.empty() && given.insert(one->finding).second) out.findings += one->finding + "\n";
    out.severityScore = visualSeverityScore(out.findings);
    out.passed = out.severityScore == 0;
    return out;
}

}  // namespace sub0squad
