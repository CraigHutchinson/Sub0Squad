#include "sub0squad/coverage.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/run_store.hpp"

#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace sub0squad {

namespace fs = std::filesystem;

namespace {

int countUnifiedControlCalls(const fs::path& at, std::map<fs::path, LoadedRunStore>& cache)
{
    const std::string leaf = at.filename().string();
    fs::path wfDir;
    std::string prefix;
    if (leaf == "planner") {
        wfDir = at.parent_path();
        prefix = "call/planner/";
    } else if (WorkflowLayout::isPassDirName(leaf) && at.parent_path().parent_path().filename() == WorkflowLayout::nodesDirName()) {
        const std::string attemptNum = std::to_string(WorkflowLayout::passOfDirName(leaf));
        const std::string itemId = at.parent_path().filename().string();
        wfDir = at.parent_path().parent_path().parent_path();
        prefix = "call/" + itemId + "/a" + attemptNum + "/";
    } else {
        return 0;
    }
    const fs::path storeDir = wfDir / "store";
    std::error_code ec;
    if (!fs::is_directory(storeDir, ec)) return 0;
    auto it = cache.find(storeDir);
    if (it == cache.end()) it = cache.emplace(storeDir, loadRunStore(storeDir)).first;
    sub0canvas::Query q;
    q.layers.insert("control");
    int count = 0;
    for (const auto* item : it->second.store.items(q)) {
        if ((item->item.kind == "transcript" || item->item.kind.empty()) && item->item.key.starts_with(prefix)) ++count;
    }
    return count;
}

std::optional<fs::path> attemptDirForKey(const fs::path& wfDir, const std::string& key)
{
    if (!key.starts_with("call/")) return std::nullopt;
    const std::string rest = key.substr(5);
    const std::size_t slash1 = rest.find('/');
    if (slash1 == std::string::npos) return std::nullopt;
    const std::string part = rest.substr(0, slash1);
    if (part == "planner") return wfDir / "planner";
    const std::size_t slash2 = rest.find('/', slash1 + 1);
    const std::string seg = slash2 == std::string::npos ? rest.substr(slash1 + 1) : rest.substr(slash1 + 1, slash2 - slash1 - 1);
    if (seg.size() < 2 || seg[0] != 'a') return std::nullopt;
    return WorkflowLayout{wfDir}.nodeDir(part) / WorkflowLayout::passDirName(std::atoi(seg.c_str() + 1));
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
    std::set<fs::path> storeDirs;
    if (fs::is_directory(dir / "store", ec)) storeDirs.insert(dir / "store");
    // A directory with a `calls.ndjson` has one record per engine call (D3 of the backbone review): the records are the calls, and each is reached when the
    // workflow store holds a `control` transcript item for it.
    std::map<fs::path, int> recorded;
    for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        const fs::path p = it->path();
        const std::string name = p.filename().string();
        if (it->is_directory(ec)) {
            if (name == "jobs") jobDirs.insert(p);
            else if (name == "store") { storeDirs.insert(p); it.disable_recursion_pending(); }
            continue;
        }
        if (!it->is_regular_file(ec)) continue;
        if (name == "calls.ndjson") recorded[p.parent_path()] = linesIn(p);
        else if (p.parent_path().filename() == "journal") r.journalRecords += linesIn(p);
    }
    std::map<fs::path, LoadedRunStore> storeCache;
    std::set<fs::path> accountedBuckets;
    const auto countCall = [&](const std::string& label, int& unifiedRemaining) {
        ++r.calls;
        if (unifiedRemaining > 0) { --unifiedRemaining; ++r.reached; return; }
        r.unaccounted.push_back(label);
    };
    for (const auto& [at, n] : recorded) {
        accountedBuckets.insert(at);
        int unified = countUnifiedControlCalls(at, storeCache);
        for (int i = 1; i <= n; ++i) countCall(fs::relative(at, dir, ec).generic_string() + "/calls.ndjson:" + std::to_string(i), unified);
    }
    // Any workflow store transcript calls in buckets without `calls.ndjson` (e.g. architect/designer).
    for (const auto& storeDir : storeDirs) {
        auto it = storeCache.find(storeDir);
        if (it == storeCache.end()) it = storeCache.emplace(storeDir, loadRunStore(storeDir)).first;
        const fs::path wfDir = storeDir.parent_path();
        sub0canvas::Query q;
        q.layers.insert("control");
        for (const auto* item : it->second.store.items(q)) {
            if (item->item.kind != "transcript" || !item->item.key.starts_with("call/")) continue;
            const auto bucket = attemptDirForKey(wfDir, item->item.key);
            if (bucket && accountedBuckets.count(*bucket)) continue;
            ++r.calls;
            ++r.reached;
        }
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
    if (const std::string refused = WorkflowLayout::checkTree(args[0]); !refused.empty()) { std::fprintf(stderr, "run coverage: %s\n", refused.c_str()); return 1; }
    const CoverageReport r = coverageOf(args[0]);
    std::fputs(coverageText(r).c_str(), stdout);
    return r.unaccounted.empty() ? 0 : 1;
}

}  // namespace sub0squad
