#include "plan_check_desk.hpp"

#include "sub0canvas/content_id.hpp"
#include "sub0squad/prompts.hpp"

#include <algorithm>
#include <cstdio>
#include <map>
#include <optional>
#include <print>
#include <set>
#include <sstream>
#include <utility>

namespace sub0squad::planning {

using sub0canvas::ItemState;

namespace {

const Actor kHarness{"harness", {}};
constexpr const char* kPasses = "checks";   ///< the session's fact that lists the passes begun, a line each

Mark markFor(const PlanProblem& problem) { return {MarkKind::planRule, problem.key()}; }

/// The mark of a finding of the harness's, nullptr for any other.
const Mark* checkOf(const FindingRecord& record)
{
    const auto at = std::ranges::find(record.subjects, MarkKind::planRule, &Mark::kind);
    return at == record.subjects.end() ? nullptr : &*at;
}

std::string_view ruleOf(const Mark& mark) { return std::string_view{mark.value}.substr(0, mark.value.find(' ')); }

}  // namespace

void PlanCheckDesk::begin(const std::string& name, const Plan& plan)
{
    pass_ = name;
    plan_ = plan;
    const auto& facts = desk_.session().facts;
    const auto had = facts.find(kPasses);
    std::string passes = had == facts.end() ? std::string{} : had->second;
    std::istringstream in(passes);
    std::string last;
    bool known = false;
    for (std::string line; std::getline(in, line); last = line) known = known || line == name;
    again_ = known && last != name;
    if (known) return;
    passes += name + "\n";
    if (const auto noted = desk_.note(kPasses, std::move(passes)); !noted) std::println(stderr, "llm-planner: findings: {}", noted.error());
}

PlanProblems PlanCheckDesk::once(const PlanProblems& found)
{
    PlanProblems out;
    for (const PlanProblem& problem : found) {
        const auto same = std::ranges::find(out, problem.key(), &PlanProblem::key);
        if (same == out.end()) out.push_back(problem);
        else if (!same->text.contains(problem.text)) same->text += "; " + problem.text;
    }
    return out;
}

std::string PlanCheckDesk::writtenBy(const Modules& modules, std::size_t module, const Plan& plan)
{
    std::string out = PlanFindings::cardsOf(plan, modules.ids[module]);
    for (const PlanFile& file : plan.scaffold)
        if (modules.writerOf(file.path) == module) out += "\n" + file.path + "\n" + file.content;
    return out;
}

FindingEntry PlanCheckDesk::entry(FindingEvent event, Actor by, std::string text, const PlanProblem& about, const Plan& plan) const
{
    FindingEntry out;
    out.event = event;
    out.by = std::move(by);
    out.text = std::move(text);
    out.evidence = {"check/" + pass_};
    const Modules modules = modules_();
    const PlanRoute to = routeOf(about, modules.ids, modules.writerOf);
    for (const auto* side : {&to.holders, &to.beside})
        for (const std::size_t i : *side)
            out.grounds["card-line/" + modules.ids[i]] = {sub0canvas::contentId(writtenBy(modules, i, plan)), toString(to.together && side == &to.holders ? Actor{"contract-owner", {}} : Actor{"contract-owner", modules.ids[i]})};
    if (out.grounds.empty()) out.grounds["card-line/plan"] = {sub0canvas::contentId(plan.toJson()), {}};
    return out;
}

void PlanCheckDesk::tell(const std::string& id, const std::string& cause, FindingEntry entry)
{
    const std::string what{toString(entry.event)};
    if (const auto refusal = desk_.tell(id, cause, std::move(entry))) std::println(stderr, "llm-planner: findings: {} of {} is not taken: {}", what, id, refusal->why);
}

const FindingRecord* PlanCheckDesk::recordOf(const PlanProblem& problem) const
{
    const Mark mark = markFor(problem);
    const auto at = std::ranges::find_if(desk_.all(), [&](const FindingRecord& record) { const Mark* known = checkOf(record); return known && *known == mark; });
    return at == desk_.all().end() ? nullptr : &*at;
}

void PlanCheckDesk::settle(const PlanProblems& found, const std::function<bool(std::string_view rule, const std::string& key)>& measured)
{
    std::set<std::string> failing;
    for (const PlanProblem& problem : found) failing.insert(problem.key());
    struct Passed { std::string id, subject; Grounds grounds; };
    std::vector<Passed> passed;
    for (const FindingRecord& record : desk_.all()) {
        const Mark* mark = checkOf(record);
        if (!mark || !isOpen(record) || failing.contains(mark->value) || !measured(ruleOf(*mark), mark->value)) continue;
        Passed one{record.id, toString(*mark), {}};
        const Modules modules = modules_();
        for (const auto& [name, ground] : record.first().grounds) {   // the cards it was about, as they are now
            const std::string of = name.substr(name.find('/') + 1);
            if (const auto at = std::ranges::find(modules.ids, of); at != modules.ids.end())
                one.grounds[name] = {sub0canvas::contentId(writtenBy(modules, static_cast<std::size_t>(at - modules.ids.begin()), plan_)), ground.by};
            else if (of == "plan") one.grounds[name] = {sub0canvas::contentId(plan_.toJson()), {}};
        }
        passed.push_back(std::move(one));
    }
    if (again_) return;   // what is open now and was not then was raised since; what was closed then is closed
    for (Passed& one : passed) {
        FindingEntry closed;
        closed.event = FindingEvent::close;
        closed.by = kHarness;
        closed.closing = "check-passed";
        closed.subject = one.subject;
        closed.evidence = {"check/" + pass_};
        closed.grounds = std::move(one.grounds);
        tell(one.id, cause("close", one.id), std::move(closed));
    }
}

void PlanCheckDesk::raise(const PlanProblems& found)
{
    for (const PlanProblem& problem : once(found)) {
        const std::string step = cause("raise", problem.key());
        const FindingRecord* known = recordOf(problem);
        if (!desk_.told(step) && (again_ || (known && known->state == ItemState::dropped))) continue;
        FindingEntry raised = entry(FindingEvent::raise, kHarness, problem.text, problem, plan_);
        raised.disposition = Disposition::now;
        // A check that had passed and fails again is seen anew, though in the same words: what its author did for it is undone.
        const auto passed = known ? std::ranges::count_if(known->history, [](const ToldEntry& told) { return !told.refusal && told.entry.event == FindingEvent::close; }) : 0;
        raised.grounds["observed-values"] = {sub0canvas::contentId(std::to_string(passed) + " " + problem.text), {}};
        raised.marks = {markFor(problem)};
        const auto id = desk_.raise(step, std::move(raised));
        if (!id) { std::println(stderr, "llm-planner: findings: {}", id.error()); continue; }
        if (!harnessSets(problem.rule)) continue;
        FindingEntry fixed = entry(FindingEvent::withdraw, kHarness, "the harness sets this from the design: no author can change it", problem, plan_);
        fixed.closing = kFixedByHarness;
        tell(*id, cause("fixed", *id), std::move(fixed));
    }
}

std::vector<PlanCheckDesk::Asked> PlanCheckDesk::ask(const PlanProblems& found)
{
    raise(found);
    std::vector<Asked> out;
    const Modules modules = modules_();
    for (const PlanProblem& problem : once(found)) {
        const FindingRecord* record = recordOf(problem);
        if (!record) continue;
        const std::string step = cause("ask", record->id);
        const PlanRoute to = routeOf(problem, modules.ids, modules.writerOf);
        const auto owner = [&](std::size_t i) { return Actor{"contract-owner", modules.ids[i]}; };
        std::optional<Actor> holder;
        if (desk_.told(step)) {   // asked in this pass by a job that was stopped
            for (const ToldEntry& told : record->history)
                if (desk_.causeOf(told.entry) == step && !told.refusal) holder = told.entry.to;
        } else if (!again_ && isOpen(*record)) {
            holder = record->holder;   // its author's reply was lost: it is still asked
            if (!holder) {
                std::vector<Actor> roster;
                if (to.together) roster.push_back({"contract-owner", {}});
                else for (const std::size_t i : to.holders) roster.push_back(owner(i));
                if (!roster.empty()) for (const std::size_t i : to.beside) roster.push_back(owner(i));   // the other side, once the first has returned it
                holder = nextHolder(desk_.typeOf(*record), *record, roster);
                if (!holder) continue;
                FindingEntry asked = entry(FindingEvent::handOff, kHarness, {}, problem, plan_);
                asked.evidence.clear();
                asked.to = holder;
                tell(record->id, step, std::move(asked));
            }
        }
        if (!holder) continue;
        Asked& work = out.emplace_back(Asked{.problem = problem, .id = record->id, .holder = *holder, .modules = {}, .beside = {}});
        if (holder->node.empty()) work.modules = to.holders;
        else if (const auto at = std::ranges::find(modules.ids, holder->node); at != modules.ids.end()) work.modules = {static_cast<std::size_t>(at - modules.ids.begin())};
        for (const auto* side : {&to.holders, &to.beside})
            for (const std::size_t i : *side)
                if (!std::ranges::contains(work.modules, i)) work.beside.push_back(i);
    }
    return out;
}

void PlanCheckDesk::answered(const Asked& asked, const std::vector<ModuleRevision>& revisions, const Plan& now)
{
    const Modules modules = modules_();
    const HolderAnswer answer = answerOf(asked.id, asked.modules, revisions, modules.ids, [&](std::size_t i) { return writtenBy(modules, i, plan_) != writtenBy(modules, i, now); });
    if (answer.kind == HolderAnswer::Kind::none) return;
    const bool changed = answer.kind == HolderAnswer::Kind::changed;
    const std::string why = !answer.why.empty() ? answer.why : changed ? "the card was written again" : "the card was left as it was";
    FindingEntry said = entry(changed ? FindingEvent::check : FindingEvent::giveBack, asked.holder, why, asked.problem, now);
    said.to = answer.whose;
    tell(asked.id, cause("answer", asked.id), std::move(said));
    // Read from prose, so its author's word settles it; what is measured stands until it is measured again.
    if (answer.kind == HolderAnswer::Kind::disputed && !answer.whose && asked.problem.rule == kUnmetCall)
        tell(asked.id, cause("taken-back", asked.id), entry(FindingEvent::withdraw, kHarness, "its author says that it is no call: " + why, asked.problem, now));
}

std::vector<std::pair<std::size_t, std::vector<std::string>>> notesOf(const std::vector<PlanCheckDesk::Asked>& asked)
{
    std::map<std::size_t, std::vector<std::string>> notes;
    for (const PlanCheckDesk::Asked& work : asked)
        for (const std::size_t i : work.modules) notes[i].push_back(work.told());
    for (const PlanCheckDesk::Asked& work : asked)
        for (const std::size_t i : work.beside)
            if (notes.contains(i)) notes[i].push_back(renderPrompt("planner/beside", {{"holder", work.holder.node}, {"finding", work.told()}}));
    return {notes.begin(), notes.end()};
}

}  // namespace sub0squad::planning
