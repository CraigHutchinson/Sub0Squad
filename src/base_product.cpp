#include "sub0squad/base_product.hpp"

#include "sub0squad/plan_checks.hpp"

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

/// The source with comments and string contents blanked, so braces and words are the code's.
std::string codeOnly(std::string_view s)
{
    std::string out{s};
    for (std::size_t i = 0; i < out.size(); ++i) {
        if (out[i] == '/' && i + 1 < out.size() && (out[i + 1] == '/' || out[i + 1] == '*')) {
            const std::size_t end = out[i + 1] == '/' ? out.find('\n', i) : out.find("*/", i + 2);
            const std::size_t stop = end == std::string::npos ? out.size() : end + (out[i + 1] == '/' ? 0 : 2);
            for (; i < stop; ++i) if (out[i] != '\n') out[i] = ' ';
            --i;
        } else if (out[i] == '\'' || out[i] == '"' || out[i] == '`') {
            const char quote = out[i];
            for (++i; i < out.size() && out[i] != quote; ++i) {
                if (out[i] == '\\') out[i++] = ' ';
                if (i < out.size() && out[i] != '\n') out[i] = ' ';
            }
        }
    }
    return out;
}

}  // namespace

std::vector<std::string> publicSignatures(std::string_view source)
{
    const std::string code = codeOnly(source);
    const auto wordAt = [&](std::size_t i) { std::size_t j = i; while (j < code.size() && wordChar(code[j])) ++j; return code.substr(i, j - i); };
    const auto paramsAt = [&](std::size_t open) { const std::size_t close = code.find(')', open); return close == std::string::npos ? std::string{} : code.substr(open + 1, close - open - 1); };
    std::map<std::string, std::string> defined;   // every `function name(params)`
    std::vector<std::string> out;
    const auto offer = [&](std::string signature) { if (std::ranges::find(out, signature) == out.end()) out.push_back(std::move(signature)); };
    for (std::size_t at = code.find("function "); at != std::string::npos; at = code.find("function ", at + 1)) {
        std::size_t i = at + 9;
        while (i < code.size() && code[i] == ' ') ++i;
        const std::string name = wordAt(i);
        const std::size_t open = code.find('(', i);
        if (name.empty() || open == std::string::npos) continue;
        defined[name] = signatureOf(name, paramsAt(open));
        const std::size_t line = code.rfind('\n', at);
        if (code.substr(line == std::string::npos ? 0 : line + 1, at - (line == std::string::npos ? 0 : line + 1)).find("export") != std::string::npos) offer(defined[name]);
    }
    int depth = 0;
    for (std::size_t i = 0; i < code.size(); ++i) {
        if (code[i] == '{') ++depth;
        else if (code[i] == '}') --depth;
        else if (depth == 1 && code.compare(i, 8, "return {") == 0) {   // what a top-level factory hands out
            int in = 1;
            bool member = true;   // at the start of a property of the returned object
            for (std::size_t k = i + 8; k < code.size() && in > 0; ++k) {
                const char ch = code[k];
                if (ch == '{' || ch == '(' || ch == '[') ++in;
                else if (ch == '}' || ch == ')' || ch == ']') --in;
                else if (ch == ',' && in == 1) member = true;
                else if (member && in == 1 && wordChar(ch)) {
                    const std::string name = wordAt(k);
                    std::size_t after = k + name.size();
                    while (after < code.size() && (code[after] == ' ' || code[after] == '\n')) ++after;
                    if (after < code.size() && code[after] == '(') offer(signatureOf(name, paramsAt(after)));
                    else if (defined.contains(name)) offer(defined[name]);
                    k += name.size() - 1;
                    member = false;
                }
            }
        }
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

std::string baseSource(const fs::path& sandbox, const std::string& path)
{
    std::error_code ec;
    return fs::exists(sandbox / "base" / path, ec) ? sub0platform::readFileText(sandbox / "base" / path) : std::string{};
}

}  // namespace sub0squad
