#include "sub0squad/registry_files.hpp"

namespace sub0squad {

std::map<std::string, FileTree> embeddedDirs(std::string_view root, int depth)
{
    std::map<std::string, FileTree> dirs;
    for (const EmbeddedFile& file : embeddedRegistryFiles()) {
        std::string_view path = file.path;
        if (!path.starts_with(root) || path.size() <= root.size() || path[root.size()] != '/') continue;
        path.remove_prefix(root.size() + 1);
        std::size_t end = 0;
        for (int level = 0; level < depth && end != std::string_view::npos; ++level) end = path.find('/', level == 0 ? 0 : end + 1);
        if (end == std::string_view::npos) continue;
        dirs[std::string{path.substr(0, end)}].emplace(path.substr(end + 1), file.content);
    }
    return dirs;
}

}  // namespace sub0squad
