#include "sub0squad/base_product.hpp"

#include "sub0squad/plan_checks.hpp"
#include "sub0squad/supplied.hpp"

#include "sub0platform/file.hpp"

#include <algorithm>
#include <cctype>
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

bool wordChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '$'; }

std::string trim(std::string_view s)
{
    const auto a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string_view::npos ? std::string{} : std::string{s.substr(a, b - a + 1)};
}

/// `name(a, b)` from the text between a definition's parentheses, default values dropped.
std::string signatureOf(const std::string& name, std::string_view params)
{
    std::string out = name + "(";
    for (std::size_t from = 0; from <= params.size();) {
        const std::size_t to = std::min(params.find(',', from), params.size());
        const std::string one = trim(params.substr(from, std::min(params.substr(from, to - from).find('='), to - from)));
        if (!one.empty()) out += (out.back() == '(' ? "" : ", ") + one;
        from = to + 1;
    }
    return out + ")";
}

}  // namespace

std::vector<std::string> publicSignatures(std::string_view source)
{
    // Read as a supplied script is (supplied.hpp), from its syntax tree: a comment, a string or a regular expression holds no function.
    std::vector<std::string> out;
    const auto offer = [&](const SuppliedMember& m) {
        if (!m.signature.starts_with('(') || !m.signature.ends_with(')')) return;
        std::string signature = signatureOf(m.name, std::string_view{m.signature}.substr(1, m.signature.size() - 2));
        if (std::ranges::find(out, signature) == out.end()) out.push_back(std::move(signature));
    };
    for (const SuppliedMember& m : scriptInterface("module.js", std::string{source})) {
        if (m.signature.empty()) continue;   // a class or a value: no function of its own, and no factory
        offer(m);
        for (const SuppliedMember& r : m.returns) offer(r);
    }
    return out;
}

std::string ChangedSignature::toText() const
{
    return "`" + item + "`: " + file + " exists and offers `" + signature + "`, which other code and the existing tests call: the contract must state it with those parameters (more may follow them).";
}

std::vector<ChangedSignature> changedSignatures(const Plan& plan)
{
    std::vector<ChangedSignature> out;
    for (const auto& item : plan.items) {
        if (std::ranges::none_of(item.files, [](const std::string& f) { return f.starts_with("src/"); })) continue;
        const std::string& contract = item.card.contract;
        for (const auto& file : item.files) {
            const auto built = std::ranges::find_if(plan.base, [&](const PlanFile& f) { return f.path == file; });
            if (built == plan.base.end() || !file.starts_with("src/")) continue;
            for (const auto& signature : publicSignatures(built->content)) {
                const std::size_t open = signature.find('(');
                const std::string name = signature.substr(0, open), params = signature.substr(open + 1, signature.size() - open - 2);
                bool kept = false;
                for (std::size_t at = contract.find(name + "("); !kept && at != std::string::npos; at = contract.find(name + "(", at + 1)) {
                    if (at > 0 && wordChar(contract[at - 1])) continue;
                    const std::size_t close = contract.find(')', at);
                    if (close == std::string::npos) break;
                    const std::string said = signatureOf(name, std::string_view{contract}.substr(at + name.size() + 1, close - at - name.size() - 1));
                    const std::string given = said.substr(name.size() + 1, said.size() - name.size() - 2);
                    kept = params.empty() || given == params || given.starts_with(params + ", ");
                }
                if (!kept && !requestNames(plan.task, signature)) out.push_back({item.id, file, signature});   // a function the request names may change
            }
        }
    }
    return out;
}

std::string baseSignatures(const Plan& plan)
{
    std::string out;
    for (const auto& f : plan.base) {
        if (!f.path.starts_with("src/")) continue;
        std::string line;
        for (const auto& s : publicSignatures(f.content)) line += " `" + s + "`";
        if (!line.empty()) out += "- " + f.path + ":" + line + "\n";
    }
    return out;
}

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
    plan.base.clear();
    for (auto& [path, text] : staged(sandbox)) {
        std::erase_if(plan.scaffold, [&](const PlanFile& f) { return f.path == path; });   // the real file replaces a planner's stub of it
        plan.base.push_back({path, std::move(text)});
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

std::set<std::string> baseFiles(const fs::path& sandbox)
{
    std::set<std::string> out;
    for (const auto& [path, text] : staged(sandbox)) out.insert(path);
    return out;
}

std::string baseSource(const fs::path& sandbox, const std::string& path)
{
    std::error_code ec;
    return fs::exists(sandbox / "base" / path, ec) ? sub0platform::readFileText(sandbox / "base" / path) : std::string{};
}

}  // namespace sub0squad
