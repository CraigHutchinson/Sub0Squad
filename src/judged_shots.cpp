#include "sub0squad/judged_shots.hpp"

#include "file_util.hpp"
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

JudgedShots::JudgedShots(std::filesystem::path file) : file_(std::move(file))
{
    std::istringstream in(files::slurp(file_));   // `<key>[,<key>..] TAB <finding, or nothing>`
    for (std::string line; std::getline(in, line);) {
        const auto tab = line.find('\t');
        if (tab == std::string::npos) continue;
        Said one{{}, line.substr(tab + 1)};
        std::istringstream keys(line.substr(0, tab));
        for (std::string key; std::getline(keys, key, ',');) one.shots.insert(key);
        said_.push_back(std::move(one));
    }
}

std::vector<const JudgedShots::Said*> JudgedShots::holding(const std::vector<DriveShot>& shown) const
{
    const std::set<std::string> now = keysOf(shown);
    std::vector<const Said*> out;
    for (const Said& one : said_)
        if (std::ranges::includes(now, one.shots)) out.push_back(&one);
    return out;
}

std::vector<DriveShot> JudgedShots::unjudged(const std::vector<DriveShot>& shown) const
{
    const std::set<std::string> now = keysOf(shown);
    std::vector<DriveShot> out;
    for (const DriveShot& shot : shown) {
        bool judged = false, lapsed = false;
        for (const Said& one : said_)
            if (one.shots.contains(shot.key)) (std::ranges::includes(now, one.shots) ? judged : lapsed) = true;
        if (!judged || lapsed) out.push_back(shot);
    }
    return out;
}

namespace {
[[nodiscard]] std::filesystem::path withdrawnFile(const std::filesystem::path& sandbox) { return sandbox / "validator" / "withdrawn-findings"; }
}  // namespace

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
    std::string gone;
    std::istringstream lines{std::string{before}};
    for (std::string line; std::getline(lines, line);)
        if (!line.empty() && !still.contains(shotOf(line))) gone += line + "\n";
    if (gone.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(withdrawnFile(sandbox).parent_path(), ec);
    files::writeFile(withdrawnFile(sandbox), files::slurp(withdrawnFile(sandbox)) + gone + "Answered: " + std::string{reason} + "\n\n");
}

std::string withdrawnSection(const std::filesystem::path& sandbox)
{
    const std::string held = files::slurp(withdrawnFile(sandbox));
    if (held.empty()) return {};
    return "# Findings Withdrawn On Dispute\nA review dropped these after the answer under them. Raise one again only if what you see shows that answer wrong.\n" + held;
}

std::vector<DriveShot> JudgedShots::found(const std::vector<DriveShot>& shown) const
{
    std::set<std::string> about;
    for (const Said* one : holding(shown))
        if (!one->finding.empty()) about.insert(one->shots.begin(), one->shots.end());
    std::vector<DriveShot> out;
    for (const DriveShot& shot : shown)
        if (about.contains(shot.key)) out.push_back(shot);
    return out;
}

void JudgedShots::judge(const std::vector<DriveShot>& sent, const VisualReading& reading)
{
    const std::set<std::string> now = keysOf(sent);
    for (Said& one : said_) std::erase_if(one.shots, [&](const std::string& key) { return now.contains(key); });   // it still holds of the others it was said of
    std::erase_if(said_, [](const Said& one) { return one.shots.empty(); });

    for (const std::string& key : now) said_.push_back({{key}, {}});
    std::istringstream lines(reading.findings);
    for (std::string line; std::getline(lines, line);) {
        if (line.empty()) continue;
        bool named = false;
        for (const DriveShot& shot : sent)
            if (names(shotField(line), shot.file)) {
                said_.push_back({{shot.key}, line});
                named = true;
            }
        if (!named) said_.push_back({now, line});
    }
    if (!reading.passed && !fails(reading.findings)) said_.push_back({now, "- VISUAL_FINDING | major | all | the review failed these screenshots and named no major defect"});

    std::string held;
    for (const Said& one : said_) {
        std::string keys;
        for (const std::string& key : one.shots) keys += (keys.empty() ? "" : ",") + key;
        held += keys + "\t" + one.finding + "\n";
    }
    std::error_code ec;
    std::filesystem::create_directories(file_.parent_path(), ec);
    files::writeFile(file_, held);
}

VisualReading JudgedShots::standing(const std::vector<DriveShot>& shown) const
{
    VisualReading out;
    out.judged = unjudged(shown).empty();
    std::set<std::string> given;   // a finding on two screenshots is one finding
    for (const Said* one : holding(shown))
        if (!one->finding.empty() && given.insert(one->finding).second) out.findings += one->finding + "\n";
    out.severityScore = visualSeverityScore(out.findings);
    out.passed = out.severityScore == 0;
    return out;
}

}  // namespace sub0squad
