#include "sub0squad/plan_replay.hpp"

#include "job_args.hpp"
#include "json_util.hpp"
#include "plan_findings.hpp"
#include "sub0platform/file.hpp"
#include "sub0squad/engine.hpp"
#include "sub0squad/part_workflow.hpp"
#include "sub0squad/planner.hpp"
#include "sub0squad/run_artefacts.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <format>
#include <map>
#include <optional>
#include <print>
#include <sstream>
#include <string_view>

namespace sub0squad {

namespace fs = std::filesystem;
using planning::PlanReviewRound;
using planning::ReviewStage;

namespace {

/// The revision number of an artefact's key (`planning/plan@r3`); 0 for none.
int revisionOf(std::string_view key)
{
    const auto at = key.rfind("@r");
    int n = 0;
    if (at != std::string_view::npos) (void)std::from_chars(key.data() + at + 2, key.data() + key.size(), n);
    return n;
}

/// The value of the first `"name":"..."` of an event line, up to the quote that ends it.
std::string_view fieldOf(std::string_view line, std::string_view name)
{
    const std::string open = std::format("\"{}\":\"", name);
    const auto at = line.find(open);
    if (at == std::string_view::npos) return {};
    line.remove_prefix(at + open.size());
    return line.substr(0, line.find('"'));
}

/// `text` line by line, without those `drop` says.
template <class Drop>
std::string without(const std::string& text, Drop drop)
{
    std::string out;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);)
        if (!drop(line)) out += line + "\n";
    return out;
}

struct KeptReview
{
    std::vector<PlanReviewRound> rounds;
    std::string text;
    int revision = 0;
};

/// The record of the last review session as it was when its round `after` had been judged.
std::expected<KeptReview, std::string> reviewUpTo(const RunArtefacts& record, int after)
{
    const std::vector<ArtefactRevision> history = record.history(artefact::planReview, {});
    for (auto at = history.rbegin(); at != history.rend(); ++at) {
        if (at->withdrawn) continue;
        auto rounds = planning::readPlanReview(at->text);
        if (!rounds) return std::unexpected(rounds.error());
        if (rounds->empty() || rounds->back().round > after) continue;
        const PlanReviewRound& last = rounds->back();
        if (last.round != after || last.stage != ReviewStage::review || !last.judged()) break;
        if (last.verdict != "revise") return std::unexpected(std::format("its review round {} asked for nothing", after));
        return KeptReview{std::move(*rounds), at->text, at->revision};
    }
    return std::unexpected(std::format("no judged review round {} is on record", after));
}

std::vector<std::string> listFrom(const std::string& text)
{
    std::vector<std::string> out;
    try {
        json::withObject("{\"list\":" + text + "}", [&](simdjson::ondemand::object& obj) {
            for (auto one : obj["list"].get_array()) out.push_back(json::toString(one.value()));
        });
    } catch (const simdjson::simdjson_error&) { return {}; }
    return out;
}

void dropArg(std::vector<std::string>& args, std::string_view name, bool valued)
{
    for (std::size_t i = 0; i < args.size();)
        if (args[i] == name) args.erase(args.begin() + static_cast<std::ptrdiff_t>(i), args.begin() + static_cast<std::ptrdiff_t>(std::min(i + (valued ? 2 : 1), args.size())));
        else ++i;
}

void setArg(std::vector<std::string>& args, const std::string& name, const std::string& value)
{
    dropArg(args, name, true);
    args.insert(args.end(), {name, value});
}

/// `words` as a shell reads them back.
std::string commandLine(const std::vector<std::string>& words)
{
    std::string out;
    for (const std::string& word : words) {
        const bool plain = !word.empty() && word.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_./:=,@+") == std::string::npos;
        std::string quoted = word;
        for (std::size_t at = 0; !plain && (at = quoted.find('\'', at)) != std::string::npos; at += 4) quoted.replace(at, 1, "'\\''");
        out += (out.empty() ? "" : " ") + (plain ? word : "'" + quoted + "'");
    }
    return out;
}

/// What each round found, and what became of the plan.
void report(const fs::path& dir, int after, int code)
{
    const auto rounds = planning::readPlanReview(readArtefact(dir, artefact::planReview, {}));
    if (!rounds) { std::println(stderr, "replay plan: {}", rounds.error()); return; }
    std::println("{:<7} {:<9} {:>8} {:>6}  {}", "round", "verdict", "blocking", "major", "read");
    for (const PlanReviewRound& round : *rounds) {
        const auto count = [&](std::string_view severity) { return std::ranges::count(round.findings, severity, &PlanFinding::severity); };
        std::println("{:<7} {:<9} {:>8} {:>6}  {}{}", round.round, round.verdict, count("blocking"), count("major"),
                     round.changed.empty() ? std::string{"the whole plan"} : std::format("{} module(s)", round.changed.size()), round.round <= after ? " (shared by the arms)" : "");
    }
    int carried = 0;
    if (const auto desk = FindingDesk::read(dir, "plan"))
        carried = static_cast<int>(std::ranges::count_if(desk->all(), [](const FindingRecord& record) { return isOpen(record) && record.carriedBy.has_value(); }));
    std::println("the plan is {}{}", code == 0 ? "accepted" : "not accepted", carried > 0 ? std::format(", with {} finding(s) carried", carried) : "");
}

}  // namespace

std::expected<void, std::string> cutBackToRound(const fs::path& from, const fs::path& to, int after)
{
    std::error_code ec;
    if (fs::exists(to, ec)) return std::unexpected(to.string() + " exists already");
    const RunArtefacts record = RunArtefacts::load(from);
    const auto kept = reviewUpTo(record, after);
    if (!kept) return std::unexpected(kept.error());
    const PlanReviewRound& last = kept->rounds.back();
    const std::map<std::string, int, std::less<>> upTo{{"planning/plan", revisionOf(last.planKey)}, {"planning/plan-review", kept->revision}, {"planning/plan-candidate", 0},
                                                       {"planning/design-brief", revisionOf(last.briefKey)}, {"planning/design", revisionOf(last.designKey)}};
    const auto later = [&](const std::string& line) {
        const std::string_view key = fieldOf(line, "subject");
        const auto limit = upTo.find(key.substr(0, key.rfind("@r")));
        return limit != upTo.end() && revisionOf(key) > limit->second;
    };

    // The findings as the round left them: what it raised and answered is told, and nobody has been asked.
    const std::string segments = "store/segments", desk = "findings-plan.ndjson";
    std::string findings = sub0platform::readFileText(from / segments / desk);
    std::size_t end = 0;
    for (const char* step : {"raise", "open", "close"}) {
        const std::string cause = std::format("\"cause\":\"r{}/{}/", after, step);
        if (const auto at = findings.rfind(cause); at != std::string::npos) end = std::max(end, std::min(findings.find('\n', at), findings.size() - 1) + 1);
    }
    if (end == 0) return std::unexpected("its findings are not on record: a run made before they were (stage 2 of docs/architecture/findings-desk.md) cannot be gone through again");
    findings.resize(end);

    // What planning reads: the kits, what the run builds on and its record. Not the work, nor the replies kept for a job run again: an arm asks everything itself.
    fs::create_directories(to / segments, ec);
    if (ec) return std::unexpected(to.string() + ": " + ec.message());
    constexpr std::string_view kLeft[] = {"store", "nodes", "product", "replays", "replies", "planner", "designer", "ws", "out"};
    for (const fs::directory_entry& entry : fs::directory_iterator(from, ec)) {
        const std::string name = entry.path().filename().string();
        if (!entry.is_directory(ec) || std::ranges::contains(kLeft, name)) continue;
        fs::copy(entry.path(), to / name, fs::copy_options::recursive, ec);
        if (ec) return std::unexpected(name + ": " + ec.message());
    }
    fs::copy(from / "store" / ".bodies", to / "store" / ".bodies", fs::copy_options::recursive, ec);
    if (ec) return std::unexpected("store/.bodies: " + ec.message());
    for (const fs::directory_entry& entry : fs::directory_iterator(from / segments, ec)) {
        const std::string name = entry.path().filename().string();
        if (!name.starts_with("record-")) continue;
        if (const auto done = sub0platform::writeFile(to / segments / name, without(sub0platform::readFileText(entry.path()), later)); !done) return std::unexpected(name + " cannot be written");
    }
    if (const auto done = sub0platform::writeFile(to / segments / desk, findings); !done) return std::unexpected(desk + " cannot be written");

    const RunArtefacts cut = RunArtefacts::load(to);
    for (const ArtefactKind* kind : {&artefact::designBrief, &artefact::design, &artefact::planReview})   // their working copies, for whoever looks
        if (const std::string text = cut.text(*kind, {}); !text.empty()) (void)sub0platform::writeFile(to / kind->file, text);
    if (cut.text(artefact::planReview, {}) != kept->text || cut.text(artefact::plan, {}) != [&] {
            for (const ArtefactRevision& revision : record.history(artefact::plan, {}))
                if (revision.key == last.planKey) return revision.text;
            return std::string{};
        }())
        return std::unexpected("the record could not be taken back to that round");
    return {};
}

int replayPlan(const PlanReplayOptions& o)
{
    const auto fail = [](const std::string& why) { std::println(stderr, "replay plan: {}", why); return 2; };
    std::vector<std::string> args = o.plannerArgs;
    if (args.empty()) {
        const auto desk = FindingDesk::read(o.dir, "plan");
        if (!desk) return fail(desk.error());
        if (const auto& facts = desk->session().facts; facts.contains(planning::kReviewArgs)) args = listFrom(facts.find(planning::kReviewArgs)->second);
        if (args.empty()) return fail("the run does not say what its planner was asked with: give the planner's arguments after `--`");
    }
    const std::string findings = o.policy.toArg(), context = o.context.toArg(), setting = findings + (findings.empty() || context.empty() ? "" : ",") + context;
    fs::path to = o.out;
    if (to.empty()) {
        std::string name = setting.empty() ? "defaults" : setting;
        std::ranges::replace_if(name, [](char c) { return c == '=' || c == ','; }, '-');
        to = o.dir / "replays" / std::format("plan-{}-{}", name, std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
    }
    for (const char* name : {"--workflow-dir", "--findings", "--context", "--resume-held"}) dropArg(args, name, true);
    if (!findings.empty()) setArg(args, "--findings", findings);
    if (!context.empty()) setArg(args, "--context", context);
    if (!o.engine.empty()) setArg(args, "--engine", o.engine);
    if (!o.reviewEngine.empty()) setArg(args, "--review-engine", o.reviewEngine);
    if (!o.prepareOnly)   // a prompt leaves the machine only on the word of whoever runs this, not because the run's did
        for (const auto& [name, given] : {std::pair{"engine", &o.engine}, std::pair{"review-engine", &o.reviewEngine}})
            if (const std::string profile = jobArg(args, name); given->empty() && o.plannerArgs.empty() && !profile.empty())
                if (const auto engine = EngineProfile::parse(profile); !engine || engine->leavesMachine())
                    return fail(std::format("the run's --{} sends prompts off this machine: name the engine to use with --{}", name, name));

    if (fs::exists(o.dir / "parts" / "catalogue.id")) {
        for (const auto* name : {"engine", "review-engine"}) {
            const auto raw = jobArg(args, name);
            if (!raw.empty())
                if (auto engine = EngineProfile::parse(raw); !engine || !localPartsEngine(*engine)) return fail("parts require local engines");
        }
        setArg(args, "--parts-id", sub0platform::readFileText(o.dir / "parts" / "catalogue.id"));
    }
    if (const auto cut = cutBackToRound(o.dir, to, o.after); !cut) return fail(cut.error());
    if (fs::exists(o.dir / "parts.lock.json")) {
        std::error_code ec;
        fs::copy_file(o.dir / "parts.lock.json", to / "parts.lock.json", ec);
        if (ec) return fail("cannot retain the parts lock");
    }
    if (o.rounds > 0) {
        const auto had = planning::readPlanReview(readArtefact(to, artefact::planReview, {}));
        setArg(args, "--max-plan-reviews", std::to_string((had ? had->size() : 0) + static_cast<std::size_t>(o.rounds)));
        dropArg(args, "--plan-polish", false);
        dropArg(args, "--plan-polish-rounds", true);
    }
    args.insert(args.end(), {"--workflow-dir", to.string()});
    std::println("the run after review round {}, with settings {}: {}", o.after, setting.empty() ? "at their defaults" : setting, to.string());
    if (o.prepareOnly) {
        std::vector<std::string> words{"sub0squad", "llm-planner"};
        words.insert(words.end(), args.begin(), args.end());
        std::println("{}", commandLine(words));
        return 0;
    }
    std::fflush(stdout);
    const int code = runLlmPlanner(args);
    report(to, o.after, code);
    return code;
}

}  // namespace sub0squad
