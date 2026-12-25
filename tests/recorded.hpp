#pragma once
/// A test's hand-made run, written as the run's own writers write it: `recorded::put` publishes an artefact (run_artefacts.hpp) named by its working copy's
/// path, so what a test sets up is what the roles read. A path that is no artefact's is written as a plain file.

#include "check.hpp"
#include "sub0platform/file.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/run_artefacts.hpp"

#include <filesystem>
#include <string>

namespace recorded {

inline void put(const std::filesystem::path& file, const std::string& text)
{
    using namespace sub0squad;
    const auto publish = [&](const std::filesystem::path& run, const ArtefactPlace& place) {
        for (const ArtefactKind& kind : artefact::all)
            if (run / artefactPath(kind, place) == file) {
                const auto done = writeArtefact(run, kind, place, text, "test");
                CHECK(done.has_value());
                return true;
            }
        return false;
    };
    const std::filesystem::path at = file.parent_path();
    const int pass = WorkflowLayout::passOfDirName(at.filename().string());
    const std::filesystem::path node = pass > 0 ? at.parent_path() : at;
    if (publish(at, {})) return;                                                                  // the workflow's own
    if (publish(node.parent_path().parent_path(), {node.filename().string(), pass})) return;       // nodes/<id>/...
    if (publish(node.parent_path(), {"", pass})) return;                                           // the root node's
    CHECK(sub0platform::writeFile(file, text).has_value());
}

}  // namespace recorded
