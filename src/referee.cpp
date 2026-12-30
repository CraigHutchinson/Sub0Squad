#include "sub0squad/referee.hpp"

#include "evidence.hpp"
#include "file_util.hpp"
#include "json_util.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/review.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0squad/stance.hpp"
#include "sub0squad/supplied.hpp"
#include "sub0squad/verdict.hpp"
#include "text_util.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <format>
#include <map>
#include <regex>

namespace sub0squad {

namespace fs = std::filesystem;

std::vector<FailedTest> failedTestsIn(std::string_view verdictJson)
{
    std::vector<FailedTest> out;
    try {
        json::withObject(verdictJson, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                if (json::keyOf(f) != "findings") continue;
                for (auto element : f.value().get_array()) {
                    simdjson::ondemand::object finding = element.get_object().value();
                    FailedTest test;
                    for (auto g : finding) {
                        const std::string_view k = json::keyOf(g);
                        if (k == "test") test.name = json::toString(g.value());
                        else if (k == "file") test.file = json::toString(g.value());
                        else if (k == "line") test.line = static_cast<int>(g.value().get_int64().value());
                        else if (k == "expected") test.expected = json::toString(g.value());
                        else if (k == "actual") test.actual = json::toString(g.value());
                        else if (k == "message") test.message = json::toString(g.value());
                    }
                    if (!test.file.empty() && !test.name.empty()) out.push_back(std::move(test));
                }
            }
        });
    } catch (const simdjson::simdjson_error&) { return {}; }
    return out;
}

std::vector<std::pair<std::string, std::string>> failingTestsIn(std::string_view verdictJson)
{
    std::vector<std::pair<std::string, std::string>> out;
    for (FailedTest& test : failedTestsIn(verdictJson)) out.emplace_back(std::move(test.file), std::move(test.name));
    return out;
}

bool onlyRounding(const FailedTest& test)
{
    if (test.message.contains('\'') || test.message.contains('"') || unquoted(test.expected) == unquoted(test.actual)) return false;
    char *pEnd = nullptr, *qEnd = nullptr;
    const double p = std::strtod(test.expected.c_str(), &pEnd), q = std::strtod(test.actual.c_str(), &qEnd);
    return p != q && !test.expected.empty() && !test.actual.empty() && *pEnd == '\0' && *qEnd == '\0' && std::fabs(p - q) <= 1e-9 * std::max(1.0, std::fabs(p));
}

bool asksTheImpossible(const FailedTest& test) { return test.message.contains(kMisuseMarker); }

bool mostlyPassing(std::string_view verdictJson, const JudgeRules& rules)
{
    std::int64_t tests = 0, failed = 0;
    try {
        json::withObject(verdictJson, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string_view key = json::keyOf(f);
                if (key == "tests") tests = f.value().get_int64().value();
                else if (key == "failed") failed = f.value().get_int64().value();
            }
        });
    } catch (const simdjson::simdjson_error&) { return false; }
    return rules.nearPass(tests, failed);
}

bool SetAside::meantBy(std::string_view text, bool ofItsFile) const
{
    if (text.contains(name)) return true;
    const auto saysNumber = [&](std::string_view before, auto&& holds) {
        for (auto at = text.find(before); at != std::string_view::npos; at = text.find(before, at + 1)) {
            if (at > 0 && text::isIdentifier(text[at - 1])) continue;
            std::size_t digit = at + before.size();
            while (digit < text.size() && (text[digit] == ' ' || text[digit] == '#')) ++digit;
            std::size_t value = 0, end = digit;
            for (; end < text.size() && end - digit < 9 && std::isdigit(static_cast<unsigned char>(text[end])); ++end) value = value * 10 + static_cast<std::size_t>(text[end] - '0');
            if (end > digit && holds(value)) return true;
        }
        return false;
    };
    const std::string base = fs::path{file}.filename().string();
    const bool itsFile = ofItsFile || text.contains(base);
    const auto within = [&](std::size_t line) { return from > 0 && line >= from && line <= to; };
    return (number > 0 && itsFile && saysNumber("test", [&](std::size_t said) { return said == static_cast<std::size_t>(number); })) ||
           (itsFile && saysNumber("line", within)) || saysNumber(base + ":", within);
}

std::string setAsideJson(const std::vector<SetAside>& tests)
{
    json::Writer w;
    w.beginObject().key("setAside").beginArray();
    for (const SetAside& t : tests) {
        w.beginObject().kv("file", t.file).kv("name", t.name).kv("id", t.id);
        if (t.number > 0) w.kv("number", t.number);
        if (t.from > 0) w.kv("from", static_cast<std::int64_t>(t.from)).kv("to", static_cast<std::int64_t>(t.to));
        w.kv("why", t.why).endObject();
    }
    w.endArray().endObject();
    return w.take();
}

std::vector<SetAside> setAsideIn(std::string_view text)
{
    std::vector<SetAside> out;
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                if (json::keyOf(f) != "setAside") continue;
                for (auto element : f.value().get_array()) {
                    simdjson::ondemand::object entry = element.get_object().value();
                    SetAside test;
                    for (auto g : entry) {
                        const std::string_view k = json::keyOf(g);
                        if (k == "file") test.file = json::toString(g.value());
                        else if (k == "name") test.name = json::toString(g.value());
                        else if (k == "id") test.id = json::toString(g.value());
                        else if (k == "why") test.why = json::toString(g.value());
                        else if (k == "number") test.number = static_cast<int>(g.value().get_int64().value());
                        else if (k == "from") test.from = static_cast<std::size_t>(g.value().get_int64().value());
                        else if (k == "to") test.to = static_cast<std::size_t>(g.value().get_int64().value());
                    }
                    out.push_back(std::move(test));
                }
            }
        });
    } catch (const simdjson::simdjson_error&) { return {}; }
    return out;
}

namespace {

[[nodiscard]] fs::path draftOf(const fs::path& dir, const std::string& item, int pass, const std::string& file) { return WorkflowLayout{dir}.passDir(item, pass) / "out" / file; }
/// A test file of `testsItem` as pass `pass` of `item` is judged by it: the pass's own draft when `item` writes it, else the accepted one.
[[nodiscard]] std::optional<std::string> testsAt(const fs::path& dir, const std::string& testsItem, const std::string& item, int pass, const std::string& file)
{
    if (testsItem != item) return acceptedText(dir, testsItem, file);
    std::string text = files::slurp(draftOf(dir, item, pass, file));
    return text.empty() ? std::nullopt : std::optional{std::move(text)};
}
/// Puts `text` in the place `testsAt` reads.
[[nodiscard]] std::expected<void, std::string> keepTests(const fs::path& dir, const std::string& testsItem, const std::string& item, int pass, const std::string& file,
                                                         const std::string& text, const std::string& by)
{
    if (testsItem != item) return amendAccepted(dir, testsItem, file, text, by);
    if (const auto written = sub0platform::writeFile(draftOf(dir, item, pass, file), text); !written) return std::unexpected("'" + file + "' could not be written");
    return {};
}

}  // namespace

std::vector<std::string> applySetAside(const fs::path& workflowDir, const std::string& testsItem, const std::string& item, int pass, std::string_view tests)
{
    std::vector<std::string> said;
    std::vector<SetAside> gaps = setAsideIn(readArtefact(workflowDir, artefact::gaps, {item, pass}));   // a pass can be judged, and lose a test, more than once
    for (SetAside& gap : setAsideIn(tests)) {
        if (const auto text = testsAt(workflowDir, testsItem, item, pass, gap.file))
            if (const auto kept = keepTests(workflowDir, testsItem, item, pass, gap.file, skipTest(*text, gap.name), "harness"); !kept) said.push_back(kept.error());
        said.push_back(std::format("test '{}' of '{}' set aside for '{}': {}", gap.name, testsItem, item, gap.why));
        gaps.push_back(std::move(gap));
    }
    if (const auto kept = writeArtefact(workflowDir, artefact::gaps, {item, pass}, setAsideJson(gaps), "harness"); !kept) said.push_back(kept.error());
    return said;
}

std::vector<std::string> applyRulings(const fs::path& workflowDir, const std::string& testsItem, const std::string& item, int pass)
{
    std::vector<std::string> said;
    const auto judged = judgementFromJson(readArtefact(workflowDir, artefact::referee, {item, pass}));
    if (!judged) return {judged.error()};
    std::set<std::string> files;
    for (const TestRuling& r : judged->rulings) {
        if (r.testsItem != testsItem || r.test.empty()) continue;
        said.push_back(std::format("test '{}' of '{}' put right, the {} at fault: {}", r.name, testsItem, r.ruling, r.why));
        files.insert(r.file);
    }
    for (const std::string& file : files) {
        const auto text = testsAt(workflowDir, testsItem, item, pass, file);
        if (!text) continue;
        const auto amended = judged->amended(file, *text);
        if (const auto kept = amended ? keepTests(workflowDir, testsItem, item, pass, file, *amended, "architect") : std::unexpected(amended.error()); !kept) said.push_back(kept.error());
    }
    return said;
}

bool stillAside(const fs::path& workflowDir, const Plan& plan, const SetAside& gap)
{
    const auto owner = std::ranges::find_if(plan.items, [&](const WorkItem& i) { return std::ranges::contains(i.files, gap.file); });
    const auto text = owner == plan.items.end() ? std::nullopt : acceptedText(workflowDir, owner->id, gap.file);
    const auto now = text ? testNamed(*text, gap.name) : std::nullopt;
    return !now || now->skipped;
}

bool ruledOnTests(const fs::path& dir, const std::string& item, int pass, const ContractChange& change)
{
    if (change.amends.empty() || !change.changes.empty()) return false;
    const auto judged = judgementFromJson(readArtefact(dir, artefact::referee, {item, pass}));
    return judged && judged->amends() == change.amends;
}

std::vector<std::string> Judgement::amends() const
{
    std::vector<std::string> out;
    for (const TestRuling& r : rulings)
        for (const std::string& edit : r.amends)
            if (!std::ranges::contains(out, edit)) out.push_back(edit);
    return out;
}

std::expected<std::string, std::string> Judgement::amended(std::string_view file, std::string_view source) const
{
    std::string text{source};
    std::vector<const TestRuling*> made;
    for (const TestRuling& r : rulings) {
        if (r.file != file || r.test.empty()) continue;
        made.push_back(&r);
        auto now = correctTest(text, r.name, {r.test, r.setup});
        if (!now) return std::unexpected(now.error());
        text = std::move(*now);
    }
    for (const TestRuling* r : made)   // each still stands beside the others: made again it changes nothing
        if (const auto again = correctTest(text, r->name, {r->test, r->setup}); !again || *again != text)
            return std::unexpected("two rulings give an import, helper or hook of '" + std::string{file} + "' otherwise, one of them that of the test \"" + r->name + "\": give it the same in both");
    return text;
}

std::string toJson(const Judgement& judgement)
{
    json::Writer w;
    w.beginObject().key("rulings").beginArray();
    for (const TestRuling& r : judgement.rulings) {
        w.beginObject().kv("item", r.testsItem).kv("file", r.file).kv("name", r.name).kv("id", r.id).kv("ruling", r.ruling).kv("quote", r.quote).kv("why", r.why);
        if (!r.draft.empty()) w.kv("draft", r.draft);
        if (!r.test.empty()) w.kv("test", r.test).kv("amendedId", r.amendedId);
        if (!r.setup.empty()) {
            w.key("setup").beginArray();
            for (const auto& statement : r.setup) w.str(statement);
            w.endArray();
        }
        if (r.passes) w.kvBool("passes", true);
        if (!r.amends.empty()) {
            w.key("amend").beginArray();
            for (const auto& edit : r.amends) w.str(edit);
            w.endArray();
        }
        w.endObject();
    }
    w.endArray();
    if (!judgement.settles.empty()) {
        w.key("settles").beginArray();
        for (const auto& claim : judgement.settles) w.str(claim);
        w.endArray();
    }
    w.endObject();
    return w.take();
}

namespace {

/// The rulings a judgement or a judge's reply holds; `each(key, value, ruling)` reads what only one of the two has.
template <class Each>
[[nodiscard]] std::expected<Judgement, std::string> readJudgement(std::string_view text, Each&& each)
{
    Judgement out;
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string_view key = json::keyOf(f);
                if (key == "settles") for (auto claim : f.value().get_array()) out.settles.push_back(json::toString(claim.value()));
                else if (key == "rulings")
                    for (auto element : f.value().get_array()) {
                        simdjson::ondemand::object entry = element.get_object().value();
                        TestRuling r;
                        const std::size_t index = out.rulings.size();
                        for (auto g : entry) {
                            const std::string k{json::keyOf(g)};
                            auto v = g.value();
                            if (k == "ruling") r.ruling = json::toString(v);
                            else if (k == "quote") r.quote = json::toString(v);
                            else if (k == "why") r.why = json::toString(v);
                            else if (k == "draft") { if (v.type().value() == simdjson::ondemand::json_type::string) r.draft = json::toString(v); }
                            else if (k == "test") { if (v.type().value() == simdjson::ondemand::json_type::string) r.test = json::toString(v); }
                            else if (k == "amend") {
                                simdjson::ondemand::array edits;
                                std::string_view edit;
                                if (v.get_array().get(edits)) continue;
                                for (auto one : edits) r.amends.emplace_back(one.get_string().get(edit) ? std::string_view{} : edit);   // what is no text is no edit, and refused as one
                            }
                            else each(k, v, r, index);
                        }
                        out.rulings.push_back(std::move(r));
                    }
            }
        });
    } catch (const simdjson::simdjson_error& e) { return std::unexpected(std::string{"it cannot be read: "} + e.what()); }
    return out;
}

}  // namespace

std::expected<Judgement, std::string> judgementFromJson(std::string_view json)
{
    return readJudgement(json, [](const std::string& k, auto& v, TestRuling& r, std::size_t) {
        if (k == "item") r.testsItem = json::toString(v);
        else if (k == "file") r.file = json::toString(v);
        else if (k == "name") r.name = json::toString(v);
        else if (k == "id") r.id = json::toString(v);
        else if (k == "amendedId") r.amendedId = json::toString(v);
        else if (k == "passes") r.passes = v.get_bool().value();
        else if (k == "setup") for (auto statement : v.get_array()) r.setup.push_back(json::toString(statement.value()));
    });
}

namespace {

/// `r` as the ruling on `cases[n]` it is, or why it does not hold (`rulingsFromReply`).
[[nodiscard]] std::expected<TestRuling, RefusedRuling> rulingOn(const std::vector<TrialCase>& cases, std::size_t n, TestRuling r, const Evidence& evidence, const Evidence& draft, const TrialPolicy& policy)
{
    const TrialCase& on = cases[n];
    const auto refuse = [](std::string why) { return std::unexpected(RefusedRuling{std::move(why), {}}); };
    const bool cardLine = r.ruling == "card line";
    if (r.ruling != "product" && r.ruling != "test" && !cardLine) return refuse("\"ruling\" must be \"product\", \"test\" or \"card line\"");
    // A test that takes a wrong step shows it in its own words, or in what it runs with. They never show that the product or a card is at fault: that would be the test proving itself.
    if (!evidence.holds(r.quote) && !(r.ruling == "test" && Evidence{on.test.setup() + "\n" + on.test.text}.holds(r.quote)))
        return refuse("\"quote\" must hold the words that settle it, exactly as a card, the kit facts, the request, the observed failure or an accepted module has them, or the test itself when it is at fault");
    if (r.why.empty()) return refuse("\"why\" is missing");
    if (cardLine && (r.amends.empty() || !std::ranges::all_of(r.amends, [](const std::string& edit) { return edit.contains(" | "); })))
        return refuse("a card line at fault needs its own \"amend\", a list of texts: \"<the words as they stand> | <the words that hold>\"");
    if (!cardLine && !r.amends.empty()) return refuse("\"amend\" goes with a ruling \"card line\" only");
    r.testsItem = on.testsItem;
    r.file = on.failure.file;
    r.name = on.failure.name;
    r.id = on.test.id;
    r.passes = on.passes;
    r.setup.clear();
    if (r.ruling == "product" && !on.passes && !draft.empty() && !(quotesCode(r.draft) && draft.holds(r.draft))) {
        TestRuling undecided = r;
        undecided.ruling = kUndecided;
        undecided.draft.clear();
        undecided.test.clear();
        return std::unexpected(RefusedRuling{"a ruling \"product\" also needs \"draft\": the line of the draft that is wrong, or the function that should do it and does not, exactly as the draft has it. "
                                             "When no line of the draft is wrong, the product is not at fault: rule on the test or the card line",
                                             std::move(undecided)});
    }
    if (r.ruling != "product") r.draft.clear();
    if (r.ruling == "product" || (cardLine && (on.passes || spaceless(r.test).empty()))) {
        r.test.clear();
        return r;
    }
    auto correction = correctionIn(r.test, on.source, on.test);
    if (!correction) return refuse("\"test\": " + correction.error());
    const auto amended = correctTest(on.source, r.name, *correction);
    if (!amended) return refuse("\"test\": " + amended.error());
    const auto onTrial = [&](const TestBlock& test) { return std::ranges::any_of(cases, [&](const TrialCase& one) { return one.failure.file == r.file && one.test.id == test.id; }); };
    if (std::string problem = setupProblem(on.source, *amended, on.test.from, [&](const TestBlock& test) { return policy.mayShare() || test.skipped || onTrial(test); }); !problem.empty())
        return refuse("\"test\": " + problem);
    const auto was = testsIn(on.source), now = testsIn(*amended);
    const TestBlock& given = now[static_cast<std::size_t>(std::ranges::find(was, on.test.from, &TestBlock::from) - was.begin())];
    if (given.id == on.test.id && given.imports == on.test.imports) {
        if (!cardLine) return refuse("the corrected test is the test as it was");
        r.test.clear();
        return r;
    }
    const bool byItself = assertsIn(on.test.text);   // a test whose checks are all in a helper may go on so
    if (given.skipped || !assertsIn(byItself ? given.text : given.text + given.helpers)) return refuse("the corrected test checks nothing: what the request asks for may not be dropped");
    r.test = std::move(correction->test);
    r.setup = std::move(correction->setup);
    r.amendedId = given.id;
    return r;
}

}  // namespace

std::expected<std::vector<std::expected<TestRuling, RefusedRuling>>, std::string> rulingsFromReply(std::string_view reply, const std::vector<TrialCase>& cases, std::string_view evidence,
                                                                                                  std::string_view draft, const TrialPolicy& policy)
{
    std::map<std::size_t, std::int64_t> number;
    auto said = readJudgement(reply, [&](const std::string& k, auto& v, TestRuling&, std::size_t index) {
        std::int64_t n = 0;
        if (k == "case" && !v.get_int64().get(n)) number[index] = n;
    });
    if (!said) return std::unexpected(said.error());
    const Evidence held{evidence}, code{draft};
    std::vector<std::expected<TestRuling, RefusedRuling>> out(cases.size(), std::unexpected(RefusedRuling{"no ruling gives its number as \"case\"", {}}));
    std::set<std::size_t> ruled;
    for (std::size_t i = 0; i < said->rulings.size(); ++i) {
        const auto of = number.find(i);
        if (of == number.end() || of->second < 1 || of->second > static_cast<std::int64_t>(cases.size())) continue;
        const std::size_t n = static_cast<std::size_t>(of->second) - 1;
        if (ruled.insert(n).second) out[n] = rulingOn(cases, n, std::move(said->rulings[i]), held, code, policy);
        else out[n] = std::unexpected(RefusedRuling{"it is ruled on twice", {}});
    }
    return out;
}

namespace {

/// The failing tests of `item` at `pass` that can be put on trial and the test files declare, each as its file declared it then: those its testers wrote, and
/// its own that ask the impossible.
[[nodiscard]] std::vector<TrialCase> failedOf(const RunArtefacts& record, const fs::path& dir, const Plan& plan, const WorkItem& item, int pass)
{
    std::vector<TrialCase> out;
    const std::string gateText = record.text(artefact::gateText, {item.id, pass});
    std::vector<std::string> writers = item.deps;
    writers.push_back(item.id);
    for (FailedTest& failure : failedTestsIn(record.text(artefact::verdict, {item.id, pass})))
        for (const std::string& writer : writers) {
            const WorkItem* tests = plan.find(writer);
            if (!tests || !std::ranges::contains(tests->files, failure.file)) continue;
            if (writer == item.id ? !asksTheImpossible(failure) : workOf(*tests) != Work::tests) continue;
            std::string source = files::slurp(WorkflowLayout{dir}.passDir(item.id, pass) / "ws" / failure.file);
            if (source.empty()) source = testsAt(dir, writer, item.id, pass, failure.file).value_or(std::string{});
            auto test = testNamed(source, failure.name);
            if (!test || test->skipped) break;
            int number = 0;   // `FAIL 19 - name: ..`
            for (auto at = gateText.find("FAIL "); at != std::string::npos; at = gateText.find("FAIL ", at + 1)) {
                const std::string_view line = std::string_view{gateText}.substr(at + 5, gateText.find('\n', at) - at - 5);
                const auto dash = line.find(" - ");
                if (dash != std::string_view::npos && line.substr(dash + 3).starts_with(failure.name)) { number = std::atoi(std::string{line.substr(0, dash)}.c_str()); break; }
            }
            out.push_back({writer, std::move(failure), std::move(*test), number, std::move(source)});
            break;
        }
    return out;
}

/// `test` as it is set aside; nullopt when it cannot be: nothing marks it, or `names`, set aside together, are the only cover of an
/// obligation of the request (`R<n>`; with `everyStatement`, of any statement).
[[nodiscard]] std::optional<std::pair<std::string, SetAside>> asideOf(const fs::path& dir, const Plan& plan, const std::string& item, int pass, const TrialCase& test,
                                                                      const std::vector<std::string>& names, const std::string& why, bool everyStatement)
{
    std::vector<std::string> sources;
    if (const WorkItem* tests = plan.find(test.testsItem))
        for (const auto& file : tests->files) sources.push_back(testsAt(dir, test.testsItem, item, pass, file).value_or(std::string{}));
    const auto alone = onlyCoveredBy(sources, names);
    if (!test.test.skippable || std::ranges::any_of(alone, [&](const std::string& id) { return everyStatement || id.starts_with('R'); })) return std::nullopt;
    return std::pair{test.testsItem, SetAside{test.failure.file, test.failure.name, test.test.id, test.number, test.test.from, test.test.to, why}};
}

/// Every ruling and claim put right on `item` up to `pass`, each judgement with its pass: a pass can be judged more than once.
[[nodiscard]] std::vector<std::pair<int, Judgement>> judgementsOf(const RunArtefacts& record, const std::string& item, int pass)
{
    std::vector<std::pair<int, Judgement>> out;
    for (int at = 1; at <= pass; ++at)
        for (const ArtefactRevision& held : record.history(artefact::referee, {item, at}))
            if (auto judgement = judgementFromJson(held.text)) out.emplace_back(at, std::move(*judgement));
    return out;
}

/// The code `text` quotes between backticks, without spaces: a call, a member, an index. A bare word or value says nothing of where it stands.
[[nodiscard]] std::vector<std::string> codeQuotedIn(const std::string& text)
{
    static const std::regex kQuoted{R"(`([^`\n]+)`)"};
    std::vector<std::string> out;
    for (std::sregex_token_iterator at{text.begin(), text.end(), kQuoted, 1}, end; at != end; ++at) {
        std::string code = spaceless(at->str());
        if (std::ranges::any_of(code, text::isIdentifier) && code.find_first_of("([.") != std::string::npos) out.push_back(std::move(code));
    }
    return out;
}

/// The trial of a pass whose tests pass (`Trial::contradiction`).
[[nodiscard]] Trial contradictionOf(const RunArtefacts& record, const fs::path& dir, const Plan& plan, const WorkItem& item, int pass)
{
    Trial out;
    std::set<std::string> judged;
    for (const auto& [at, judgement] : judgementsOf(record, item.id, pass)) {
        out.settled.insert(judgement.settles.begin(), judgement.settles.end());
        for (const TestRuling& r : judgement.rulings) judged.insert({r.id, r.amendedId});
    }
    const ArtefactPlace here{item.id, pass};
    const auto verdict = verdictFromJson(record.text(artefact::verdict, here));
    const auto review = reviewFromJson(record.text(artefact::review, here));
    if (!verdict || verdict->outcome != Outcome::pass || !review) return out;
    static const std::regex kOfTests{R"(\btests?\b)", std::regex::icase};
    std::string said;
    const auto claims = [&](const std::string& text, const std::string& fingerprint) {
        if (out.settled.contains(fingerprint) || !std::regex_search(text, kOfTests)) return false;
        out.contradiction.push_back(fingerprint);
        said += text + "\n";
        return true;
    };
    bool reviewer = false, author = false;
    for (const Finding& f : review->findings)
        if (f.question == Question::wrong && f.trace == "contract" && claims(f.text, f.fingerprint.empty() ? fingerprintOf(f.text, f.anchor) : f.fingerprint)) reviewer = true;
    for (const Concern& c : recordedConcerns(record.text(artefact::concerns, here)))
        if ((c.kind == "wrong" || c.kind == "contradictory") && claims(c.text, fingerprintOf(c.text, ""))) author = true;
    if (!reviewer || !author) { out.contradiction.clear(); return out; }
    std::vector<TrialCase> named, quoted;
    const std::vector<std::string> code = codeQuotedIn(said);
    for (const std::string& writer : item.deps) {
        const WorkItem* tests = plan.find(writer);
        if (!tests || workOf(*tests) != Work::tests) continue;
        for (const std::string& file : tests->files) {
            std::string source = files::slurp(WorkflowLayout{dir}.passDir(item.id, pass) / "ws" / file);
            if (source.empty()) source = testsAt(dir, writer, item.id, pass, file).value_or(std::string{});
            for (TestBlock& test : testsIn(source)) {
                const auto passing = std::ranges::find_if(verdict->passing, [&](const std::string& name) { return test.named(name); });
                if (test.skipped || passing == verdict->passing.end() || judged.contains(test.id)) continue;
                const bool byTitle = std::ranges::any_of(std::string_view{"`'\""}, [&](char q) { return said.contains(q + *passing + q); });
                const std::string text = spaceless(test.text);
                if (!byTitle && std::ranges::none_of(code, [&](const std::string& part) { return text.contains(part); })) continue;
                FailedTest seen{*passing, file, static_cast<int>(test.from), {}, {}, "the test passes with this draft"};
                (byTitle ? named : quoted).push_back({writer, std::move(seen), std::move(test), 0, source, true});
            }
        }
    }
    out.unjudged = named.empty() ? std::move(quoted) : std::move(named);
    return out;
}

}  // namespace

Trial trialOf(const fs::path& workflowDir, const Plan& plan, const WorkItem& item, int pass, const TestsStanding& standing, bool noJudge)
{
    Trial out;
    const RunArtefacts record = RunArtefacts::load(workflowDir, item.id);
    std::vector<TrialCase> failing = failedOf(record, workflowDir, plan, item, pass);
    if (failing.empty()) return contradictionOf(record, workflowDir, plan, item, pass);
    std::set<std::string> passed, judged, judgedBefore, upheld, here;
    for (const auto& [at, judgement] : judgementsOf(record, item.id, pass))
        for (const TestRuling& r : judgement.rulings) {
            if (r.ruling == "product") upheld.insert(r.id);
            for (const std::string& id : {r.id, r.amendedId}) {
                if (id.empty()) continue;
                judged.insert(id);
                if (at < pass) judgedBefore.insert(id);
            }
        }
    for (const SetAside& gap : setAsideIn(record.text(artefact::gaps, {item.id, pass}))) here.insert(gap.id);   // tried at this pass already
    for (int before = 1; before < pass; ++before) {
        const auto verdict = verdictFromJson(record.text(artefact::verdict, {item.id, before}));
        if (!verdict || verdict->passing.empty()) continue;
        for (const TrialCase& test : failing)
            if (std::ranges::contains(verdict->passing, test.failure.name))
                if (const auto then = testNamed(files::slurp(WorkflowLayout{workflowDir}.passDir(item.id, before) / "ws" / test.failure.file), test.failure.name); then && then->id == test.test.id)
                    passed.insert(test.test.id);
    }
    for (TrialCase& test : failing) {
        const std::string& id = test.test.id;
        if (passed.contains(id) || here.contains(id)) continue;
        const bool own = test.testsItem == item.id;   // its author has not been told yet when it was ruled on at this pass
        const bool impossible = asksTheImpossible(test.failure) && (own ? judgedBefore.contains(id) : noJudge || judged.contains(id));
        const std::string why = standing.aside.contains(id)                  ? "it was set aside before and came back as it was"
                                : standing.returned.contains(id) && !upheld.contains(id) ? "its author was sent it back and handed it over as it was"
                                : impossible                        ? "it asks what nobody can do"
                                : onlyRounding(test.failure)        ? "it asks for more digits than arithmetic gives"
                                                                    : "";
        if (!why.empty())
            if (auto gap = asideOf(workflowDir, plan, item.id, pass, test, {test.failure.name}, why, false)) { out.aside.push_back(std::move(*gap)); continue; }
        if (!judged.contains(id) && std::ranges::none_of(out.unjudged, [&](const TrialCase& had) { return had.test.id == id; })) out.unjudged.push_back(std::move(test));
    }
    return out;
}

std::optional<std::vector<std::pair<std::string, SetAside>>> gapsOf(const fs::path& workflowDir, const Plan& plan, const WorkItem& item, int pass, const std::string& why)
{
    const RunArtefacts record = RunArtefacts::load(workflowDir, item.id);
    const auto failing = failedOf(record, workflowDir, plan, item, pass);
    if (failing.empty() || failing.size() != failedTestsIn(record.text(artefact::verdict, {item.id, pass})).size()) return std::nullopt;
    std::vector<std::string> names;
    for (const TrialCase& test : failing) names.push_back(test.failure.name);
    std::vector<std::pair<std::string, SetAside>> out;
    for (const TrialCase& test : failing) {
        auto gap = asideOf(workflowDir, plan, item.id, pass, test, names, why, true);
        if (!gap) return std::nullopt;
        out.push_back(std::move(*gap));
    }
    return out;
}

}  // namespace sub0squad
