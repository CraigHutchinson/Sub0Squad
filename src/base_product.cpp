#include "sub0squad/base_product.hpp"

#include "sub0platform/file.hpp"

#include <algorithm>
#include <map>
#include <sstream>
#include <system_error>

namespace sub0squad {

namespace fs = std::filesystem;

namespace {

/// The staged files by their path in the project, in path order.
std::map<std::string, std::string> staged(const fs::path& sandbox)
{
    std::map<std::string, std::string> out;
    const fs::path root = sandbox / "base";
    std::error_code ec;
    for (fs::recursive_directory_iterator it(root, ec), last; !ec && it != last; it.increment(ec))
        if (it->is_regular_file(ec)) out[it->path().lexically_relative(root).generic_string()] = sub0platform::readFileText(it->path());
    return out;
}

}  // namespace

std::expected<std::string, std::string> stageBase(const fs::path& from, const fs::path& sandbox)
{
    std::error_code ec;
    if (!fs::is_directory(from / "src", ec)) return std::unexpected("--base: '" + from.string() + "' has no src/ directory");
    std::map<std::string, std::string> files;
    for (fs::recursive_directory_iterator it(from / "src", ec), last; !ec && it != last; it.increment(ec))
        if (it->is_regular_file(ec)) files[it->path().lexically_relative(from).generic_string()] = sub0platform::readFileText(it->path());
    if (fs::exists(from / "index.html", ec)) files["index.html"] = sub0platform::readFileText(from / "index.html");
    for (fs::directory_iterator it(from / "tests", ec), last; !ec && it != last; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        if (it->is_regular_file(ec) && name.ends_with(".test.mjs"))
            files["tests/" + std::string{name.starts_with("base-") ? "" : "base-"} + name] = sub0platform::readFileText(it->path());
    }
    for (const auto& [path, text] : files) {
        fs::create_directories((sandbox / "base" / path).parent_path(), ec);
        if (!sub0platform::writeFile(sandbox / "base" / path, text)) return std::unexpected("--base: cannot write " + (sandbox / "base" / path).string());
    }
    std::string brief = "\n\nTHE PRODUCT THAT ALREADY EXISTS (context, not a module; no markdown heading is meant here):\nThis request is built ON an existing, working product. Keep everything it does. Add new modules for new "
                        "behaviour; to change an existing module, plan a module with the SAME id as its file (src/<id>.js), so that it edits that file. The existing tests stay and must keep passing.\n";
    for (const auto& [path, text] : files) {
        if (!path.starts_with("src/")) continue;
        brief += "- " + path + ":";
        std::istringstream in(text);
        for (std::string line; std::getline(in, line);)
            if (line.starts_with("export ")) brief += " `" + line.substr(7, std::min(line.find('{', 8), std::size_t{127}) - 7) + "`";
        brief += "\n";
    }
    return brief;
}

void seedPlanFromBase(Plan& plan, const fs::path& sandbox)
{
    for (auto& [path, text] : staged(sandbox)) {
        const auto same = std::find_if(plan.scaffold.begin(), plan.scaffold.end(), [&](const PlanFile& f) { return f.path == path; });
        if (same != plan.scaffold.end()) same->content = std::move(text);
        else plan.scaffold.push_back({path, std::move(text)});
    }
}

std::set<std::string> baseModules(const fs::path& sandbox)
{
    std::set<std::string> out;
    for (const auto& [path, text] : staged(sandbox)) {
        if (!path.starts_with("src/")) continue;
        std::string id = fs::path{path}.stem().string();
        if (const auto dash = id.find('-'); dash != std::string::npos) id[dash] = '.';
        out.insert(std::move(id));
    }
    return out;
}

std::string baseSource(const fs::path& sandbox, const std::string& path)
{
    std::error_code ec;
    return fs::exists(sandbox / "base" / path, ec) ? sub0platform::readFileText(sandbox / "base" / path) : std::string{};
}

}  // namespace sub0squad
