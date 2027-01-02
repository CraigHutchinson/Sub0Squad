#include "context_scope.hpp"

#include "agent_impl.hpp"
#include "file_util.hpp"
#include "json_util.hpp"
#include "sub0squad/base_product.hpp"
#include "sub0squad/brief_amend.hpp"
#include "sub0squad/briefing.hpp"
#include "sub0squad/design.hpp"
#include "sub0squad/engine.hpp"
#include "sub0squad/gate_records.hpp"
#include "sub0squad/kit_gate.hpp"
#include "sub0squad/part_workflow.hpp"
#include "sub0squad/kit_snapshot.hpp"
#include "sub0squad/last_verdict.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/referee.hpp"
#include "sub0squad/review.hpp"
#include "sub0squad/supplied.hpp"
#include "sub0squad/triage.hpp"
#include "view.hpp"

#include <algorithm>
#include <charconv>
#include <sstream>
#include <utility>

namespace sub0squad::agent {

namespace fs = std::filesystem;

namespace {

std::string planCard(const WorkItem& item)
{
    std::ostringstream card;
    card << "# " << item.id << ": " << item.title << "\n\nFiles: ";
    for (std::size_t i = 0; i < item.files.size(); ++i) card << (i ? ", " : "") << item.files[i];
    card << "\n\n## Contract\n" << item.card.contract << "\n";
    if (!item.card.acceptance.empty()) { card << "\n## Acceptance\n"; for (const auto& line : item.card.acceptance) card << "- " << line << "\n"; }
    if (!item.card.examples.empty()) { card << "\n## Examples\n"; for (const auto& line : item.card.examples) card << "- " << line << "\n"; }
    return card.str();
}

/// What a file declares, for a reader who is not shown its insides.
std::string namesOnly(const std::string& text)
{
    std::string names;
    for (const auto& signature : publicSignatures(text)) names += signature + "\n";
    return names.empty() ? std::string{"(it declares no function)\n"} : names;
}

/// What was arbitrated, ruled of a test or set aside in the passes of `item`.
std::string rulingsOf(const fs::path& dir, const std::string& item, const RunArtefacts& record)
{
    const WorkflowLayout layout{dir};
    std::string decided;
    for (int pass = 1; fs::is_directory(layout.passDir(item, pass)); ++pass) {
        const ArtefactPlace at{item, pass};
        if (const auto ruling = arbitrationFromJson(record.text(artefact::arbitration, at))) {
            decided += "pass " + std::to_string(pass) + ": " + ruling->decision;
            for (const auto& reason : ruling->reasons) decided += "\n- " + reason;
            decided += "\n";
        }
        for (const ArtefactRevision& held : record.history(artefact::referee, at))
            if (const auto judged = judgementFromJson(held.text))
                for (const TestRuling& r : judged->rulings)
                    decided += "pass " + std::to_string(pass) + ": the test `" + r.name + "` of " + r.file +
                               (r.ruling == kUndecided ? " failed, and the judge showed no line of the draft at fault: " : !r.passes ? " failed, " + r.ruling + " at fault: " : r.ruling == "product" ? " and the cards hold together: " : " and a card excluded each other, " + r.ruling + " at fault: ") + r.why + "\n";
        for (const SetAside& gap : setAsideIn(record.text(artefact::gaps, at)))
            decided += "pass " + std::to_string(pass) + ": the test `" + gap.name + "` of " + gap.file + " is set aside: " + gap.why + "\n";
    }
    return decided;
}

/// The sections of a design by module id, each from its `## <id>` heading to the next; what stands before the first is `overview`.
std::map<std::string, std::string> designSections(const std::string& design)
{
    std::map<std::string, std::string> out;
    std::string name = "overview";
    std::istringstream in(design);
    for (std::string line; std::getline(in, line);) {
        if (line.starts_with("## ")) {
            std::istringstream heading(line.substr(3));
            heading >> name;
        }
        out[name] += line + "\n";
    }
    if (const auto first = out.find("overview"); first != out.end() && first->second.find_first_not_of(" \n\r\t") == std::string::npos) out.erase(first);
    return out;
}

constexpr std::string_view kCatalogue = mountOf(Mount::catalogue).path;

/// The answer to a read of the catalogue: `kit-catalogue SYMBOL list FILTERS`, `kit-catalogue SYMBOL show ID` or `kit-catalogue/ID`.
std::string readCatalogue(const KitCatalogue& kits, const ReadRequest& read)
{
    if (read.path.size() > kCatalogue.size()) {
        const auto* kit = kits.find(std::string_view{read.path}.substr(kCatalogue.size() + 1));
        return kit ? answerRead(read, kitDetail(*kit)) : "No kit with that exact ID. Read kit-catalogue to list the IDs.\n";
    }
    const std::string_view action = read.symbol;
    const std::string heading = "=== Kit catalogue (" + (read.symbol.empty() ? std::string{"list"} : read.symbol) + ") ===\n";
    if (read.from != 0 || read.to != 0) return heading + "Use SYMBOL show ID or SYMBOL list with optional filters.\n";
    if (action.starts_with("show ")) {
        const auto* kit = kits.find(action.substr(5));
        return heading + (kit ? kitDetail(*kit) : "No kit with that exact ID. Read kit-catalogue to list the IDs.\n");
    }
    if (action.empty() || action == "list") return heading + kitIndexPage(kits.query());
    if (!action.starts_with("list ")) return heading + "Use SYMBOL show ID or SYMBOL list with optional filters.\n";
    KitQuery query;
    std::size_t page = 0;
    std::string_view filters = action.substr(5);
    while (!filters.empty()) {
        const auto end = filters.find(';');
        const auto filter = filters.substr(0, end);
        const auto eq = filter.find('=');
        const auto key = filter.substr(0, eq);
        const auto value = eq == filter.npos ? std::string_view{} : filter.substr(eq + 1);
        if (key == "page" && page == 0 && !value.empty()) {
            const auto [ptr, ec] = std::from_chars(value.data(), value.data() + value.size(), page);
            if (ec != std::errc{} || ptr != value.data() + value.size() || page == 0) return heading + "Use page=N with N starting at 1.\n";
        } else if (!query.set(key, value)) {
            return heading + "Use task=, theme=, target=, runner=, query= or page= once each, separated by semicolons.\n";
        }
        if (end == filters.npos) break;
        filters.remove_prefix(end + 1);
    }
    return heading + kitIndexPage(kits.query(query), page == 0 ? 1 : page);
}

/// Whether `path` is `asked` or ends in it: a gate names a file by the tail of its path (`app.test.mjs:140`).
bool endsIn(std::string_view path, std::string_view asked) { return path == asked || (path.ends_with(asked) && path[path.size() - asked.size() - 1] == '/'); }

std::string reasonFor(const ContextRule& rule, const std::string& item)
{
    std::string reason{rule.reason};
    if (const auto at = reason.find("{}"); at != std::string::npos) reason.replace(at, 2, item);
    return reason;
}

std::string joined(const std::set<std::string>& names)
{
    std::string out;
    for (const auto& name : names) out += (out.empty() ? "" : ", ") + name;
    return out;
}

struct ParsedShot
{
    std::string file, bodyId, moment;
    std::int64_t bytes = 0;
};

/// Reads the `shots.json` manifest: either a JSON array of `{file, bodyId, bytes, moment}` objects or an object holding `"shots": [...]`.
std::vector<ParsedShot> parseShotsManifest(const std::string& jsonText)
{
    std::vector<ParsedShot> out;
    if (jsonText.empty()) return out;
    try {
        json::PooledParser parser;
        simdjson::padded_string padded{jsonText};
        auto doc = (*parser).iterate(padded);
        const auto readArray = [&](simdjson::ondemand::array arr) {
            for (auto elem : arr) {
                ParsedShot s;
                for (auto field : elem.get_object()) {
                    const std::string_view key = json::keyOf(field);
                    if (key == "file") s.file = json::toString(field.value());
                    else if (key == "bodyId") s.bodyId = json::toString(field.value());
                    else if (key == "bytes") s.bytes = field.value().get_int64();
                    else if (key == "moment") s.moment = json::toString(field.value());
                }
                if (!s.file.empty() && !s.bodyId.empty()) out.push_back(std::move(s));
            }
        };
        const auto type = doc.type().value();
        if (type == simdjson::ondemand::json_type::array) {
            readArray(doc.get_array());
        } else if (type == simdjson::ondemand::json_type::object) {
            for (auto field : doc.get_object())
                if (json::keyOf(field) == "shots") readArray(field.value().get_array());
        }
    } catch (const simdjson::simdjson_error&) {
        return {};
    }
    return out;
}

}  // namespace

const Asker& askerOf(ContextRole role) { return *std::ranges::find(kAskers, role, &Asker::role); }

ContextRole workerRole(Work work) { return work == Work::tests ? ContextRole::tester : ContextRole::author; }

std::string_view toString(Answered how)
{
    switch (how) {
        case Answered::text: return "text";
        case Answered::names: return "names";
        case Answered::denied: return "denied";
        case Answered::planned: return "planned";
        case Answered::unrecorded: return "unrecorded";
        case Answered::noRoom: return "no-room";
    }
    return "unrecorded";
}

void ContextScope::put(Mount mount, const std::string& name, std::string text, std::string origin, std::string item)
{
    std::string path = std::string{mountOf(mount).path} + name;
    entries_[path] = {mount, path, std::move(item), std::move(text), std::move(origin)};
}

void ContextScope::offerParts(const fs::path& dir, std::string_view id)
{
    put(Mount::brief, "parts.md", partBrief(dir, id), "frozen personal modules");
    for (const auto& p : frozenParts(dir, id).search({}))
        put(Mount::brief, "parts/" + p.ref.str() + ".json", p.manifest(), "local part contract and evidence");
}

ContextScope ContextScope::open(const fs::path& dir, const Plan* plan, ContextReader reader, const std::string& request)
{
    ContextScope scope;
    scope.dir_ = dir;
    scope.reader_ = std::move(reader);
    const std::string& mine = scope.reader_.item;
    const RunArtefacts record = RunArtefacts::load(dir, "");

    // What belongs to the workflow: what was asked for, designed and checked.
    const auto whole = [&](Mount mount, const ArtefactKind& kind, const char* name, const char* origin) {
        if (std::string text = record.text(kind, {}); !text.empty()) scope.put(mount, name, std::move(text), origin);
    };
    if (plan && !plan->task.empty()) scope.put(Mount::brief, "request.md", plan->task + "\n", "the request");
    else if (!request.empty()) scope.put(Mount::brief, "request.md", request + "\n", "the request");
    whole(Mount::brief, artefact::designVision, "vision.md", "the design vision");
    whole(Mount::brief, artefact::designBrief, "brief.md", "the design brief");
    whole(Mount::brief, artefact::brief, "answers.json", "what the owner settled");
    whole(Mount::checks, artefact::projectChecks, "project-checks.json", "the checks of the whole product");
    whole(Mount::checks, artefact::validationReport, "validation-report.md", "what the last validation reported");
    whole(Mount::drive, artefact::drive, "drive.txt", "what driving the product showed");
    whole(Mount::accepted, artefact::standalone, "standalone.html", "the standalone deliverable");
    for (ParsedShot& shot : parseShotsManifest(record.text(artefact::shots, {}))) {
        std::string key = std::string{mountOf(Mount::shots).path} + shot.file;
        scope.shots_[std::move(key)] = {std::move(shot.file), std::move(shot.bodyId), std::move(shot.moment), shot.bytes};
    }
    const std::string designBrief = record.text(artefact::designBrief, {});
    std::string obligations;
    for (const Obligation& one : obligationsOf(designBrief)) obligations += one.id + ": " + one.text + "\n";
    if (!obligations.empty()) scope.put(Mount::brief, "obligations.md", std::move(obligations), "the design brief's obligations");
    for (auto& [module, text] : designSections(record.text(artefact::design, {}))) scope.put(Mount::design, module + ".md", std::move(text), "the module design");
    if (std::string decisions = decisionsOf(designBrief); !decisions.empty()) scope.put(Mount::decisions, "plan.md", std::move(decisions), "what the plan review decided");
    if (!plan) {
        if (scope.reader_.role == ContextRole::designer) {
            const std::string kitId = kitOfDesign(designBrief, request, builtinKits());
            if (const KitManifest* kit = builtinKits().find(kitId))
                for (const SuppliedFile& file : suppliedFiles(*kit))
                    if (const KitFile* kf = kit->file(file.path))
                        scope.put(Mount::kit, file.path, kf->content, "supplied by " + kit->id.str());
        }
        return scope;
    }

    scope.items_ = plan->items;
    const WorkItem* item = plan->find(mine);
    if (item) {
        scope.built_ = plan->dependencyClosure(mine);
        scope.built_.insert(mine);
        for (const WorkItem& other : plan->items)
            if (std::ranges::any_of(other.gate.tests, [&](const std::string& test) { return other.id != mine && std::ranges::contains(item->files, test); })) scope.judged_.insert(other.id);
    }
    // The project: the files it starts with, what is accepted over them, and the plan beside the code.
    const auto accepted = acceptedFiles(*plan, dir);
    if (auto mount = resolveParts(dir, *plan, PartAction::verify, {}, mine))
        for (auto& [path, text] : mount->sources) scope.put(Mount::starting, path, std::move(text), "locked part (read only)");
    if (const auto kit = kitOfItem(dir, *plan, mine)) {
        for (auto& [path, text] : startingFiles(*kit, *plan)) scope.put(Mount::starting, path, std::move(text), "the project's starting file");
        for (const SuppliedFile& file : suppliedFiles(*kit)) scope.put(Mount::kit, file.path, kit->file(file.path)->content, "supplied by " + kit->id.str());
    }
    for (const WorkItem& other : plan->items) {
        scope.put(Mount::plan, other.id + ".md", planCard(other), "the plan's card for " + other.id);
        for (const auto& path : other.files)
            if (const auto file = scope.entries_.find(path); file != scope.entries_.end() && !accepted.contains(path)) file->second.origin += ", until " + other.id + " writes it";
    }
    for (const auto& [path, file] : accepted) scope.put(Mount::accepted, path, file.text, "accepted from " + file.item, file.item);
    if (!item) return scope;

    // What the harness and the reviewer said of this item, the last pass's; the earlier ones are under `@passes/`.
    const RunArtefacts own = RunArtefacts::load(dir, mine);
    if (std::string decided = rulingsOf(dir, mine, own); !decided.empty()) scope.put(Mount::decisions, mine + ".md", std::move(decided), "what was arbitrated for " + mine);
    if (std::string owner = own.text(artefact::ownerRequirements, {mine}); !owner.empty()) scope.put(Mount::brief, "owner-" + mine + ".md", std::move(owner), "what the owner asks of " + mine);
    const std::vector<int> passes = own.passes(artefact::gateText, mine);
    const std::string earlier = passes.size() < 2 ? std::string{} : "; earlier passes are under @passes/" + mine + "/";
    const ItemVerdicts verdicts{dir, mine};
    for (const int pass : passes) {
        const GateVerdict said = verdicts.at(pass);
        scope.put(Mount::gate, mine + ".txt", said.told(), "what the harness found at pass " + std::to_string(pass) + (said.current() ? "" : ", under tests that have changed since") + earlier, mine);
        if (const auto review = findingsOf(own, mine, pass))
            scope.put(Mount::findings, mine + ".md", findingsGuidance(*review), "the reviewer's findings on pass " + std::to_string(pass) + earlier, mine);
    }
    return scope;
}

bool ContextScope::isCatalogue(std::string_view path)
{
    return path == kCatalogue || (path.starts_with(kCatalogue) && path[kCatalogue.size()] == '/');
}

const ContextRule* ContextScope::ruleFor(const Entry& entry) const
{
    const auto fits = [&](const ContextRule& rule) {
        if (rule.role != reader_.role || !std::ranges::contains(rule.mounts, entry.mount)) return false;
        switch (rule.whose) {
            case Whose::any: return true;
            case Whose::judged: return judged_.contains(entry.item);
            case Whose::notBuiltWith: return !built_.empty() && !built_.contains(entry.item);
        }
        return false;
    };
    const auto rule = std::ranges::find_if(kContextRules, fits);
    return rule == std::end(kContextRules) ? nullptr : &*rule;
}

std::string ContextScope::pathOf(const std::string& asked, const ProjectTexts& own) const
{
    if (own.contains(asked) || entries_.contains(asked)) return asked;
    std::set<std::string> ends;
    for (const auto& [path, text] : own)
        if (endsIn(path, asked)) ends.insert(path);
    for (const auto& [path, entry] : entries_)
        if (mountOf(entry.mount).path.empty() && endsIn(path, asked)) ends.insert(path);
    return ends.size() == 1 ? *ends.begin() : std::string{};
}

std::vector<ContextScope::Entry> ContextScope::passEntries(const std::string& item, int pass) const
{
    const RunArtefacts record = RunArtefacts::load(dir_, item);
    const ArtefactPlace at{item, pass};
    std::vector<Entry> out;
    if (!record.latest(artefact::gateText, at)) return out;
    const std::string under = std::string{mountOf(Mount::drafts).path} + item + "/p" + std::to_string(pass) + "/", of = " of " + item + ", pass " + std::to_string(pass);
    const auto add = [&](Mount mount, const std::string& name, std::string text, const char* origin) {
        if (!text.empty()) out.push_back({mount, under + name, item, std::move(text), origin + of});
    };
    for (const auto& [path, text] : passFiles(dir_, item, pass)) add(Mount::drafts, "out/" + path, text, "a draft");
    add(Mount::passGate, "gate.txt", ItemVerdicts{dir_, item}.at(pass).told(), "what the harness found");
    add(Mount::passGate, std::string{artefact::failures.file}, record.text(artefact::failures, at), "every failing test");
    add(Mount::passGate, std::string{artefact::passDrive.file}, record.text(artefact::passDrive, at), "what driving it showed");
    add(Mount::passConcerns, std::string{artefact::concerns.file}, record.text(artefact::concerns, at), "what its author objected to");
    if (const auto review = findingsOf(record, item, pass)) add(Mount::passFindings, "findings.md", findingsGuidance(*review), "the reviewer's findings");
    return out;
}

std::optional<ContextScope::Entry> ContextScope::ofPass(std::string_view path) const
{
    // `@passes/<item>/p<n>/<what>`: looked up among what the pass left, so no other file of the machine can be named.
    const std::string_view prefix = mountOf(Mount::drafts).path;
    if (!path.starts_with(prefix)) return std::nullopt;
    std::string_view rest = path.substr(prefix.size());
    const std::string item{rest.substr(0, rest.find('/'))};
    if (std::ranges::find(items_, item, &WorkItem::id) == items_.end() || rest.size() < item.size() + 2 || rest[item.size() + 1] != 'p') return std::nullopt;
    rest.remove_prefix(item.size() + 2);
    int pass = 0;
    const auto number = std::from_chars(rest.data(), rest.data() + rest.size(), pass);
    if (number.ec != std::errc{} || number.ptr == rest.data() + rest.size() || *number.ptr != '/') return std::nullopt;
    std::vector<Entry> left = passEntries(item, pass);
    const auto entry = std::ranges::find(left, path, &Entry::path);
    return entry == left.end() ? std::nullopt : std::optional{std::move(*entry)};
}

Found ContextScope::answer(ReadRequest asked, const Entry& entry, std::size_t room) const
{
    asked.path = entry.path;
    const bool whole = asked.from == 0 && asked.symbol.empty();
    std::string text = entry.text, origin = entry.origin;
    Answered how = Answered::text;
    if (const ContextRule* rule = ruleFor(entry)) {
        const std::string reason = reasonFor(*rule, entry.item);
        if (!rule->names || !whole)
            return {"=== " + asked.path + ": refused: " + reason + " If your work needs more, " + std::string{askerOf(reader_.role).route} + ". ===\n", 0, 0, Answered::denied};
        text = namesOnly(text);
        origin += ": its functions only, since " + reason;
        how = Answered::names;
    }
    const std::string heading = "=== " + asked.path + ": read only, " + origin + " ===\n";
    if (whole) return {heading + fileView(asked.path, text, "", room) + "\n", 0, 0, how};
    const auto lines = readAnswer(asked, text);
    return {heading + lines.text, lines.from, lines.to, how};
}

Found ContextScope::missing(const ReadRequest& asked, const ProjectTexts& own) const
{
    const std::string route{askerOf(reader_.role).route};
    // Decided, and not written yet: by whom, and what it will be.
    std::vector<std::pair<const WorkItem*, std::string>> writers;
    for (const WorkItem& item : items_)
        for (const auto& file : item.files)
            if (endsIn(file, asked.path)) writers.emplace_back(&item, file);
    if (writers.size() == 1) {
        const auto& [item, path] = writers.front();
        if (item->id == reader_.item) return {"=== " + path + ": it does not exist yet: it is yours to write ===\n", 0, 0, Answered::planned};
        return {"=== " + path + ": not written yet: `" + item->id + "` will write it, to this card ===\n" + planCard(*item) + "If your work needs more decided than the card says, " + route + ".\n", 0, 0,
                Answered::planned};
    }
    std::set<std::string> names;
    for (const auto& [path, text] : own) names.insert(path);
    for (const auto& [path, entry] : entries_)
        if (mountOf(entry.mount).inView) names.insert(path);
    std::string out = "=== " + asked.path + ": no such file in the project: nobody has recorded it ===\nThe project's files: " + joined(names) + "\n";
    if (const std::string also = index(); !also.empty()) out += "What else can be read:\n" + also;
    return {out + "If it is none of these and your work needs it decided, " + route + ".\n", 0, 0, Answered::unrecorded};
}

std::optional<Found> ContextScope::answerShot(std::string_view path) const
{
    const std::string_view prefix = mountOf(Mount::shots).path;
    if (path == "@shots" || path == prefix) {
        if (shots_.empty()) return std::nullopt;
        std::string list = "=== @shots/: recorded screenshots ===\n";
        for (const auto& [shotPath, shot] : shots_) {
            list += "- `" + shotPath + "`";
            if (shot.bytes > 0) list += " (" + std::to_string(shot.bytes) + " bytes)";
            if (!shot.moment.empty()) list += ": " + shot.moment;
            list += "\n";
        }
        return Found{std::move(list), 0, 0, Answered::text};
    }
    const auto it = shots_.find(std::string{path});
    if (it == shots_.end()) return std::nullopt;
    const Entry probe{Mount::shots, it->first, {}, {}, {}};
    if (const ContextRule* rule = ruleFor(probe)) {
        const std::string reason = reasonFor(*rule, {});
        return Found{"=== " + it->first + ": refused: " + reason + " If your work needs more, " + std::string{askerOf(reader_.role).route} + ". ===\n", 0, 0, Answered::denied};
    }
    if (!reader_.vision)
        return Found{"=== " + it->first + ": this engine cannot see pictures (vision=0); read @drive/drive.txt for telemetry instead ===\n", 0, 0, Answered::text};
    const Shot& shot = it->second;
    const auto raw = readBody(dir_ / "store", shot.bodyId);
    if (!raw)
        return Found{"=== " + it->first + ": screenshot body '" + shot.bodyId + "' is missing from the run store ===\n", 0, 0, Answered::unrecorded};
    std::string uri = encodeImageBytes(*raw, imageMimeOf(fs::path{shot.file}));
    if (uri.empty())
        return Found{"=== " + it->first + ": screenshot could not be encoded ===\n", 0, 0, Answered::unrecorded};
    std::string label = "=== " + it->first + ": screenshot attached";
    if (!shot.moment.empty()) label += " (" + shot.moment + ")";
    label += " ===\n";
    return Found{std::move(label), 0, 0, Answered::text, std::move(uri), shot.bodyId};
}

Found ContextScope::find(const ReadRequest& request, const ProjectTexts& own, std::size_t room) const
{
    ReadRequest asked = request;
    if (asked.path.starts_with("./")) asked.path.erase(0, 2);
    if (const std::string path = pathOf(asked.path, own); !path.empty()) {
        const auto held = own.find(path);
        if (held == own.end()) return answer(asked, entries_.at(path), room);
        asked.path = path;
        const auto lines = readAnswer(asked, held->second);
        return {lines.text, lines.from, lines.to, Answered::text};
    }
    if (kits_ && isCatalogue(asked.path)) return {readCatalogue(*kits_, asked), 0, 0, Answered::text};
    if (const auto shot = answerShot(asked.path)) return *shot;
    if (const auto entry = ofPass(asked.path)) return answer(asked, *entry, room);
    return missing(asked, own);
}

void ContextScope::shownIn(ProjectTexts& out, const Entry& entry) const
{
    const ContextRule* rule = ruleFor(entry);
    if (!rule) out[entry.path] = entry.text;
    else if (rule->names) out[entry.path] = namesOnly(entry.text);
}

ProjectTexts ContextScope::view(bool starting) const
{
    ProjectTexts out;
    for (const auto& [path, entry] : entries_)
        if (mountOf(entry.mount).inView && (entry.mount != Mount::starting || starting)) shownIn(out, entry);
    return out;
}

ProjectTexts ContextScope::everything() const
{
    ProjectTexts out;
    for (const auto& [path, entry] : entries_) shownIn(out, entry);
    for (const WorkItem& item : items_)
        for (const int pass : RunArtefacts::load(dir_, item.id).passes(artefact::gateText, item.id))
            for (const Entry& entry : passEntries(item.id, pass)) shownIn(out, entry);
    return out;
}

std::string ContextScope::index(bool all) const
{
    std::set<Mount> held;
    for (const auto& [path, entry] : entries_) held.insert(entry.mount);
    if (!shots_.empty()) held.insert(Mount::shots);
    if (!items_.empty()) held.insert(Mount::drafts);
    if (kits_) held.insert(Mount::catalogue);
    std::string out;
    for (const ContextMount& mount : kMounts) {
        if ((mount.inView && !all) || mount.what.empty() || !held.contains(mount.mount)) continue;
        std::set<std::string> names;
        for (const auto& [path, entry] : entries_)
            if (entry.mount == mount.mount) names.insert(path);
        if (mount.mount == Mount::shots)
            for (const auto& [path, shot] : shots_) names.insert(path);
        out += (mount.path.empty() ? std::string{"- "} : "- `" + std::string{mount.path} + "`: ") + std::string{mount.what} + (names.empty() ? "" : " (" + joined(names) + ")") + "\n";
    }
    return out;
}

std::size_t projectReadRoom(int contextTokens, int maxTokens)
{
    // As many characters as the window has tokens left over after the reply: about a third of what is free, so a read never crowds out the work.
    return static_cast<std::size_t>(std::max(6000, contextTokens - maxTokens));
}

}  // namespace sub0squad::agent
