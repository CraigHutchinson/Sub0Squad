#pragma once
/// @file stance.hpp
/// How a worker is told what it is, and the one channel it has to object (docs/tooling/prompts.md, docs/proving/experiments.md E1).
///
/// The STANCE is the part of a worker's system block that says who the worker is and what standing it has. Three are defined, so they can be compared
/// on the same seeds:
/// * `baseline` (the default): "the tester on a small software squad ... implement the contract so the provided tests pass", and how to push back.
/// * `closed`: the baseline wording of every run up to 2026-12-01, with no way to object stated (the A/B arm for the line above).
/// * `specialist`: the worker owns a dedicated, specialised assignment; it is the expert for that piece and is trusted to decide how; the card and the
///   provided tests are claims by other specialists to be checked, not orders; it may contest them, ask, and propose to delegate what is not its own.
///
/// A CONCERN is how a worker contests or asks without leaving the reply format (the worker probe, docs/tooling/prompts.md, found that a worker's
/// objection had nowhere to go and was discarded as prose):
/// ```
/// === CONCERN: wrong ===
/// tests/eval.test.cpp:14 expects 2 + 3 * 4 to be 7; the contract's precedence and its own example give 14.
/// === END CONCERN ===
/// ```
/// Concerns are taken out of a reply before the reply is parsed (so they never count as stray prose or break an edit) and recorded with the attempt.
/// Concerns are read under every stance; every stance but `closed` tells the worker the block exists.

#include "sub0squad/node.hpp"

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// The stances a worker can be given. `baseline` is the default (new behaviour is off until an A/B says otherwise).
[[nodiscard]] bool isKnownStance(std::string_view stance);

/// Which kind of worker the stance text is written for: one whole piece written as files (the session executor) or as transactions on a canvas (the
/// canvas executor), or one function of a shared file (fork sections).
enum class WorkerShape { files, canvas, section };

/// The stance paragraph of a worker's system block, the work kind last (the worker is told it is "the tester" or "the developer"). For `closed` this is exactly the text used before stances existed.
[[nodiscard]] std::string stanceText(std::string_view stance, Work work, WorkerShape shape);

/// The one-paragraph description of the CONCERN block (form, kinds, what happens to it). Part of every stance's text but `closed`'s.
[[nodiscard]] std::string concernSyntax(std::string_view stance);

/// One concern a worker raised.
struct Concern
{
    std::string kind;   ///< wrong | contradictory | underspecified | missing | too-big | better-idea (as written, lower-cased; an unknown word is kept)
    std::string text;   ///< the worker's evidence and proposal
};

/// The kinds a concern may name, in the order the prompt lists them.
[[nodiscard]] const std::vector<std::string>& concernKinds();

/// Whether an entry was filled in to say there is nothing to say: empty, or the whole text a word for none ("None.", "n/a", "no concerns at this time").
[[nodiscard]] bool saysNothing(std::string_view text);

/// Takes every `=== CONCERN: kind ===` block out of `reply` and returns them in order, without those that say nothing. A block ends at `=== END CONCERN ===`, at the next line that
/// starts with `=== `, or at the end of the reply. The rest of the reply is left as it was, minus the blocks.
[[nodiscard]] std::vector<Concern> takeConcerns(std::string& reply);

/// As `takeConcerns`, but only the blocks of kind `onlyKind` (lower case) are taken; a block of any other kind is left in `reply` byte for byte, for whoever
/// reads that kind. An empty `onlyKind` takes every block. The developer option of harness_diagnostics.hpp takes its `harness` blocks this way, at the call.
[[nodiscard]] std::vector<Concern> takeConcernsOf(std::string& reply, std::string_view onlyKind);

/// Adds `concerns` to those of the node's pass on the run's record (`artefact::concerns`; `concerns.md` is its working copy): who raised them and on which
/// turn. Returns false when they could not be recorded.
bool recordConcerns(const std::filesystem::path& workflowDir, const std::string& node, int pass, std::string_view who, int turn, const std::vector<Concern>& concerns);

/// The concerns recorded in `concernsMd` (recordConcerns's text), in the order raised, each kind and text once: one raised again in the same words is left out.
[[nodiscard]] std::vector<Concern> recordedConcerns(std::string_view concernsMd);

/// The concerns recorded in `concernsMd` (recordConcerns's text) that name any of `names` (a file, by its path or its own name, or an item id), each whole
/// with its heading, in the order raised; a concern raised again in the same words is given once. Empty when none does.
[[nodiscard]] std::string concernsNaming(std::string_view concernsMd, const std::vector<std::string>& names);

/// `recordedConcerns` as the lines whoever builds on the work reads: `- <kind>: <text>`; "" when there are none.
[[nodiscard]] std::string concernList(std::string_view concernsMd);

/// Concerns as a job's result: `{"concerns":[{"kind":..,"text":..}]}`, the first four, each text clipped, so it fits an exit record.
[[nodiscard]] std::string concernsResult(const std::vector<Concern>& concerns);

/// Writes `concernsResult` to the running job's `result.json` (SUB0SQUAD_RUN_DIR; nothing outside a job or with no concerns). The shim carries it into the
/// journal with the job's end, where the workflow engine reads it.
void publishConcerns(const std::vector<Concern>& concerns);

/// What a worker is told after a reply that held concerns and no work: they are recorded with the attempt; nobody answers during it; do the work as well as it can be done, and keep code that is right even where an expectation was questioned.
[[nodiscard]] std::string concernAcknowledgement(const std::vector<Concern>& concerns);

}  // namespace sub0squad
