#pragma once
/// @file harness_diagnostics.hpp
/// Harness diagnostics, a developer option (`do --harness-diagnostics`, kept in the workflow spec so a resumed run keeps it; off by default): every model
/// call of the run is asked to report faults in the HARNESS itself (what it was not given, what contradicts, what was refused without a reason it could act
/// on, what it was made to waste), as one more kind of the CONCERN channel (stance.hpp):
/// ```
/// === CONCERN: harness ===
/// missing: supplied/page.js - the card says openPage() is supplied; page.js exports only open()
/// === END CONCERN ===
/// ```
/// The text asked for is `registry/prompts/stance/harness-diagnostics.md`, added at the end of a call's system message where the call is made
/// (`ModelCalls::ask`, the fork's sections, the hosted command-line worker), so no prompt builder changes and nothing changes with the option off.
/// The block is taken out of the reply before any reader sees it: a role whose reply is strict JSON, file blocks or edit lines parses the rest as before.
///
/// A report is DATA for whoever builds the harness. It is never shown to a model again, never routed as a concern, and never changes a verdict, a revision,
/// a block or anyone's count. Reports, and the harness's own cheap signals (a reply cut off at its limit, the same refusal given to the next reply),
/// are published on the run store's `harness` layer (one item per report, by the writer of the actor that made the call, its evidence a stored body):
/// that layer is the one record. `harness-diagnostics.md` in the workflow directory, `project status`, the portal and bundle export, and
/// `validation/run_kpis.py` (which also groups across runs, so a fault that recurs stands out) all read it.

#include "sub0squad/engine.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0squad/stance.hpp"

#include <filesystem>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// The variable that carries the option to a job (`baseJob` sets it from the workflow spec; nothing else need set it).
inline constexpr const char* kHarnessDiagnosticsVariable = "SUB0SQUAD_HARNESS_DIAGNOSTICS";
/// The concern kind of a harness report, and the run store layer the reports are published on.
inline constexpr std::string_view kHarnessConcernKind = "harness";
inline constexpr const char* kHarnessLayer = "harness";

/// Whether this process's model calls ask for harness reports: `SUB0SQUAD_HARNESS_DIAGNOSTICS=1`.
[[nodiscard]] bool harnessDiagnosticsOn();

/// The paragraph a call is given (`stance/harness-diagnostics`).
[[nodiscard]] std::string harnessDiagnosticsPrompt();

/// `messages` with the paragraph appended to the first system message (a system message is put first when there is none). Unchanged when the option is off.
[[nodiscard]] std::vector<ChatMessage> withHarnessDiagnostics(std::vector<ChatMessage> messages);

/// One harness report: what a model said, or what the harness noticed itself.
struct HarnessReport
{
    std::string source = "model";   ///< model | harness (a signal the harness noticed, not a model's words)
    std::string category;           ///< missing | contradictory | refused | wasted | other; the harness's own: cut-off | repeated-refusal | dropped | over-limit
    std::string subject;            ///< the file, helper, rule or instruction named, as written
    std::string text;               ///< the evidence
};

/// The reports of one block's text: one per line that opens with a category (`missing: <subject> - <evidence>`); a line that opens with none continues
/// the report before it, or is a report of category `other` when it is the first.
[[nodiscard]] std::vector<HarnessReport> parseHarnessReports(std::string_view block);

/// Takes every `=== CONCERN: harness ===` block out of `reply` (the rules of takeConcerns: at the start of a line, before the first file block) and returns
/// its reports. Every other part of the reply, other concerns included, is left byte for byte.
[[nodiscard]] std::vector<HarnessReport> takeHarnessReports(std::string& reply);

/// The reports among a worker's concerns (`kind == harness`), taken out of `concerns`.
[[nodiscard]] std::vector<HarnessReport> takeHarnessConcerns(std::vector<Concern>& concerns);

/// Where a report was made.
struct HarnessCallSite
{
    std::string role;     ///< the role of the call (planner, reviewer, agent, ...)
    std::string call;     ///< the call's key or label
    std::string engine;   ///< the engine's name
};

/// What two reports of one fault share: the one file or item the subject names, when it names exactly one; else the subject without case, quotes,
/// back-ticks or runs of space; with no subject, the evidence's first words. Published with each item (`data.group`) and worked out again on reading.
[[nodiscard]] std::string harnessGroupKey(const HarnessReport& report);

/// Publishes `reports` on the `harness` layer through `writer` (the actor's own segment of `<workflowDir>/store`): one item each, keyed by the call and
/// the report, so a report said twice in one call is one item; its data a JSON object naming the evidence's stored body. Then writes
/// `<workflowDir>/harness-diagnostics.md` again from the layer. False when the store refused one; nothing is written for no reports.
bool publishHarnessReports(RunStoreWriter& writer, const std::filesystem::path& workflowDir, const HarnessCallSite& site, const std::vector<HarnessReport>& reports);

/// As above, for an actor with no writer open: one is opened for `actor` in `<workflowDir>/store` (the fork's sections, a hosted command-line worker).
bool publishHarnessReports(const std::filesystem::path& workflowDir, const std::string& actor, const HarnessCallSite& site, const std::vector<HarnessReport>& reports);

/// The one owner of what the harness leaves out: anything a role raised or wrote (a finding, an edit, an entry, a file) that is not acted on is recorded here,
/// as a `dropped` report of the harness's own whether or not the developer option is on, never on standard error alone. `subject` is what was left out (the
/// file, item or line), `text` why, with its words where they are nowhere else.
/// Threads of one process may call it at once. False when it could not be recorded, which is then said on standard error.
bool recordDropped(const std::filesystem::path& workflowDir, const std::string& role, const std::string& call, const std::string& subject, const std::string& text);

/// Records on the same layer, as `over-limit` reports, what was taken though it is past a stated limit (`Plan::overLimit`), so that what the margin lets by is seen.
void recordOverLimit(const std::filesystem::path& workflowDir, const std::string& role, const std::string& call, const std::vector<Plan::OverLimit>& over);

/// The reports of one fault: one category and one subject (compared without case, quotes or back-ticks).
struct HarnessReportGroup
{
    std::string source, category, subject;
    int calls = 0;                        ///< the calls that reported it
    std::set<std::string> roles;
    std::vector<std::string> texts;       ///< the distinct evidence, in the order given
    /// The call that first gave each of `texts`: a report says what that call saw then, which a later step may have answered (calc-haiku-9: a module
    /// card's "no item owns main.js", which the plan polish then gave it, read as open).
    std::vector<std::string> saidBy{};
};

/// The run's `harness` layer (`<workflowDir>/store`), grouped, the most reported first.
[[nodiscard]] std::vector<HarnessReportGroup> harnessReportGroups(const std::filesystem::path& workflowDir);

/// `harness-diagnostics.md` for `groups`.
[[nodiscard]] std::string harnessDiagnosticsMarkdown(const std::vector<HarnessReportGroup>& groups);

}  // namespace sub0squad
