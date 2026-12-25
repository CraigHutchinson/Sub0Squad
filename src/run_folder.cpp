#include "sub0squad/run_folder.hpp"

#include "sub0squad/journal.hpp"
#include "sub0squad/workflow.hpp"

#include <system_error>

namespace sub0squad {

namespace fs = std::filesystem;

std::expected<fs::path, std::string> runFolder(const RuntimePaths& home, const std::string& target)
{
    if (target.empty()) return std::unexpected("no run is named");
    std::error_code ec;
    if (fs::is_directory(target, ec)) return fs::weakly_canonical(target, ec);
    const auto journal = Journal::replay(home.journalDir());
    if (!journal) return std::unexpected("cannot look up workflow '" + target + "': " + journal.error());
    WorkflowStore workflows;
    for (const JournalRecord& rec : journal->records) workflows.apply(rec);
    const WorkflowRecord* wf = workflows.find(target);
    if (!wf) return std::unexpected("workflow '" + target + "' not found: it is no directory, and the journal in " + home.journalDir().string() + " records no such workflow");
    const fs::path sandbox{wf->spec.sandboxDir};
    if (!fs::is_directory(sandbox, ec)) return std::unexpected("workflow '" + target + "' was run in " + sandbox.string() + ", which is not there any more");
    return fs::weakly_canonical(sandbox, ec);
}

}  // namespace sub0squad
