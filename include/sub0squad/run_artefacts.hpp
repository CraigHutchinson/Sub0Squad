#pragma once
/// @file run_artefacts.hpp
/// The run's record of what its roles hand each other (docs/sessions/canvas-file-path-audit-2026-12-24.md, section 4): every artefact a role decides on,
/// or that someone may review, is an ITEM of the run store, by layer and kind of content, its text a stored body (`.bodies/<content id>`). A revision is a
/// new item that `revises` the last, never an overwrite, so the history of a plan, a gate's text or a ruling is the store's. A file of the same name in the
/// workflow directory is a working copy written from the item (for a compiler, a browser or a person with an editor).
///
/// Keys, so that anything (a requirement, a finding, a person) can link to an artefact by a name that does not change:
///   `<layer>/<kind>@r<n>`                    an artefact of the workflow (`planning/plan@r3`)
///   `<layer>/<node>/<kind>@r<n>`             an artefact of a node (`guidance/dev-app/strategy@r1`; the root node is `root`)
///   `<layer>/<node>/p<pass>/<kind>@r<n>`     an artefact of one pass (`gate/dev-app/p2/gate-text@r1`)
/// Data: `{"kind","node","pass","revision","path","bodyId","bytes"}`, `path` the working copy relative to the workflow directory (never a machine path).
/// A text that names this machine's directories is tagged `private/machine-path`, which every store reader hides unless asked for it by name.
///
/// Each writer publishes through its own segment, `record-<actor>-<node>` (one process writes one node's artefacts as one actor at a time), and the
/// reader replays only the `record-` segments: the record of a run is cheap to read whatever its attempt logs hold.

#include "sub0squad/run_store.hpp"

#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// What an artefact belongs to.
enum class ArtefactScope { workflow, node, pass };

/// One kind of artefact: its layer, its kind, the name of its working copy, and what it belongs to.
struct ArtefactKind
{
    std::string_view layer, kind, file;
    ArtefactScope scope = ArtefactScope::pass;
};

/// Every kind of artefact the record holds, the one table of them: a writer and a reader name one of these, never a file.
namespace artefact {
inline constexpr ArtefactKind plan{"planning", "plan", "plan.json", ArtefactScope::workflow};
/// The table, for code that goes over every kind (the record check, the census).
inline constexpr ArtefactKind all[] = {plan};
}  // namespace artefact

/// Where an artefact belongs: the node ("" is the root node) and the pass, as its kind's scope needs.
struct ArtefactPlace
{
    std::string node;
    int pass = 0;
};

/// The tag of an artefact whose text names a directory of this machine: hidden from every reader that does not ask for it.
inline constexpr const char* kMachinePathTag = "private/machine-path";

/// The key of revision `revision` of an artefact.
[[nodiscard]] std::string artefactKey(const ArtefactKind& kind, const ArtefactPlace& place, int revision);
/// The working copy of an artefact, relative to the workflow directory (generic separators).
[[nodiscard]] std::string artefactPath(const ArtefactKind& kind, const ArtefactPlace& place);

/// One revision of an artefact as the record holds it.
struct ArtefactRevision
{
    std::string key, text;
    int revision = 0;
    std::string writer;   ///< who put it (the event's writer name)
};

/// Publishes `text` as the next revision of an artefact (`revises` the last; `derivedFrom`, when given, linked `derived-from`) and returns its key. A text
/// equal to the latest revision's publishes nothing and returns that revision's key. Nothing is written but the store.
[[nodiscard]] std::expected<std::string, std::string> publishArtefact(const std::filesystem::path& workflowDir, const ArtefactKind& kind, const ArtefactPlace& place,
                                                                     std::string_view text, const std::string& actor, const std::string& derivedFrom = {});
/// Writes the working copy, then publishes `text` as `publishArtefact` does: what every writer of an artefact calls. A copy that cannot be written is
/// not published, so the record never names an artefact its readers could not find.
[[nodiscard]] std::expected<std::string, std::string> writeArtefact(const std::filesystem::path& workflowDir, const ArtefactKind& kind, const ArtefactPlace& place,
                                                                   std::string_view text, const std::string& actor, const std::string& derivedFrom = {});

/// The one reader of the record: loaded once (the `record-` segments only), asked many times.
class RunArtefacts
{
public:
    /// The record of the run in `workflowDir` (empty when it has none).
    [[nodiscard]] static RunArtefacts load(const std::filesystem::path& workflowDir);

    /// The latest revision of an artefact; nullopt when it has none.
    [[nodiscard]] std::optional<ArtefactRevision> latest(const ArtefactKind& kind, const ArtefactPlace& place) const;
    /// The latest revision's text, "" when there is none: for the readers that treat a missing artefact as an empty one.
    [[nodiscard]] std::string text(const ArtefactKind& kind, const ArtefactPlace& place) const;
    /// Every revision of an artefact, oldest first.
    [[nodiscard]] std::vector<ArtefactRevision> history(const ArtefactKind& kind, const ArtefactPlace& place) const;
    /// The passes of `node` that hold an artefact of `kind`, in order.
    [[nodiscard]] std::vector<int> passes(const ArtefactKind& kind, std::string_view node) const;
    /// The store the record was read into, for a query of its own (`project items`).
    [[nodiscard]] const sub0canvas::Store& store() const { return loaded_.store; }

private:
    std::filesystem::path storeDir_;
    LoadedRunStore loaded_;
};

/// The `record-` segments of a store, in replay order.
[[nodiscard]] std::vector<std::filesystem::path> recordSegments(const std::filesystem::path& storeDir);

}  // namespace sub0squad
