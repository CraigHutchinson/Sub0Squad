#include "sub0squad/finding_desk.hpp"

#include "json_util.hpp"

#include <algorithm>
#include <charconv>
#include <format>
#include <stdexcept>
#include <utility>

namespace sub0squad {

namespace {

constexpr std::string_view kEntrySchema = "finding-entry-1", kSessionSchema = "finding-session-1";

std::function<void(const std::string&)>& entryTold()
{
    static std::function<void(const std::string&)> told;
    return told;
}

void writeActor(json::Writer& w, std::string_view key, const Actor& actor) { w.key(key).beginObject().kv("role", actor.role).kv("node", actor.node).endObject(); }

void writeList(json::Writer& w, std::string_view key, const std::vector<std::string>& list)
{
    if (list.empty()) return;
    w.key(key).beginArray();
    for (const std::string& one : list) w.str(one);
    w.endArray();
}

std::string kindOf(MarkKind kind)
{
    std::string name = toString(Mark{kind, {}});
    name.pop_back();
    return name;
}

std::string toJson(const FindingEntry& e, int session, const std::string& cause)
{
    json::Writer w;
    w.beginObject().kv("schema", kEntrySchema).kv("session", session).kv("cause", cause).kv("event", toString(e.event)).kv("at", static_cast<std::int64_t>(e.at)).kv("key", e.key);
    writeActor(w, "by", e.by);
    const auto text = [&](std::string_view key, const std::string& value) { if (!value.empty()) w.kv(key, value); };
    text("type", e.type);
    text("about", e.about);
    text("text", e.text);
    writeList(w, "evidence", e.evidence);
    if (!e.grounds.empty()) {
        w.key("grounds").beginArray();
        for (const auto& [name, ground] : e.grounds) w.beginObject().kv("name", name).kv("id", ground.id).kv("by", ground.by).endObject();
        w.endArray();
    }
    if (e.event == FindingEvent::raise) w.kv("disposition", toString(e.disposition));
    if (!e.marks.empty()) {
        w.key("marks").beginArray();
        for (const Mark& mark : e.marks) w.beginObject().kv("kind", kindOf(mark.kind)).kv("value", mark.value).endObject();
        w.endArray();
    }
    if (e.to) writeActor(w, "to", *e.to);
    if (e.blocking) w.kvBool("blocking", true);
    writeList(w, "amends", e.amends);
    text("overturns", e.overturns);
    text("refused", e.refused);
    text("closing", e.closing);
    text("subject", e.subject);
    w.endObject();
    return w.take();
}

/// The value of an enum whose name is `name`; throws for a word it does not have.
template <class E, class Name>
E named(std::initializer_list<E> all, std::string_view name, Name nameOf)
{
    for (const E one : all)
        if (nameOf(one) == name) return one;
    throw std::runtime_error(std::format("it has no word '{}'", name));
}

struct StoredEntry
{
    int session = 0;
    std::string cause;
    FindingEntry entry;
};

StoredEntry entryFrom(std::string_view text)
{
    StoredEntry out;
    FindingEntry& e = out.entry;
    const auto actor = [](auto&& value) {
        Actor a;
        for (auto field : value.get_object()) (json::keyOf(field) == "role" ? a.role : a.node) = json::toString(field.value());
        return a;
    };
    const auto list = [](auto&& value) {
        std::vector<std::string> all;
        for (auto one : value.get_array()) all.push_back(json::toString(one.value()));
        return all;
    };
    json::withObject(text, [&](simdjson::ondemand::object& obj) {
        for (auto field : obj) {
            const std::string key{json::keyOf(field)};
            auto value = field.value();
            if (key == "schema") { if (json::toString(value) != kEntrySchema) throw std::runtime_error("it is of another schema"); }
            else if (key == "session") out.session = static_cast<int>(value.get_int64().value());
            else if (key == "cause") out.cause = json::toString(value);
            else if (key == "event")
                e.event = named({FindingEvent::raise, FindingEvent::handOff, FindingEvent::check, FindingEvent::giveBack, FindingEvent::rule, FindingEvent::amend,
                                 FindingEvent::close, FindingEvent::withdraw, FindingEvent::reopen, FindingEvent::carry},
                                json::toString(value), [](FindingEvent event) { return toString(event); });
            else if (key == "at") e.at = value.get_uint64().value();
            else if (key == "key") e.key = json::toString(value);
            else if (key == "by") e.by = actor(value);
            else if (key == "to") e.to = actor(value);
            else if (key == "type") e.type = json::toString(value);
            else if (key == "about") e.about = json::toString(value);
            else if (key == "text") e.text = json::toString(value);
            else if (key == "evidence") e.evidence = list(value);
            else if (key == "grounds")
                for (auto one : value.get_array()) {
                    std::string name;
                    Ground ground;
                    for (auto part : one.get_object()) {
                        const std::string what{json::keyOf(part)};
                        (what == "name" ? name : what == "id" ? ground.id : ground.by) = json::toString(part.value());
                    }
                    e.grounds[name] = std::move(ground);
                }
            else if (key == "disposition")
                e.disposition = named({Disposition::now, Disposition::registered, Disposition::declined, Disposition::askParent, Disposition::carried}, json::toString(value),
                                      [](Disposition d) { return toString(d); });
            else if (key == "marks")
                for (auto one : value.get_array()) {
                    Mark mark;
                    for (auto part : one.get_object())
                        if (json::keyOf(part) == "kind")
                            mark.kind = named({MarkKind::finding, MarkKind::testId, MarkKind::test, MarkKind::values, MarkKind::statement, MarkKind::planRule, MarkKind::direction,
                                               MarkKind::shot, MarkKind::journey, MarkKind::refusal, MarkKind::harnessFault, MarkKind::span, MarkKind::fingerprint},
                                              json::toString(part.value()), kindOf);
                        else mark.value = json::toString(part.value());
                    e.marks.push_back(std::move(mark));
                }
            else if (key == "blocking") e.blocking = value.get_bool().value();
            else if (key == "amends") e.amends = list(value);
            else if (key == "overturns") e.overturns = json::toString(value);
            else if (key == "refused") e.refused = json::toString(value);
            else if (key == "closing") e.closing = json::toString(value);
            else if (key == "subject") e.subject = json::toString(value);
            else throw std::runtime_error(std::format("it has no key '{}'", key));
        }
    });
    return out;
}

/// The plan's desk was the first, and its ids have no letter of their own; each other desk takes its initial (`w`, `r`, `e`, `v`).
std::string prefixOf(std::string_view writer) { return writer == "plan" ? std::string{} : std::string{writer.substr(0, 1)}; }

FindingSession sessionFrom(std::string_view text)
{
    FindingSession out;
    json::withObject(text, [&](simdjson::ondemand::object& obj) {
        for (auto field : obj) {
            const std::string key{json::keyOf(field)};
            if (key == "session") out.number = static_cast<int>(field.value().get_int64().value());
            else if (key == "outcome") out.outcome = json::toString(field.value());
            else if (key == "facts")
                for (auto fact : field.value().get_object()) {
                    const std::string name{json::keyOf(fact)};
                    out.facts[name] = json::toString(fact.value());
                }
        }
    });
    return out;
}

}  // namespace

void onFindingEntry(std::function<void(const std::string& key)> told) { entryTold() = std::move(told); }

std::expected<FindingDesk, std::string> FindingDesk::open(const std::filesystem::path& workflowDir, std::string_view writer)
{
    FindingDesk desk;
    desk.prefix_ = prefixOf(writer);
    const std::string name = "findings-" + std::string{writer};
    desk.writer_ = std::make_unique<RunStoreWriter>(RunStoreWriter::segmentPath(workflowDir / "store", name), workflowDir.filename().string(), name);
    if (auto folded = desk.fold(desk.writer_->store()); !folded) return std::unexpected(folded.error());
    return desk;
}

std::expected<FindingDesk, std::string> FindingDesk::read(const std::filesystem::path& workflowDir, std::string_view writer)
{
    FindingDesk desk;
    desk.prefix_ = prefixOf(writer);
    const std::filesystem::path segment = RunStoreWriter::segmentPath(workflowDir / "store", "findings-" + std::string{writer});
    if (std::error_code ec; !std::filesystem::exists(segment, ec)) return desk;
    if (auto folded = desk.fold(loadRunStoreFiles({segment}).store); !folded) return std::unexpected(folded.error());
    return desk;
}

std::expected<std::vector<FindingRecord>, std::string> carriedBy(const std::filesystem::path& workflowDir, std::string_view node)
{
    std::vector<FindingRecord> out;
    const auto desk = FindingDesk::read(workflowDir, "plan");
    if (!desk) return std::unexpected(desk.error());
    for (const FindingRecord& record : desk->all())
        if (isOpen(record) && record.carriedBy && (record.carriedBy->node == node || node.starts_with(record.carriedBy->node + "."))) out.push_back(record);
    return out;
}

std::expected<std::vector<FindingRecord>, std::string> leftOpen(const std::filesystem::path& workflowDir)
{
    std::vector<FindingRecord> out;
    const auto desk = FindingDesk::read(workflowDir, "plan");
    if (!desk) return std::unexpected(desk.error());
    for (const FindingRecord& record : desk->all())
        if (isOpen(record) && (record.possibly.empty() || !std::ranges::contains(out, record.possibly, &FindingRecord::id))) out.push_back(record);
    return out;
}

std::expected<void, std::string> FindingDesk::fold(const sub0canvas::Store& store)
{
    sub0canvas::Query query;
    query.layers.insert(kFindingsLayer);
    std::vector<StoredEntry> entries;
    for (const auto* item : store.items(query)) {
        try {
            if (item->item.kind == "session") {
                if (FindingSession session = sessionFrom(item->data); session.number > session_.number) session_ = std::move(session);
            } else entries.push_back(entryFrom(item->data));
        } catch (const std::exception& e) { return std::unexpected(std::format("the finding entry '{}' cannot be read: {}", item->item.key, e.what())); }
    }
    std::ranges::sort(entries, {}, [](const StoredEntry& e) { return e.entry.at; });
    for (StoredEntry& stored : entries) {
        at_ = std::max(at_, stored.entry.at);
        if (int number = 0; stored.entry.event == FindingEvent::raise) {
            const std::string_view key = stored.entry.key.starts_with(prefix_) ? std::string_view{stored.entry.key}.substr(prefix_.size()) : std::string_view{};
            if (const auto [end, ec] = std::from_chars(key.data(), key.data() + key.size(), number); ec == std::errc{} && !key.empty() && end == key.data() + key.size()) lastId_ = std::max(lastId_, number);
        }
        if (stored.session != session_.number) continue;
        byCause_[stored.cause] = stored.entry.key;
        causes_[stored.entry.key] = stored.cause;
        (void)register_.add(std::move(stored.entry));
    }
    return {};
}

std::expected<void, std::string> FindingDesk::writeSession()
{
    if (!writer_) return std::unexpected("this desk is only read");
    json::Writer w;
    w.beginObject().kv("schema", kSessionSchema).kv("session", session_.number).kv("outcome", session_.outcome).key("facts").beginObject();
    for (const auto& [name, value] : session_.facts) w.kv(name, value);
    w.endObject().endObject();
    sub0canvas::ItemInput in;
    in.item = {kFindingsLayer, 0, "session", std::format("session {}", session_.number), session_.outcome, {}, std::format("finding-session/{}", session_.number)};
    in.data = w.take();
    if (const auto put = writer_->putItem(kFindingsLayer, "finding-desk", in); !put) return std::unexpected(put.error());
    return {};
}

std::expected<void, std::string> FindingDesk::begin(std::map<std::string, std::string, std::less<>> facts)
{
    session_ = {.number = session_.number + 1, .outcome = {}, .facts = std::move(facts)};
    register_ = FindingRegister{};
    byCause_.clear();
    causes_.clear();
    return writeSession();
}

std::expected<void, std::string> FindingDesk::note(const std::string& name, std::string value)
{
    session_.facts[name] = std::move(value);
    return session_.number == 0 ? std::expected<void, std::string>{} : writeSession();
}

std::expected<void, std::string> FindingDesk::conclude(std::string outcome)
{
    if (session_.number == 0 || session_.outcome == outcome) return {};
    session_.outcome = std::move(outcome);
    return writeSession();
}

std::expected<void, std::string> FindingDesk::write(const FindingEntry& entry, const std::string& cause)
{
    if (!writer_) return std::unexpected("this desk is only read");
    sub0canvas::ItemInput in;
    const std::string of = entry.event == FindingEvent::raise ? toString(entry.by) : entry.to ? toString(entry.by) + " to " + toString(*entry.to) : toString(entry.by);
    in.item = {kFindingsLayer, 0, std::string{toString(entry.event)}, std::format("{}: {}", toString(entry.event), of), entry.text, {}, std::format("finding/{}", entry.key)};
    in.data = toJson(entry, session_.number, cause);
    if (const auto put = writer_->putItem(kFindingsLayer, toString(entry.by), in); !put) return std::unexpected(put.error());
    byCause_[cause] = entry.key;
    causes_[entry.key] = cause;
    return {};
}

std::expected<std::string, std::string> FindingDesk::raise(const std::string& cause, FindingEntry entry)
{
    if (const auto known = byCause_.find(cause); known != byCause_.end()) {
        for (const FindingRecord& record : register_.all())
            if (std::ranges::any_of(record.history, [&](const ToldEntry& t) { return t.entry.key == known->second; })) return record.id;
        return std::unexpected("the entry of '" + cause + "' is of no finding");
    }
    const FindingType* type = typeFor(findingTypes(), entry.by.role, entry.marks);
    if (!type) return std::unexpected("no type of finding covers what " + toString(entry.by) + " raised");
    entry.event = FindingEvent::raise;
    entry.type = type->name;
    entry.at = ++at_;
    entry.key = register_.find(type->name, entry.marks) ? std::format("s{}/{}", session_.number, cause) : prefix_ + std::to_string(++lastId_);
    if (auto written = write(entry, cause); !written) return std::unexpected(written.error());
    const std::string key = entry.key;
    const std::size_t at = register_.raise(*type, std::move(entry));
    std::string id = register_.all()[at].id;
    if (entryTold()) entryTold()(key);
    return id;
}

std::optional<FindingRefusal> FindingDesk::tell(const std::string& id, const std::string& cause, FindingEntry entry)
{
    if (byCause_.contains(cause)) return std::nullopt;
    const auto found = std::ranges::find(register_.all(), id, &FindingRecord::id);
    if (found == register_.all().end()) return FindingRefusal{0, "there is no finding " + id};
    entry.at = ++at_;
    entry.key = std::format("s{}/{}", session_.number, cause);
    entry.about = found->first().key;
    if (const auto written = write(entry, cause); !written) return FindingRefusal{0, written.error()};
    const std::string key = entry.key;
    auto refusal = register_.tell(static_cast<std::size_t>(found - register_.all().begin()), std::move(entry));
    if (entryTold()) entryTold()(key);
    return refusal;
}

const FindingRecord* FindingDesk::find(std::string_view id) const
{
    const auto found = std::ranges::find(register_.all(), id, &FindingRecord::id);
    return found == register_.all().end() ? nullptr : &*found;
}

const FindingEntry* FindingDesk::entryOf(std::string_view cause) const
{
    const auto key = byCause_.find(cause);
    if (key == byCause_.end()) return nullptr;
    for (const FindingRecord& record : register_.all())
        for (const ToldEntry& told : record.history) if (told.entry.key == key->second) return &told.entry;
    return nullptr;
}

const std::string& FindingDesk::causeOf(const FindingEntry& entry) const
{
    static const std::string none;
    const auto at = causes_.find(entry.key);
    return at == causes_.end() ? none : at->second;
}

}  // namespace sub0squad
