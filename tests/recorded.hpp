#pragma once
/// A test's hand-made run, written as the run's own writers write it: `recorded::put` publishes an artefact (run_artefacts.hpp) named by its working copy's
/// path, so what a test sets up is what the roles read. A path that is no artefact's is written as a plain file.

#include "check.hpp"
#include "sub0platform/file.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/finding_desk.hpp"
#include "sub0squad/work_findings.hpp"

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

/// Somebody asked `words` of the work of `node`, and its author has not answered (work_findings.hpp).
inline void ask(const std::filesystem::path& run, const std::string& node, const std::string& words)
{
    using namespace sub0squad;
    auto desk = FindingDesk::open(run, kWorkDesk);
    CHECK(desk.has_value());
    if (!desk) return;
    if (!desk->session().isOpen()) CHECK(desk->begin({}).has_value());
    const std::string step = std::to_string(desk->all().size());
    FindingEntry said;
    said.by = {"owner", node};
    said.text = words;
    said.marks = {{MarkKind::direction, step + " " + node}};
    const auto id = desk->raise("ask/" + step, said);
    CHECK(id.has_value());
    FindingEntry given;
    given.event = FindingEvent::handOff;
    given.by = {"harness", ""};
    given.to = Actor{"author", node};
    given.text = words;
    if (id) CHECK(!desk->tell(*id, "given/" + step, given));
}

/// `node` answered whatever it was asked with its pass `pass`.
inline void answer(const std::filesystem::path& run, const std::string& node, int pass)
{
    using namespace sub0squad;
    auto desk = FindingDesk::open(run, kWorkDesk);
    CHECK(desk.has_value());
    if (!desk) return;
    if (!desk->session().isOpen()) CHECK(desk->begin({}).has_value());
    const Actor author{"author", node};
    std::vector<std::string> held;
    for (const FindingRecord& record : desk->all()) if (record.holder == author) held.push_back(record.id);
    CHECK(!held.empty());
    for (const std::string& id : held) {
        FindingEntry said;
        said.event = FindingEvent::check;
        said.by = author;
        said.text = std::format("pass {}", pass);
        said.evidence = {std::format("verdict/{}/{}", node, pass)};
        CHECK(!desk->tell(id, std::format("answer/{}/{}", node, pass), said));
    }
}

/// `gap` was set aside for `node` at `pass`, and the owner has it.
inline void setAside(const std::filesystem::path& run, const std::string& node, int pass, const sub0squad::SetAside& gap)
{
    using namespace sub0squad;
    const auto held = writeArtefact(run, artefact::gaps, {node, pass}, setAsideJson({gap}), "test");
    auto desk = FindingDesk::open(run, kWorkDesk);
    CHECK(held.has_value() && desk.has_value());
    if (!held || !desk) return;
    if (!desk->session().isOpen()) CHECK(desk->begin({}).has_value());
    FindingEntry failed;
    failed.by = {"gate", node};
    failed.text = gap.name + " fails";
    failed.marks = {{MarkKind::testId, gap.id}};
    const auto id = desk->raise("gate/" + gap.id, failed);
    CHECK(id.has_value());
    FindingEntry given;
    given.event = FindingEvent::handOff;
    given.by = {"harness", ""};
    given.to = Actor{"owner", ""};
    given.text = std::string{kSetAside.name} + ": " + gap.why;
    given.evidence = {*held};
    if (id) CHECK(!desk->tell(*id, "aside/" + gap.id, given));
}

}  // namespace recorded
