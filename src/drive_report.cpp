#include "sub0squad/drive_report.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <format>
#include <regex>
#include <sstream>

namespace sub0squad {

namespace {

constexpr std::string_view kOpened = "drive: opened ", kNotChecked = "drive: not checked: ", kErrors = "drive: errors: ", kCheck = "check ", kDid = "  did: ",
                           kHeld = "  held: ", kScripted = "  scripted: ", kNothingHeld = "nothing on the page was checked";

/// `check ID [o1,o2]: PASS` or `...: FAIL (why)`; false for a line that is no journey's result.
[[nodiscard]] bool readJourney(const std::string& line, DrivenJourney& out)
{
    if (!line.starts_with(kCheck)) return false;
    const auto end = line.find(": ");
    if (end == std::string::npos) return false;
    const std::string_view result = std::string_view{line}.substr(end + 2);
    out.passed = result.starts_with("PASS");
    if (!out.passed && !result.starts_with("FAIL")) return false;
    const std::string name = line.substr(kCheck.size(), end - kCheck.size());
    const auto open = name.find(" [");
    out.id = name.substr(0, open);
    if (open != std::string::npos && name.ends_with(']')) {
        std::istringstream ids(name.substr(open + 2, name.size() - open - 3));
        for (std::string id; std::getline(ids, id, ',');) out.covers.push_back(id);
    }
    return true;
}

[[nodiscard]] std::vector<DriveDefect> defectsOf(const std::string& driven)
{
    using Kind = DriveDefect::Kind;
    std::vector<DriveDefect> found;
    const auto has = [&](std::string_view mark) { return driven.contains(mark); };
    if (const auto pos = driven.find(kErrors); pos != std::string::npos)
        if (const int errors = std::atoi(driven.c_str() + pos + kErrors.size()); errors > 0)
            found.push_back({Kind::runtimeErrors, std::format("{} runtime error(s)", errors), errors});
    const bool hasProjectChecks = has("\ncheck ") || driven.starts_with(kCheck);
    if (has("WARNING: low-resolution"))
        found.push_back({Kind::lowResolution, "visible <canvas> rendered at low backing-buffer resolution relative to CSS layout"});
    if (!hasProjectChecks && has("WARNING: canvas obscured"))
        found.push_back({Kind::obscured, "visible <canvas> remains obscured by an interactive overlay after clicking start/mode buttons"});
    if (has("WARNING: canvas blank/monochrome"))
        found.push_back({Kind::blankCanvas, "visible <canvas> rendered blank/monochrome (no multi-colour scene geometry)"});
    if (const auto pos = driven.find("WARNING: unreachable/dead modules: "); pos != std::string::npos)
        found.push_back({Kind::deadModules, driven.substr(pos, driven.find('\n', pos) - pos) +
                                            " (the page must load them, with a module script and imports, whatever a card says; code copied into the page does not count, nor does use by tests)"});
    std::istringstream lines(driven);
    for (std::string line; std::getline(lines, line);) {
        if (line.starts_with(kCheck) && line.contains(": FAIL")) found.push_back({Kind::failedCheck, "project check failed: " + line});
        if (line.starts_with("measured major: ")) found.push_back({Kind::measured, line});
    }
    if (has(": never changed") && !has(": changed") && has("domChanged: false"))
        found.push_back({Kind::neverChanged, "interactive page remained completely static (no post-start canvas pixel change and no DOM text change after driving buttons/keys)"});
    return found;
}

/// `text` as one cell of a table.
[[nodiscard]] std::string cell(std::string_view text)
{
    std::string out;
    for (const char c : text) {
        if (c == '|') out += '\\';
        out += c == '\n' ? ' ' : c;
    }
    return out;
}

/// Whether all that `held` says of the page is that things are on it or off it. A fact ends at a comma outside quoted text.
[[nodiscard]] bool visibilityOnly(std::string_view held)
{
    static constexpr std::string_view kOther[] = {"new errors: ", "nothing matches ", "no canvas is "};   // what the drive adds that no element was looked at for
    bool quoted = false;
    std::size_t from = 0;
    for (std::size_t i = 0; i <= held.size(); ++i) {
        if (i < held.size() && held[i] == '\\' && quoted) { ++i; continue; }
        if (i < held.size() && held[i] == '"') quoted = !quoted;
        if (i < held.size() && (quoted || !held.substr(i).starts_with(", "))) continue;
        const std::string_view fact = held.substr(from, i - from);
        from = i + 2;
        const bool other = std::ranges::any_of(kOther, [&](std::string_view start) { return fact.starts_with(start); }) || fact.ends_with(" was asked for no text");
        if (!other && !fact.ends_with(" is shown") && !fact.ends_with(" is hidden") && !fact.ends_with(" was removed")) return false;
    }
    return true;
}

/// Whether an observable is about what is there to be seen, not about what it says or does: "shows" tells of a value more often than of a thing.
[[nodiscard]] bool aboutVisibility(const std::string& observable)
{
    static const std::regex words(R"(\b(?:visible|invisible|hidden|hides?|shown|displayed|appears?|disappears?|present|opens?|closes?|dismissed|on screen|exists?)\b)", std::regex::icase);
    return std::regex_search(observable, words);
}

/// What the drive saw of the observable `id`, which reads `observable`.
[[nodiscard]] std::string seenOf(const std::string& id, const std::string& observable, const DriveReading& drive)
{
    std::string failed, shown, claimed;
    const auto add = [](std::string& to, const std::string& one) { to += (to.empty() ? "" : "; ") + one; };
    for (const DrivenJourney& j : drive.journeys) {
        if (!std::ranges::contains(j.covers, id)) continue;
        const std::string name = "`" + j.id + "`";
        if (!j.passed) add(failed, name);
        else if (j.scripted) add(claimed, std::format("{} (it put input in by `eval`, not by typing or clicking; did: {}; held: {})", name, j.did, j.held));
        else if (j.lookedAtPage && visibilityOnly(j.held) && !aboutVisibility(observable)) add(claimed, std::format("{} (only visibility was checked; did: {}; held: {})", name, j.did, j.held));
        else if (j.lookedAtPage) add(shown, std::format("{} (did: {}; held: {})", name, j.did, j.held));
        else if (j.held.empty()) add(claimed, name + " (the report does not say what it did)");
        else add(claimed, std::format("{} (did: {}; {})", name, j.did, j.held));
    }
    if (!failed.empty()) return "failed in " + failed;
    if (!shown.empty()) return "shown by " + shown;
    return claimed.empty() ? "not exercised" : "claimed by " + claimed;
}

}  // namespace

bool typesWhatNoFieldHolds(const DriveDefect& defect)
{
    // The drive's own words (`typeInto`, and the window driver's); "did not take the focus" is another matter and may well be the product's.
    return defect.kind == DriveDefect::Kind::failedCheck && defect.text.contains(" did not take \"");
}

std::vector<ShotLines> linesByShot(const std::string& driven)
{
    constexpr std::string_view kViews = "views: ", kControls = "controls ";
    static const std::regex kShot{R"([A-Za-z0-9_.-]+\.png)"};
    const std::vector<std::string> whole{"drive.png"};
    std::vector<ShotLines> out;
    std::istringstream in(driven);
    for (std::string line; std::getline(in, line);) {
        DrivenJourney journey;
        std::vector<std::string> shots;
        if (line.starts_with(kViews)) shots.assign(std::sregex_token_iterator{line.begin(), line.end(), kShot}, {});
        else if (readJourney(line, journey)) {
            for (char& c : journey.id) if (std::isalnum(static_cast<unsigned char>(c)) == 0 && c != '_' && c != '-') c = '-';   // as the drive names its file
            shots = {"drive-" + journey.id + ".png"};
        } else if (!out.empty() && (line.starts_with(' ') || line.starts_with(kControls))) shots = out.back().shots;   // more of the line before it
        if (shots.empty()) shots = whole;
        if (out.empty() || out.back().shots != shots) out.push_back({std::move(shots), {}});
        out.back().text += line + "\n";
    }
    return out;
}

std::string_view DriveReading::verdict() const
{
    if (!driven) return "no drive";
    if (!defects.empty()) return "FAIL";
    return notChecked.empty() ? "PASS" : "NOT CHECKED";
}

DriveReading readDrive(const std::string& driven)
{
    DriveReading out;
    if (driven.empty()) return out;
    out.driven = true;
    bool finished = false;
    std::string own;   // the drive's own lines: what it says about a journey quotes the page and the checks, and is no finding
    std::istringstream lines(driven);
    for (std::string line; std::getline(lines, line);) {
        if (line.starts_with("  ")) {
            if (out.journeys.empty()) continue;
            DrivenJourney& last = out.journeys.back();
            if (line.starts_with(kScripted)) last.scripted = true;
            else if (line.starts_with(kDid)) last.did = line.substr(kDid.size());
            else if (line.starts_with(kHeld)) {
                last.held = line.substr(kHeld.size());
                last.lookedAtPage = !last.held.starts_with(kNothingHeld);
            }
            continue;
        }
        own += line + "\n";
        if (line.starts_with(kOpened)) out.opened = line.substr(kOpened.size());
        else if (line.starts_with(kNotChecked)) out.notChecked = line.substr(kNotChecked.size());
        else if (line.starts_with(kErrors)) finished = true;
        else if (DrivenJourney journey; readJourney(line, journey)) out.journeys.push_back(std::move(journey));
    }
    if (!finished && out.notChecked.empty()) out.notChecked = "its report ends before its result";
    out.defects = defectsOf(own);
    return out;
}

std::string observableTable(const std::vector<std::string>& observables, const DriveReading& drive, const std::vector<std::pair<std::string, std::string>>& moduleTests)
{
    if (observables.empty()) return {};
    std::string out = "## Observables\n\n";
    if (!drive.opened.empty()) out += "The drive opened " + drive.opened + ". ";
    out += "A journey names the observables it is for; what it did and what then held is beside each.\n\n| id | observable | by the drive |\n|---|---|---|\n";
    for (std::size_t i = 0; i < observables.size(); ++i) {
        const std::string id = "o" + std::to_string(i + 1);
        out += std::format("| {} | {} | {} |\n", id, cell(observables[i]), cell(seenOf(id, observables[i], drive)));
    }
    if (!moduleTests.empty()) {
        out += "\nThe modules' own test files, run whole on the product as delivered (no test is matched to one observable):\n\n";
        for (const auto& [module, reading] : moduleTests) out += std::format("- {}: {}\n", module, reading);
    }
    return out + "\n";
}

}  // namespace sub0squad
