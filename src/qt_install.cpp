#include "qt_install.hpp"

#include "sub0platform/proc.hpp"
#include "sub0platform/process.hpp"

#include <algorithm>

namespace sub0squad {

namespace fs = std::filesystem;

namespace {

[[nodiscard]] std::string variable(const std::string& name) { return sub0platform::getEnvironment(name).value_or(std::string{}); }

/// The Qt whose libraries are in `<prefix>/lib`, `lib64` or, as Debian has them, `lib/<architecture>`.
[[nodiscard]] std::optional<QtInstall> qtIn(const fs::path& prefix)
{
    std::vector<fs::path> libraries = {prefix / "lib", prefix / "lib64"};
    std::error_code ec;
    for (fs::directory_iterator it(prefix / "lib", ec), end; !ec && it != end; it.increment(ec))
        if (it->path().filename().string().contains("-linux-")) libraries.push_back(it->path());
    std::ranges::sort(libraries);
    for (const fs::path& lib : libraries) {
        if (!fs::exists(lib / "cmake/Qt6/Qt6Config.cmake", ec)) continue;
        QtInstall found{.config = lib / "cmake/Qt6/Qt6Config.cmake", .libraries = lib, .plugins = {}, .prefix = {}};
        for (const fs::path& plugins : {lib / "qt6/plugins", prefix / "plugins"})
            if (found.plugins.empty() && fs::is_directory(plugins / "platforms", ec)) found.plugins = plugins;
        return found;
    }
    return std::nullopt;
}

}  // namespace

std::optional<QtInstall> findQt(const std::string& chosen)
{
    if (!chosen.empty()) {
        auto found = qtIn(chosen);
        if (found) found->prefix = chosen;
        return found;
    }
    for (const char* prefix : {"/usr", "/usr/local"})
        if (auto found = qtIn(prefix)) return found;
    return std::nullopt;
}

bool usesQt(const KitManifest& kit) { return std::ranges::contains(kit.needs, "qt6"); }

std::vector<std::pair<std::string, std::string>> qtEnvironment(const KitManifest& kit, const fs::path& scratch, const fs::path& plugins)
{
    if (!usesQt(kit)) return {};
    const fs::path own = fs::absolute(scratch) / "home";
    std::error_code ec;
    fs::create_directories(own, ec);
    std::vector<std::pair<std::string, std::string>> env = {
        {"QT_QPA_PLATFORM", "offscreen"},
        {"XDG_CONFIG_HOME", (own / "config").string()}, {"XDG_DATA_HOME", (own / "data").string()}, {"XDG_CACHE_HOME", (own / "cache").string()},
        {"ASAN_OPTIONS", "detect_leaks=0"},   // Qt and the font libraries keep what they allocate once to the end of the program
    };
    const auto qt = findQt(variable("SUB0SQUAD_QT"));
    const bool named = qt && !qt->prefix.empty();
    std::string pluginPath = plugins.string();
    if (named && !qt->plugins.empty()) pluginPath += (pluginPath.empty() ? "" : ":") + qt->plugins.string();
    if (!pluginPath.empty()) env.emplace_back("QT_PLUGIN_PATH", pluginPath);
    if (!named) return env;
    const std::string inherited = variable("LD_LIBRARY_PATH");
    env.emplace_back("CMAKE_PREFIX_PATH", qt->prefix.string());
    env.emplace_back("LD_LIBRARY_PATH", qt->libraries.string() + (inherited.empty() ? "" : ":" + inherited));
    return env;
}

}  // namespace sub0squad
