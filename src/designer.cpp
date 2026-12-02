#include "sub0squad/designer.hpp"

#include "sub0squad/design.hpp"
#include "sub0squad/engine.hpp"
#include "sub0squad/event_channel.hpp"
#include "sub0squad/harness_common.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <format>
#include <map>
#include <set>
#include <sstream>
#include <utility>

namespace sub0squad {

namespace {

namespace fs = std::filesystem;

constexpr const char* kSystem = R"(You are the DESIGNER of a software project. You divide ONE module into its parts; you write no code.
Reply with one section for each child module, and nothing else is needed:
## <parent id>.<short-name>
One or more lines of design: the data it holds, the risks, the reasoning.
Provides: the exported names and signatures
Needs: ids of other modules it calls, comma separated (only when it calls one)
Observable: something a person or a test can see (one line each; never an internal formula)
Check: how this module alone is judged
Size: estimated tokens of its code
Split: write - why one worker can finish it in one go  |  divide - why it needs parts of its own
Give every part that has a responsibility of its own its own module. At most 8 children. A child never repeats its parent's Provides and Observable.
Every id is the parent's id, a dot, and ONE short name without dots. Needs names only ids you have written here or were shown, and two modules never need each other.
A module is a unit of WORK and of testing, not a file. How the result is delivered (one script, one page) is done by assembling the modules at the end,
and is never a reason not to divide.
A module that holds more than one responsibility a person could test on its own MUST say divide, however small you estimate it: a driving game is a world,
a vehicle, a camera, rendering, input, a head-up display and a loop, each its own module.)";

std::string arg(const std::vector<std::string>& a, const std::string& key, const std::string& d = {})
{
    for (std::size_t i = 0; i + 1 < a.size(); ++i)
        if (a[i] == "--" + key) return a[i + 1];
    return d;
}

struct Section
{
    std::string id, text, provides, split;
    std::vector<std::string> observable, needs;
    int size = 0;
};

/// What is wrong with the children as a set: a heading a level too deep, a need nothing answers, a loop of needs. Empty: nothing.
std::string slipsIn(const std::string& reply, const std::string& parent, const std::vector<Section>& children, const std::set<std::string>& known)
{
    for (std::size_t at = 0; (at = reply.find("## " + parent + ".", at)) != std::string::npos; ++at) {
        const std::string id = reply.substr(at + 3, reply.find_first_of(" \r\n", at + 3) - at - 3);
        if (id.find('.', parent.size() + 1) != std::string::npos)
            return id + " is not a child of " + parent + ": every id is exactly one level below it (" + parent + ".<name>, no further dots)";
    }
    std::map<std::string, const Section*> siblings;
    for (const auto& c : children) siblings[c.id] = &c;
    for (const auto& c : children)
        for (const auto& n : c.needs)
            if (!siblings.contains(n) && !known.contains(n)) return c.id + " needs " + n + ", which is no module: name an id written here, or leave the line out";
    std::set<std::string> clear;
    while (clear.size() < siblings.size()) {
        const std::size_t before = clear.size();
        for (const auto& [id, c] : siblings)
            if (std::ranges::all_of(c->needs, [&](const std::string& n) { return !siblings.contains(n) || clear.contains(n); })) clear.insert(id);
        if (clear.size() == before) {
            std::string stuck;
            for (const auto& [id, c] : siblings)
                if (!clear.contains(id)) stuck += (stuck.empty() ? "" : ", ") + id;
            return "these modules need each other in a loop: " + stuck + ". Needs names only what a module calls";
        }
    }
    return {};
}

/// The `## id` sections of a reply that are direct children of `parent`; anything else is chatter.
std::vector<Section> childrenIn(const std::string& reply, const std::string& parent)
{
    std::vector<Section> out;
    bool inside = false;
    for (std::size_t start = 0; start < reply.size();) {
        const auto end = std::min(reply.find('\n', start), reply.size());
        std::string line = reply.substr(start, end - start);
        start = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.starts_with("## ")) {
            const std::string id = line.substr(3);
            inside = id.starts_with(parent + ".") && id.find('.', parent.size() + 1) == std::string::npos && id.find(' ') == std::string::npos;
            if (inside) out.push_back({.id = id, .text = line + "\n", .provides = {}, .split = {}, .observable = {}, .needs = {}, .size = 0});
            continue;
        }
        if (!inside || line.starts_with("```")) continue;
        Section& s = out.back();
        s.text += line + "\n";
        const auto value = [&](std::string_view key) { return line.substr(std::min(line.size(), line.find_first_not_of(' ', key.size()))); };
        if (line.starts_with("Provides:")) s.provides = value("Provides:");
        else if (line.starts_with("Observable:")) s.observable.push_back(value("Observable:"));
        else if (line.starts_with("Split:")) s.split = value("Split:");
        else if (line.starts_with("Size:")) s.size = std::atoi(value("Size:").c_str());
        else if (line.starts_with("Needs:")) {
            std::string list = value("Needs:");
            std::ranges::replace(list, ',', ' ');
            std::istringstream words(list);
            for (std::string w; words >> w;) s.needs.push_back(w);
        }
    }
    return out;
}

}  // namespace

int runLlmDesigner(const std::vector<std::string>& args)
{
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    const fs::path dir = arg(args, "workflow-dir");
    const std::string request = arg(args, "request");
    if (dir.empty() || request.empty()) { std::fprintf(stderr, "llm-designer: --workflow-dir and --request are required\n"); return 64; }
    auto engine = EngineProfile::parse(arg(args, "engine"));
    if (!engine) { std::fprintf(stderr, "llm-designer: %s\n", engine.error().c_str()); return 64; }
    const DesignLimits limits;
    const int maxCalls = std::atoi(arg(args, "max-calls", "24").c_str());
    const int maxTokens = std::atoi(arg(args, "max-tokens", "0").c_str()) > 0 ? std::atoi(arg(args, "max-tokens").c_str()) : 12000;
    const int timeoutSec = std::atoi(arg(args, "timeout", "3300").c_str());

    Section root{.id = "app", .text = "## app\n" + request + "\nCheck: every clause of the request is met in the assembled project\n", .provides = {}, .split = "divide", .observable = {}, .needs = {}, .size = 0};
    std::string design = root.text + "\n";
    std::deque<Section> toDivide{root};
    std::vector<std::string> deficiencies;
    std::set<std::string> known{root.id};
    int calls = 0;
    while (!toDivide.empty()) {
        const Section parent = std::move(toDivide.front());
        toDivide.pop_front();
        std::string problem;
        std::vector<Section> children;
        for (int attempt = 0; attempt < 2 && children.empty() && calls < maxCalls; ++attempt) {
            events::progress(calls, maxCalls, "designing " + parent.id);
            std::string user = "Request: " + request + "\n\nDivide this module into its children:\n" + parent.text;
            if (!problem.empty()) user += "\nYour last reply was refused: " + problem + "\n";
            ++calls;
            const auto reply = chatCompleteMessages(*engine, {{"system", kSystem}, {"user", user}}, maxTokens, timeoutSec, {});
            if (!reply) { std::fprintf(stderr, "llm-designer: %s: %s\n", parent.id.c_str(), reply.error().c_str()); return 2; }
            harnessutil::writeFile(dir / "designer" / std::format("call-{}.md", calls), reply->content + "\n");
            children = childrenIn(reply->content, parent.id);
            problem = children.empty() ? "it has no `## " + parent.id + ".<name>` section" : "";
            for (const auto& c : children)
                if (!parent.provides.empty() && c.provides == parent.provides && c.observable == parent.observable)
                    problem = c.id + " restates its parent: its Provides and Observable lines are the same. Give each child a part of the work";
            if (problem.empty()) problem = slipsIn(reply->content, parent.id, children, known);
            if (!problem.empty()) children.clear();
        }
        if (children.empty()) {
            if (calls >= maxCalls && parent.id != "app") {
                deficiencies.push_back(std::format("{}: stopped-by-guard design.maxCalls {}", parent.id, maxCalls));
                continue;
            }
            std::fprintf(stderr, "llm-designer: %s: no usable division: %s\n", parent.id.c_str(), problem.c_str());
            return 1;
        }
        for (const auto& c : children) {
            design += c.text + "\n";
            known.insert(c.id);
            const bool divides = c.split.starts_with("divide") || c.size > limits.divideAt;
            if (!divides) continue;
            if (std::ranges::count(c.id, '.') >= limits.maxDepth) deficiencies.push_back(std::format("{}: stopped-by-guard design.maxDepth {}", c.id, limits.maxDepth));
            else toDivide.push_back(c);
        }
    }
    const auto projected = projectDesign(design, limits);
    if (!projected) { std::fprintf(stderr, "llm-designer: the design does not project: %s\n", projected.error().c_str()); return 1; }
    for (const auto& d : projected->deficiencies) deficiencies.push_back(d);
    if (!harnessutil::writeFile(dir / "design.md", design)) { std::fprintf(stderr, "llm-designer: cannot write the design\n"); return 1; }
    std::string notes;
    for (const auto& d : deficiencies) notes += d + "\n";
    if (!notes.empty()) harnessutil::writeFile(dir / "design-deficiencies.txt", notes);
    std::printf("designed %zu leaf module(s) in %d call(s)\n%s", projected->leaves.size(), calls, notes.c_str());
    return 0;
}

}  // namespace sub0squad
