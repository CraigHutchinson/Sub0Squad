#include "sub0squad/run_folder.hpp"

#include "sub0squad/journal.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/workflow.hpp"

#include <system_error>

namespace sub0squad {

namespace fs = std::filesystem;

namespace {

/// `dir` when this build can read the run in it.
std::expected<fs::path, std::string> readable(const fs::path& dir)
{
    std::error_code ec;
    if (std::string refused = WorkflowLayout{dir}.checkFormat(); !refused.empty()) return std::unexpected(std::move(refused));
    if (std::string refused = checkRecorded(dir); !refused.empty()) return std::unexpected(std::move(refused));
    return fs::weakly_canonical(dir, ec);
}

}  // namespace

std::expected<fs::path, std::string> runFolder(const RuntimePaths& home, const std::string& target)
{
    if (target.empty()) return std::unexpected("no run is named");
    std::error_code ec;
    if (fs::is_directory(target, ec)) return readable(target);
    const auto journal = Journal::replay(home.journalDir());
    if (!journal) return std::unexpected("cannot look up workflow '" + target + "': " + journal.error());
    WorkflowStore workflows;
    for (const JournalRecord& rec : journal->records) workflows.apply(rec);
    const WorkflowRecord* wf = workflows.find(target);
    if (!wf) return std::unexpected("workflow '" + target + "' not found: it is no directory, and the journal in " + home.journalDir().string() + " records no such workflow");
    const fs::path sandbox{wf->spec.sandboxDir};
    if (!fs::is_directory(sandbox, ec)) return std::unexpected("workflow '" + target + "' was run in " + sandbox.string() + ", which is not there any more");
    return readable(sandbox);
}

}  // namespace sub0squad
