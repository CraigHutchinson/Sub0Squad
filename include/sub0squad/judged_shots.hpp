#pragma once
/// @file judged_shots.hpp
/// What the visual reviews of a run said of each screenshot, kept with the run. A drive shoots every journey again, and most of the pages it shoots are as the last
/// review judged them: a second opinion on such a page costs its pictures and is noise. So a screenshot is judged once as it is, by its pixels, what the drive
/// says of it and what it is held to, and again only when one of those changes or its finding is disputed.
/// A finding a dispute withdraws is kept with why, for whoever would raise it again (`withdrawnSection`).

#include "sub0squad/validator.hpp"

#include <filesystem>
#include <set>
#include <string>
#include <vector>

namespace sub0squad {

/// A screenshot of a drive as its reviewer is given it.
struct DriveShot
{
    std::string file, image;   ///< its name and its data URI
    std::string key;           ///< the content id of both, of what the drive says of it (`linesByShot`) and of what it is judged by
};
/// The screenshots of `project` (`collectDriveImages`), taken by the drive whose report is `driven`; `judgedBy` is all a reviewer holds each of them to.
[[nodiscard]] std::vector<DriveShot> driveShots(const std::filesystem::path& project, const std::string& driven, const std::string& judgedBy);

/// Keeps, in the run at `sandbox`, those findings of `before` (`VISUAL_FINDING` lines) whose screenshot `after`, the review of them in dispute, says nothing of
/// any more, with `reason`, what was answered to them.
void keepWithdrawn(const std::filesystem::path& sandbox, std::string_view before, std::string_view after, std::string_view reason);
/// What a turn that could raise them again is told of the findings the run's disputes withdrew; "" when none was.
[[nodiscard]] std::string withdrawnSection(const std::filesystem::path& sandbox);

class JudgedShots
{
public:
    /// What `file` holds of earlier reviews; it is written again after each `judge`.
    explicit JudgedShots(std::filesystem::path file);

    /// Those of `shown` that no review has judged as they are now.
    [[nodiscard]] std::vector<DriveShot> unjudged(const std::vector<DriveShot>& shown) const;
    /// Those of `shown` that a finding is about, whether or not it fails the verdict: what a dispute is judged on again.
    [[nodiscard]] std::vector<DriveShot> found(const std::vector<DriveShot>& shown) const;
    /// Takes in a review that was given `sent` and judged them (`VisualReading::judged`): what earlier ones said of these is replaced.
    void judge(const std::vector<DriveShot>& sent, const VisualReading& said);
    /// What stands of `shown`, as one review of them all would have said it.
    [[nodiscard]] VisualReading standing(const std::vector<DriveShot>& shown) const;

private:
    /// One thing said of `shots` (keys), together: a finding that names no screenshot of its review is about all of them, and holds while all are shown.
    /// `finding` is empty for a screenshot that was judged.
    struct Said
    {
        std::set<std::string> shots;
        std::string finding;
    };
    [[nodiscard]] std::vector<const Said*> holding(const std::vector<DriveShot>& shown) const;

    std::filesystem::path file_;
    std::vector<Said> said_;
};

}  // namespace sub0squad
