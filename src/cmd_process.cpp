#include "cmd_process.hpp"

#include "sub0squad/mends.hpp"
#include "sub0squad/loop_process.hpp"
#include "sub0platform/file.hpp"

#include <cstdio>
#include <expected>
#include <fstream>
#include <sstream>
#include <print>

namespace sub0squad {

namespace fs = std::filesystem;

int runProcessCommand(const std::vector<std::string>& args, const fs::path& stateDir)
{
    const fs::path dir = stateDir / "processes";
    const auto usage = [] {
        std::fputs("process list | show NAME | tools | check FILE | mends [--json | --check FILE]\n"
                   "process add NAME [--from BASE] [--without STEP]... [--set PATH=VALUE]... [--describe TEXT]\n"
                   "process add NAME --file FILE\n"
                   "  a process (`process-2`) is the node loop as data: the jobs the root runs (each runs one registered tool, `process tools`), how a node's author works,\n"
                   "  who reviews, which moves of the escalation ladder exist and in what order, the budgets, the termination rules and the acceptance floor.\n"
                   "  When a root step is entered and when it is done are conditions over the workflow's state (`process show standard` is the worked example;\n"
                   "  `process show standard` also lists every PATH `--set` takes).\n"
                   "  `add` writes <state>/processes/NAME.json: a copy of BASE (default standard) with steps removed and values set, or FILE once it is checked.\n"
                   "  Use it with `do \"...\" --process NAME`. `check` says what is wrong with a file without registering it. A file of an earlier schema is retired: write process-2.\n", stderr);
        return 2;
    };
    if (args.empty()) return usage();
    const std::string& sub = args[0];
    const auto readText = [](const std::string& path) { std::ifstream in(path, std::ios::binary); std::stringstream ss; ss << in.rdbuf(); std::string t = ss.str(); while (!t.empty() && (t.back() == '\n' || t.back() == ' ')) t.pop_back(); return t; };
    if (sub == "list") {
        for (const auto& name : processNames(dir)) {
            const auto p = findProcess(name, dir);
            std::println("{:<20} {}", name, p ? p->description.c_str() : ("(unreadable: " + p.error() + ")"));
        }
        return 0;
    }
    if (sub == "show") {
        if (args.size() < 2) return usage();
        const auto p = findProcess(args[1], dir);
        if (!p) { std::println(stderr, "{}", p.error()); return 1; }
        std::println("{}", p->toJson());
        return 0;
    }
    if (sub == "mends") {   // the self-mending table: which known errors the harness repairs itself, and how (mends.hpp)
        if (args.size() >= 3 && args[1] == "--check") {
            const auto t = readText(args[2]);
            const auto parsed = parseMends(t);
            if (t.empty() || !parsed) { std::println(stderr, "{}: {}", args[2], t.empty() ? "cannot read the file" : parsed.error()); return 1; }
            std::println("{}: {} mend(s), valid; use it with `project submit --mends {}`", args[2], parsed->size(), args[2]);
            return 0;
        }
        if (args.size() >= 2 && args[1] == "--json") { std::fputs(builtinMendsJson().c_str(), stdout); return 0; }
        for (const Mend& m : builtinMends()) {
            std::println("{:<28} {:<15} requires {:<9} at most {} per item   (fixture {})", m.name, m.action, m.requires_, m.maxPerItem, m.fixture);
            for (const auto& p : m.match) std::println("    first error matches: {}", p);
        }
        std::println("a process turns mends off with author.mends.enabled=false or lists names in author.mends.disabled; a workflow adds its own with --mends FILE (`process mends --json` is the format)");
        return 0;
    }
    if (sub == "tools") {
        for (const StageTool& t : stageTools()) std::println("{:<20} {}{}", t.name, t.what, t.needsPlan ? " (needs a plan)" : "");
        return 0;
    }
    const auto readFile = [](const std::string& path) -> std::expected<LoopProcess, std::string> {
        std::ifstream in(path, std::ios::binary);
        if (!in) return std::unexpected("cannot read " + path);
        std::stringstream ss;
        ss << in.rdbuf();
        auto p = LoopProcess::fromJson(ss.str());
        if (!p) return std::unexpected(path + ": " + p.error());
        return p;
    };
    if (sub == "check") {
        if (args.size() < 2) return usage();
        const auto p = readFile(args[1]);
        if (!p) { std::println(stderr, "{}", p.error()); return 1; }
        std::print("{}: process '{}' is valid, {} root step(s):", args[1], p->name, p->root.size());
        for (const auto& s : p->root) std::print(" {}", s.name);
        if (p->delegate) std::print(" (delegate {})", p->delegate->name);
        std::println("");
        return 0;
    }
    if (sub == "add") {
        if (args.size() < 2) return usage();
        const std::string name = args[1];
        std::string from = "standard", describe, fromFile;
        std::vector<std::pair<std::string, std::string>> sets;
        std::vector<std::string> without;
        for (std::size_t i = 2; i < args.size(); ++i) {
            if (args[i] == "--from" && i + 1 < args.size()) from = args[++i];
            else if (args[i] == "--file" && i + 1 < args.size()) fromFile = args[++i];
            else if (args[i] == "--without" && i + 1 < args.size()) without.push_back(args[++i]);
            else if (args[i] == "--describe" && i + 1 < args.size()) describe = args[++i];
            else if (args[i] == "--set" && i + 1 < args.size()) {
                const std::string kv = args[++i];
                const auto eq = kv.find('=');
                if (eq == std::string::npos) { std::println(stderr, "--set takes PATH=VALUE, not '{}'", kv); return 2; }
                sets.emplace_back(kv.substr(0, eq), kv.substr(eq + 1));
            } else { std::println(stderr, "process add: unknown option '{}'", args[i]); return 2; }
        }
        if (!fromFile.empty() && (!sets.empty() || !without.empty() || from != "standard")) { std::println(stderr, "process add: --file takes the process as written; it cannot be combined with --from, --without or --set"); return 2; }
        auto base = fromFile.empty() ? findProcess(from, dir) : readFile(fromFile);
        if (!base) { std::println(stderr, "{}{}", fromFile.empty() ? "--from: " : "", base.error()); return 1; }
        LoopProcess p = *base;
        if (!fromFile.empty() && p.name != name) { std::println(stderr, "{} holds a process named '{}', not '{}'", fromFile, p.name, name); return 1; }
        p.name = name;
        if (fromFile.empty()) { p.version = 1; p.description = describe.empty() ? "based on " + from : describe; }
        else if (!describe.empty()) p.description = describe;
        for (const auto& step : without)
            if (auto r = p.removeStep(step); !r) { std::println(stderr, "--without {}: {}", step, r.error()); return 1; }
        for (const auto& [path, value] : sets)
            if (auto r = p.set(path, value); !r) { std::println(stderr, "--set {}={}: {}", path, value, r.error()); return 1; }
        if (const std::string bad = p.validate(); !bad.empty()) { std::println(stderr, "{}", bad); return 1; }
        for (const LoopProcess& b : builtinProcesses()) if (b.name == name) { std::println(stderr, "'{}' is a built-in process: pick another name", name); return 1; }
        std::error_code ec;
        fs::create_directories(dir, ec);
        const fs::path file = dir / (name + ".json");
        if (fs::exists(file)) { std::println(stderr, "{} exists: remove it or pick another name", file.string()); return 1; }
        (void)sub0platform::writeFile(file, p.toJson() + "\n");
        if (!std::ifstream(file)) { std::println(stderr, "cannot write {}", file.string()); return 1; }
        std::println("wrote {}\nuse it: sub0squad do \"write a calculator in C++\" --process {}", file.string(), name);
        return 0;
    }
    return usage();
}

}  // namespace sub0squad
