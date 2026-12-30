#include "plan_findings.hpp"

#include "evidence.hpp"
#include "json_util.hpp"
#include "sub0canvas/content_id.hpp"
#include "sub0squad/harness_diagnostics.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/run_artefacts.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstdio>
#include <format>
#include <print>
#include <regex>
#include <set>
#include <sstream>
#include <utility>

namespace sub0squad::planning {

using sub0canvas::ItemState;

namespace {

const Actor kReviewer{"plan-reviewer", {}}, kArbitrator{"arbitrator", {}}, kHarness{"harness", {}};
constexpr const char* kDroppedRounds = "droppedRounds";

std::string normFindingText(std::string_view text)
{
    std::string out;
    bool space = true;
    for (const char raw : text) {
        const unsigned char c = static_cast<unsigned char>(raw);
        if (std::isalnum(c) || raw == '_' || raw == '-') {
            out += static_cast<char>(std::tolower(c));
            space = false;
        } else if (!space) {
            out += ' ';
            space = true;
        }
    }
    if (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

std::string_view fixClause(std::string_view text)
{
    const std::size_t at = text.rfind("Fix:");
    return at == std::string_view::npos ? text : text.substr(at);
}

std::set<std::string> symbolsOf(const PlanFinding& f)
{
    std::set<std::string> out = findingNames(f.text);
    static const std::regex call(R"(\b([A-Za-z_][A-Za-z0-9_]{1,})\s*\()");
    for (std::sregex_iterator it(f.text.begin(), f.text.end(), call), end; it != end; ++it) {
        std::string name = (*it)[1].str();
        std::ranges::transform(name, name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        out.insert(std::move(name));
    }
    constexpr std::string_view kIgnore[] = {"if", "for", "while", "switch", "return", "catch", "function", "new", "typeof", "await"};
    std::erase_if(out, [&](const std::string& name) {
        return name.starts_with("dev-") || name.starts_with("test-") || name.starts_with("src/") || name.starts_with("tests/") ||
               name.ends_with(".js") || name.ends_with(".mjs") || name.ends_with(".cpp") || name.ends_with(".hpp") || name.ends_with(".py") ||
               std::ranges::contains(kIgnore, name);
    });
    return out;
}

bool isDuplicateFinding(const PlanFinding& a, const PlanFinding& b)
{
    if (!a.id.empty() && a.id == b.id) return true;
    const std::string na = normFindingText(a.text), nb = normFindingText(b.text);
    if (na == nb) return true;
    if (fingerprintOf(a.text, a.item) == fingerprintOf(b.text, b.item)) return true;
    const std::string fa = normFindingText(fixClause(a.text)), fb = normFindingText(fixClause(b.text));
    if (a.category == b.category && sameMatter(a.text, b.text) && fa == fb) return true;
    if (a.category == b.category && a.text.contains("Fix:") && b.text.contains("Fix:") && !fa.empty() && fa == fb && symbolsOf(a) == symbolsOf(b)) return true;
    return false;
}

bool conflictsOnModule(const PlanFinding& a, const PlanFinding& b)
{
    if (isDuplicateFinding(a, b)) return false;
    const std::set<std::string> sa = symbolsOf(a), sb = symbolsOf(b);
    for (const std::string& sym : sa)
        if (sb.contains(sym)) return true;
    if (sameMatter(a.text, b.text)) return true;
    if (sa.empty() || sb.empty()) {
        const bool contractLike = a.category == b.category || (a.text.contains("Fix:") && b.text.contains("Fix:")) ||
                                  a.category == "interface" || a.category == "domain" || a.category == "example" || a.category == "composition" ||
                                  b.category == "interface" || b.category == "domain" || b.category == "example" || b.category == "composition";
        if (contractLike) return true;
    }
    return false;
}

int rankOf(const PlanFinding& f) { return f.blocks() ? 2 : f.needsWork() ? 1 : 0; }

/// The round an entry was told in, by its step.
int roundOf(const std::string& cause) { return cause.starts_with('r') ? std::atoi(cause.c_str() + 1) : 0; }

bool isAnswer(FindingEvent event) { return event == FindingEvent::check || event == FindingEvent::giveBack; }

/// The last standing entry of `record` that is a raise, or an answer by whoever was asked; nullptr when there is none.
const FindingEntry* lastSaid(const FindingRecord& record)
{
    for (auto told = record.history.rbegin(); told != record.history.rend(); ++told)
        if (!told->refusal && (told->entry.event == FindingEvent::raise || isAnswer(told->entry.event))) return &told->entry;
    return nullptr;
}

/// Why the harness withdrew `record`; nullptr when it did not.
const FindingEntry* overruledBy(const FindingRecord& record)
{
    if (record.state != ItemState::dropped) return nullptr;
    const auto told = std::ranges::find_if(record.history.rbegin(), record.history.rend(), [](const ToldEntry& t) { return !t.refusal && t.entry.event == FindingEvent::withdraw; });
    return told != record.history.rend() && told->entry.closing == kFixedByHarness ? &told->entry : nullptr;
}

void writeList(json::Writer& w, std::string_view key, const std::vector<std::string>& list)
{
    if (list.empty()) return;
    w.key(key).beginArray();
    for (const std::string& one : list) w.str(one);
    w.endArray();
}

}  // namespace

// ---- plan-review.json -------------------------------------------------------------------------------------------------------------------------------------

std::string planReviewJson(const std::vector<PlanReviewRound>& rounds)
{
    json::Writer w;
    w.beginObject().kv("schema", "plan-review-1").key("rounds").beginArray();
    for (const PlanReviewRound& rd : rounds) {
        w.beginObject().kv("round", rd.round).kv("turn", rd.turn).kv("verdict", rd.verdict);
        const auto key = [&](std::string_view name, const std::string& value) { if (!value.empty()) w.kv(name, value); };
        key("planKey", rd.planKey);
        key("briefKey", rd.briefKey);
        key("designKey", rd.designKey);
        if (rd.stage == ReviewStage::polish) w.kvBool("polish", true);
        if (rd.stage == ReviewStage::polished) w.kvBool("polished", true);
        if (!rd.whole) w.kvBool("whole", false);
        writeList(w, "changed", rd.changed);
        writeList(w, "dropped", rd.dropped);
        writeList(w, "asked", rd.asked);
        writeList(w, "alone", rd.alone);
        if (!rd.answers.empty()) {
            w.key("answers").beginArray();
            for (const FindingAnswer& answer : rd.answers) w.beginObject().kv("id", answer.id).kv("state", answer.state).kv("why", answer.why).endObject();
            w.endArray();
        }
        w.key("findings").beginArray();
        for (const PlanFinding& f : rd.findings) {
            w.beginObject();
            key("id", f.id);
            w.kv("category", f.category).kv("item", f.item).kv("severity", f.severity).kv("text", f.text);
            writeList(w, "replaces", f.replaces);
            key("outcome", f.outcome);
            w.endObject();
        }
        w.endArray().endObject();
    }
    w.endArray().endObject();
    return w.take() + "\n";
}

std::expected<std::vector<PlanReviewRound>, std::string> readPlanReview(std::string_view text)
{
    std::vector<PlanReviewRound> out;
    const auto list = [](auto&& value) {
        std::vector<std::string> all;
        for (auto one : value.get_array()) all.push_back(json::toString(one.value()));
        return all;
    };
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto field : obj) {
                if (json::keyOf(field) != "rounds") continue;
                for (auto given : field.value().get_array()) {
                    PlanReviewRound& rd = out.emplace_back();
                    for (auto part : given.get_object()) {
                        const std::string key{json::keyOf(part)};
                        auto value = part.value();
                        if (key == "round") rd.round = static_cast<int>(value.get_int64().value());
                        else if (key == "turn") rd.turn = static_cast<int>(value.get_int64().value());
                        else if (key == "verdict") rd.verdict = json::toString(value);
                        else if (key == "planKey") rd.planKey = json::toString(value);
                        else if (key == "briefKey") rd.briefKey = json::toString(value);
                        else if (key == "designKey") rd.designKey = json::toString(value);
                        else if (key == "polish") rd.stage = ReviewStage::polish;
                        else if (key == "polished") rd.stage = ReviewStage::polished;
                        else if (key == "whole") rd.whole = value.get_bool().value();
                        else if (key == "changed") rd.changed = list(value);
                        else if (key == "dropped") rd.dropped = list(value);
                        else if (key == "asked") rd.asked = list(value);
                        else if (key == "alone") rd.alone = list(value);
                        else if (key == "answers")
                            for (auto one : value.get_array()) {
                                FindingAnswer& answer = rd.answers.emplace_back();
                                for (auto said : one.get_object()) {
                                    const std::string what{json::keyOf(said)};
                                    (what == "id" ? answer.id : what == "state" ? answer.state : answer.why) = json::toString(said.value());
                                }
                            }
                        else if (key == "findings")
                            for (auto one : value.get_array()) {
                                PlanFinding& f = rd.findings.emplace_back();
                                for (auto said : one.get_object()) {
                                    const std::string what{json::keyOf(said)};
                                    if (what == "replaces") f.replaces = list(said.value());
                                    else (what == "id" ? f.id : what == "category" ? f.category : what == "item" ? f.item : what == "severity" ? f.severity : what == "text" ? f.text : f.outcome) =
                                             json::toString(said.value());
                                }
                            }
                    }
                }
            }
        });
    } catch (const simdjson::simdjson_error& e) { return std::unexpected(std::format("plan-review.json cannot be read: {}", e.what())); }
    return out;
}

// ---- What an entry holds ----------------------------------------------------------------------------------------------------------------------------------

std::string PlanFindings::cardsOf(const Plan& plan, const std::string& module)
{
    std::string slug = module;
    std::ranges::replace(slug, '.', '-');
    Plan cards;
    for (const char* role : {"test-", "dev-"})
        if (const WorkItem* item = plan.find(role + slug)) {
            cards.items.push_back(*item);
            cards.items.back().deps.clear();   // the harness's, and another module's card may change them
            for (const PlanFile& file : plan.scaffold)
                if (std::ranges::contains(item->files, file.path)) cards.scaffold.push_back(file);
        }
    return cards.items.empty() ? std::string{} : cards.toJson();
}

Grounds PlanFindings::grounds(const PlanFinding& finding, const std::string& reading) const
{
    Grounds out;
    const PlanRoute to = route(finding);
    std::string cards;
    for (const std::size_t i : to.holders) cards += cardsOf(*plan_, modules_[i]);
    if (cards.empty()) cards = plan_->toJson();
    const std::string by = to.holders.size() == 1 ? toString(Actor{"contract-owner", modules_[to.holders.front()]}) : std::string{"contract-owner"};
    out["card-line/" + finding.item] = {sub0canvas::contentId(cards), by};
    if (!brief_.empty()) {
        Ground brief{sub0canvas::contentId(brief_), toString(kReviewer)};
        for (const FindingRecord& record : desk_.all())   // whose words it now holds is on record where a ruling changed it
            for (const ToldEntry& told : record.history)
                if (const auto had = told.entry.grounds.find("card-line/brief"); had != told.entry.grounds.end() && had->second.id == brief.id) brief.by = had->second.by;
        out["card-line/brief"] = std::move(brief);
    }
    if (!reading.empty()) out["reading"] = {sub0canvas::contentId(reading + "\n" + cards), {}};
    return out;
}

FindingEntry PlanFindings::entry(FindingEvent event, Actor by, std::string text, std::vector<std::string> evidence, const PlanFinding& about) const
{
    FindingEntry out;
    out.event = event;
    out.by = std::move(by);
    out.text = std::move(text);
    out.evidence = std::move(evidence);
    out.grounds = grounds(about);
    return out;
}

void PlanFindings::tell(const std::string& id, const std::string& cause, FindingEntry entry)
{
    const std::string what{toString(entry.event)};
    if (const auto refusal = desk_.tell(id, cause, std::move(entry))) std::println(stderr, "llm-planner: findings: {} of {} is not taken: {}", what, id, refusal->why);
}

PlanFindings::PlanFindings(FindingDesk desk, const std::filesystem::path& dir, const std::vector<PlanReviewRound>& rounds, const std::string& brief)
    : desk_(std::move(desk)), dir_(dir), rounds_(rounds), brief_(brief)
{
    const auto& facts = desk_.session().facts;
    if (const auto at = facts.find(kDroppedRounds); at != facts.end() && !at->second.empty()) {
        std::istringstream in(at->second);
        for (std::string tok; std::getline(in, tok, ',');)
            if (!tok.empty()) droppedRounds_.insert(std::atoi(tok.c_str()));
    }
}

std::optional<PlanFinding> PlanFindings::said(const std::string& id) const
{
    std::optional<PlanFinding> out;
    for (const PlanReviewRound& round : rounds_) {
        if (droppedRounds_.contains(round.round)) continue;
        for (const PlanFinding& f : round.findings)
            if (f.id == id && f.severity != "overruled" && (!out || f.needsWork())) out = f;   // called less by a later part, it is still what it was
    }
    if (out) return out;
    for (const PlanReviewRound& round : rounds_) {
        if (!droppedRounds_.contains(round.round)) continue;
        for (const PlanFinding& f : round.findings)
            if (f.id == id && f.severity != "overruled" && (!out || f.needsWork())) out = f;
    }
    return out;
}

bool PlanFindings::raise(PlanFinding& f, int round, const std::string& call, Disposition disposition)
{
    FindingEntry raised = entry(FindingEvent::raise, kReviewer, f.text, {call}, f);
    raised.disposition = disposition;
    raised.grounds = grounds(f, f.text);
    if (!f.id.empty()) raised.marks.push_back(markOf(f.id));
    raised.marks.push_back({MarkKind::fingerprint, fingerprintOf(f.text, f.item)});
    // By its words, not its place: a review asked again because its job was stopped here may say other things.
    auto id = desk_.raise(cause(round, "raise", f.id + "~" + fingerprintOf(f.text, f.item)), std::move(raised));
    if (!id) { std::println(stderr, "llm-planner: findings: {}", id.error()); return false; }
    f.id = std::move(*id);
    return true;
}

bool PlanFindings::sameCards(const PlanFinding& finding, const Plan& other) const
{
    const PlanRoute to = route(finding);
    return !to.holders.empty() && std::ranges::all_of(to.holders, [&](std::size_t i) { return cardsOf(other, modules_[i]) == cardsOf(*plan_, modules_[i]); });
}

HolderAnswer answerOf(const std::string& id, const std::vector<std::size_t>& modules, const std::vector<ModuleRevision>& revisions, const std::vector<std::string>& ids,
                      const std::function<bool(std::size_t)>& differs)
{
    using enum HolderAnswer::Kind;
    std::vector<const ModuleRevision*> of;
    for (const ModuleRevision& revision : revisions)
        if (std::ranges::contains(modules, revision.module)) of.push_back(&revision);
    if (!of.empty() && std::ranges::all_of(of, [](const ModuleRevision* r) { return !r->refused.empty(); })) return {refused, of.front()->refused};
    for (const ModuleRevision* revision : of)
        for (const FindingDispute& dispute : revision->disputes) {
            if (dispute.id != id) continue;
            HolderAnswer out{disputed, dispute.why};
            if (const auto whose = leavesForFinding(dispute.whose, ids); whose.size() == 1 && !std::ranges::contains(modules, whose.front())) out.whose = Actor{"contract-owner", ids[whose.front()]};
            return out;
        }
    if (std::ranges::none_of(of, &ModuleRevision::written)) return {};
    return {std::ranges::any_of(modules, differs) ? changed : same};
}

// ---- A review's reply -------------------------------------------------------------------------------------------------------------------------------------

void PlanFindings::take(PlanReply& reply, int round, const std::string& call, const std::vector<std::string>& asked)
{
    std::vector<PlanFinding> once;   // one two parts of a review say again by its id is one finding, at its greater weight
    for (PlanFinding& f : reply.findings) {
        if (!f.id.empty() && !desk_.find(f.id)) f.id.clear();   // no finding has it
        const auto had = f.id.empty() ? once.end() : std::ranges::find(once, f.id, &PlanFinding::id);
        if (had == once.end()) once.push_back(std::move(f));
        else if (rankOf(f) > rankOf(*had)) *had = std::move(f);
    }
    reply.findings = std::move(once);
    std::set<std::string> found;
    for (PlanFinding& f : reply.findings) {
        if (!raise(f, round, call, f.needsWork() ? Disposition::now : Disposition::registered)) continue;
        found.insert(f.id);
        if (const FindingEntry* why = overruledBy(*desk_.find(f.id)); why && f.severity != "overruled") {
            f.severity = "overruled";
            f.text += " (overruled: the harness refused the revision it asks for: " + why->text + ")";
        }
    }
    for (const FindingAnswer& answer : reply.answers) {
        const FindingRecord* record = std::ranges::contains(asked, answer.id) ? desk_.find(answer.id) : nullptr;
        const auto about = record ? said(answer.id) : std::nullopt;
        if (!about) {
            (void)recordDropped(dir_, "plan-reviewer", call, answer.id, "an answer about a finding it was not asked about: " + answer.state + " " + answer.why);
            continue;
        }
        if (answer.closes() || !found.insert(answer.id).second) continue;
        FindingEntry again = entry(FindingEvent::raise, kReviewer, answer.why.empty() ? about->text : answer.why, {call}, *about);
        again.disposition = about->needsWork() ? Disposition::now : Disposition::registered;
        again.grounds = grounds(*about, answer.why);
        again.marks.push_back(markOf(answer.id));
        if (const auto id = desk_.raise(cause(round, "open", answer.id), std::move(again)); !id) std::println(stderr, "llm-planner: findings: {}", id.error());
        PlanFinding& f = reply.findings.emplace_back(*about);
        f.replaces.clear();
        f.outcome = answer.why.empty() ? std::string{} : "still open: " + answer.why;
    }
    std::optional<Evidence> planEvidence;
    for (const FindingAnswer& answer : reply.answers) {   // open to one part of a review outweighs settled to another
        if (!answer.closes() || found.contains(answer.id) || !std::ranges::contains(asked, answer.id) || !desk_.find(answer.id)) continue;
        const auto about = said(answer.id);
        if (!about) continue;
        const FindingEntry* last = lastSaid(*desk_.find(answer.id));
        if (answer.state == "withdrawn" && last && last->event == FindingEvent::giveBack) {
            tell(answer.id, cause(round, "close", answer.id), entry(FindingEvent::withdraw, kReviewer, answer.why, {call}, *about));
            continue;
        }
        if (answer.state == "resolved") {
            if (!planEvidence) planEvidence.emplace(plan_->toJson() + "\n" + brief_ + "\n" + readArtefact(dir_, artefact::design, {}));
            if (!quotesFrom(answer.why, *planEvidence)) {   // A3: deciding words must stand in the plan, else the finding stays open
                if (found.insert(answer.id).second) {
                    const std::string why = "resolution not shown in the plan: " + answer.why;
                    FindingEntry again = entry(FindingEvent::raise, kReviewer, why, {call}, *about);
                    again.disposition = about->needsWork() ? Disposition::now : Disposition::registered;
                    again.grounds = grounds(*about, why);
                    again.marks.push_back(markOf(answer.id));
                    if (const auto id = desk_.raise(cause(round, "open", answer.id), std::move(again)); !id) std::println(stderr, "llm-planner: findings: {}", id.error());
                    PlanFinding& f = reply.findings.emplace_back(*about);
                    f.replaces.clear();
                    f.outcome = why;
                }
                continue;
            }
        }
        FindingEntry closed = entry(FindingEvent::close, kReviewer, answer.why.empty() ? answer.why : answer.state + ": " + answer.why, {call}, *about);
        closed.closing = "raiser-resolved";
        closed.subject = toString(markOf(answer.id));
        tell(answer.id, cause(round, "close", answer.id), std::move(closed));
    }
    if (reply.verdict == "none") return;
    const bool work = std::ranges::any_of(reply.findings, &PlanFinding::needsWork);
    if (work) reply.verdict = "revise";
    else if (reply.verdict == "revise" && std::ranges::contains(reply.findings, "overruled", &PlanFinding::severity)) reply.verdict = reply.whole ? "accept" : "none";
}

std::vector<PlanFinding> PlanFindings::overdue(const PlanReply& reply, const std::vector<std::string>& asked) const
{
    std::vector<PlanFinding> out;
    const auto before = std::ranges::find_if(rounds_.rbegin(), rounds_.rend(), &PlanReviewRound::judged);
    if (before == rounds_.rend()) return out;
    const auto answers = [](const auto& said, const std::string& id) {
        return std::ranges::contains(said.answers, id, &FindingAnswer::id) || std::ranges::contains(said.findings, id, &PlanFinding::id);
    };
    for (const std::string& id : asked) {
        if (answers(reply, id) || !std::ranges::contains(before->asked, id) || answers(*before, id)) continue;
        if (std::ranges::any_of(rounds_, [&](const PlanReviewRound& r) { return std::ranges::contains(r.alone, id); })) continue;
        if (const FindingRecord* record = desk_.find(id); !record || record->disposition == Disposition::registered) continue;   // worth no call of its own
        if (auto f = said(id)) out.push_back(std::move(*f));
    }
    return out;
}

// ---- Where each stands ------------------------------------------------------------------------------------------------------------------------------------

std::vector<PlanFinding> PlanFindings::open() const
{
    std::vector<PlanFinding> out;
    for (const FindingRecord& record : desk_.all())
        if (isOpen(record) && record.state != ItemState::done && record.disposition == Disposition::now)
            if (auto f = said(record.id)) out.push_back(std::move(*f));
    return out;
}

std::string PlanFindings::disputes() const
{
    std::string disputed, settled;
    for (const FindingRecord& record : desk_.all()) {
        const auto about = said(record.id);
        if (!about) continue;
        const std::string line = "- " + record.id + " " + about->item + ": ";
        const auto ruling = std::ranges::find_if(record.history.rbegin(), record.history.rend(), [](const ToldEntry& t) { return !t.refusal && t.entry.event == FindingEvent::rule; });
        if (const FindingEntry* why = overruledBy(record)) settled += line + about->text + ": refused by the harness: " + why->text + "\n";
        else if (record.state == ItemState::done && ruling != record.history.rend() && ruling->entry.by == kArbitrator) settled += line + about->text + ": ruled: " + ruling->entry.text + "\n";
        else if (const FindingEntry* last = lastSaid(record); isOpen(record) && last && last->event == FindingEvent::giveBack && last->by.role == "contract-owner")
            disputed += line + last->text + "\n";
    }
    std::string out;
    if (!disputed.empty()) out += "\n# Findings Their Authors Dispute\n" + disputed;
    if (!settled.empty()) out += "\n# Settled Findings\n" + settled;
    return out;
}

std::vector<std::pair<const FindingRecord*, PlanFinding>> PlanFindings::registered() const
{
    std::vector<std::pair<const FindingRecord*, PlanFinding>> out;
    for (const FindingRecord& record : desk_.all())
        if (isOpen(record) && record.disposition == Disposition::registered)
            if (auto f = said(record.id)) out.emplace_back(&record, std::move(*f));
    return out;
}

std::vector<PlanFinding> PlanFindings::toAsk() const
{
    std::vector<PlanFinding> out = open();
    for (auto& [record, f] : registered()) {
        const FindingEntry* last = lastSaid(*record);
        const std::string on = "card-line/" + f.item;
        const auto had = last->grounds.find(on);
        const Grounds now = grounds(f);
        if (had != last->grounds.end() && had->second.id != now.find(on)->second.id) out.push_back(std::move(f));
    }
    return out;
}

std::string PlanFindings::minors() const
{
    std::string out;
    for (const auto& [record, f] : registered()) out += "- [" + f.category + "] " + f.item + ": " + f.text + "\n";
    return out.empty() ? out : "\n# Minor Findings of the Review\n" + out;
}

std::map<std::size_t, std::vector<PlanFinding>> PlanFindings::alongside(const std::set<std::size_t>& modules) const
{
    std::map<std::size_t, std::vector<PlanFinding>> out;
    for (const auto& [record, f] : registered()) {
        if (modules_.empty()) { out[0].push_back(f); continue; }
        const PlanRoute to = route(f);
        if (to.together) continue;   // several cards have to change with it, and not all of them are being written
        for (const std::size_t i : to.holders)
            if (modules.contains(i)) out[i].push_back(f);
    }
    return out;
}

bool PlanFindings::leave(PlanReviewRound& round, const std::string& call, const Plan* judged)
{
    bool any = false;
    for (PlanFinding& f : round.findings)
        if (f.id.empty() && (!judged || sameCards(f, *judged) || standsIn(f, *judged, *plan_))) any = raise(f, round.round, call, Disposition::registered) || any;
    return any;
}

// ---- Who is asked -----------------------------------------------------------------------------------------------------------------------------------------

PlanFindings::Asking PlanFindings::handOffs(int round, bool stopping, const std::map<std::string, std::size_t>& added)
{
    Asking out;
    for (const FindingRecord& record : desk_.all()) {   // ruled on in this round: one rule for every side, so they cannot swap
        if (!desk_.told(cause(round, "rule", record.id)) || desk_.told(cause(round, "answer", record.id)) || record.state != ItemState::done) continue;
        const auto f = said(record.id);
        if (!f) continue;
        const PlanRoute to = route(*f);
        PlanHandOff& work = out.work.emplace_back(PlanHandOff{.finding = *f, .holder = {}, .modules = to.holders, .beside = {}});
        work.modules.insert(work.modules.end(), to.beside.begin(), to.beside.end());
    }
    for (const PlanFinding& f : open()) {
        if (stopping && !f.stops()) continue;
        const FindingRecord& record = *desk_.find(f.id);
        PlanRoute to = route(f);
        if (const auto made = added.find(f.id); made != added.end()) {   // its card is written, and whoever it was filed on makes room for it
            std::erase(to.holders, made->second);
            to.holders.insert(to.holders.begin(), made->second);
            std::erase(to.beside, made->second);
        }
        const bool together = to.together || modules_.empty() || added.contains(f.id);
        const auto owner = [&](std::size_t i) { return Actor{"contract-owner", modules_[i]}; };
        std::vector<Actor> roster;
        if (to.together || modules_.empty()) roster.push_back({"contract-owner", {}});
        else if (added.contains(f.id)) roster.push_back(owner(to.holders.front()));
        else {   // one filed on several: the one who has not been asked first
            const std::vector<Actor> asked = record.asked();
            std::vector<std::size_t> order = to.holders;
            std::ranges::stable_sort(order, {}, [&](std::size_t i) { return std::ranges::contains(asked, owner(i)); });
            for (const std::size_t i : order) roster.push_back(owner(i));
        }
        if (roster.empty()) continue;   // nobody's card: it stays open, and the record says so
        std::optional<Actor> holder = record.holder;
        if (!holder) {
            const FindingEntry* last = lastSaid(record);
            if (last && isAnswer(last->event)) continue;   // answered: the reviewer has not looked yet
            roster.push_back(kArbitrator);
            holder = nextHolder(desk_.typeOf(record), record, roster);
            if (!holder) continue;
            if (*holder != kArbitrator) {
                FindingEntry asked = entry(FindingEvent::handOff, kHarness, {}, {}, f);
                asked.to = holder;
                tell(f.id, cause(round, "ask", f.id), std::move(asked));
            }
        }
        if (*holder == kArbitrator) {
            if (f.stops()) out.disputed.push_back(f);
            continue;
        }
        PlanHandOff& work = out.work.emplace_back(PlanHandOff{.finding = f, .holder = *holder, .modules = {}, .beside = to.beside});
        if (together || holder->node.empty()) work.modules = to.holders;
        else if (const auto at = std::ranges::find(modules_, holder->node); at != modules_.end()) work.modules = {static_cast<std::size_t>(at - modules_.begin())};
        for (const std::size_t i : to.holders)
            if (!std::ranges::contains(work.modules, i)) work.beside.push_back(i);
        std::erase_if(work.beside, [&](std::size_t i) { return std::ranges::contains(work.modules, i); });
    }
    return out;
}

void PlanFindings::ruled(int round, const PlanFinding& finding, const Actor& by, const std::vector<std::string>& rules)
{
    FindingEntry asked = entry(FindingEvent::handOff, kHarness, {}, {}, finding);
    asked.to = by;
    tell(finding.id, cause(round, "judge", finding.id), std::move(asked));
    if (rules.empty()) {
        tell(finding.id, cause(round, "unruled", finding.id), entry(FindingEvent::giveBack, by, "its reply held no decision", {}, finding));
        return;
    }
    std::string all;
    for (const std::string& rule : rules) all += (all.empty() ? "" : "; ") + rule.substr(std::min(rule.find_first_not_of(' '), rule.size()));
    FindingEntry ruling = entry(FindingEvent::rule, by, all, {}, finding);
    ruling.amends = {"brief"};
    ruling.grounds["card-line/brief"] = {sub0canvas::contentId(brief_), toString(by)};
    tell(finding.id, cause(round, "rule", finding.id), std::move(ruling));
}

void PlanFindings::answered(int round, const PlanHandOff& asked, const std::vector<ModuleRevision>& revisions, const Plan& were, const std::string& planKey)
{
    const std::string& id = asked.finding.id;
    const std::string step = cause(round, "answer", id);
    if (asked.holder.role.empty()) {   // a ruling is carried out, not answered
        const auto& history = desk_.find(id)->history;
        const auto ruling = std::ranges::find_if(history.rbegin(), history.rend(), [](const ToldEntry& t) { return !t.refusal && t.entry.event == FindingEvent::rule; });
        if (ruling != history.rend()) tell(id, step, entry(FindingEvent::amend, ruling->entry.by, "the cards were written again to it", {planKey}, asked.finding));
        return;
    }
    const HolderAnswer answer = answerOf(id, asked.modules, revisions, modules_, [&](std::size_t i) { return cardsOf(were, modules_[i]) != cardsOf(*plan_, modules_[i]); });
    switch (modules_.empty() ? (were.toJson() != plan_->toJson() ? HolderAnswer::Kind::changed : HolderAnswer::Kind::same) : answer.kind) {
        case HolderAnswer::Kind::none: return;
        case HolderAnswer::Kind::refused: {
            FindingEntry fixed = entry(FindingEvent::withdraw, kHarness, answer.why, {planKey}, asked.finding);
            fixed.closing = kFixedByHarness;
            tell(id, step, std::move(fixed));
            std::println(stderr, "llm-planner: plan-review: {} {} is overruled: its revision was refused twice by the harness: {}", asked.finding.category, asked.finding.item, answer.why);
            return;
        }
        case HolderAnswer::Kind::disputed: {
            FindingEntry back = entry(FindingEvent::giveBack, asked.holder, answer.why, {}, asked.finding);
            back.to = answer.whose;
            tell(id, step, std::move(back));
            return;
        }
        case HolderAnswer::Kind::changed: tell(id, step, entry(FindingEvent::check, asked.holder, "the card was written again", {planKey}, asked.finding)); return;
        case HolderAnswer::Kind::same: tell(id, step, entry(FindingEvent::giveBack, asked.holder, "the card was left as it was", {}, asked.finding)); return;
    }
}

bool PlanFindings::acted(int round) const
{
    return std::ranges::any_of(desk_.all(), [&](const FindingRecord& record) { return desk_.told(cause(round, "answer", record.id)); });
}

void PlanFindings::putBack(int round, const std::string& planKey, const Plan& dropped)
{
    bool added = false;
    for (const PlanReviewRound& r : rounds_)
        if (r.round > round) added = droppedRounds_.insert(r.round).second || added;
    if (added && desk_.session().isOpen()) {
        std::string list;
        for (const int r : droppedRounds_) list += (list.empty() ? "" : ",") + std::to_string(r);
        (void)desk_.note(kDroppedRounds, std::move(list));
    }
    std::vector<std::string> ids;
    for (const FindingRecord& record : desk_.all()) ids.push_back(record.id);
    for (const std::string& id : ids) {
        const FindingRecord& record = *desk_.find(id);
        const auto about = said(id);
        if (!about) continue;
        if (roundOf(desk_.causeOf(record.first())) > round) {
            if (!isOpen(record) || standsIn(*about, dropped, *plan_) || (record.disposition == Disposition::registered && sameCards(*about, dropped))) continue;
            FindingEntry gone = entry(FindingEvent::withdraw, kHarness, "the plan it was found in was not taken", {planKey}, *about);
            gone.closing = kNotTaken;
            tell(id, cause(round, "back", id), std::move(gone));
        } else if (record.state == ItemState::verified && roundOf(desk_.causeOf(record.history.back().entry)) > round) {
            FindingEntry again = entry(FindingEvent::reopen, kHarness, "the revision that settled it was not taken", {planKey}, *about);
            const auto closed = record.history.back().entry.grounds.find("card-line/" + about->item);
            if (closed != record.history.back().entry.grounds.end() && closed->second.id == again.grounds["card-line/" + about->item].id) continue;   // that card was kept
            tell(id, cause(round, "back", id), std::move(again));
        }
    }
}

int PlanFindings::raisedThoughRuled() const
{
    int most = 0;
    for (const FindingRecord& record : desk_.all())
        if (isOpen(record) && std::ranges::any_of(record.history, [](const ToldEntry& t) { return !t.refusal && t.entry.event == FindingEvent::rule && t.entry.by == kArbitrator; }))
            most = std::max(most, record.repeats() + 1);
    return most;
}

// ---- What a plan may be accepted with ---------------------------------------------------------------------------------------------------------------------

std::vector<PlanFinding> PlanFindings::stopping() const
{
    std::vector<PlanFinding> out = open();
    std::erase_if(out, [](const PlanFinding& f) { return !f.stops(); });
    return out;
}

bool PlanFindings::churned(int round) const
{
    int raised = 0, closed = 0;
    for (const FindingRecord& record : desk_.all()) {
        const auto f = said(record.id);
        if (!f || !f->stops()) continue;
        if (roundOf(desk_.causeOf(record.first())) == round) ++raised;
        else if (desk_.told(cause(round, "close", record.id)) && !isOpen(record)) ++closed;
    }
    return raised >= closed;
}

bool PlanFindings::localised(const PlanFinding& finding) const
{
    const PlanRoute to = route(finding);
    if (to.together || to.holders.size() != 1 || cardsOf(*plan_, modules_[to.holders.front()]).empty() || finding.saysGateCannotPass()) return false;
    const std::size_t at = finding.text.rfind("Fix:");   // what it asks for; the fault itself may well be told by what another module does
    const std::string asks = at == std::string::npos ? finding.text : finding.text.substr(at);
    // A finding filed on a test-* item whose text/fix contradicts or conflicts with its dev-* counterpart cannot be safely carried to the worker.
    if (finding.item.starts_with("test-")) {
        const std::string devId = "dev-" + finding.item.substr(5);
        if (asks.contains(devId)) return false;
        static const std::regex conflictWords(R"(\b(?:conflict\w*|disagree\w*|mismatch\w*|inconsisten\w*|differ\w*|contradict\w*|contrary|against|instead of|vs\.?|whereas|while)\b)", std::regex::icase);
        if (finding.text.contains(devId) && std::regex_search(finding.text, conflictWords)) return false;
    }
    for (const std::size_t named : leavesNamed(asks, modules_))
        if (named != to.holders.front()) return false;
    std::set<std::string> dependsOn;
    for (const WorkItem& item : plan_->items)
        if (leavesForFinding(item.id, modules_) == to.holders) dependsOn.insert(item.deps.begin(), item.deps.end());
    const auto imported = [&asks](std::size_t at) {   // `./app-court.js`, or "import { lineCall } from src/app-court.js"
        const std::string_view before = std::string_view{asks}.substr(at > 80 ? at - 80 : 0, std::min<std::size_t>(at, 80));
        return before.ends_with("./") || before.contains("import");
    };
    for (const WorkItem& item : plan_->items) {
        if (leavesForFinding(item.id, modules_) == to.holders) continue;
        for (const std::string& file : item.files) {
            const std::string name = std::filesystem::path{file}.filename().string();
            for (std::size_t at = asks.find(name); at != std::string::npos; at = asks.find(name, at + 1))
                if (!dependsOn.contains(item.id) || !imported(at)) return false;
        }
    }
    return true;
}

bool PlanFindings::conflictFree(const std::vector<PlanFinding>& findings) const
{
    std::map<std::size_t, std::vector<PlanFinding>> byModule;
    std::set<std::size_t> touched;
    for (const PlanFinding& f : findings) {
        const PlanRoute to = route(f);
        if (to.holders.size() != 1) return false;
        touched.insert(to.holders.front());
        byModule[to.holders.front()].push_back(f);
    }
    for (const PlanFinding& existing : carried()) {
        const PlanRoute to = route(existing);
        if (to.holders.size() == 1 && touched.contains(to.holders.front())) byModule[to.holders.front()].push_back(existing);
    }
    for (const PlanFinding& other : open()) {
        if (!other.needsWork()) continue;
        const PlanRoute to = route(other);
        if (to.holders.size() == 1 && touched.contains(to.holders.front())) {
            auto& bucket = byModule[to.holders.front()];
            if (std::ranges::none_of(bucket, [&](const PlanFinding& had) { return !had.id.empty() && had.id == other.id; })) bucket.push_back(other);
        }
    }
    for (const auto& [module, list] : byModule)
        for (std::size_t i = 0; i < list.size(); ++i)
            for (std::size_t j = i + 1; j < list.size(); ++j)
                if (conflictsOnModule(list[i], list[j])) return false;
    return true;
}

bool PlanFindings::carriable(const PlanFinding& finding) const
{
    const FindingRecord& record = *desk_.find(finding.id);
    const bool answered = std::ranges::any_of(record.history, [](const ToldEntry& t) { return !t.refusal && isAnswer(t.entry.event); });
    return localised(finding) && answered && !record.holder && record.state == ItemState::open;
}

void PlanFindings::carryOne(int round, const PlanFinding& finding, const std::string& planKey)
{
    std::string slug = modules_[route(finding).holders.front()];
    std::ranges::replace(slug, '.', '-');
    FindingEntry carried = entry(FindingEvent::carry, kHarness, {}, {planKey}, finding);
    carried.to = Actor{"author", "dev-" + slug};
    tell(finding.id, cause(round, "carry", finding.id), std::move(carried));
}

bool PlanFindings::carry(int round, const std::vector<PlanFinding>& findings, const std::string& planKey)
{
    if (!std::ranges::all_of(findings, [&](const PlanFinding& f) { return carriable(f); }) || !conflictFree(findings)) return false;
    std::map<std::size_t, std::vector<PlanFinding>> kept;
    for (const PlanFinding& existing : carried()) {
        const PlanRoute to = route(existing);
        if (to.holders.size() == 1) kept[to.holders.front()].push_back(existing);
    }
    for (const PlanFinding& f : findings) {
        const std::size_t mod = route(f).holders.front();
        const auto dup = std::ranges::find_if(kept[mod], [&](const PlanFinding& had) { return isDuplicateFinding(had, f); });
        if (dup != kept[mod].end()) {
            FindingEntry gone = entry(FindingEvent::withdraw, kHarness, "duplicate of " + dup->id, {planKey}, f);
            gone.closing = kNotTaken;
            tell(f.id, cause(round, "dedup", f.id), std::move(gone));
            continue;
        }
        carryOne(round, f, planKey);
        kept[mod].push_back(f);
    }
    return true;
}

void PlanFindings::carryMajors(int round, const std::string& planKey)
{
    const std::vector<PlanFinding> allOpen = open();
    std::set<std::size_t> blockedModules;
    std::map<std::size_t, std::vector<PlanFinding>> openByModule;
    for (const PlanFinding& f : allOpen) {
        if (!f.needsWork()) continue;
        const PlanRoute to = route(f);
        if (to.holders.size() != 1) continue;
        const std::size_t mod = to.holders.front();
        openByModule[mod].push_back(f);
        if (f.stops()) {
            const FindingRecord* rec = desk_.find(f.id);
            if (!rec || !rec->carriedBy) blockedModules.insert(mod);
        }
    }
    std::map<std::size_t, std::vector<PlanFinding>> kept;
    for (const PlanFinding& existing : carried()) {
        const PlanRoute to = route(existing);
        if (to.holders.size() != 1) continue;
        kept[to.holders.front()].push_back(existing);
        if (std::ranges::none_of(openByModule[to.holders.front()], [&](const PlanFinding& had) { return !had.id.empty() && had.id == existing.id; }))
            openByModule[to.holders.front()].push_back(existing);
    }
    for (const PlanFinding& f : allOpen) {
        if (!f.needsWork() || !carriable(f)) continue;
        const std::size_t mod = route(f).holders.front();
        if (blockedModules.contains(mod)) continue;
        const auto& peers = openByModule[mod];
        if (std::ranges::any_of(peers, [&](const PlanFinding& other) { return other.id != f.id && conflictsOnModule(f, other); })) continue;
        if (std::ranges::any_of(kept[mod], [&](const PlanFinding& had) { return isDuplicateFinding(had, f); })) continue;
        carryOne(round, f, planKey);
        kept[mod].push_back(f);
    }
}

std::vector<PlanFinding> PlanFindings::carried() const
{
    std::vector<PlanFinding> out;
    for (const FindingRecord& record : desk_.all())
        if (isOpen(record) && record.carriedBy)
            if (auto f = said(record.id)) out.push_back(std::move(*f));
    return out;
}

std::vector<std::string> PlanFindings::modulesOf(const PlanFinding& finding) const
{
    const PlanRoute to = route(finding);
    std::vector<std::string> out;
    for (const auto* named : {&to.holders, &to.beside})
        for (const std::size_t i : *named) out.push_back(modules_[i]);
    return out;
}

}  // namespace sub0squad::planning
