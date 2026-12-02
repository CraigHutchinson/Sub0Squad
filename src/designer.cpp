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
Split: write - why one file is enough  |  divide - why it needs parts of its own
Give every part that has a responsibility of its own its own module. At most 8 children. A child never repeats its parent's Provides and Observable.)";

std::string arg(const std::vector<std::string>& a, const std::string& key, const std::string& d = {})
{
    for (std::size_t i = 0; i + 1 < a.size(); ++i)
        if (a[i] == "--" + key) return a[i + 1];
    return d;
}

struct Section
{
    std::string id, text, provides, split;
    std::vector<std::string> observable;
    int size = 0;
};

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
            if (inside) out.push_back({.id = id, .text = line + "\n", .provides = {}, .split = {}, .observable = {}, .size = 0});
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

    Section root{.id = "app", .text = "## app\n" + request + "\nCheck: every clause of the request is met in the assembled project\n", .provides = {}, .split = "divide", .observable = {}, .size = 0};
    std::string design = root.text + "\n";
    std::deque<Section> toDivide{root};
    std::vector<std::string> deficiencies;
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
