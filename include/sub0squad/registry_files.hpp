#pragma once
/// @file registry_files.hpp
/// The data under `registry/kits`, `registry/parts`, `registry/fixtures` and the process-2 files `registry/processes/*@2.json`, embedded in the binary at build time
/// (cmake/EmbedTree.cmake), and the one way it is cut into directories. Kits (kit.hpp), fixtures (fixtures.hpp) and the built-in processes
/// (loop_process.hpp) are read from here; nothing reads the source tree at run time.

#include <map>
#include <span>
#include <string>
#include <string_view>

namespace sub0squad {

/// One embedded file: its path under `registry/` (generic separators) and its bytes.
struct EmbeddedFile
{
    std::string_view path;
    std::string_view content;
};

/// The files of one directory, by path relative to it (generic separators).
using FileTree = std::map<std::string, std::string>;

/// Every embedded file, sorted by path. Defined by the generated `kit_builtin.cpp`.
[[nodiscard]] std::span<const EmbeddedFile> embeddedRegistryFiles();

/// The embedded directories `depth` levels below `root` ("kits" with 2: "web/app@1"; "fixtures" with 1: the fixture's name), each with its files.
/// A file that lies higher than `depth` belongs to no directory and is left out.
[[nodiscard]] std::map<std::string, FileTree> embeddedDirs(std::string_view root, int depth);

}  // namespace sub0squad
