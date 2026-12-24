#pragma once
/// @file view.hpp
/// The one view of the project a model is given (docs/sessions/canvas-view-adoption.md, the model in three parts): the accepted work and the starting files,
/// the attempt's own files over them, and the non-code layers mounted beside them, folded as ONE Sub0Canvas project view under a band priced in the model's
/// tokens. The same sources answer every READ. Nothing is ever cut part-way: what does not fit is folded and says what it hides.

#include "sub0squad/engine.hpp"
#include "sub0squad/outline.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/review.hpp"
#include "sub0squad/run_store.hpp"

#include <cstddef>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace sub0squad::agent {

/// A file of the project as any worker may read it, and whose text it is. `denied`: why this reader may not open it further than `text` shows; a read of its
/// lines is answered with that and the route to say the work needs it.
struct ProjectFile { std::string text, origin, denied = {}; };

/// The project as `forItem` reads it: the `starting` files (the platform's, the plan's stubs and given tests) with each item's accepted files over them, what is
/// accepted but not part of the item's build at its names only, and the plan's cards under `@plan/`, the decisions that settle disputes under `@decisions/`
/// and the item's last gate and findings under `@gate/` and `@findings/` (all read only). `role` is the reader's view policy (`kViewPolicies`).
[[nodiscard]] std::map<std::string, ProjectFile> projectFiles(const std::map<std::string, std::string>& starting, const Plan& plan, const std::filesystem::path& dir,
                                                              const std::string& forItem = {}, std::string_view role = {});

/// What a role may not open, and why: the view policy, as data. Every reader is also refused the insides of work its build does not include.
struct ViewPolicy { std::string_view role, mount, reason; };
inline constexpr ViewPolicy kViewPolicies[] = {
    {"reviewer", "@findings/", "a review judges the work afresh, so earlier findings are not shown to it."},
};

/// Characters per token of the engine that reads the view, measured with its own tokeniser on a sample of what it reads; the engine profile's `cpt=` when it
/// states one. A ratio measured once is written to the workflow's record of the engine's profile (`<keptIn>/engine-cpt/<engine>--<model>`) and read from
/// there by every later job. `estimated`: the engine could not count, and the ratio is the fallback.
struct TokenScale
{
    double charsPerToken = kCharsPerToken;
    bool estimated = true;
    [[nodiscard]] std::size_t tokens(std::string_view text) const;
    [[nodiscard]] std::size_t chars(std::size_t tokens) const;
};
[[nodiscard]] TokenScale tokenScale(const EngineProfile& engine, const std::string& sample, const std::filesystem::path& keptIn = {});

/// What a view is made of. `own` are the files the reader works on, in order; `nearest` the files nearest them (what it is built on), most relevant first.
struct ViewInput
{
    std::map<std::string, std::string> project;   ///< path to text: accepted work, starting files and mounts, as the reader may see them
    std::map<std::string, std::string> attempt;   ///< the attempt's own files, over the project
    std::vector<std::string> own, nearest;
};

/// A note shown under one line of a file being worked on: where a review finding is anchored.
struct ViewMark { std::string path; int line = 0; std::string note; };
/// The `now` findings of `review` anchored in its `path:line` form, moved to where that line is in `current` (by the library's source anchors over the text
/// `reviewed`): a finding whose line is gone has no mark.
[[nodiscard]] std::vector<ViewMark> findingMarks(const Review& review, const std::map<std::string, std::string>& reviewed, const std::map<std::string, std::string>& current);

/// What keeps regions open: the lines a failure names (`path:line`, `FAIL n - name`) and the definitions the reader has read before.
struct ViewOpen
{
    std::string focus;
    std::vector<std::pair<std::string, std::string>> kept;   ///< (path, target) of earlier reads, as `keptTarget` names them
    std::vector<ViewMark> marks = {};                       ///< opened, and noted under their line
};

/// The budget band, in tokens (`scale`): files are raised from the focus outwards while the view is under `floor`, and folded so that it never passes
/// `maximum`.
struct ViewBand { std::size_t floor = 0, maximum = 0; TokenScale scale; };

struct RenderedView
{
    std::map<std::string, std::string> own;       ///< each own file's rows (no header), by path
    std::string context;                          ///< the rest of the project as far as the band shows it: folder lines, file headers, folded files
    std::map<std::string, sub0canvas::FoldEchoes> echoes;   ///< per own file, the derived lines a reply may copy back by mistake
    std::size_t tokens = 0, over = 0;             ///< what it costs, and by how much the smallest view passes the maximum (0: it fits)
    bool folded = false;                          ///< an own file has lines folded away
};
[[nodiscard]] RenderedView renderView(const ViewInput& input, const ViewOpen& open, const ViewBand& band);

/// One file fitted to `room` characters by the same fold, numbered as a view numbers it: whole when it fits, else its shape with what `focus` names open. For a
/// prompt that shows a file on its own (a provided file of a card, a project read).
[[nodiscard]] std::string fileView(const std::string& path, const std::string& text, const std::string& focus, std::size_t room);

/// The name under which a read is remembered so that a later pass opens with it: the definition that holds it (`SYMBOL`, or the function around the first line),
/// empty when the lines belong to no definition.
[[nodiscard]] std::string keptTarget(std::string_view path, const std::string& text, const ReadRequest& request);
/// Whether `target` still names something in `text`: a kept read whose code is gone is dropped and reported.
[[nodiscard]] bool targetExists(std::string_view path, const std::string& text, std::string_view target);

/// The definitions a role has read while working on an item, kept across its passes: the folds of its view `<role>--<item>` in the run store (`view.put@1`,
/// segment `store/segments/views-<role>--<item>.ndjson`), so who kept what, and when, is in the log.
class KeptViews
{
public:
    KeptViews(const std::filesystem::path& workflowDir, std::string_view role, std::string_view itemId);
    [[nodiscard]] const std::vector<std::pair<std::string, std::string>>& held() const { return held_; }
    /// Remembers `(path, target)`; written at once, so a crash keeps it.
    void keep(const std::string& path, const std::string& target);
    /// Drops the entries whose code no longer exists in `files` and returns them.
    [[nodiscard]] std::vector<std::pair<std::string, std::string>> dropOrphans(const std::map<std::string, std::string>& files);

private:
    void save();
    std::unique_ptr<RunStoreWriter> writer_;
    std::string view_;   ///< the view's id
    std::vector<std::pair<std::string, std::string>> held_;
};

/// The one answer to a READ, for every worker. A file the reader holds (`own`) answers with its current lines; any other file of the project answers as read
/// only, whole when it fits `room` characters and else folded; an unknown path is answered with the list of files.
struct ReadResolved
{
    std::string text;
    int from = 0, to = 0;   ///< the numbered lines shown (0: an outline or a notice)
    bool found = true;
};
[[nodiscard]] ReadResolved resolveRead(const ReadRequest& request, const std::map<std::string, std::string>& own,
                                       const std::map<std::string, ProjectFile>& project, std::size_t room);
/// The most replies of reads alone that cost a worker nothing while they show something new: a runaway guard, not an allowance.
inline constexpr int kReadCeiling = 16;
/// What a worker's READs have shown it, and what they cost: free while they show something new, free once when they only repeat, then a turn each.
struct ReadAllowance
{
    std::map<std::string, std::set<int>> lines;   ///< lines shown, per file (by a view or a read)
    std::set<std::string> others;                 ///< reads that show no line to keep (an outline, a notice), as asked
    int replies = 0, redundant = 0;
    /// Records what `request` was answered with and says whether any of it is new.
    bool note(const ReadRequest& request, const ReadResolved& shown);
    /// Counts one reply of reads alone and says whether it costs a turn.
    bool spend(bool showedNew);
};
/// The characters one project read may show whole: what a model with this window and reply budget can take in, and never under 6,000.
[[nodiscard]] std::size_t projectReadRoom(int contextTokens, int maxTokens);

}  // namespace sub0squad::agent
