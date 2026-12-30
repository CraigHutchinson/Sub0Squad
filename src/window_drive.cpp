#include "window_drive.hpp"

#include "project_checks.hpp"
#include "qt_install.hpp"
#include "sub0platform/file.hpp"
#include "window_drive_plugin.hpp"

#include <algorithm>
#include <format>
#include <set>
#include <sstream>

namespace sub0squad {

namespace {

namespace fs = std::filesystem;

/// What the drive did in one journey and what it saw, from the record.
struct Driven
{
    std::vector<std::string> fails, did, held, aside, notes, steps;
    std::string doing;         ///< the step it was at
    bool finished = false;
};

/// The record of one process (window_drive_plugin.hpp).
struct Record
{
    bool loaded = false, noWindow = false, silent = false, stays = false, ended = false, changed = false;
    std::string window, doing;
    int clicked = 0;
    std::vector<std::string> errors;
    std::vector<Driven> journeys;
};

[[nodiscard]] Record readRecord(const fs::path& file)
{
    Record r;
    std::istringstream lines(sub0platform::readFileText(file));
    for (std::string line; std::getline(lines, line);) {
        const auto space = line.find(' ');
        const std::string kind = line.substr(0, space), text = space == std::string::npos ? std::string{} : line.substr(space + 1);
        Driven* in = r.journeys.empty() || r.journeys.back().finished ? nullptr : &r.journeys.back();
        if (kind == "loaded") r.loaded = true;
        else if (kind == "nowindow") r.noWindow = true;
        else if (kind == "silent") r.silent = true;
        else if (kind == "stays") r.stays = true;
        else if (kind == "end") r.ended = true;
        else if (kind == "changed") r.changed = text == "true";
        else if (kind == "window") r.window = text;
        else if (kind == "clicked") ++r.clicked;
        else if (kind == "error") r.errors.push_back(text);
        else if (kind == "journey") r.journeys.emplace_back();
        else if (kind == "doing") (in ? in->doing : r.doing) = text;
        else if (!in) continue;
        else if (kind == "done") in->finished = true;
        else if (kind == "fail") in->fails.push_back(text);
        else if (kind == "did") in->did.push_back(text);
        else if (kind == "held") in->held.push_back(text);
        else if (kind == "aside") in->aside.push_back(text);
        else if (kind == "note") in->notes.push_back(text);
        else if (kind == "step") in->steps.push_back(text);
    }
    return r;
}

[[nodiscard]] std::string joined(const std::vector<std::string>& parts, std::string_view between)
{
    std::string out;
    for (const auto& part : parts) out += (out.empty() ? "" : std::string{between}) + part;
    return out;
}

/// The lines of the report for one journey.
[[nodiscard]] std::string journeyLines(const ProjectJourney& journey, const Driven& seen)
{
    std::string out = "check " + journey.id + (journey.covers.empty() ? "" : " [" + journey.covers + "]") + ": ";
    if (!seen.fails.empty()) {
        out += "FAIL (" + joined(seen.fails, "; ") + ")\n";
        for (const auto& note : seen.notes) out += "  note: " + note + "\n";
        for (std::size_t i = 0; i < seen.steps.size(); ++i) out += std::format("  step {}: {}\n", i + 1, seen.steps[i]);
        return out;
    }
    std::vector<std::string> held = seen.held;
    if (held.empty()) held.emplace_back("nothing on the page was checked");   // drive_report.cpp reads these words
    held.insert(held.end(), seen.aside.begin(), seen.aside.end());
    out += "PASS\n  did: " + (!seen.did.empty() ? joined(seen.did, ", ") : journey.fresh ? "nothing, the window as it opened" : "nothing after the journey before");
    out += "\n  held: " + joined(held, ", ") + "\n";
    for (const auto& note : seen.notes) out += "  note: " + note + "\n";
    return out;
}

/// What a sanitizer or the C library said as the program ended or went on, in brief.
[[nodiscard]] std::vector<std::string> saidWrong(const std::string& output)
{
    std::vector<std::string> found;
    std::istringstream lines(output);
    for (std::string line; std::getline(lines, line);)
        if (line.contains(": runtime error: ") || line.contains("ERROR: AddressSanitizer") || line.contains("terminate called") || line.contains("what():"))
            if (!std::ranges::contains(found, line)) found.push_back(line.substr(0, 240));
    return found;
}

/// How the program ended before the drive was done with it: an error it printed says more than its exit code alone.
[[nodiscard]] std::string programEnd(const ProcResult& proc)
{
    const bool crashed = proc.killed || proc.exitCode >= 128;
    return !crashed && !saidWrong(proc.output).empty() ? std::format("was ended by an error (exit code {})", proc.exitCode) : endedHow(proc);
}

/// Build the plugin against the program's Qt; "" or why it could not be.
[[nodiscard]] std::string buildPlugin(const RunRequest& req, const fs::path& dir, std::vector<Program>& record)
{
    std::string fields;
    for (const auto& [name, shape] : windowExpectFields()) fields += std::format("{}{{\"{}\", \"{}\"}}", fields.empty() ? "" : ", ", name, shape);
    std::string source = kWindowDrivePlugin;
    const std::string mark = "/*EXPECT*/";
    source.replace(source.find(mark), mark.size(), fields);
    std::string actions;
    for (const JourneyAction& action : journeyActions(Surface::Kind::window)) {
        std::string needs;
        for (const auto& [name, shape] : action.needs) needs += std::format("{}{{\"{}\", \"{}\"}}", needs.empty() ? "" : ", ", name, shape);
        actions += std::format("{}{{\"{}\", {{{}}}}}", actions.empty() ? "" : ", ", action.name, needs);
    }
    const std::string steps = "/*STEPS*/";
    source.replace(source.find(steps), steps.size(), actions);
    if (!sub0platform::writeFile(dir / "drive.cpp", source) || !sub0platform::writeFile(dir / "drive.json", "{ \"Keys\": [ \"window-drive\" ] }\n") ||
        !sub0platform::writeFile(dir / "CMakeLists.txt", kWindowDriveCMake))
        return "its plugin could not be written";
    auto env = qtEnvironment(*req.kit, dir);
    const auto temporary = temporaryFilesIn(dir);
    env.insert(env.end(), temporary.begin(), temporary.end());
    const std::string cmake = programFor("cmake", "cmake"), build = (dir / "build").string();
    for (const std::vector<std::string>& argv : {std::vector<std::string>{cmake, "-S", dir.string(), "-B", build, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Debug",
                                                                          "-DCMAKE_CXX_COMPILER=" + programFor("cxx", "g++"), "-DPRODUCT=" + fs::absolute(req.ws.root).generic_string()},
                                                 std::vector<std::string>{cmake, "--build", build}}) {
        record.push_back({"drive-build", {}, runTree(argv, dir, within(req, req.perStep), env), std::nullopt});
        const ProcResult& proc = record.back().proc;
        if (proc.timedOut) return "its plugin was not built in time";
        if (proc.exitCode != 0) return "its plugin could not be built: " + compilerExcerpt(proc.output, 1);
    }
    return {};
}

[[nodiscard]] std::string oneLine(std::string text)
{
    std::ranges::replace(text, '\n', ' ');
    return text;
}

}  // namespace

const std::vector<std::pair<std::string, std::string>>& windowExpectFields()
{
    static const std::vector<std::pair<std::string, std::string>> fields = {
        {"mustHide", "list"}, {"mustShow", "list"}, {"domTextContains", "list"}, {"domTextIs", "list"}, {"focused", "string"}, {"maxErrors", "number"}};
    return fields;
}

std::string driveWindow(const RunRequest& req, const fs::path& scratch, const fs::path& program, std::vector<Program>& record)
{
    const auto notChecked = [](const std::string& why) { return "drive: not checked: " + oneLine(why) + "\n"; };
    const ProjectChecks checks = readProjectChecks(req.ws.root);
    if (program.empty()) return notChecked("the project has no program (src/main.cpp)");
    const fs::path dir = fs::absolute(scratch) / "window-drive";
    if (const std::string why = buildPlugin(req, dir, record); !why.empty()) return notChecked(why);

    std::string opened, stopped, said;
    std::vector<std::string> errors;
    int clicked = 0;
    bool changed = false;
    if (!checks.fault.empty()) said += "check project-checks: FAIL (" + oneLine(checks.fault) + ")\n";

    std::size_t next = 0;
    int processes = 0;
    do {   // one process for a journey and those that go on from it; one, too, when there are none
        const std::size_t first = next;
        if (next < checks.journeys.size()) ++next;
        while (next < checks.journeys.size() && !checks.journeys[next].fresh) ++next;
        const fs::path own = dir / std::format("run-{}", ++processes);
        std::string list;
        for (std::size_t i = first; i < next; ++i) list += (list.empty() ? "" : ",") + checks.journeys[i].text;
        if (!sub0platform::writeFile(own / "journeys.json", "[" + list + "]\n")) return notChecked("the journeys could not be written");

        auto run = qtEnvironment(*req.kit, own, dir / "build/plugins");
        run.emplace_back("QT_QPA_GENERIC_PLUGINS", "window-drive");
        run.emplace_back("S0Q_RECORD", (own / "record.txt").string());
        run.emplace_back("S0Q_JOURNEYS", (own / "journeys.json").string());
        const auto limit = req.perCheck * 3 / 2 + req.perCheck * static_cast<long>(next - first);
        record.push_back({"drive", {}, runTree(std::vector<std::string>{program.string()}, req.ws.root, within(req, limit), run), std::nullopt});
        const ProcResult& proc = record.back().proc;
        Record seen = readRecord(own / "record.txt");

        for (auto& error : seen.errors) errors.push_back(std::move(error));
        for (auto& error : saidWrong(proc.output)) errors.push_back(std::move(error));
        clicked += seen.clicked;
        changed = changed || seen.changed;
        if (opened.empty()) opened = seen.window;

        // Why the drive did not get to its end in this process: the program's own fault (`fault`), or something that says nothing about it (`stopped`).
        std::string fault;
        if (proc.output.contains("no Qt platform plugin could be initialized")) stopped = "Qt could not start without a display (its offscreen platform plugin was not found)";
        else if (seen.silent) fault = "the program stopped answering";
        else if (seen.noWindow) fault = "the program opened no window";
        else if (!seen.ended && proc.timedOut && !seen.loaded) stopped = std::format("it did not finish in {} s and the drive's plugin never loaded into it, so the drive could not get into it (as far as the drive saw, the program never started Qt's application)", proc.took.count() / 1000);
        else if (!seen.ended && proc.timedOut) stopped = std::format("it did not finish in {} s", proc.took.count() / 1000);
        else if (!seen.ended) fault = "the program " + programEnd(proc);
        else if (!proc.timedOut && !seen.stays && (proc.killed || proc.exitCode >= 128 || !saidWrong(proc.output).empty())) errors.push_back("the program " + programEnd(proc) + " as it was closed");

        if (checks.journeys.empty()) {
            if (!fault.empty() && !(seen.window.size() && proc.exitCode == 0 && !seen.silent))   // a button that closes the program is no fault
                said += std::format("check opens: FAIL ({}{})\n", fault, seen.doing.empty() ? "" : " while the drive was " + seen.doing);
            if (!stopped.empty()) break;
            continue;
        }
        for (std::size_t i = first; i < next; ++i) {
            const std::size_t at = i - first;
            Driven one = at < seen.journeys.size() ? std::move(seen.journeys[at]) : Driven{};
            if (!one.finished) {
                if (!stopped.empty()) { stopped += "; it was at journey " + checks.journeys[i].id + (one.doing.empty() ? "" : ": " + one.doing); break; }
                one.fails.push_back(at <= seen.journeys.size() && (at + 1 == seen.journeys.size() || seen.journeys.empty())
                                        ? fault + (one.doing.empty() ? "" : " at: " + one.doing)
                                        : "not run: " + fault + " in the journey before");
            }
            said += journeyLines(checks.journeys[i], one);
        }
    } while (stopped.empty() && next < checks.journeys.size());

    if (!stopped.empty()) return notChecked(stopped) + said;
    std::string report = std::format("drive: opened {}{}\ndrive: errors: {}, buttons clicked: {}, domChanged: {}\n", program.lexically_relative(fs::absolute(req.ws.root)).generic_string(),
                                     opened.empty() ? "" : " (window " + opened + ")", errors.size(), clicked, changed);
    report += said;
    std::set<std::string> once(errors.begin(), errors.end());
    for (std::size_t shown = 0; const auto& error : once)
        if (shown++ < 10) report += "error: " + oneLine(error) + "\n";
    return report;
}

}  // namespace sub0squad
