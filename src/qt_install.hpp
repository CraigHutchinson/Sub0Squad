#pragma once
/// @file qt_install.hpp
/// Where this host's Qt 6 is, and what a program built with it needs to run: the one place that knows how a Qt installation is laid out. A system Qt is found
/// as CMake finds it; one that is unpacked or built elsewhere is named by SUB0SQUAD_QT, its prefix (docs/dev/dev-setup.md).

#include "sub0squad/kit.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace sub0squad {

struct QtInstall
{
    std::filesystem::path config;      ///< Qt6Config.cmake: what shows that the development files are there
    std::filesystem::path libraries;   ///< the directory of its libraries
    std::filesystem::path plugins;     ///< its plugins; empty when they are not where such an installation has them
    std::filesystem::path prefix;      ///< set when SUB0SQUAD_QT named it: neither CMake nor the loader finds it by itself then
};

/// The Qt under `chosen` when it is not empty (and nowhere else), else the system's.
[[nodiscard]] std::optional<QtInstall> findQt(const std::string& chosen);

/// Whether projects of `kit` are built with Qt.
[[nodiscard]] bool usesQt(const KitManifest& kit);

/// The environment in which a project of `kit` is built, tested and driven: where its Qt is, no display, and settings of its own in `scratch`, so that a
/// program neither reads nor writes the user's; `plugins`, when given, is a directory of further Qt plugins. Empty for a kit without Qt.
[[nodiscard]] std::vector<std::pair<std::string, std::string>> qtEnvironment(const KitManifest& kit, const std::filesystem::path& scratch,
                                                                               const std::filesystem::path& plugins = {});

}  // namespace sub0squad
