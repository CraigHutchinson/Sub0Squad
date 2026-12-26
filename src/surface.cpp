#include "sub0squad/surface.hpp"

#include <algorithm>
#include <cctype>

namespace sub0squad {

std::string Surface::driveWord() const
{
    std::string word{drive};
    std::ranges::transform(word, word.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return word;
}

const Surface* surfaceOf(const KitManifest& kit)
{
    static constexpr Surface page{Surface::Kind::page, "index.html", "page", "Browser", "Chrome", "runtime browser error(s) on live index.html load"};
    static constexpr Surface window{Surface::Kind::window, "src/main.cpp", "window", "Window", "window", "runtime error(s) as its window opened and its buttons were clicked"};
    if (kit.file(page.entryFile)) return &page;
    return std::ranges::contains(kit.targets, "desktop") ? &window : nullptr;
}

PromptValues surfaceValues(const KitManifest& kit)
{
    const Surface* surface = surfaceOf(kit);
    return {{"window", surface && surface->kind == Surface::Kind::window}};
}

}  // namespace sub0squad
