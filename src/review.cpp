#include "sub0squad/review.hpp"

#include "sub0squad/stance.hpp"
#include "json_util.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <regex>
#include <set>
#include <stdexcept>

namespace sub0squad {

namespace {

using Value = simdjson::ondemand::value;
using JsonType = simdjson::ondemand::json_type;

constexpr std::size_t kMaxFindings = 20, kMaxStatements = 64, kMaxText = 1000, kMaxList = 20, kMaxCardText = 65536;

/// A record that breaks the format: the message says where and what.
struct BadRecord : std::runtime_error { using std::runtime_error::runtime_error; };
[[noreturn]] void bad(const std::string& where, const std::string& what) { throw BadRecord(where + ": " + what); }

bool oneOf(std::string_view v, std::initializer_list<std::string_view> allowed) { return std::ranges::find(allowed, v) != allowed.end(); }
std::string namesOf(std::initializer_list<std::string_view> allowed)
{
    std::string out;
    for (const auto a : allowed) out += (out.empty() ? "" : ", ") + std::string{a};
    return out;
}

// ---- reading: every value is type-checked and named by its path ----

std::string text(Value v, const std::string& where, std::size_t max = kMaxText)
{
    if (v.type().value() != JsonType::string) bad(where, "must be text");
    std::string_view sv = v.get_string();
    if (sv.size() > max) bad(where, "is longer than " + std::to_string(max) + " bytes");
    return std::string{sv};
}
std::string word(Value v, const std::string& where, std::initializer_list<std::string_view> allowed)
{
    std::string s = text(v, where, 64);
    if (!oneOf(s, allowed)) bad(where, "'" + s + "' is not one of " + namesOf(allowed));
    return s;
}
int whole(Value v, const std::string& where, int lo, int hi)
{
    if (v.type().value() != JsonType::number) bad(where, "must be a whole number");
    const std::int64_t n = v.get_int64();
    if (n < lo || n > hi) bad(where, std::to_string(n) + " is not from " + std::to_string(lo) + " to " + std::to_string(hi));
    return static_cast<int>(n);
}
bool flag(Value v, const std::string& where)
{
    if (v.type().value() != JsonType::boolean) bad(where, "must be true or false");
    return v.get_bool();
}
/// Calls `fn(key, value)` for every field of the object `v` (the keys are the caller's to check: an unknown one goes to `unknownKey`).
template <class F> void fields(Value v, const std::string& where, F&& fn)
{
    if (v.type().value() != JsonType::object) bad(where, "must be an object");
    for (auto f : v.get_object()) {
        const std::string_view k = f.unescaped_key();
        fn(k, f.value().value());
    }
}
template <class F> void elements(Value v, const std::string& where, std::size_t max, F&& fn)
{
    if (v.type().value() != JsonType::array) bad(where, "must be a list");
    std::size_t n = 0;
    for (auto e : v.get_array()) {
        if (++n > max) bad(where, "has more than " + std::to_string(max) + " entries");
        fn(e.value(), where + "[" + std::to_string(n - 1) + "]");
    }
}
std::vector<std::string> texts(Value v, const std::string& where, std::size_t most = kMaxList)
{
    std::vector<std::string> out;
    elements(v, where, most, [&](Value e, const std::string& at) { out.push_back(text(e, at)); });
    return out;
}
std::string joined(const std::vector<std::string>& list)
{
    std::string out;
    for (const auto& x : list) out += (out.empty() ? "" : ", ") + x;
    return out;
}
[[noreturn]] void unknownKey(const std::string& where, std::string_view key) { bad(where, "has no key '" + std::string{key} + "'"); }

template <class T, class F> std::expected<T, std::string> readRecord(std::string_view json, std::string_view what, F&& fill)
{
    T out;
    try {
        json::PooledParser parser;
        simdjson::padded_string padded{json};
        auto doc = (*parser).iterate(padded);
        Value top = doc.get_value().value();
        fill(out, top);
    } catch (const BadRecord& e) {
        return std::unexpected(std::string{what} + ": " + e.what());
    } catch (const simdjson::simdjson_error& e) {
        return std::unexpected(std::string{what} + " is not valid JSON of the expected shape: " + e.what());
    }
    return out;
}

// ---- the shared parts of the records ----

bool statementId(std::string_view s, char letter)
{
    return s.size() >= 2 && s[0] == letter && std::ranges::all_of(s.substr(1), [](char c) { return c >= '0' && c <= '9'; });
}
bool validTrace(std::string_view t) { return t == "contract" || t == "extra" || statementId(t, 'a') || statementId(t, 'R'); }

Question parseQuestion(std::string_view s)
{
    for (const Question q : {Question::gap, Question::depth, Question::more, Question::constraint, Question::wrong, Question::evidence})
        if (toString(q) == s) return q;
    return Question::gap;
}
Disposition parseProposal(std::string_view s) { return s == "register" ? Disposition::registered : s == "decline" ? Disposition::declined : Disposition::now; }

Finding readFinding(Value v, const std::string& where)
{
    Finding f;
    bool haveId = false, haveText = false, haveQuestion = false, haveTrace = false, haveFingerprint = false;
    fields(v, where, [&](std::string_view k, Value x) {
        const std::string at = where + "." + std::string{k};
        if (k == "id") { f.id = text(x, at, 40); haveId = !f.id.empty(); }
        else if (k == "question") { f.question = parseQuestion(word(x, at, {"gap", "depth", "more", "constraint", "wrong", "evidence"})); haveQuestion = true; }
        else if (k == "text") { f.text = text(x, at); haveText = !f.text.empty(); }
        else if (k == "anchor") f.anchor = text(x, at, 200);
        else if (k == "trace") { f.trace = text(x, at, 40); haveTrace = true; }
        else if (k == "value") f.value = whole(x, at, 1, 3);
        else if (k == "cost") f.cost = word(x, at, {"S", "M", "L"})[0];
        else if (k == "proposed") f.proposed = parseProposal(word(x, at, {"now", "register", "decline"}));
        else if (k == "fingerprint") { f.fingerprint = text(x, at, 64); haveFingerprint = !f.fingerprint.empty(); }
        else unknownKey(where, k);
    });
    if (!haveId) bad(where, "needs an id");
    if (!haveQuestion) bad(where, "needs a question (" + namesOf({"gap", "depth", "more", "constraint", "wrong", "evidence"}) + ")");
    if (!haveText) bad(where, "needs text");
    if (!haveTrace || !validTrace(f.trace)) bad(where + ".trace", "'" + f.trace + "' names nothing: a statement id (a1), a root clause (R1), contract or extra");
    if (!haveFingerprint) f.fingerprint = fingerprintOf(f.text, f.anchor);
    return f;
}

void writeFinding(json::Writer& w, const Finding& f)
{
    w.beginObject().kv("id", f.id).kv("question", toString(f.question)).kv("text", f.text).kv("anchor", f.anchor).kv("trace", f.trace).kv("value", f.value)
        .kv("cost", std::string(1, f.cost)).kv("proposed", toString(f.proposed)).kv("fingerprint", f.fingerprint).endObject();
}

/// A review; in a script the position names the node and pass, so the identity keys are refused there and the verdict and independence have defaults.
Review readReview(Value v, const std::string& where, bool script)
{
    Review r;
    bool haveSchema = script, haveNode = script, haveVerdict = script, haveIndependence = script;
    std::set<std::string> ids;
    fields(v, where, [&](std::string_view k, Value x) {
        const std::string at = where + "." + std::string{k};
        const bool identity = k == "schema" || k == "node" || k == "pass" || k == "reviewer" || k == "scripted" || k == "contractRev" || k == "artefact";
        if (identity && script) bad(at, "is not written in a script: the node and pass name the review");
        if (k == "schema") { if (text(x, at, 32) != "review-1") bad(at, "must be review-1"); haveSchema = true; }
        else if (k == "node") { r.node = text(x, at, 80); haveNode = !r.node.empty(); }
        else if (k == "pass") r.pass = whole(x, at, 1, 1000);
        else if (k == "reviewer") r.reviewer = text(x, at, 80);
        else if (k == "independence") { r.independence = word(x, at, {"other-engine", "fresh-context", "mechanical"}); haveIndependence = true; }
        else if (k == "scripted") r.scripted = flag(x, at);
        else if (k == "contractRev") r.contractRev = whole(x, at, 1, 1000);
        else if (k == "artefact") r.artefact = text(x, at, 128);
        else if (k == "verdict") { r.verdict = word(x, at, {"accept", "revise"}); haveVerdict = true; }
        else if (k == "statements") {
            elements(x, at, kMaxStatements, [&](Value e, const std::string& ea) {
                StatementCheck s;
                fields(e, ea, [&](std::string_view sk, Value sv) {
                    const std::string sa = ea + "." + std::string{sk};
                    if (sk == "id") s.id = text(sv, sa, 40);
                    else if (sk == "met") s.met = flag(sv, sa);
                    else if (sk == "evidence") s.evidence = text(sv, sa);
                    else unknownKey(ea, sk);
                });
                if (!statementId(s.id, 'a')) bad(ea, "needs a statement id (a1, a2, ...)");
                r.statements.push_back(std::move(s));
            });
        }
        else if (k == "scope") {
            elements(x, at, kMaxStatements, [&](Value e, const std::string& ea) {
                ScopeAnswer a;
                fields(e, ea, [&](std::string_view sk, Value sv) {
                    const std::string sa = ea + "." + std::string{sk};
                    if (sk == "id") a.id = text(sv, sa, 40);
                    else if (sk == "sameMeaning") a.sameMeaning = flag(sv, sa);
                    else unknownKey(ea, sk);
                });
                if (!statementId(a.id, 'a')) bad(ea, "needs a statement id (a1, a2, ...)");
                r.scope.push_back(std::move(a));
            });
        }
        else if (k == "findings") {
            elements(x, at, kMaxFindings, [&](Value e, const std::string& ea) {
                Finding f = readFinding(e, ea);
                if (!ids.insert(f.id).second) bad(ea, "the finding id '" + f.id + "' is used twice");
                r.findings.push_back(std::move(f));
            });
        }
        else unknownKey(where, k);
    });
    if (!haveSchema) bad(where, "needs \"schema\": \"review-1\"");
    if (!haveNode) bad(where, "needs a node");
    if (!haveVerdict) bad(where, "needs a verdict (accept, revise)");
    if (!haveIndependence) bad(where, "needs an independence (other-engine, fresh-context, mechanical)");
    return r;
}

void writeReview(json::Writer& w, const Review& r, bool script)
{
    w.beginObject();
    if (!script)
        w.kv("schema", "review-1").kv("node", r.node).kv("pass", r.pass).kv("reviewer", r.reviewer).kv("independence", r.independence).kvBool("scripted", r.scripted)
            .kv("contractRev", r.contractRev).kv("artefact", r.artefact).kv("verdict", r.verdict);
    else
        w.kv("verdict", r.verdict).kv("independence", r.independence);
    w.key("statements").beginArray();
    for (const auto& s : r.statements) w.beginObject().kv("id", s.id).kvBool("met", s.met).kv("evidence", s.evidence).endObject();
    w.endArray().key("scope").beginArray();
    for (const auto& a : r.scope) w.beginObject().kv("id", a.id).kvBool("sameMeaning", a.sameMeaning).endObject();
    w.endArray().key("findings").beginArray();
    for (const auto& f : r.findings) writeFinding(w, f);
    w.endArray().endObject();
}

Arbitration readArbitration(Value v, const std::string& where, bool script)
{
    Arbitration a;
    bool haveSchema = script, haveNode = script, haveQuestion = script, haveDecision = false;
    fields(v, where, [&](std::string_view k, Value x) {
        const std::string at = where + "." + std::string{k};
        if (script && (k == "schema" || k == "node" || k == "pass")) bad(at, "is not written in a script: the node and pass name the arbitration");
        if (k == "schema") { if (text(x, at, 32) != "arbitration-1") bad(at, "must be arbitration-1"); haveSchema = true; }
        else if (k == "node") { a.node = text(x, at, 80); haveNode = !a.node.empty(); }
        else if (k == "pass") a.pass = whole(x, at, 1, 1000);
        else if (k == "question") { a.question = word(x, at, {"conflict", "dispute", "converged", "oscillation", "ceiling", "child-failed"}); haveQuestion = true; }
        else if (k == "decision") {
            a.decision = word(x, at, {"uphold", "overturn", "accept-with-deficiencies", "divide", "ask-parent", "continue", "fail"});
            haveDecision = true;
        }
        else if (k == "intent") a.intent = flag(x, at);
        else if (k == "reasons") a.reasons = texts(x, at);
        else if (k == "findings") {
            fields(x, at, [&](std::string_view fid, Value fv) {
                a.findings[std::string{fid}] = word(fv, at + "." + std::string{fid}, {"uphold", "overturn"});
            });
        }
        else unknownKey(where, k);
    });
    if (!haveSchema) bad(where, "needs \"schema\": \"arbitration-1\"");
    if (!haveNode) bad(where, "needs a node");
    if (!haveQuestion) bad(where, "needs a question (" + namesOf({"conflict", "dispute", "converged", "oscillation", "ceiling", "child-failed"}) + ")");
    if (!haveDecision) bad(where, "needs a decision");
    return a;
}

void writeArbitration(json::Writer& w, const Arbitration& a, bool script)
{
    w.beginObject();
    if (!script) w.kv("schema", "arbitration-1").kv("node", a.node).kv("pass", a.pass).kv("question", a.question);
    w.kv("decision", a.decision).kvBool("intent", a.intent).key("reasons").beginArray();
    for (const auto& r : a.reasons) w.str(r);
    w.endArray().key("findings").beginObject();
    for (const auto& [id, how] : a.findings) w.kv(id, how);
    w.endObject().endObject();
}

/// `{"node": {"2": X}}`: calls `fn(node, pass, value, where)` for every entry.
template <class F> void perPass(Value v, const std::string& where, F&& fn)
{
    fields(v, where, [&](std::string_view node, Value passes) {
        const std::string at = where + "." + std::string{node};
        fields(passes, at, [&](std::string_view pass, Value entry) {
            const std::string pa = at + "." + std::string{pass};
            if (pass.empty() || !std::ranges::all_of(pass, [](char c) { return c >= '0' && c <= '9'; }) || pass.size() > 4 || pass == "0")
                bad(at, "'" + std::string{pass} + "' is not a pass number");
            fn(std::string{node}, std::stoi(std::string{pass}), entry, pa);
        });
    });
}

template <class T, class W> void writePerPass(json::Writer& w, const char* name, const LoopScript::PerPass<T>& m, W&& write)
{
    w.key(name).beginObject();
    for (const auto& [node, passes] : m) {
        w.key(node).beginObject();
        for (const auto& [pass, entry] : passes) { w.key(std::to_string(pass)); write(w, entry); }
        w.endObject();
    }
    w.endObject();
}

/// A revision's changes by revisable path: `{"card.acceptance": ["..."], "complexity": 3}` (the one form a script, a parent's reply and `contract-1` share).
std::map<std::string, FieldChange> readChanges(Value v, const std::string& where)
{
    std::map<std::string, FieldChange> changes;
    fields(v, where, [&](std::string_view path, Value cv) {
        const std::string ca = where + "." + std::string{path};
        const std::string_view kind = revisableKind(path);
        if (kind.empty()) bad(where, "'" + std::string{path} + "' is not a field a revision may change (" + joined(revisablePaths()) + ")");
        FieldChange c;
        if (kind == "list") { c.list = true; c.values = texts(cv, ca, Plan::kMaxStatements); }   // as long as the plan's own list: a shorter one lost the revision of a longer card
        else if (kind == "number") c.values.push_back(std::to_string(whole(cv, ca, 0, 1000)));
        // A card's own words are as long as the work needs (a planned contract is often past 1,000 bytes, and a revision held to that could never
        // be accepted: calc-17). The reply's token limit bounds them.
        else c.values.push_back(text(cv, ca, kMaxCardText));
        changes[std::string{path}] = std::move(c);
    });
    return changes;
}

void writeChanges(json::Writer& o, const std::map<std::string, FieldChange>& changes)
{
    o.beginObject();
    for (const auto& [path, change] : changes) {
        o.key(path);
        if (change.list) { o.beginArray(); for (const auto& v : change.values) o.str(v); o.endArray(); }
        else if (revisableKind(path) == "number") o.num(static_cast<std::int64_t>(std::stoll(change.values.front())));
        else o.str(change.values.front());
    }
    o.endObject();
}

/// `contract-1`; in a model's reply the identity keys (`schema`, `node`, `pass`) are refused: the job names them.
ContractChange readContractChange(Value v, const std::string& where, bool reply)
{
    ContractChange c;
    bool haveSchema = reply, haveNode = reply, haveDecision = false, haveAnswer = false;
    fields(v, where, [&](std::string_view k, Value x) {
        const std::string at = where + "." + std::string{k};
        if (reply && (k == "schema" || k == "node" || k == "pass")) bad(at, "is not written in a reply: the job names the node and the pass");
        if (k == "schema") { if (text(x, at, 32) != "contract-1") bad(at, "must be contract-1"); haveSchema = true; }
        else if (k == "node") { c.node = text(x, at, 80); haveNode = !c.node.empty(); }
        else if (k == "pass") c.pass = whole(x, at, 1, 1000);
        else if (k == "decision") { c.decision = word(x, at, {"revised", "declined"}); haveDecision = true; }
        else if (k == "answer") { c.answer = text(x, at, 2000); haveAnswer = !c.answer.empty(); }
        else if (k == "changes") c.changes = readChanges(x, at);
        else if (k == "amend") c.amends = texts(x, at);
        else unknownKey(where, k);
    });
    if (!haveSchema) bad(where, "needs \"schema\": \"contract-1\"");
    if (!haveNode) bad(where, "needs a node");
    if (!haveDecision) bad(where, "needs a decision (revised, declined)");
    if (!haveAnswer) bad(where, "needs an answer: tell the node what was decided and why");
    if (c.decision == "revised" && c.changes.empty() && c.amends.empty()) bad(where, "a revision needs at least one change");
    if (c.decision == "declined" && (!c.changes.empty() || !c.amends.empty())) bad(where, "a declined request changes nothing");
    return c;
}

std::string lower(std::string_view s)
{
    std::string out{s};
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}
/// Lower case, white space collapsed to one space, trimmed: what two statements are compared on.
std::string words(std::string_view s)
{
    std::string out;
    for (const char c : lower(s)) {
        if (std::isspace(static_cast<unsigned char>(c))) { if (!out.empty() && out.back() != ' ') out.push_back(' '); }
        else out.push_back(c);
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

}  // namespace

std::string_view toString(Question q)
{
    switch (q) {
        case Question::gap: return "gap";
        case Question::depth: return "depth";
        case Question::more: return "more";
        case Question::constraint: return "constraint";
        case Question::wrong: return "wrong";
        case Question::evidence: return "evidence";
    }
    return "gap";
}

std::string_view toString(Disposition d)
{
    switch (d) {
        case Disposition::now: return "now";
        case Disposition::registered: return "register";
        case Disposition::declined: return "decline";
        case Disposition::askParent: return "ask-parent";
        case Disposition::carried: return "carried";
    }
    return "now";
}

std::string fingerprintOf(std::string_view text, std::string_view anchor)
{
    // Where in a file something is moves with every edit, so a line number is not part of what is said; any other number is (`R1`, `1e400`, "3 of 5").
    static const std::regex lineNumber(R"(\b(lines?)\s*\d+(?:\s*(?:-|to|and|,)\s*\d+)*|(\.\w+):\d+(?::\d+)?)");
    std::string norm = std::regex_replace(words(text), lineNumber, "$1$2");
    norm.push_back('\n');
    norm += anchor.substr(0, anchor.rfind(':'));   // the file: an anchor without a colon is all file
    std::uint64_t h = 1469598103934665603ULL;   // FNV-1a, 64 bit: stable across machines and compilers, which a std::hash is not
    for (const char c : norm) { h ^= static_cast<unsigned char>(c); h *= 1099511628211ULL; }
    static constexpr char hex[] = "0123456789abcdef";
    std::string out(16, '0');
    for (int i = 15; i >= 0; --i, h >>= 4) out[static_cast<std::size_t>(i)] = hex[h & 0xf];
    return out;
}

MergedFindings mergeFindings(std::span<const Finding> findings)
{
    MergedFindings out;
    std::set<std::string> seen;
    for (const Finding& f : findings) {
        if (seen.insert(f.fingerprint.empty() ? fingerprintOf(f.text, f.anchor) : f.fingerprint).second) out.findings.push_back(f);
        else ++out.duplicates;
    }
    return out;
}

Review settledReview(Review review, const std::string& node, int pass, std::vector<Finding> taken)
{
    std::ranges::stable_sort(taken, std::ranges::greater{}, &Finding::value);
    if (taken.size() > kMaxFindings) taken.resize(kMaxFindings);   // the most a review holds: the rest are raised again by the next one
    for (Finding& f : taken) f.proposed = Disposition::now;
    review.node = node;
    review.pass = pass;
    review.verdict = taken.empty() ? "accept" : "revise";
    review.findings = std::move(taken);
    return review;
}

bool saysNotShown(const Finding& finding)
{
    if (finding.question != Question::evidence) return false;
    static const std::regex unseen{R"(\b(was|were|is|are) not (shown|provided|visible)\b)", std::regex::icase}, absent{R"(\b(no|nothing|none|neither|missing)\b)", std::regex::icase};
    return std::regex_search(finding.text, unseen) && !std::regex_search(finding.text, absent);
}

std::string namingStatements(std::string_view text, const WorkItem& of)
{
    const std::vector<std::string> ids = statementIds(of);
    std::string out;
    std::set<std::string> named;
    const auto word = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '-' || c == '#' || c == '$'; };
    for (std::size_t at = 0; at < text.size();) {
        if (at > 0 && (word(text[at - 1]) || text[at - 1] == '.')) { out += text[at++]; continue; }
        std::size_t end = at + 1;
        while (end < text.size() && std::isdigit(static_cast<unsigned char>(text[end]))) ++end;
        const std::string id{text.substr(at, end - at)};
        const auto known = std::ranges::find(ids, id);
        if (known == ids.end() || (end < text.size() && word(text[end])) || text.substr(end).starts_with(" of '") || !named.insert(id).second) { out += text[at++]; continue; }
        out += id + " of '" + of.id + "' (\"" + of.card.acceptance[static_cast<std::size_t>(known - ids.begin())] + "\")";
        at = end;
    }
    return out;
}

Disposition guardDisposition(const Finding& f, int tokensLeftPercent, bool extraTakenThisPass, bool changesOtherContract, const FindingStanding& standing)
{
    if (saysNotShown(f)) return Disposition::registered;
    const bool polish = (standing.reviewAccepted && f.proposed != Disposition::now) || standing.statementsMet || standing.registeredBefore;
    if (polish && f.value == 1 && f.trace != "extra") return Disposition::registered;
    if (f.question == Question::wrong && f.trace == "contract" && f.proposed == Disposition::registered && standing.reviewAccepted) return Disposition::askParent;
    if (f.question == Question::constraint || f.question == Question::wrong) return f.trace == "extra" ? f.proposed : Disposition::now;
    if (f.trace != "extra" && validTrace(f.trace)) {
        const int needs = f.cost == 'L' ? 50 : f.cost == 'M' ? 25 : 10;
        return tokensLeftPercent >= needs ? Disposition::now : Disposition::askParent;
    }
    if (f.proposed == Disposition::declined) return Disposition::declined;
    if (f.trace == "extra" && !extraTakenThisPass && f.cost == 'S' && f.value == 3 && tokensLeftPercent > 50 && !changesOtherContract) return Disposition::now;
    return Disposition::registered;
}

std::optional<std::string> fileOwner(const Plan& plan, const WorkItem& item, std::string_view path)
{
    if (std::ranges::contains(item.files, path)) return std::nullopt;
    for (const WorkItem& other : plan.items)
        if (std::ranges::contains(other.files, path)) return other.id;
    for (const auto* supplied : {&plan.scaffold, &plan.given})
        if (std::ranges::contains(*supplied, path, &PlanFile::path)) return std::string{};
    return std::nullopt;
}

namespace {

/// Whether a test is what the finding's `text` is about: its subject, the words it opens with, is one of the test `files`, a test of `passing` by its title
/// (`The "adds two" test ..`), or a test there is none of (`No test checks ..`). One that says what the code does and names a test further on is about the code.
[[nodiscard]] bool aboutATest(std::string_view text, const std::vector<std::string>& files, const std::vector<std::string>& passing)
{
    static const std::regex kNone{R"(^\W*(no|none of the)\s+(\w+\s+)?tests?\b)", std::regex::icase}, kLead{R"(^\s*((the|a|this|in|tests?|case|file)\s+)*)", std::regex::icase},
        kTest{R"(\btests?\b)", std::regex::icase};
    if (std::regex_search(text.begin(), text.end(), kNone)) return true;
    std::match_results<std::string_view::const_iterator> lead;
    std::regex_search(text.begin(), text.end(), lead, kLead);
    const bool saidTest = std::regex_search(lead[0].first, lead[0].second, kTest);
    std::string_view subject = text.substr(static_cast<std::size_t>(lead.length(0)));
    const char quote = !subject.empty() && std::string_view{"`'\""}.contains(subject.front()) ? subject.front() : '\0';
    if (quote != '\0') subject.remove_prefix(1);
    if (std::ranges::any_of(files, [&](const std::string& file) { return subject.starts_with(file) || subject.starts_with(file.substr(file.rfind('/') + 1)); })) return true;
    const auto end = quote == '\0' ? std::string_view::npos : subject.find(quote);
    if (end == std::string_view::npos || end == 0) return false;
    const std::string_view title = subject.substr(0, end), after = subject.substr(end + 1);
    return (saidTest || after.starts_with(" test")) && std::ranges::any_of(passing, [&](const std::string& name) { return name.starts_with(title); });
}

}  // namespace

std::optional<std::string> findingOwner(const Plan& plan, const WorkItem& item, const Finding& finding, const std::vector<std::string>& passing)
{
    const std::string_view anchor = finding.anchor, file = anchor.substr(0, anchor.rfind(':'));
    if (!file.empty())
        if (auto owner = fileOwner(plan, item, file)) return owner;
    if (std::ranges::any_of(item.files, isTestPath)) return std::nullopt;
    if (finding.question == Question::evidence || (!std::ranges::contains(item.files, file) && aboutATest(finding.text, item.gate.tests, passing)))
        for (const std::string& test : item.gate.tests)
            if (auto owner = fileOwner(plan, item, test)) return owner;
    return std::nullopt;
}

std::vector<std::string> scopeProblems(const Scope& scope, const WorkItem& item)
{
    std::vector<std::string> out;
    if (scope.contractRev != item.rev)
        out.push_back("the scope was written against revision " + std::to_string(scope.contractRev) + " of the contract, which is at revision " + std::to_string(item.rev));
    const std::vector<std::string> ids = statementIds(item);
    std::set<std::string> seen;
    for (const auto& [id, own] : scope.statements) {
        if (std::ranges::find(ids, id) == ids.end()) { out.push_back("the scope answers '" + id + "', which is not a statement of the contract"); continue; }
        if (!seen.insert(id).second) out.push_back("the scope answers " + id + " twice");
        if (words(own).empty()) out.push_back("the scope's own words for " + id + " are empty");
    }
    for (const auto& id : ids)
        if (!seen.contains(id)) out.push_back("the scope does not say what " + id + " asks for");
    for (const auto& ex : scope.exclusions) {
        const std::string e = words(ex);
        for (std::size_t i = 0; i < ids.size(); ++i) {
            const std::string stated = words(item.card.acceptance[i]);
            if (!e.empty() && !stated.empty() && e.find(stated) != std::string::npos)
                out.push_back("the exclusion '" + ex + "' repeats the words of " + ids[i] + ": a statement cannot be excluded");
        }
    }
    return out;
}

Floor floorOf(const FloorInput& in)
{
    Floor f;
    const auto has = [](const std::vector<std::string>& list, std::string_view s) { return std::ranges::find(list, s) != list.end(); };
    if (!in.gatePassed) { f.holds = true; f.deficiencies.push_back("gate-not-passed"); }

    // points 1 and 2: every statement met by a passing test that covers it, or by a review that cites harness evidence
    if (in.acceptance.statements == "required") {
        for (const auto& id : in.statements) {
            StatementCheck s;
            s.id = id;
            const StatementCheck* claim = nullptr;
            if (in.review)
                for (const auto& c : in.review->statements) if (c.id == id) claim = &c;
            if (has(in.coveredByTests, id)) { s.met = true; s.by = "harness:kit-gate"; s.evidence = "covered by a passing test"; }
            else if (claim && claim->met) {
                s.evidence = claim->evidence;
                const bool test = claim->evidence.starts_with("test:") && has(in.passingTests, std::string_view{claim->evidence}.substr(5));
                if (test || has(in.harnessArtefacts, claim->evidence)) { s.met = true; s.by = "harness:kit-gate"; }
                else { s.by = "reviewer"; ++f.unverified; f.deficiencies.push_back("unverified:" + id); }
            } else f.deficiencies.push_back("unevidenced:" + id);
            f.statements.push_back(std::move(s));
        }
    }

    // point 4: a review by someone other than the author, or a node trivial enough to be judged by its gate alone
    const bool reviewed = in.review && in.review->independence != "mechanical" && in.review->reviewer != in.authorActor;
    if (reviewed) {
        if (in.review->independence == "fresh-context") f.marks.emplace_back("fresh-context");
        if (in.review->scripted) f.marks.emplace_back("scripted");
    } else if (in.trivial && in.acceptance.reviewer == "not-author") f.marks.emplace_back("mechanical");
    else if (in.acceptance.reviewer == "not-author" || in.reviewFailed) f.deficiencies.emplace_back("unreviewed");

    // points 5 and 6
    if (in.openBlocking) f.holds = true;
    if (in.openNonBlocking) f.deficiencies.emplace_back("open-requests");
    if (in.branch && !(in.integrationPassed && in.childrenAccepted)) f.holds = true;

    if (in.budgetSpent && in.nowOpen > 0) f.deficiencies.emplace_back("budget-spent");
    for (const auto& rid : in.declinedRequests) f.deficiencies.push_back("contract-request-declined:" + rid);
    if (in.restored) f.deficiencies.emplace_back("restored");
    f.met = !f.holds && f.deficiencies.empty();
    return f;
}

// ---- the four formats ----

std::string toJson(const Review& r)
{
    json::Writer w;
    writeReview(w, r, false);
    return w.take();
}
std::expected<Review, std::string> reviewFromJson(std::string_view json)
{
    return readRecord<Review>(json, "review-1", [](Review& r, Value v) { r = readReview(v, "the review", false); });
}

std::string toJson(const Scope& s)
{
    json::Writer w;
    w.beginObject().kv("schema", "scope-1").kv("node", s.node).kv("contractRev", s.contractRev).key("statements").beginArray();
    for (const auto& [id, own] : s.statements) w.beginObject().kv("id", id).kv("own", own).endObject();
    w.endArray();
    for (const auto& [name, list] : {std::pair<const char*, const std::vector<std::string>*>{"assumptions", &s.assumptions}, {"exclusions", &s.exclusions}, {"questions", &s.questions}}) {
        w.key(name).beginArray();
        for (const auto& x : *list) w.str(x);
        w.endArray();
    }
    w.endObject();
    return w.take();
}
std::expected<Scope, std::string> scopeFromJson(std::string_view json)
{
    return readRecord<Scope>(json, "scope-1", [](Scope& s, Value v) {
        const std::string where = "the scope";
        bool haveSchema = false, haveNode = false;
        fields(v, where, [&](std::string_view k, Value x) {
            const std::string at = where + "." + std::string{k};
            if (k == "schema") { if (text(x, at, 32) != "scope-1") bad(at, "must be scope-1"); haveSchema = true; }
            else if (k == "node") { s.node = text(x, at, 80); haveNode = !s.node.empty(); }
            else if (k == "contractRev") s.contractRev = whole(x, at, 1, 1000);
            else if (k == "statements") {
                elements(x, at, kMaxStatements, [&](Value e, const std::string& ea) {
                    std::string id, own;
                    fields(e, ea, [&](std::string_view sk, Value sv) {
                        if (sk == "id") id = text(sv, ea + ".id", 40);
                        else if (sk == "own") own = text(sv, ea + ".own");
                        else unknownKey(ea, sk);
                    });
                    if (!statementId(id, 'a')) bad(ea, "needs a statement id (a1, a2, ...)");
                    s.statements.emplace_back(std::move(id), std::move(own));
                });
            }
            else if (k == "assumptions") s.assumptions = texts(x, at);
            else if (k == "exclusions") s.exclusions = texts(x, at);
            else if (k == "questions") s.questions = texts(x, at);
            else unknownKey(where, k);
        });
        if (!haveSchema) bad(where, "needs \"schema\": \"scope-1\"");
        if (!haveNode) bad(where, "needs a node");
    });
}

std::string toJson(const Arbitration& a)
{
    json::Writer w;
    writeArbitration(w, a, false);
    return w.take();
}
std::expected<Arbitration, std::string> arbitrationFromJson(std::string_view json)
{
    return readRecord<Arbitration>(json, "arbitration-1", [](Arbitration& a, Value v) { a = readArbitration(v, "the arbitration", false); });
}

std::string toJson(const LoopScript& s)
{
    json::Writer w;
    w.beginObject().kv("schema", "loop-script-1");
    writePerPass(w, "authors", s.authors, [](json::Writer& o, const std::string& how) { o.str(how); });
    writePerPass(w, "concerns", s.concerns, [](json::Writer& o, const std::vector<ScriptedConcern>& list) {
        o.beginArray();
        for (const auto& c : list) o.beginObject().kv("kind", c.kind).kv("text", c.text).endObject();
        o.endArray();
    });
    writePerPass(w, "reviews", s.reviews, [](json::Writer& o, const Review& r) { writeReview(o, r, true); });
    writePerPass(w, "panel2", s.panel2, [](json::Writer& o, const Review& r) { writeReview(o, r, true); });
    writePerPass(w, "arbitrations", s.arbitrations, [](json::Writer& o, const Arbitration& a) { writeArbitration(o, a, true); });
    writePerPass(w, "revisions", s.revisions, [](json::Writer& o, const std::map<std::string, FieldChange>& changes) { writeChanges(o, changes); });
    writePerPass(w, "rulings", s.rulings, [](json::Writer& o, const std::string& reply) { o.raw(reply); });
    w.endObject();
    return w.take();
}

std::expected<LoopScript, std::string> loopScriptFromJson(std::string_view json)
{
    return readRecord<LoopScript>(json, "loop-script-1", [](LoopScript& s, Value v) {
        const std::string where = "the script";
        bool haveSchema = false;
        fields(v, where, [&](std::string_view k, Value x) {
            const std::string at = where + "." + std::string{k};
            if (k == "schema") { if (text(x, at, 32) != "loop-script-1") bad(at, "must be loop-script-1"); haveSchema = true; }
            else if (k == "authors")
                perPass(x, at, [&](const std::string& n, int p, Value e, const std::string& ea) { s.authors[n][p] = word(e, ea, {"ok", "bug", "same"}); });
            else if (k == "concerns")
                perPass(x, at, [&](const std::string& n, int p, Value e, const std::string& ea) {
                    std::vector<ScriptedConcern> list;
                    elements(e, ea, kMaxList, [&](Value c, const std::string& ca) {
                        ScriptedConcern sc;
                        fields(c, ca, [&](std::string_view ck, Value cv) {
                            if (ck == "kind") sc.kind = text(cv, ca + ".kind", 40);
                            else if (ck == "text") sc.text = text(cv, ca + ".text");
                            else unknownKey(ca, ck);
                        });
                        if (sc.kind.empty() || sc.text.empty()) bad(ca, "needs a kind and a text");
                        list.push_back(std::move(sc));
                    });
                    s.concerns[n][p] = std::move(list);
                });
            else if (k == "reviews")
                perPass(x, at, [&](const std::string& n, int p, Value e, const std::string& ea) { s.reviews[n][p] = readReview(e, ea, true); });
            else if (k == "panel2")
                perPass(x, at, [&](const std::string& n, int p, Value e, const std::string& ea) { s.panel2[n][p] = readReview(e, ea, true); });
            else if (k == "arbitrations")
                perPass(x, at, [&](const std::string& n, int p, Value e, const std::string& ea) { s.arbitrations[n][p] = readArbitration(e, ea, true); });
            else if (k == "rulings")
                perPass(x, at, [&](const std::string& n, int p, Value e, const std::string&) { s.rulings[n][p] = std::string{std::string_view{e.raw_json()}}; });
            else if (k == "revisions")
                perPass(x, at, [&](const std::string& n, int p, Value e, const std::string& ea) { s.revisions[n][p] = readChanges(e, ea); });
            else unknownKey(where, k);
        });
        if (!haveSchema) bad(where, "needs \"schema\": \"loop-script-1\"");
    });
}

std::string reviewProblem(const Plan& plan, const WorkItem& item, const Review& review)
{
    const auto statements = statementIds(item);
    const auto clauses = rootClauseIds(plan);
    const auto has = [](const std::vector<std::string>& list, const std::string& id) { return std::ranges::find(list, id) != list.end(); };
    for (const auto& s : review.statements)
        if (!has(statements, s.id)) return "the review judges statement '" + s.id + "', which '" + item.id + "' does not have";
    for (const auto& a : review.scope)
        if (!has(statements, a.id)) return "the review answers for statement '" + a.id + "', which '" + item.id + "' does not have";
    for (const auto& f : review.findings) {
        if (statementId(f.trace, 'a') && !has(statements, f.trace)) return "finding '" + f.id + "' is traced to statement '" + f.trace + "', which '" + item.id + "' does not have";
        if (statementId(f.trace, 'R') && !has(clauses, f.trace)) return "finding '" + f.id + "' is traced to root clause '" + f.trace + "', which the plan does not have";
    }
    return {};
}

std::string scopeSyntax(const WorkItem& item)
{
    std::string out = "Before you write any file, say in your own words what you understand each statement of your contract to ask of you, in one block:\n"
                      "=== SCOPE ===\n";
    for (const auto& id : statementIds(item)) out += id + ": (what this statement asks of your files, in your words)\n";
    out += "assume: (anything you take for granted; leave the line out when there is none)\n"
           "exclude: (anything you will not do; leave the line out when there is none)\n"
           "ask: (anything you cannot do without an answer; leave the line out when there is none)\n"
           "=== END SCOPE ===\n"
           "Then do the work. The block is checked against the statements and read by a reviewer: do not copy the statements.\n";
    return out;
}

std::optional<Scope> takeScope(std::string& reply, const WorkItem& item, std::vector<std::string>* dropped)
{
    static constexpr std::string_view head = "=== SCOPE ===", tail = "=== END SCOPE ===";
    auto atLineStart = [&](std::string_view needle, std::size_t from) {
        std::size_t at = reply.find(needle, from);
        while (at != std::string::npos && at > 0 && reply[at - 1] != '\n') at = reply.find(needle, at + 1);
        return at;
    };
    const std::size_t at = atLineStart(head, 0), fileAt = atLineStart("=== FILE:", 0);
    if (at == std::string::npos || (fileAt != std::string::npos && fileAt < at)) return std::nullopt;
    const std::size_t bodyFrom = std::min(reply.find('\n', at), reply.size());
    std::size_t bodyTo = reply.size(), next = reply.size();
    for (std::size_t line = bodyFrom < reply.size() ? bodyFrom + 1 : reply.size(); line < reply.size();) {
        const std::size_t e = std::min(reply.find('\n', line), reply.size());
        const std::string_view l{reply.data() + line, e - line};
        if (l.substr(0, tail.size()) == tail) { bodyTo = line; next = e < reply.size() ? e + 1 : e; break; }
        if (l.substr(0, 4) == "=== ") { bodyTo = line; next = line; break; }
        line = e + 1;
    }
    Scope scope;
    scope.node = item.id;
    scope.contractRev = item.rev;
    std::set<std::string> seen;
    for (std::size_t line = bodyFrom < reply.size() ? bodyFrom + 1 : reply.size(); line < bodyTo;) {
        const std::size_t e = std::min(reply.find('\n', line), bodyTo);
        std::string l = reply.substr(line, e - line);
        line = e + 1;
        l.erase(0, l.find_first_not_of(" \t-*"));
        while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
        const std::size_t colon = l.find(':');
        if (colon == std::string::npos) continue;
        std::string key = lower(l.substr(0, colon)), value = l.substr(colon + 1);
        value.erase(0, value.find_first_not_of(" \t"));
        if (saysNothing(value)) continue;   // "ask: none" asks nothing
        const auto drop = [&](const std::string& what) { if (dropped) dropped->push_back(what); };
        if (value.size() > kMaxText) { drop(l); value.resize(kMaxText); }
        const auto add = [&](std::vector<std::string>& list) {
            if (list.size() < kMaxList) list.push_back(value);
            else drop(l);
        };
        if (statementId(key, 'a')) { if (seen.insert(key).second) scope.statements.emplace_back(key, value); else drop(l); }
        else if (key == "assume") add(scope.assumptions);
        else if (key == "exclude") add(scope.exclusions);
        else if (key == "ask") add(scope.questions);
        else drop(l);
    }
    reply = reply.substr(0, at) + reply.substr(next);
    return scope;
}

std::string toJson(const ContractChange& c)
{
    json::Writer w;
    w.beginObject().kv("schema", "contract-1").kv("node", c.node).kv("pass", c.pass).kv("decision", c.decision).kv("answer", c.answer);
    if (!c.changes.empty()) { w.key("changes"); writeChanges(w, c.changes); }
    if (!c.amends.empty()) { w.key("amend").beginArray(); for (const auto& one : c.amends) w.str(one); w.endArray(); }
    w.endObject();
    return w.take();
}
std::expected<ContractChange, std::string> contractChangeFromJson(std::string_view json)
{
    return readRecord<ContractChange>(json, "contract-1", [](ContractChange& c, Value v) { c = readContractChange(v, "the contract change", false); });
}
std::expected<ContractChange, std::string> contractChangeFromReply(std::string_view json)
{
    return readRecord<ContractChange>(json, "the revision", [](ContractChange& c, Value v) { c = readContractChange(v, "the reply", true); });
}
std::expected<Arbitration, std::string> arbitrationFromReply(std::string_view json)
{
    return readRecord<Arbitration>(json, "the arbitration", [](Arbitration& a, Value v) { a = readArbitration(v, "the reply", true); });
}

std::string reviewSummary(const Review& r)
{
    int now = 0;
    for (const auto& f : r.findings) now += f.proposed == Disposition::now ? 1 : 0;
    json::Writer w;
    w.beginObject().key("review").beginObject().kv("verdict", r.verdict).kv("now", now).kv("findings", static_cast<std::int64_t>(r.findings.size()))
        .kv("independence", r.independence).endObject().endObject();
    return w.take();
}
std::string arbitrationSummary(const Arbitration& a)
{
    json::Writer w;
    w.beginObject().key("arbitration").beginObject().kv("decision", a.decision).kvBool("intent", a.intent).endObject().endObject();
    return w.take();
}

}  // namespace sub0squad
