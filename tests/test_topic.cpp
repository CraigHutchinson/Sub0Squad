// The topic test (GW10, docs/sessions/generic-harness.md): the squad's code names no project of its own. A request about a calculator, a page or an operating
// system is the owner's; the harness, the planner and the ladder do not assume any of them. Today some files still name the calculator (the proving ladder's
// fixtures, the first harness's templates); `tests/data/topic-allowlist.txt` lists each with the number of mentions it is allowed, and the list can only SHRINK:
//   * a mention in a file that is not on the list fails (a new assumption),
//   * a file with more mentions than its allowance fails,
//   * a file with FEWER mentions than its allowance fails too, until the allowance is lowered to the count (so a mend is recorded and cannot be undone).
#include "check.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

namespace fs = std::filesystem;

namespace {

std::string slurp(const fs::path& p)
{
    std::ifstream in(p, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

/// How many times `word` occurs in `text`, ignoring case.
std::size_t occurrences(std::string text, std::string word)
{
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    std::transform(word.begin(), word.end(), word.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    std::size_t n = 0;
    for (auto at = text.find(word); at != std::string::npos; at = text.find(word, at + word.size())) ++n;
    return n;
}

}  // namespace

int main()
{
    const fs::path root{SUB0SQUAD_SOURCE_DIR};
    std::map<std::string, std::size_t> allowed;
    {
        std::istringstream in(slurp(root / "tests" / "data" / "topic-allowlist.txt"));
        for (std::string line; std::getline(in, line);) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty() || line[0] == '#') continue;
            const auto sp = line.rfind(' ');
            CHECK(sp != std::string::npos);
            if (sp == std::string::npos) continue;
            allowed[line.substr(0, sp)] = static_cast<std::size_t>(std::stoul(line.substr(sp + 1)));
        }
    }
    CHECK(!allowed.empty());
    std::map<std::string, std::size_t> found;
    for (const char* dir : {"src", "include"})
        for (const auto& e : fs::recursive_directory_iterator(root / dir)) {
            if (!e.is_regular_file()) continue;
            const std::string ext = e.path().extension().string();
            if (ext != ".cpp" && ext != ".hpp" && ext != ".h" && ext != ".js" && ext != ".mjs") continue;
            if (const auto n = occurrences(slurp(e.path()), "calculator"); n > 0) found[fs::relative(e.path(), root).generic_string()] = n;
        }
    for (const auto& [path, n] : found) {
        const auto it = allowed.find(path);
        if (it == allowed.end()) { std::fprintf(stderr, "topic: %s names the calculator %zu time(s) and is not on the allowlist: the squad's code assumes no project\n", path.c_str(), n); CHECK(false); }
        else if (n > it->second) { std::fprintf(stderr, "topic: %s names the calculator %zu time(s), %zu allowed\n", path.c_str(), n, it->second); CHECK(false); }
        else if (n < it->second) { std::fprintf(stderr, "topic: %s names the calculator %zu time(s), %zu allowed: lower its allowance to %zu in tests/data/topic-allowlist.txt\n", path.c_str(), n, it->second, n); CHECK(false); }
    }
    for (const auto& [path, n] : allowed)
        if (!found.count(path)) { std::fprintf(stderr, "topic: %s no longer names the calculator: remove it from tests/data/topic-allowlist.txt (it allowed %zu)\n", path.c_str(), n); CHECK(false); }
    return finish();
}
