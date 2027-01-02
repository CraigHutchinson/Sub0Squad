#include "job_args.hpp"
#include "sub0canvas/content_id.hpp"
#include "sub0squad/finding_desk.hpp"
#include "sub0squad/work_findings.hpp"
#include "sub0squad/enhance.hpp"
#include "sub0squad/finding_route.hpp"

#include "sub0squad/gate_records.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/referee.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/review.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0squad/stance.hpp"
#include "sub0squad/verdict.hpp"

#include "evidence.hpp"
#include "file_util.hpp"
#include "json_util.hpp"
#include "model_rows.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <print>
#include <regex>
#include <sstream>

namespace sub0squad {

namespace fs = std::filesystem;

namespace {

constexpr std::string_view kBegin = "<!-- sub0squad:enhancements -->";
constexpr std::string_view kEnd = "<!-- /sub0squad:enhancements -->";
constexpr std::string_view kAsk = "Improve what the review registered for later, keeping the contract and every passing behaviour:";
constexpr std::string_view kRebuildNote = "\n[REBUILD PERMITTED: if small tweaks still look weak or primitive, discard and rebuild this component cleanly with higher craft while preserving its public contract and passing tests.]";
/// What a worker's concern may take of a node's guidance (`nextRound`'s 4000): half, so the review's own findings still fit beside it.
constexpr std::size_t kConcernRoom = 2000;
/// A concern is worth more than a finding a review rated 1: a worker stopped short of what it was asked for it, or proposed better.
constexpr int kConcernValue = 2;

/// The node a concern of `raiser` goes to: "whoever owns what you name" (the CONCERN syntax), the first node of the plan whose file it names, else the raiser.
[[nodiscard]] std::string concernOwner(const Plan* plan, const std::string& raiser, std::string_view text)
{
    if (plan)
        for (const WorkItem& item : plan->items)
            if (item.id != raiser && std::ranges::any_of(item.files, [&](const std::string& file) { return text.contains(file); })) return item.id;
    return raiser;
}

/// Whether a concern opens by saying that there is nothing to raise (beyond the bare "none" `saysNothing` reads).
[[nodiscard]] bool saysNothingWrong(std::string_view text)
{
    if (saysNothing(text)) return true;
    static const std::regex opening{R"(^\W*(nothing (i could not|(is )?(wrong|to (report|raise|flag|add|declare|change))|needs? (a )?(change|changing|fix))|)"
                                    R"((none|no (concern|issue|problem|blocker|objection|change)s?( (to (report|raise|flag|declare)|found|needed|is needed))?) *([.;:!\n]|$)))",
                                    std::regex::icase | std::regex::optimize};
    const std::string_view first = text.substr(0, text.find_first_of(".;\n"));
    for (const std::string_view but : {" but ", " however", " except", " apart from", " other than"})
        if (first.contains(but)) return false;
    return std::regex_search(text.begin(), text.end(), opening);
}

/// What `taken` keys named is held against the nodes of `reopened` for which `putBack` holds: asked for, and not landed.
void keepUnlanded(Enhancement& record, const std::set<std::string>& taken, const std::function<bool(const std::string&)>& putBack)
{
    for (const RegisteredFinding& f : record.registered)
        if (taken.contains(f.key) && putBack(f.node)) record.unlanded[f.node].insert(f.files.begin(), f.files.end());
}

std::vector<std::string> evidenceOf(const RegisteredFinding& f)
{
    std::vector<std::string> ev{
        "enhance:key=" + f.key,
        "enhance:node=" + f.node,
        "enhance:value=" + std::to_string(f.value),
    };
    if (!f.anchor.empty()) ev.push_back("enhance:anchor=" + f.anchor);
    if (!f.from.empty()) ev.push_back("enhance:from=" + f.from);
    for (const std::string& file : f.files) ev.push_back("enhance:file=" + file);
    if (f.elsewhere) ev.push_back("enhance:elsewhere=1");
    if (!f.mode.empty()) ev.push_back("enhance:mode=" + f.mode);
    if (!f.screenshot.empty()) ev.push_back("enhance:screenshot=" + f.screenshot);
    if (f.joins) ev.push_back("enhance:joins=1");
    if (!f.recordOnly.empty()) ev.push_back("enhance:recordOnly=" + f.recordOnly);
    return ev;
}

std::string metaDigest(std::string_view text, const std::vector<std::string>& ev)
{
    std::string joined{text};
    joined.push_back('\n');
    for (const std::string& one : ev) { joined += one; joined.push_back('\n'); }
    return sub0canvas::contentId(joined);
}

std::optional<RegisteredFinding> registeredFromEvidence(const FindingEntry& entry)
{
    RegisteredFinding out;
    out.text = entry.text;
    bool hasKey = false;
    for (const std::string& item : entry.evidence) {
        const std::string_view sv{item};
        if (sv.starts_with("enhance:key=")) { out.key = std::string{sv.substr(12)}; hasKey = true; }
        else if (sv.starts_with("enhance:node=")) out.node = std::string{sv.substr(13)};
        else if (sv.starts_with("enhance:value=")) out.value = std::atoi(item.c_str() + 14);
        else if (sv.starts_with("enhance:anchor=")) out.anchor = std::string{sv.substr(15)};
        else if (sv.starts_with("enhance:from=")) out.from = std::string{sv.substr(13)};
        else if (sv.starts_with("enhance:file=")) out.files.insert(std::string{sv.substr(13)});
        else if (sv == "enhance:elsewhere=1") out.elsewhere = true;
        else if (sv.starts_with("enhance:mode=")) out.mode = std::string{sv.substr(13)};
        else if (sv.starts_with("enhance:screenshot=")) out.screenshot = std::string{sv.substr(19)};
        else if (sv == "enhance:joins=1") out.joins = true;
        else if (sv.starts_with("enhance:recordOnly=")) out.recordOnly = std::string{sv.substr(19)};
    }
    if (!hasKey) return std::nullopt;
    return out;
}

int roundFromEvidence(const std::vector<std::string>& evidence)
{
    for (const std::string& item : evidence)
        if (item.starts_with("enhance:round=")) return std::atoi(item.c_str() + 14);
    return -1;
}

}  // namespace

std::string Enhancement::toJson() const
{
    json::Writer w;
    w.beginObject().kv("schema", "enhancement-2").kv("round", static_cast<std::int64_t>(round));
    w.key("pending").beginObject();
    for (const auto& [node, guidance] : pending) w.kv(node, guidance);
    w.endObject().key("reopened").beginObject();
    for (const auto& [node, pass] : reopened) w.kv(node, pass);
    w.endObject();
    if (!craftScores.empty()) {
        w.key("craftScores").beginArray();
        for (int s : craftScores) w.num(static_cast<std::int64_t>(s));
        w.endArray();
    }
    if (!stillWeak.empty()) {
        w.key("stillWeak").beginArray();
        for (const std::string& s : stillWeak) w.str(s);
        w.endArray();
    }
    w.kvBool("ended", ended).endObject();
    return w.take() + "\n";
}

Enhancement Enhancement::fromJson(const std::string& text)
{
    Enhancement out;
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string_view key = json::keyOf(f);
                if (key == "round") out.round = static_cast<int>(static_cast<std::int64_t>(f.value().get_int64()));
                else if (key == "pending") { for (auto entry : f.value().get_object()) out.pending[std::string{json::keyOf(entry)}] = json::toString(entry.value()); }
                else if (key == "reopened") { for (auto entry : f.value().get_object()) { const std::string node{json::keyOf(entry)}; out.reopened[node] = static_cast<int>(static_cast<std::int64_t>(entry.value().get_int64())); } }
                else if (key == "craftScores") { for (auto s : f.value().get_array()) out.craftScores.push_back(static_cast<int>(static_cast<std::int64_t>(s.value().get_int64()))); }
                else if (key == "stillWeak") { for (auto s : f.value().get_array()) out.stillWeak.push_back(json::toString(s.value())); }
                else if (key == "ended") out.ended = f.value().get_bool();
            }
        });
    } catch (const simdjson::simdjson_error&) { return {}; }
    return out;
}

Enhancement loadEnhancement(const fs::path& sandbox)
{
    Enhancement out = Enhancement::fromJson(readArtefact(sandbox, artefact::enhancement, {}));
    const auto desk = FindingDesk::read(sandbox, kEnhanceDesk);
    if (!desk) return out;
    for (const FindingRecord& rec : desk->all()) {
        std::optional<RegisteredFinding> parsed;
        for (const ToldEntry& told : rec.history) {
            if (told.refusal || told.entry.event != FindingEvent::raise) continue;
            if (auto f = registeredFromEvidence(told.entry)) parsed = std::move(*f);
        }
        if (!parsed) continue;
        int handOffRound = -1;
        bool wasTaken = false;
        bool wasRolledBack = false;
        bool wasUnlanded = false;
        for (const ToldEntry& told : rec.history) {
            if (told.refusal) continue;
            const FindingEntry& e = told.entry;
            if (e.event == FindingEvent::handOff) {
                const int r = roundFromEvidence(e.evidence);
                if (r >= 0 && r <= out.round) {
                    wasTaken = true;
                    handOffRound = std::max(handOffRound, r);
                    wasUnlanded = false;
                    wasRolledBack = false;
                }
            } else if (e.event == FindingEvent::giveBack) {
                const int r = roundFromEvidence(e.evidence);
                if (r >= 0 && r <= out.round) wasUnlanded = true;
            } else if (e.event == FindingEvent::check) {
                const int r = roundFromEvidence(e.evidence);
                if (r >= 0 && r <= out.round) wasUnlanded = false;
            } else if (e.event == FindingEvent::withdraw && e.closing == kNotTaken) {
                const int r = roundFromEvidence(e.evidence);
                if (r >= 0 && r <= out.round) wasRolledBack = true;
            }
        }
        if (wasTaken) out.taken.insert(parsed->key);
        if (wasRolledBack) {
            out.rolledBack.insert(parsed->key);
            out.unlanded[parsed->node].insert(parsed->files.begin(), parsed->files.end());
        } else if (wasUnlanded) {
            out.unlanded[parsed->node].insert(parsed->files.begin(), parsed->files.end());
        }
        if (wasTaken && !wasRolledBack && handOffRound == out.round && (rec.holder.has_value() || !out.reopened.empty()))
            out.latest.insert(parsed->key);
        out.registered.push_back(std::move(*parsed));
    }
    return out;
}

std::expected<void, std::string> saveEnhancement(const fs::path& sandbox, const Enhancement& record, const std::string& actor)
{
    auto desk = FindingDesk::open(sandbox, kEnhanceDesk);
    if (!desk) return std::unexpected(desk.error());
    if (!desk->session().isOpen())
        if (const auto begun = desk->begin({}); !begun) return std::unexpected(begun.error());

    const auto findIdByKey = [&](const std::string& key) -> std::string {
        const Mark mark{MarkKind::fingerprint, key};
        for (const FindingRecord& r : desk->all())
            if (std::ranges::contains(r.marks, mark)) return r.id;
        return {};
    };
    const auto activeRoundOf = [](const FindingRecord& r, int fallback) {
        int found = -1;
        for (const ToldEntry& t : r.history)
            if (!t.refusal && t.entry.event == FindingEvent::handOff) found = std::max(found, roundFromEvidence(t.entry.evidence));
        return found >= 0 ? found : fallback;
    };

    for (const RegisteredFinding& f : record.registered) {
        std::vector<std::string> ev = evidenceOf(f);
        const std::string digest = metaDigest(f.text, ev);
        const std::string existingId = findIdByKey(f.key);
        const std::string groundKey = f.node.empty() ? "work" : "work/" + f.node;
        if (existingId.empty()) {
            FindingEntry entry;
            entry.by = Actor{"reviewer", f.node};
            entry.text = f.text;
            entry.disposition = Disposition::registered;
            entry.marks = {{MarkKind::fingerprint, f.key}};
            entry.evidence = std::move(ev);
            entry.grounds = {{groundKey, {"registered", ""}}};
            if (const auto id = desk->raise("register/" + f.key, std::move(entry)); !id) return std::unexpected(id.error());
        } else if (const FindingRecord* existing = desk->find(existingId)) {
            if (record.rolledBack.contains(f.key) || !isOpen(*existing)) continue;
            std::optional<RegisteredFinding> cur;
            for (const ToldEntry& t : existing->history)
                if (!t.refusal && t.entry.event == FindingEvent::raise)
                    if (auto parsed = registeredFromEvidence(t.entry)) cur = std::move(*parsed);
            if (!cur || metaDigest(cur->text, evidenceOf(*cur)) != digest) {
                FindingEntry entry;
                entry.by = Actor{"reviewer", f.node};
                entry.text = f.text;
                entry.disposition = Disposition::registered;
                entry.marks = {{MarkKind::fingerprint, f.key}};
                entry.evidence = std::move(ev);
                entry.grounds = {{groundKey, {"meta:" + digest, ""}}};
                if (const auto id = desk->raise("meta/" + f.key + "/" + digest, std::move(entry)); !id) return std::unexpected(id.error());
            }
        }
    }

    for (const RegisteredFinding& f : record.registered) {
        if (f.node.empty()) continue;
        const std::string fid = findIdByKey(f.key);
        if (fid.empty()) continue;
        const bool isTaken = record.taken.contains(f.key) || record.latest.contains(f.key) || record.rolledBack.contains(f.key);
        if (!isTaken) continue;
        const FindingRecord* existing = desk->find(fid);
        if (!existing) continue;
        const bool alreadyHandedOff = std::ranges::any_of(existing->history, [](const ToldEntry& t) { return !t.refusal && t.entry.event == FindingEvent::handOff; });
        const int r = alreadyHandedOff ? activeRoundOf(*existing, record.round) : record.round;
        const std::string groundKey = "work/" + f.node;
        const std::string roundTag = std::format("r{}", r);
        if (!alreadyHandedOff) {
            FindingEntry promote;
            promote.by = Actor{"reviewer", f.node};
            promote.text = std::format("taken up in enhancement round {}", r);
            promote.disposition = Disposition::now;
            promote.marks = {{MarkKind::fingerprint, f.key}};
            promote.evidence = {std::format("enhance:round={}", r)};
            promote.grounds = {{groundKey, {roundTag, ""}}};
            if (const auto id = desk->raise(std::format("{}/take-raise/{}", roundTag, f.key), std::move(promote)); !id) return std::unexpected(id.error());

            FindingEntry hand;
            hand.event = FindingEvent::handOff;
            hand.by = Actor{"harness", ""};
            hand.to = Actor{"author", f.node};
            hand.text = std::format("enhancement round {}", r);
            hand.evidence = {std::format("enhance:round={}", r)};
            hand.grounds = {{groundKey, {roundTag, ""}}};
            (void)desk->tell(fid, std::format("{}/take/{}", roundTag, f.key), std::move(hand));
        }
        existing = desk->find(fid);
        if (!existing) continue;
        if (record.rolledBack.contains(f.key)) {
            if (isOpen(*existing)) {
                FindingEntry back;
                back.event = FindingEvent::withdraw;
                back.by = Actor{"harness", ""};
                back.closing = std::string{kNotTaken};
                back.text = std::format("enhancement round {} was rolled back", r);
                back.evidence = {std::format("enhance:round={}", r), "enhance:rollback=1"};
                back.grounds = {{groundKey, {roundTag, ""}}};
                (void)desk->tell(fid, std::format("{}/rollback/{}", roundTag, f.key), std::move(back));
            }
        } else if (!record.latest.contains(f.key) && existing->holder.has_value()) {
            const auto unlanded = record.unlanded.find(f.node);
            const bool failed = unlanded != record.unlanded.end() && std::ranges::includes(unlanded->second, f.files);
            if (failed) {
                FindingEntry ret;
                ret.event = FindingEvent::giveBack;
                ret.by = *existing->holder;
                ret.text = std::format("enhancement round {} did not land on '{}'", r, f.node);
                ret.evidence = {std::format("enhance:round={}", r), "enhance:unlanded=1"};
                ret.grounds = {{groundKey, {roundTag, ""}}};
                (void)desk->tell(fid, std::format("{}/unlanded/{}", roundTag, f.key), std::move(ret));
            } else {
                FindingEntry done;
                done.event = FindingEvent::check;
                done.by = *existing->holder;
                done.text = std::format("enhancement round {} landed on '{}'", r, f.node);
                done.evidence = {std::format("enhance:round={}", r), "enhance:landed=1"};
                done.grounds = {{groundKey, {roundTag, ""}}};
                (void)desk->tell(fid, std::format("{}/landed/{}", roundTag, f.key), std::move(done));
            }
        }
    }

    if (const auto written = writeArtefact(sandbox, artefact::enhancement, {}, record.toJson(), actor); !written) return std::unexpected(written.error());
    return {};
}

std::vector<RegisteredFinding> registeredFindings(const fs::path& sandbox)
{
    std::vector<RegisteredFinding> out;
    std::set<std::string> seen;
    const auto plan = Plan::fromJson(readArtefact(sandbox, artefact::plan, {}));
    const RunArtefacts record = RunArtefacts::load(sandbox);
    std::set<std::string> repaired;   // the accepted files that are now as the validation left them
    if (plan)
        for (const WorkItem& item : plan->items)
            for (const auto& [path, by] : acceptedBy(sandbox, item.id))
                if (by == "validator") repaired.insert(path);
    std::set<std::string> settled;   // what a judge put right on the card or the test since it was said
    for (const ArtefactRevision& held : record.everything(artefact::referee))
        if (const auto judged = judgementFromJson(held.text)) settled.insert(judged->settles.begin(), judged->settles.end());
    constexpr const char* kSettled = "a judge settled it between the card and the tests";
    // The gaps the harness itself made: tests it set aside. Asking for one back fails as it did (calc-haiku-full-18, -20).
    std::vector<SetAside> setAside;
    for (Gap& gap : setAsideTests(sandbox)) setAside.push_back(std::move(gap.test));
    const auto ofItsFile = [&](const std::string& node, const std::string& file) {   // it writes the test file, or is judged by that one alone
        const WorkItem* item = plan ? plan->find(node) : nullptr;
        return item && (std::ranges::contains(item->files, file) || (item->gate.tests.size() == 1 && item->gate.tests.front() == file));
    };
    const auto add = [&](RegisteredFinding found, const ArtefactPlace& raisedAt, bool concern) {
        const auto keep = [&](RegisteredFinding one) {   // whoever acts on it has its own card: a statement of another's is said whole
            const WorkItem* said = plan && one.node != raisedAt.node ? plan->find(raisedAt.node) : nullptr;
            if (said) one.text = namingStatements(one.text, *said);
            return one;
        };
        const int accepted = acceptedPassIn(record.text(artefact::acceptance, {raisedAt.node}));
        found.elsewhere = accepted > 0 && raisedAt.pass != accepted;
        found.files = filesNamed(plan ? &*plan : nullptr, found.text + " " + found.anchor);
        if (concern && !found.files.empty() && std::ranges::includes(repaired, found.files)) found.elsewhere = true;
        // The author of the accepted pass had the files in hand and delivered them: what it says of them is no second request for them.
        const WorkItem* own = plan ? plan->find(found.node) : nullptr;
        // It is about the test, by its title, number or lines, or it misses evidence in a file that a test was taken out of.
        if (found.recordOnly.empty() && std::ranges::any_of(setAside, [&](const SetAside& test) {
                return test.meantBy(found.text + " " + found.anchor, ofItsFile(raisedAt.node, test.file)) || (found.joins && own && std::ranges::contains(own->files, test.file));
            }))
            found.recordOnly = "the harness set that test aside as a known gap";
        if (concern && found.recordOnly.empty() && found.node == raisedAt.node && accepted > 0 && raisedAt.pass == accepted && own &&
            std::ranges::all_of(found.files, [&](const std::string& file) { return std::ranges::contains(own->files, file); }))
            found.recordOnly = "raised by the author of the accepted pass about its own work";
        // Said on several passes, it is of the accepted one when any of them is.
        if (seen.insert(found.key).second) { out.push_back(keep(std::move(found))); return; }
        if (found.elsewhere) return;
        RegisteredFinding& had = *std::ranges::find(out, found.key, &RegisteredFinding::key);
        if (had.elsewhere) had = keep(std::move(found));
        else {
            if (found.recordOnly.empty()) had.recordOnly.clear();
            had.joins = had.joins && found.joins;
        }
    };
    for (const ArtefactRevision& held : record.everything(artefact::review)) {
        const auto review = reviewFromJson(held.text);
        if (!review) continue;
        if (!record.latest(artefact::acceptance, {review->node})) continue;
        const WorkItem* item = plan ? plan->find(review->node) : nullptr;
        const auto passed = verdictFromJson(record.text(artefact::verdict, {review->node, held.place.pass}));
        for (const Finding& f : review->findings) {
            // A finding that needs another's files is that owner's to act on, whatever was proposed: it never re-opens the node it was found on.
            const auto owner = item ? findingOwner(*plan, *item, f, passed ? passed->passing : std::vector<std::string>{}) : std::nullopt;
            if (!owner && f.proposed != Disposition::registered) continue;
            const std::string node = owner ? *owner : review->node;
            const std::string key = node + "|" + (f.fingerprint.empty() ? f.text : f.fingerprint);
            RegisteredFinding found{node, key, f.text, f.anchor, f.value, owner ? review->node : std::string{}};
            const WorkItem* on = plan ? plan->find(node) : nullptr;
            if (settled.contains(f.fingerprint.empty() ? fingerprintOf(f.text, f.anchor) : f.fingerprint)) found.recordOnly = kSettled;
            else if (saysNotShown(f)) found.recordOnly = "it says what its reviewer was not shown, which is no fault of the work";
            found.joins = f.question == Question::evidence && on && workOf(*on) == Work::tests;
            add(std::move(found), {review->node, held.place.pass}, false);
        }
    }
    // What workers raised on accepted nodes: a concern answered only on a revise or an arbitration would otherwise reach nobody once its node is accepted.
    for (const ArtefactRevision& held : record.everything(artefact::concerns)) {
        const std::string& raiser = held.place.node;
        if (!record.latest(artefact::acceptance, {raiser})) continue;
        for (const Concern& c : recordedConcerns(held.text)) {
            const std::string node = concernOwner(plan ? &*plan : nullptr, raiser, c.text);
            const std::string key = node + "|concern-" + fingerprintOf(c.text, "");
            const std::string text = "a worker's concern (" + (c.kind.empty() ? std::string{"no kind"} : c.kind) + "): " + fitText(c.text, kConcernRoom);
            RegisteredFinding found{node, key, text, "", kConcernValue, node == raiser ? std::string{} : raiser};
            if (!std::ranges::contains(concernKinds(), c.kind)) found.recordOnly = "not a kind of concern";
            else if (saysNothingWrong(c.text)) found.recordOnly = "it says nothing is wrong";
            else if (settled.contains(fingerprintOf(c.text, ""))) found.recordOnly = kSettled;
            add(std::move(found), held.place, true);
        }
    }
    // Persisted visual review findings on `kValidationDesk` (including `minor` aesthetic findings from passing validation rounds).
    if (const std::string visText = openVisualFindings(sandbox); !visText.empty() && plan) {
        std::istringstream in(visText);
        for (std::string line; std::getline(in, line);) {
            const auto b = line.find_first_not_of(" \t-*`");
            if (b == std::string::npos) continue;
            line.erase(0, b);
            if (!line.starts_with("VISUAL_FINDING")) continue;
            const auto parts = splitBars(line, 4);
            if (parts.size() < 4 || parts[3].empty()) continue;
            const std::string& sev = parts[1];
            const std::string& shot = parts[2];
            const std::string& desc = parts[3];
            std::string node = concernOwner(&*plan, "", desc);
            if (node.empty()) {
                for (const WorkItem& it : plan->items)
                    if (workOf(it) == Work::code) node = it.id;   // entry/last code node owns unanchored UI/visual polish
            }
            if (node.empty()) continue;
            const int val = sev == "blocking" ? 3 : sev == "major" ? 3 : 2;
            const std::string key = node + "|visual-" + fingerprintOf(desc, shot);
            RegisteredFinding rf{node, key, "visual review (" + sev + ", " + shot + "): " + desc, shot, val, "visual-reviewer", filesNamed(&*plan, desc), false, "tweak", shot};
            if (seen.insert(rf.key).second) out.push_back(std::move(rf));
        }
    }
    std::ranges::sort(out, [](const RegisteredFinding& a, const RegisteredFinding& b) { return a.value != b.value ? a.value > b.value : a.key < b.key; });
    return out;
}

std::string redoneReason(std::string_view source, std::string_view node) { return std::format("{} changed what '{}' must deliver: it is redone", source, node); }

bool redoneForEnhancement(std::string_view reason) { return reason.starts_with(std::format("{} changed what ", kEnhancementRequest)); }

std::set<std::string> filesNamed(const Plan* plan, std::string_view text)
{
    const auto part = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '-'; };
    std::set<std::string> out;
    if (!plan) return out;
    for (const WorkItem& item : plan->items)
        for (const std::string& file : item.files) {
            const std::string name = file.substr(file.rfind('/') + 1);
            for (std::size_t at = text.find(name); at != std::string_view::npos; at = text.find(name, at + 1))
                if ((at == 0 || !part(text[at - 1])) && (at + name.size() == text.size() || !part(text[at + name.size()]))) { out.insert(file); break; }
        }
    return out;
}

CraftCritique parseCraftCritique(std::string_view text, const Plan* plan, const AcceptedWork& accepted)
{
    CraftCritique out;
    const auto trim = [](std::string_view s) {
        const auto a = s.find_first_not_of(" \t\r");
        if (a == std::string_view::npos) return std::string{};
        const auto b = s.find_last_not_of(" \t\r");
        return std::string{s.substr(a, b - a + 1)};
    };
    const auto lower = [](std::string s) {
        for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    };
    std::istringstream in{std::string{text}};
    for (std::string line; std::getline(in, line);) {
        const auto b = line.find_first_not_of(" \t-*`");
        if (b == std::string::npos) continue;
        line.erase(0, b);
        if (line.starts_with("CRAFT_SCORE:")) {
            const int v = std::atoi(trim(std::string_view{line}.substr(12)).c_str());
            if (v >= 1 && v <= 10) out.score = v;
        } else if (line.starts_with("POLISH_VERDICT:")) {
            const std::string word = lower(trim(std::string_view{line}.substr(15)));
            if (word.starts_with("converged") || word.starts_with("pass")) { out.judged = true; out.converged = true; }
            else if (word.starts_with("improve") || word.starts_with("revise") || word.starts_with("fail")) { out.judged = true; out.converged = false; }
        } else if (line.starts_with("STILL_WEAK")) {
            const auto bar = line.find('|');
            const auto colon = line.find(':');
            const std::size_t sep = bar != std::string::npos ? bar : colon;
            if (sep != std::string::npos) {
                const std::string w = trim(std::string_view{line}.substr(sep + 1));
                if (!w.empty() && lower(w) != "none") out.stillWeak.push_back(w);
            }
        } else if (line.starts_with("STILL_THERE")) {
            const auto parts = splitBars(line, 3);
            const auto digits = parts.size() < 3 ? std::string::npos : parts[1].find_first_of("0123456789");
            if (digits != std::string::npos) out.stillThere.emplace_back(std::atoi(parts[1].c_str() + digits), parts[2]);
        } else if (line.starts_with("CRAFT_FINDING")) {
            // CRAFT_FINDING | <value 1-3> | <cost S|M|L> | <node_id> | <screenshot_file> | <tweak|rebuild> | <description>
            const auto parts = splitBars(line, 7);
            if (parts.size() < 7) continue;
            const int val = std::clamp(std::atoi(parts[1].c_str()), 1, 3);
            std::string node = parts[3];
            const std::string& shot = parts[4];
            std::string mode = lower(parts[5]);
            if (mode != "rebuild") mode = "tweak";
            const std::string& desc = parts[6];
            if (desc.empty()) continue;
            if (plan && !plan->find(node)) {
                // Fall back to file-named owner when critic named a module instead of item id (e.g. `app.corridor` -> `dev-app-corridor`).
                const std::string dashed = [&] {
                    std::string s = node;
                    for (char& c : s) if (c == '.') c = '-';
                    return s;
                }();
                if (plan->find("dev-" + dashed)) node = "dev-" + dashed;
                else if (const std::string byFile = concernOwner(plan, "", desc); !byFile.empty()) node = byFile;
                else continue;
            }
            if (plan) node = fixOwner(*plan, accepted, node, desc);
            const std::string key = node + "|craft-" + fingerprintOf(desc, shot);
            RegisteredFinding rf;
            rf.node = node;
            rf.key = key;
            rf.text = "craft critique" + (shot.empty() ? std::string{} : " (" + shot + ")") + ": " + desc;
            rf.anchor = shot;
            rf.value = val;
            rf.from = "craft-critic";
            rf.files = filesNamed(plan, desc);
            rf.mode = mode;
            rf.screenshot = shot;
            out.findings.push_back(std::move(rf));
        }
    }
    return out;
}

std::vector<RegisteredFinding> targetedFindings(const Enhancement& record)
{
    std::vector<RegisteredFinding> out;
    for (const RegisteredFinding& f : record.registered) {
        const auto unlanded = record.unlanded.find(f.node);
        const bool landed = !record.rolledBack.contains(f.key) && (unlanded == record.unlanded.end() || !std::ranges::includes(unlanded->second, f.files));
        if (record.taken.contains(f.key) && landed) out.push_back(f);
    }
    return out;
}

void checkRepeats(CraftCritique& critique, const std::vector<RegisteredFinding>& targeted, std::string_view now)
{
    const auto wordsOf = [](std::string_view text) {   // of what is said, without "craft critique (<screenshot>): "
        if (const auto end = text.find("): "); end != std::string_view::npos && (text.starts_with("craft critique (") || text.starts_with("visual review ("))) text.remove_prefix(end + 3);
        std::set<std::string> out;
        std::string word;
        for (const char c : std::string{text} + " ") {
            if (std::isalnum(static_cast<unsigned char>(c)) != 0) { word += static_cast<char>(std::tolower(static_cast<unsigned char>(c))); continue; }
            if (word.size() > 3) out.insert(word);
            word.clear();
        }
        return out;
    };
    const auto plain = [](std::string_view text) { std::string out = spaceless(text); std::erase(out, '`'); return out; };   // a critic marks code as Markdown does
    const std::string held = plain(now);
    std::set<std::size_t> shown;   // the targeted findings that words of the product as it is still show
    for (const auto& [number, quote] : critique.stillThere)
        if (const std::string words = plain(quote); number >= 1 && words.size() >= 6 && held.contains(words)) shown.insert(static_cast<std::size_t>(number) - 1);
    for (RegisteredFinding& f : critique.findings) {
        const std::set<std::string> mine = wordsOf(f.text);
        bool repeats = false, still = false;
        for (std::size_t i = 0; i < targeted.size(); ++i) {
            const RegisteredFinding& was = targeted[i];
            const std::set<std::string> theirs = wordsOf(was.text);
            const auto shared = static_cast<std::size_t>(std::ranges::count_if(mine, [&](const std::string& word) { return theirs.contains(word); }));
            // In the calc-haiku-full runs a point said again on one screenshot shared about half of the shorter's words or more (once 48 %) and on another about
            // three quarters; different matters on one screenshot mostly shared under 40 %.
            const std::size_t share = !f.screenshot.empty() && was.text.contains(f.screenshot) ? 45 : 70;
            if (was.node != f.node || shared < 4 || shared * 100 < share * std::min(mine.size(), theirs.size())) continue;
            repeats = true;
            still = still || shown.contains(i);
        }
        if (repeats && !still) f.recordOnly = "targeted before and changed since: said again without words of the product as it is now that show it";
    }
}

void applyCritique(Enhancement& record, const CraftCritique& critique)
{
    if (critique.score >= 1 && critique.score <= 10) {
        if (!record.craftScores.empty() && critique.score <= record.craftScores.back())
            record.ended = true;   // diminishing returns: score did not improve over the previous round
        record.craftScores.push_back(critique.score);
    }
    if (!critique.stillWeak.empty()) record.stillWeak = critique.stillWeak;
    if (critique.judged && critique.converged) record.ended = true;
    if (record.ended && record.stillWeak.empty() && !critique.findings.empty()) {
        for (const RegisteredFinding& f : critique.findings)
            if (f.recordOnly.empty() && record.stillWeak.size() < 3) record.stillWeak.push_back(f.text);
    }
}

Enhancement settledRound(Enhancement record, const std::function<int(const std::string&)>& acceptedPass)
{
    const auto putBack = [&](const std::string& node) {
        const auto was = record.reopened.find(node);
        return was != record.reopened.end() && was->second > 0 && acceptedPass(node) == was->second;
    };
    if (record.reopened.empty() || !record.pending.empty()) return record;   // none to judge, or not applied yet
    keepUnlanded(record, record.latest, putBack);
    record.ended = record.ended || std::ranges::all_of(record.reopened, [&](const auto& entry) { return putBack(entry.first); });
    record.latest.clear();
    record.reopened.clear();
    return record;
}

Enhancement nextRound(const Enhancement& previous, const std::vector<RegisteredFinding>& found, int rounds, int minValue, std::size_t limit,
                      std::size_t maxNodes, bool allowRebuild)
{
    Enhancement next;
    next.round = previous.round;
    next.taken = previous.taken;
    next.rolledBack = previous.rolledBack;
    next.unlanded = previous.unlanded;
    next.craftScores = previous.craftScores;
    next.stillWeak = previous.stillWeak;
    next.ended = previous.ended;
    next.registered = found;
    for (const RegisteredFinding& f : previous.registered)   // what a rebuilt node's fresh reviews no longer repeat is still on record
        if (std::ranges::none_of(found, [&](const RegisteredFinding& g) { return g.key == f.key; })) next.registered.push_back(f);
    if (previous.ended || previous.round >= rounds) return next;
    const auto triedBefore = [&](const RegisteredFinding& f) {   // nothing it names is new to what this node was asked for and could not land
        const auto tried = next.unlanded.find(f.node);
        return tried != next.unlanded.end() && std::ranges::includes(tried->second, f.files);
    };
    std::set<std::string> rebuildNodes;
    const auto take = [&](const RegisteredFinding& f) {
        if (f.node.empty() || f.elsewhere || !f.recordOnly.empty() || f.value < minValue || next.taken.contains(f.key) || triedBefore(f)) return;   // no node owns what it needs: reported, never taken
        if (maxNodes > 0 && !next.pending.contains(f.node) && next.pending.size() >= maxNodes) return;   // worst-first blast-radius cap
        std::string& guidance = next.pending[f.node];
        const bool wantsRebuild = allowRebuild && (f.mode == "rebuild" || previous.reopened.contains(f.node));
        const std::string line = "\n- " + f.text + (f.anchor.empty() ? std::string{} : " (" + f.anchor + ")");
        const std::size_t extra = (wantsRebuild && !rebuildNodes.contains(f.node)) ? kRebuildNote.size() : 0;
        const std::size_t head = guidance.empty() ? kAsk.size() : guidance.size();
        if (head + line.size() + extra > limit) return;
        if (guidance.empty()) guidance = kAsk;
        if (wantsRebuild && rebuildNodes.insert(f.node).second) guidance += kRebuildNote;
        guidance += line;
        next.taken.insert(f.key);
        next.latest.insert(f.key);
    };
    for (const RegisteredFinding& f : found)
        if (!f.joins) take(f);
    if (!next.pending.empty())   // a finding that only joins is taken with a round the others open
        for (const RegisteredFinding& f : found)
            if (f.joins) take(f);
    std::erase_if(next.pending, [](const auto& entry) { return entry.second.empty(); });
    if (!next.pending.empty()) ++next.round;
    return next;
}

std::string withEnhancementSection(const std::string& report, const Enhancement& record)
{
    std::string out = report;
    const auto from = out.find(kBegin);
    if (from != std::string::npos) {
        const auto to = out.find(kEnd, from);
        out.erase(from, to == std::string::npos ? std::string::npos : to + kEnd.size() + 1 - from);
    }
    if (record.registered.empty() && record.craftScores.empty() && record.stillWeak.empty()) return out;
    if (!out.empty() && out.back() != '\n') out += '\n';
    out += std::string{kBegin} + "\n## Registered findings\n\nWhat reviews kept for later, and whether the enhancement stage took it up (" + std::to_string(record.round) + " round(s)).\n\n";
    for (const RegisteredFinding& f : record.registered)
        out += std::format("- [{}] {} (value {}{}): {}\n", record.rolledBack.contains(f.key) ? std::string{"rolled back"} : record.taken.contains(f.key) ? "taken up" : f.elsewhere ? std::string{"not of the accepted work"} : f.recordOnly.empty() ? std::string{"open"} : "on record: " + f.recordOnly,
                           f.node.empty() ? std::string{"no node owns it"} : f.node, f.value, f.from.empty() ? std::string{} : ", raised on " + f.from, f.text);
    if (!record.craftScores.empty()) {
        out += "\n### Craft progression\n\n- Scores by round:";
        for (std::size_t i = 0; i < record.craftScores.size(); ++i)
            out += (i == 0 ? " " : " -> ") + std::to_string(record.craftScores[i]) + "/10";
        out += "\n";
    }
    if (!record.stillWeak.empty()) {
        out += "\n### What remains weak or unchecked\n\n";
        for (const std::string& w : record.stillWeak) out += "- " + w + "\n";
    }
    out += std::string{kEnd} + "\n";
    return out;
}

void noteEnhancementRolledBack(const fs::path& sandbox)
{
    Enhancement record = loadEnhancement(sandbox);
    if (record.latest.empty() && (record.ended || record.rolledBack.empty())) return;
    keepUnlanded(record, record.latest, [](const std::string&) { return true; });
    record.rolledBack.merge(record.latest);
    record.latest.clear();
    record.reopened.clear();
    record.ended = true;
    (void)saveEnhancement(sandbox, record, "gate");
    if (std::error_code ec; fs::exists(sandbox / "report.md", ec)) files::writeFile(sandbox / "report.md", withEnhancementSection(files::slurp(sandbox / "report.md"), record));
}

int runEnhance(const std::vector<std::string>& args)
{
    const fs::path sandbox = jobArg(args, "workflow-dir", "");
    if (sandbox.empty()) { std::println(stderr, "usage: enhance --workflow-dir DIR [--rounds N] [--min-value N] [--polish LEVEL] [--max-nodes-per-round N]"); return 64; }
    const PolishLevel polish = polishLevel(jobArg(args, "polish", ""), jobArg(args, "scope-level", ""));
    const int argRounds = std::max(0, std::atoi(jobArg(args, "rounds", std::to_string(polish.critiqueRounds)).c_str()));
    const int rounds = polish.critiqueRounds == 0 ? 0 : std::min(polish.critiqueRounds, argRounds);
    const int minValue = std::max(1, std::atoi(jobArg(args, "min-value", std::to_string(polish.minValue)).c_str()));
    const std::size_t maxNodes = static_cast<std::size_t>(std::max(0, std::atoi(jobArg(args, "max-nodes-per-round", std::to_string(polish.maxNodesPerRound)).c_str())));
    const auto acceptedPass = [&](const std::string& node) { return acceptedPassIn(readArtefact(sandbox, artefact::acceptance, {node})); };
    Enhancement next = nextRound(settledRound(loadEnhancement(sandbox), acceptedPass), registeredFindings(sandbox), rounds, minValue, 4000, maxNodes, polish.allowRebuild);
    for (const auto& [node, guidance] : next.pending) next.reopened[node] = acceptedPass(node);
    if (const auto saved = saveEnhancement(sandbox, next, "enhance"); !saved) { std::println(stderr, "enhance: {}", saved.error()); return 1; }
    if (std::error_code ec; fs::exists(sandbox / "report.md", ec)) files::writeFile(sandbox / "report.md", withEnhancementSection(files::slurp(sandbox / "report.md"), next));
    std::println("enhance: {} registered, {} node(s) to improve (round {} of {}, polish {})", next.registered.size(), next.pending.size(), next.round, rounds, polish.name);
    return 0;
}

}  // namespace sub0squad
