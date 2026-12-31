#pragma once
/// @file last_verdict.hpp
/// The one answer to "what did the gate last say of this item's work, and does it still hold?". A gate's text is about a draft AND the tests that judged it:
/// once the tests are rewritten or set aside, it says nothing about the work as it stands, and a worker sent to repair to it repairs to tests that are gone.
/// The gate records the content id of every test file it judged by (`testIds` in verdict.json); this compares them with the tests as they are now. Everyone
/// who hands a gate's text on (a worker, the architect, a dispute, a briefing, a view, a search) reads it here.

#include "sub0squad/plan.hpp"
#include "sub0squad/run_artefacts.hpp"

#include <filesystem>
#include <map>
#include <string>

namespace sub0squad {

/// What the gate said of one pass.
struct GateVerdict
{
    int pass = 0;          ///< 0: no pass was judged
    std::string text;      ///< as the gate wrote it
    std::string changed;   ///< "" while it is judged by the tests as they are now; else what changed since: the verdict is superseded

    [[nodiscard]] bool current() const { return changed.empty(); }
    [[nodiscard]] bool passed() const { return text.starts_with("GATE PASS"); }
    /// The text for a reader: as it is while current, under a line that says it is history once superseded.
    [[nodiscard]] std::string told() const;
    /// Which of several drafts is closest, the lowest first: by failing tests, a draft the tests as they are now judged before any other, one that did not run last.
    [[nodiscard]] int rank() const;
};

/// The verdicts on one item's passes: the record, the plan and the tests as they are now, read once.
class ItemVerdicts
{
public:
    ItemVerdicts(const std::filesystem::path& workflowDir, const std::string& item);

    /// The verdict on `pass`; its `pass` is 0 when the gate said nothing of it.
    [[nodiscard]] GateVerdict at(int pass) const;
    /// The latest verdict before pass `before`; only one that did not pass when `failed`.
    [[nodiscard]] GateVerdict last(int before, bool failed = false) const;

private:
    [[nodiscard]] std::string changedSince(int pass) const;

    std::string item_;
    RunArtefacts record_;
    bool planned_ = false;                      ///< the plan has the item (one since divided away has no tests to compare with)
    std::map<std::string, std::string> now_;    ///< the content id of each test file judged by that another item writes or the plan gives, "" while it has none
    std::map<std::string, bool> gateTests_;     ///< each test file the item is judged by, and whether the item writes it itself
};

/// The test files of `item` as they stand in the workspace `ws` it was judged in, but those it writes itself: path to content id.
[[nodiscard]] std::map<std::string, std::string> judgedTestIds(const WorkItem& item, const std::filesystem::path& ws);

/// The judged item, dependency cards and supplied scaffold and base inputs.
[[nodiscard]] std::string judgedContractId(const Plan& plan, const WorkItem& item);

}  // namespace sub0squad
