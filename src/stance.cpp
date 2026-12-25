// The stance of a worker's system block and the CONCERN channel (include/sub0squad/stance.hpp, docs/tooling/prompts.md).
#include "sub0squad/stance.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/prompts.hpp"
#include "json_util.hpp"
#include "sub0platform/file.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <format>
#include <regex>
#include <set>
#include <fstream>
#include <print>

namespace sub0squad {

bool isKnownStance(std::string_view stance) { return stance == "baseline" || stance == "specialist" || stance == "closed"; }

const std::vector<std::string>& concernKinds()
{
    static const std::vector<std::string> kinds{"wrong", "contradictory", "underspecified", "missing", "too-big", "better-idea"};
    return kinds;
}

std::string concernSyntax(std::string_view stance)
{
    if (stance == "closed") return {};
    return renderPrompt("stance/concern-syntax");
}

std::string stanceText(std::string_view stance, Work work, WorkerShape shape)
{
    // `closed` is exactly the wording of every run up to 2026-12-01; `baseline` adds only the way to push back.
    const bool specialist = stance == "specialist", section = shape == WorkerShape::section;
    PromptValues values{{"who", std::string{work == Work::tests ? "tester" : work == Work::compose ? "integrator" : "developer"}}, {"closed", stance == "closed"}, {"tester", work == Work::tests}};
    if (!section) {
        values["verb"] = std::string{shape == WorkerShape::canvas ? "change" : "write"};
        values["specialist"] = specialist;
    }
    return renderPrompt(std::string{specialist ? "stance/specialist-" : "stance/plain-"} + (section ? "section" : "piece"), values);
}

namespace {
/// Whether `line` is one a harness report is made of (stance/harness-diagnostics.md): empty, indented, a list item, or opening with its category.
[[nodiscard]] bool reportLine(std::string_view line)
{
    if (line.empty() || line == "\r" || line.front() == ' ' || line.front() == '\t' || line.front() == '-' || line.front() == '*') return true;
    for (const std::string_view word : {"missing:", "contradictory:", "refused:", "wasted:", "other:"})
        if (line.starts_with(word)) return true;
    return false;
}
}  // namespace

bool saysNothing(std::string_view text)
{
    static const std::regex nothing{R"((none|nothing|nil|null|n/?a|no( (concern|question|request|assumption|exclusion|issue|objection)s?)?))"
                                    R"(( (at (this|the) (time|moment|stage)|so far|to (report|raise|add|declare)|needed|identified|required|found|raised))?)",
                                    std::regex::icase | std::regex::optimize};
    const auto wordy = [](unsigned char c) { return std::isalnum(c) != 0 || c >= 0x80; };
    const auto from = std::ranges::find_if(text, wordy);
    if (from == text.end()) return true;
    const auto to = std::find_if(text.rbegin(), text.rend(), wordy).base();
    if (to - from > 80) return false;
    return std::regex_match(from, to, nothing);
}

std::vector<Concern> takeConcerns(std::string& reply) { return takeConcernsOf(reply, {}); }

std::vector<Concern> takeConcernsOf(std::string& reply, std::string_view onlyKind)
{
    static constexpr std::string_view head = "=== CONCERN:", tail = "=== END CONCERN ===";
    // A FILE payload can contain complete concern examples. Stop before the first file header,
    // leaving the frame and everything after it byte-for-byte for the Canvas parser.
    std::size_t fileAt = 0;
    while ((fileAt = reply.find("=== FILE:", fileAt)) != std::string::npos &&
           fileAt != 0 && reply[fileAt - 1] != '\n') ++fileAt;
    std::vector<Concern> found;
    std::string kept;
    bool taken = false;
    std::size_t pos = 0;
    while (pos < reply.size()) {
        std::size_t at = reply.find(head, pos);
        while (at != std::string::npos && at > 0 && reply[at - 1] != '\n') at = reply.find(head, at + 1);   // only at the start of a line
        if (at == std::string::npos || at >= fileAt) { kept += reply.substr(pos); break; }
        kept += reply.substr(pos, at - pos);
        const std::size_t lineEnd = std::min(reply.find('\n', at), reply.size());
        std::string kind = reply.substr(at + head.size(), lineEnd - at - head.size());
        if (const auto close = kind.find("==="); close != std::string::npos) kind.erase(close);
        kind.erase(0, kind.find_first_not_of(" \t"));
        kind.erase(kind.find_last_not_of(" \t\r") + 1);
        std::transform(kind.begin(), kind.end(), kind.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        // The body runs to the END line, else to the next line that opens another block, else to the end of the reply.
        std::size_t bodyFrom = lineEnd < reply.size() ? lineEnd + 1 : reply.size();
        std::size_t bodyTo = reply.size(), next = reply.size();
        std::size_t unlike = std::string::npos;   // the first line that is not written as a report's own
        bool closed = false;
        for (std::size_t line = bodyFrom; line < reply.size();) {
            const std::size_t e = std::min(reply.find('\n', line), reply.size());
            const std::string_view l{reply.data() + line, e - line};
            if (l.substr(0, tail.size()) == tail) { bodyTo = line; next = e < reply.size() ? e + 1 : e; closed = true; break; }
            if (l.substr(0, 4) == "=== ") { bodyTo = line; next = line; closed = true; break; }
            if (unlike == std::string::npos && !reportLine(l)) unlike = line;
            line = e + 1;
        }
        // A harness report changes nothing in the task, so one left open takes only its own lines: the reply after it (a JSON answer, a VERDICT)
        // stays the reply. Another kind's block is read as before.
        if (!closed && kind == "harness" && unlike != std::string::npos) bodyTo = next = unlike;
        if (!onlyKind.empty() && kind != onlyKind) {   // a block of another kind stays in the reply as it was written, for the reader of that kind
            kept += reply.substr(at, next - at);
            pos = next;
            continue;
        }
        std::string text = reply.substr(bodyFrom, bodyTo - bodyFrom);
        text.erase(0, text.find_first_not_of(" \t\r\n"));
        text.erase(text.find_last_not_of(" \t\r\n") + 1);
        taken = true;
        // The form filled in to say there is nothing to say is no concern; a sentence written where the kind goes is one, without a text of its own.
        if (!saysNothing(text) || (kind.contains(' ') && !saysNothing(kind))) found.push_back({kind, text});
        pos = next;
    }
    if (taken) reply = kept;
    return found;
}

bool recordConcerns(const std::filesystem::path& workflowDir, const std::string& node, int pass, std::string_view who, int turn, const std::vector<Concern>& concerns)
{
    if (concerns.empty()) return true;
    std::string text;
    for (const auto& c : concerns) text += std::format("## CONCERN: {}  ({}, turn {})\n\n{}\n\n", c.kind.empty() ? "(no kind)" : c.kind, who, turn, c.text);
    const auto added = appendArtefact(workflowDir, artefact::concerns, {node, pass}, text, "worker");
    if (!added) std::println(stderr, "worker: {}", added.error());
    return added.has_value();
}

namespace {

/// Each `## CONCERN:` block of a concerns.md, whole with its heading, in order.
[[nodiscard]] std::vector<std::string_view> concernBlocks(std::string_view concernsMd)
{
    std::vector<std::string_view> blocks;
    for (std::size_t at = concernsMd.find("## CONCERN: "); at != std::string_view::npos;) {
        const std::size_t next = concernsMd.find("\n## CONCERN: ", at);
        blocks.push_back(concernsMd.substr(at, next == std::string_view::npos ? std::string_view::npos : next + 1 - at));
        at = next == std::string_view::npos ? next : next + 1;
    }
    return blocks;
}

[[nodiscard]] std::string_view trimmed(std::string_view text)
{
    const auto from = text.find_first_not_of(" \t\r\n");
    if (from == std::string_view::npos) return {};
    return text.substr(from, text.find_last_not_of(" \t\r\n") - from + 1);
}

}  // namespace

std::vector<Concern> recordedConcerns(std::string_view concernsMd)
{
    std::vector<Concern> out;
    std::set<std::string_view> said;
    for (const std::string_view block : concernBlocks(concernsMd)) {
        const std::size_t body = block.find('\n');
        const std::string_view heading = block.substr(12, body == std::string_view::npos ? std::string_view::npos : body - 12);   // after "## CONCERN: "
        const std::string_view text = trimmed(body == std::string_view::npos ? std::string_view{} : block.substr(body));
        if (text.empty() || !said.insert(text).second) continue;
        std::string_view kind = heading.substr(0, heading.find("  ("));
        out.push_back({std::string{kind == "(no kind)" ? std::string_view{} : trimmed(kind)}, std::string{text}});
    }
    return out;
}

std::string concernList(std::string_view concernsMd)
{
    std::string out;
    for (const Concern& c : recordedConcerns(concernsMd)) out += "- " + (c.kind.empty() ? std::string{} : c.kind + ": ") + c.text + "\n";
    return out;
}

std::string concernsNaming(std::string_view concernsMd, const std::vector<std::string>& names)
{
    const std::vector<std::string_view> blocks = concernBlocks(concernsMd);
    const auto mentions = [&](std::string_view block) {
        const std::size_t body = block.find('\n');
        const std::string_view text = body == std::string_view::npos ? std::string_view{} : block.substr(body);
        return std::ranges::any_of(names, [&](const std::string& name) {
            if (name.empty()) return false;
            const std::string own = name.substr(name.rfind('/') + 1);
            return text.contains(name) || text.contains(own);
        });
    };
    std::string out;
    std::set<std::string_view> said;
    for (const std::string_view block : blocks) {
        const std::size_t body = block.find('\n');
        if (!mentions(block) || !said.insert(body == std::string_view::npos ? block : block.substr(body)).second) continue;   // the same words, raised again
        out += block;
        if (!out.ends_with('\n')) out += '\n';
    }
    return out;
}

std::string concernsResult(const std::vector<Concern>& concerns)
{
    constexpr std::size_t kMost = 4, kText = 700;
    json::Writer w;
    w.beginObject().key("concerns").beginArray();
    for (std::size_t i = 0; i < concerns.size() && i < kMost; ++i) {
        std::size_t n = std::min(concerns[i].text.size(), kText);
        while (n > 0 && n < concerns[i].text.size() && (static_cast<unsigned char>(concerns[i].text[n]) & 0xC0) == 0x80) --n;   // not inside a UTF-8 sequence
        w.beginObject().kv("kind", concerns[i].kind).kv("text", concerns[i].text.substr(0, n)).endObject();
    }
    w.endArray().endObject();
    return w.take();
}

void publishConcerns(const std::vector<Concern>& concerns)
{
    const char* runDir = std::getenv("SUB0SQUAD_RUN_DIR");
    if (!runDir || !*runDir || concerns.empty()) return;
    (void)sub0platform::writeFile(std::filesystem::path{runDir} / "result.json", concernsResult(concerns) + "\n");
}

std::string concernAcknowledgement(const std::vector<Concern>& concerns)
{
    std::string kinds;
    for (const auto& c : concerns) kinds += (kinds.empty() ? "" : ", ") + (c.kind.empty() ? std::string{"unnamed"} : c.kind);
    return "Your concern" + std::string{concerns.size() == 1 ? "" : "s"} + " (" + kinds + ") " + (concerns.size() == 1 ? "is" : "are") +
           " recorded with this attempt; no one can answer during the attempt. Now do your piece as well as it can be done: reply with your work in "
           "the required form. Where you questioned an expectation, follow the contract and its worked examples as you understand them, and keep code that is right even "
           "if a test you questioned then fails.\n";
}

}  // namespace sub0squad
