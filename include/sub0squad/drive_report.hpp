#pragma once
/// @file drive_report.hpp
/// What a drive's report (`drive.txt`, written by the Node runner's drive of a page and by window_drive.cpp of a window) says was seen: the one reading of that text. The entry node's gate, the
/// integrator and the validator each act on what is theirs; none of them takes a drive that did not check the page for one that found nothing wrong.

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace sub0squad {

/// One thing the drive says is wrong with the delivered product.
struct DriveDefect
{
    enum class Kind { runtimeErrors, lowResolution, obscured, blankCanvas, deadModules, failedCheck, measured, neverChanged };
    Kind kind = Kind::runtimeErrors;
    std::string text;       ///< the sentence the worker or the report is given
    int count = 0;          ///< the number of errors (`runtimeErrors`)
};

/// A journey of the project checks that was run.
struct DrivenJourney
{
    std::string id;
    std::vector<std::string> covers;   ///< the observables it names (`o1`)
    bool passed = false;
    std::string did, held;             ///< of one that passed: its actions, and what then held; empty when the report does not say
    bool lookedAtPage = false;         ///< whether anything about the page itself was among what held
    bool scripted = false;             ///< a step of it ran script (`eval`), which no person can: what it shows is a claim only
};

struct DriveReading
{
    std::string opened;                    ///< the file and how it was opened: `standalone.html (file:)`
    std::string notChecked;                ///< why the page was not checked, or not to its end; "" when it was, and when there was no drive
    bool driven = false;                   ///< there is a report at all: a kit without a page has none
    std::vector<DriveDefect> defects;      ///< in a fixed order; a drive that stopped part-way has those of the journeys it ran
    std::vector<DrivenJourney> journeys;   ///< in the order they were run

    /// `PASS`, `FAIL`, `NOT CHECKED` or `no drive`: PASS only of a page that was checked to its end with nothing found wrong.
    [[nodiscard]] std::string_view verdict() const;
};
[[nodiscard]] DriveReading readDrive(const std::string& driven);

/// The lines of a report that tell of the same screenshots, in the report's order.
struct ShotLines
{
    std::vector<std::string> shots;   ///< their file names; a journey's line is about the screenshot it ends with, and what is about no journey or view about `drive.png`
    std::string text;
};
[[nodiscard]] std::vector<ShotLines> linesByShot(const std::string& driven);

/// A failed journey that typed what its field does not take (a comma into a number field): the check's fault, which no repair of the product is asked for.
[[nodiscard]] bool typesWhatNoFieldHolds(const DriveDefect& defect);

/// One row for each observable of the design (`o1` is the first) with what the drive saw of it: shown (a journey that names it passed, with what that journey
/// did and what then held), claimed (it passed and checked nothing on the page, or only that something is on it while the observable is about more), failed, or
/// not exercised. Naming an observable is the journey's own claim, so
/// the evidence is beside it for the reader to judge. `moduleTests`, (module, what its test file did), follows the table: no test is matched to one observable.
[[nodiscard]] std::string observableTable(const std::vector<std::string>& observables, const DriveReading& drive,
                                          const std::vector<std::pair<std::string, std::string>>& moduleTests = {});

}  // namespace sub0squad
