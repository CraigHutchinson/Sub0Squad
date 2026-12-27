#pragma once
/// @file run_record.hpp
/// The run canvas: the record of what a workflow has accepted (docs/sessions/canvas-view-adoption.md step 4), and of what each attempt has committed.
///
/// Accepted work is a list per node, `nodes/<id>/accepted.files` (one `<content id>\t<path>` line per file, replaced atomically), over the texts in
/// `store/.bodies`; every change to it is also logged as a `canvas.edit@1` event in `store/segments/accept-<node>.ndjson`, saying who changed what from
/// what. There is no folder of accepted files: a gate's workspace, the product and every view are written out from this record.
///
/// An attempt's canvas is logged the same way (`store/segments/canvas-<item>-a<n>.ndjson`), so a job that was killed is taken up at its last commit.

#include "sub0squad/canvas.hpp"
#include "sub0squad/run_store.hpp"

#include <expected>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace sub0squad {

/// Files of the project: path to text.
using ProjectTexts = std::map<std::string, std::string>;

/// True when `node` has accepted work (which may hold no file).
[[nodiscard]] bool hasAccepted(const std::filesystem::path& workflowDir, std::string_view node);
/// What `node` has had accepted; empty when nothing has.
[[nodiscard]] ProjectTexts acceptedTexts(const std::filesystem::path& workflowDir, std::string_view node);
/// One accepted file of `node`; nullopt when it has none of that path.
[[nodiscard]] std::optional<std::string> acceptedText(const std::filesystem::path& workflowDir, std::string_view node, std::string_view path);
/// `files` becomes all that `node` has accepted, changed by `by`. On failure what was accepted before stands.
[[nodiscard]] std::expected<void, std::string> accept(const std::filesystem::path& workflowDir, std::string_view node, const ProjectTexts& files, const std::string& by);
/// One accepted file of `node` changed (or added) by `by`.
[[nodiscard]] std::expected<void, std::string> amendAccepted(const std::filesystem::path& workflowDir, std::string_view node, const std::string& path, const std::string& text,
                                                             const std::string& by);
/// Who made each accepted file of `node` what it is now, by path: the `by` of the last change logged of it.
[[nodiscard]] std::map<std::string, std::string> acceptedBy(const std::filesystem::path& workflowDir, std::string_view node);
/// Takes back everything `node` had accepted.
void withdrawAccepted(const std::filesystem::path& workflowDir, std::string_view node);
/// Writes what `node` has accepted into `into`.
[[nodiscard]] std::expected<void, std::string> writeAccepted(const std::filesystem::path& workflowDir, std::string_view node, const std::filesystem::path& into);
/// The file that lists what `node` has accepted: what an enhancement keeps a copy of so that it can be taken back.
[[nodiscard]] std::filesystem::path acceptedList(const std::filesystem::path& workflowDir, std::string_view node);

/// `node` has again accepted what `keptList`, a copy of its list, names: a change like any other, logged as made `by`.
[[nodiscard]] std::expected<void, std::string> restoreAccepted(const std::filesystem::path& workflowDir, std::string_view node, const std::filesystem::path& keptList,
                                                               const std::string& by);

/// The log of one attempt's canvas.
class AttemptLog
{
public:
    AttemptLog(const std::filesystem::path& workflowDir, std::string_view itemId, int attempt);
    /// Logs every revision of `canvas` not logged yet.
    void record(const Canvas& canvas);

private:
    std::filesystem::path storeDir_;
    std::unique_ptr<RunStoreWriter> writer_;
    std::map<std::string, int> logged_;          ///< per path, the last revision in the log
    std::map<std::string, std::string> last_;    ///< per path, its text there
};

/// The canvas an attempt's log holds, every revision of it; nullopt when it logged none or the log cannot be replayed.
[[nodiscard]] std::optional<Canvas> replayAttempt(const std::filesystem::path& workflowDir, std::string_view itemId, int attempt);

}  // namespace sub0squad
