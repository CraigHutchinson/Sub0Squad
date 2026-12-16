#include "sub0squad/paths.hpp"

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <system_error>
#include <string_view>

namespace sub0squad {

RuntimePaths RuntimePaths::fromEnvironment()
{
    namespace fs = std::filesystem;
    RuntimePaths p;
    if (const char* home = std::getenv("SUB0SQUAD_HOME"); home && *home) {
        p.stateDir = fs::path{home} / "state";
        p.runtimeDir = fs::path{home} / "run";
        return p;
    }
    const char* xdgState = std::getenv("XDG_STATE_HOME");
    const char* userHome = std::getenv("HOME");
    fs::path base = (xdgState && *xdgState) ? fs::path{xdgState} : fs::path{userHome ? userHome : "/tmp"} / ".local" / "state";
    p.stateDir = base / "sub0squad";
    const char* xdgRun = std::getenv("XDG_RUNTIME_DIR");
    p.runtimeDir = (xdgRun && *xdgRun) ? fs::path{xdgRun} / "sub0squad" : p.stateDir / "run";
    return p;
}

namespace {
constexpr std::string_view kNodesDir = "nodes";
constexpr std::string_view kProductDir = "product";
constexpr std::string_view kRootDir = "root";
constexpr std::string_view kPassPrefix = "pass-";
constexpr std::string_view kOldNodesDir = "items";
}  // namespace

std::string_view WorkflowLayout::nodesDirName() { return kNodesDir; }
std::string_view WorkflowLayout::productDirName() { return kProductDir; }

std::filesystem::path WorkflowLayout::nodesDir() const { return dir / kNodesDir; }
std::filesystem::path WorkflowLayout::nodeDir(std::string_view node) const
{
    return node.empty() ? dir / kRootDir : dir / kNodesDir / std::string{node};
}
std::filesystem::path WorkflowLayout::passDir(std::string_view node, int pass) const { return nodeDir(node) / passDirName(pass); }
std::filesystem::path WorkflowLayout::acceptedDir(std::string_view node) const { return nodeDir(node) / "accepted"; }
std::filesystem::path WorkflowLayout::productDir() const { return dir / kProductDir; }
std::filesystem::path WorkflowLayout::kitsDir() const { return dir / "kits"; }

std::string WorkflowLayout::passDirName(int pass) { return std::string{kPassPrefix} + std::to_string(pass); }

int WorkflowLayout::passOfDirName(std::string_view name)
{
    if (!name.starts_with(kPassPrefix) || name.size() == kPassPrefix.size()) return 0;
    int n = 0;
    for (const char c : name.substr(kPassPrefix.size())) {
        if (c < '0' || c > '9' || n > 100000) return 0;
        n = n * 10 + (c - '0');
    }
    return n;
}

std::string WorkflowLayout::nodeRelPrefix(std::string_view node) { return std::string{kNodesDir} + "/" + std::string{node} + "/"; }
std::string WorkflowLayout::productRel(std::string_view rel) { return std::string{kProductDir} + "/" + std::string{rel}; }
std::string WorkflowLayout::passRelDir(std::string_view node, int pass) { return nodeRelPrefix(node) + passDirName(pass); }

namespace {

std::string readTrimmed(const std::filesystem::path& file)
{
    std::ifstream in(file, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    std::string text = ss.str();
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ')) text.pop_back();
    return text;
}

bool hasEntries(const std::filesystem::path& dir)
{
    std::error_code ec;
    return std::filesystem::is_directory(dir, ec) && std::filesystem::directory_iterator(dir, ec) != std::filesystem::directory_iterator{};
}

}  // namespace

std::string RuntimePaths::checkFormat() const
{
    namespace fs = std::filesystem;
    std::error_code ec;
    const std::string marker = readTrimmed(formatFile());
    if (marker == kLayoutFormat) return {};
    if (marker.empty() && !fs::exists(ledgerFile(), ec) && !hasEntries(journalDir()) && !hasEntries(jobsDir()) && !hasEntries(workflowsDir())) return {};   // fresh
    return "the state directory " + stateDir.string() + " was written " + (marker.empty() ? std::string{"before"} : "by another layout than") + " " + std::string{kLayoutFormat} +
           " (this build writes nodes/<id>/pass-N/ and product/, not items/<id>/attempt-N/ and project/): move it aside or remove it, or point SUB0SQUAD_HOME at a new directory; old state is not converted";
}

std::string WorkflowLayout::checkFormat() const
{
    namespace fs = std::filesystem;
    std::error_code ec;
    const std::string marker = readTrimmed(formatFile());
    if (marker == kLayoutFormat) return {};
    if (marker.empty() && !fs::is_directory(dir / kOldNodesDir, ec)) return {};   // nothing of an older layout in it
    return "the workflow directory " + dir.string() + " was written " + (marker.empty() ? std::string{"before"} : "by another layout than") + " " + std::string{kLayoutFormat} +
           " (this build writes nodes/<id>/pass-N/ and product/, not items/<id>/attempt-N/ and project/): it cannot be read; run the workflow again or remove the directory; old runs are not converted";
}

std::string WorkflowLayout::checkTree(const std::filesystem::path& top)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    const auto check = [&](const fs::path& dir) -> std::string {
        return fs::is_regular_file(dir / "plan.json", ec) ? WorkflowLayout{dir}.checkFormat() : std::string{};
    };
    if (std::string refused = check(top); !refused.empty()) return refused;
    for (fs::recursive_directory_iterator it(top, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_directory(ec)) continue;
        const std::string name = it->path().filename().string();
        if (name == kNodesDir || name == kOldNodesDir || name == kProductDir || name == "node_modules" || name == ".bodies" || name == "_deps") { it.disable_recursion_pending(); continue; }
        if (std::string refused = check(it->path()); !refused.empty()) return refused;
    }
    return {};
}

std::string WorkflowLayout::stampFormat() const
{
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) return "cannot create " + dir.string() + ": " + ec.message();
    std::ofstream out(formatFile(), std::ios::binary | std::ios::trunc);
    out << kLayoutFormat << "\n";
    return out ? std::string{} : "cannot write " + formatFile().string();
}

std::string RuntimePaths::ensureDirectories() const
{
    namespace fs = std::filesystem;
    if (const std::string refused = checkFormat(); !refused.empty()) return refused;
    std::error_code ec;
    for (const auto& d : {stateDir, journalDir(), jobsDir(), runtimeDir}) {
        fs::create_directories(d, ec);
        if (ec) return "cannot create " + d.string() + ": " + ec.message();
    }
    fs::permissions(runtimeDir, fs::perms::owner_all, fs::perm_options::replace, ec);   // the daemon socket's directory: the owner only
    if (ec) return "cannot restrict " + runtimeDir.string() + " to its owner: " + ec.message();
    if (!fs::exists(formatFile(), ec)) {
        std::ofstream out(formatFile(), std::ios::binary | std::ios::trunc);
        out << kLayoutFormat << "\n";
        if (!out) return "cannot write " + formatFile().string();
    }
    return {};
}

}  // namespace sub0squad
