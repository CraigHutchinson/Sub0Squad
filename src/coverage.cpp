#include "sub0squad/coverage.hpp"

#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>

namespace sub0squad {

namespace fs = std::filesystem;

namespace {

bool startsWith(const std::string& s, const char* p) { return s.rfind(p, 0) == 0; }

bool hasControlLayer(const fs::path& dir)
{
    std::ifstream in(dir / "store" / "events.ndjson", std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str().find("\"control\"") != std::string::npos;
}

int linesIn(const fs::path& p)
{
    std::ifstream in(p, std::ios::binary);
    int n = 0;
    for (std::string line; std::getline(in, line);) if (!line.empty()) ++n;
    return n;
}

}  // namespace

CoverageReport coverageOf(const fs::path& dir)
{
    CoverageReport r;
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return r;
    std::set<fs::path> jobDirs;
    for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        const fs::path p = it->path();
        const std::string name = p.filename().string();
        if (it->is_directory(ec)) { if (name == "jobs") jobDirs.insert(p); continue; }
        if (!it->is_regular_file(ec)) continue;
        const std::string parent = p.parent_path().filename().string();
        const bool agentReply = startsWith(name, "reply-") && p.extension() == ".txt";
        const bool plannerTurn = parent == "planner" && startsWith(name, "turn-") && p.extension() == ".txt";
        if (agentReply || plannerTurn) {
            ++r.calls;
            if (hasControlLayer(p.parent_path())) ++r.reached;
            else r.unaccounted.push_back(fs::relative(p, dir, ec).generic_string());
        } else if (parent == "journal") r.journalRecords += linesIn(p);
    }
    for (const auto& j : jobDirs)
        for (const auto& e : fs::directory_iterator(j, ec)) if (e.is_regular_file(ec) || e.is_directory(ec)) ++r.jobs;
    return r;
}

std::string coverageText(const CoverageReport& r)
{
    std::ostringstream o;
    o << "model calls: " << r.calls << ", reached by a canvas node: " << r.reached << ", unaccounted: " << r.unaccounted.size() << "\n"
      << "journal records: " << r.journalRecords << " (counted, not yet matched to a node)\n"
      << "jobs: " << r.jobs << " (counted, not yet matched to a node)\n";
    for (const auto& u : r.unaccounted) o << "  unaccounted: " << u << "\n";
    return o.str();
}

int runCoverageCommand(const std::vector<std::string>& args)
{
    if (args.size() != 1) { std::fputs("usage: sub0squad run coverage DIR   (report only: the model calls of a saved run that no canvas node reaches)\n", stderr); return 2; }
    std::error_code ec;
    if (!fs::is_directory(args[0], ec)) { std::fprintf(stderr, "run coverage: '%s' is not a directory\n", args[0].c_str()); return 2; }
    const CoverageReport r = coverageOf(args[0]);
    std::fputs(coverageText(r).c_str(), stdout);
    return r.unaccounted.empty() ? 0 : 1;
}

}  // namespace sub0squad
