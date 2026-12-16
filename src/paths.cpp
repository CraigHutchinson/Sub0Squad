#include "sub0squad/paths.hpp"

#include <cstdlib>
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
constexpr std::string_view kNodesDir = "items";
constexpr std::string_view kProductDir = "project";
constexpr std::string_view kRootDir = "root";
constexpr std::string_view kPassPrefix = "attempt-";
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

std::string RuntimePaths::ensureDirectories() const
{
    namespace fs = std::filesystem;
    std::error_code ec;
    for (const auto& d : {stateDir, journalDir(), jobsDir(), runtimeDir}) {
        fs::create_directories(d, ec);
        if (ec) return "cannot create " + d.string() + ": " + ec.message();
    }
    fs::permissions(runtimeDir, fs::perms::owner_all, fs::perm_options::replace, ec);   // the daemon socket's directory: the owner only
    if (ec) return "cannot restrict " + runtimeDir.string() + " to its owner: " + ec.message();
    return {};
}

}  // namespace sub0squad
