#include "sub0squad/stubs.hpp"

#include "sub0canvas/names.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <regex>

namespace sub0squad {

namespace {

bool nameByte(char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '$'; }

/// `name` as a whole word of `text`.
bool mentions(std::string_view text, std::string_view name)
{
    for (std::size_t at = text.find(name); at != std::string_view::npos; at = text.find(name, at + 1))
        if ((at == 0 || !nameByte(text[at - 1])) && (at + name.size() == text.size() || !nameByte(text[at + name.size()]))) return true;
    return false;
}

}  // namespace

std::vector<ImportLine> importsOf(const KitManifest& kit, std::string_view path, const std::string& text)
{
    std::vector<ImportLine> out;
    if (kit.importPattern.empty()) return out;
    const std::regex pattern(kit.importPattern);
    // Comments inside a list of names are no names.
    static const std::regex comment(R"(//[^\n]*|/\*[\s\S]*?\*/|#[^\n]*)"), word(R"([A-Za-z_$][\w$]*)"), entry("[^,]+");
    const bool dotted = !kit.moduleFiles.empty();   // a dotted module names files from the project root, and is written before its names
    for (std::sregex_iterator it(text.begin(), text.end(), pattern), end; it != end; ++it) {
        ImportLine line;
        line.module = (*it)[dotted ? 1 : 2].str();
        const std::string list = std::regex_replace((*it)[dotted ? 2 : 1].str(), comment, " ");
        for (std::sregex_iterator one(list.begin(), list.end(), entry), last; one != last; ++one) {
            const std::string part = one->str();
            std::smatch first;
            if (std::regex_search(part, first, word)) line.names.push_back(first.str());   // the name before any `as`
        }
        if (dotted) {
            std::string at = line.module;
            std::ranges::replace(at, '.', '/');
            for (std::string file : kit.moduleFiles) {
                if (const auto slot = file.find("{module}"); slot != std::string::npos) file.replace(slot, 8, at);
                line.paths.push_back(std::move(file));
            }
        } else {
            line.paths.push_back((std::filesystem::path{path}.parent_path() / line.module).lexically_normal().generic_string());
        }
        out.push_back(std::move(line));
    }
    return out;
}

std::string promisedStubs(const KitManifest& kit, std::string_view path, std::string_view source, std::string_view contract, const std::vector<std::string>& names,
                          std::vector<std::string>& added)
{
    std::string out;
    if (kit.stubFunction.empty()) return out;
    const auto declared = sub0canvas::declarationsOf(path, source);
    for (const std::string& name : names) {
        if (name.find('$') != std::string::npos || !mentions(contract, name) || std::ranges::find(added, name) != added.end()) continue;
        // Declared here, or written here at all (re-exported, imported, assigned): a stub beside it would be a second definition.
        if (std::ranges::any_of(declared, [&](const auto& d) { return d.name == name; }) || !sub0canvas::usesOf(path, source, name).sites.empty()) continue;
        std::string stub = kit.stubFunction;
        for (std::size_t at = stub.find("{name}"); at != std::string::npos; at = stub.find("{name}", at + name.size())) stub.replace(at, 6, name);
        out += stub;
        added.push_back(name);
    }
    return out;
}

bool appendStubs(Canvas& canvas, const std::string& path, const std::string& text)
{
    const std::string& now = canvas.text(path);
    const int lines = static_cast<int>(std::count(now.begin(), now.end(), '\n')) + (now.empty() || now.ends_with('\n') ? 0 : 1);
    return canvas.apply({path, canvas.revision(path), "harness", {{CanvasOp::Kind::insertAfter, lines, 0, {}, text}}}).ok;
}

}  // namespace sub0squad
