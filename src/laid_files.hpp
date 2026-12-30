#pragma once
/// @file laid_files.hpp
/// Files a command-line worker may open, in its workspace only while it runs (docs/architecture/context-access.md). The workspace is also where its work is read
/// from, so what was laid is on record before it is laid: a job that was killed leaves nothing the next one, or the gate, could take for work.


#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad::agent {

class LaidFiles
{
public:
    /// `list` is where what is laid is written down, outside the workspace. What an earlier job of the same list left is taken out first.
    LaidFiles(std::filesystem::path workspace, std::filesystem::path list);
    ~LaidFiles() { remove(); }
    LaidFiles(const LaidFiles&) = delete;
    LaidFiles& operator=(const LaidFiles&) = delete;

    /// Lays each file of `texts` (path to text) read only, except `own`, the files the worker writes, and any path that is there already or leaves the workspace.
    /// `leavesMachine`: what the worker reads is sent off this machine, so where this machine keeps things is taken out (machine_paths.hpp).
    void lay(const std::map<std::string, std::string>& texts, const std::set<std::string>& own, bool leavesMachine);
    /// Takes out what was laid, and the directories that are empty then. Returns the paths whose text the worker had changed: they are no work of its own.
    std::vector<std::string> remove();
    [[nodiscard]] const std::map<std::string, std::string>& laid() const { return laid_; }

private:
    void takeOut(const std::string& path);

    std::filesystem::path workspace_, list_;
    std::map<std::string, std::string> laid_;
};

/// Which of `laid` a `claude` event stream (stream-json) says the worker opened: those a tool was called on by name.
[[nodiscard]] std::vector<std::string> openedIn(std::string_view stream, const std::map<std::string, std::string>& laid);

}  // namespace sub0squad::agent
