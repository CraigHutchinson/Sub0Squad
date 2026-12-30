#pragma once
/// @file review.hpp
/// The records a role writes in the loop, and the pure rules that read them (docs/architecture/loop-core.md sections 5.5, 5.6 and 5.8): `review-1` (a reviewer's
/// findings and statement checks), `scope-1` (an author's own words for what it was asked), `arbitration-1` (an arbitrator's decision) and `loop-script-1` (what
/// the scripted agents say, so a whole loop runs with no model call); the scope guard that decides which findings are taken now; the echo check of a scope; and
/// the acceptance floor with its deficiencies and marks. Every format is read strictly: a key it does not have is an error that names it, and every limit of
/// section 5.5 is checked, so a model's malformed record is refused where it is read and the engine never sees it.

#include "sub0squad/loop_process.hpp"
#include "sub0squad/node.hpp"

#include <expected>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// What a finding says about the work (the design's six questions).
enum class Question { gap, depth, more, constraint, wrong, evidence };
[[nodiscard]] std::string_view toString(Question q);
/// What becomes of a finding. `now`, `registered` and `declined` are what a reviewer may propose (`now`, `register`, `decline` in a file); `askParent` is only ever
/// the guard's: the finding is in scope but its cost does not fit what is left, or it is the contract's and not the work's, so the node asks its parent.
/// `carried` is only ever the findings core's (findings.hpp): the plan was accepted with it open, and the author of one node has it.
enum class Disposition { now, registered, declined, askParent, carried };
[[nodiscard]] std::string_view toString(Disposition d);

/// One finding of a review. `trace` is a statement id (`a3`), a root clause (`R1`), `contract` or `extra` (nothing in the request asks for it).
struct Finding
{
    std::string id, text, anchor, trace, fingerprint;
    Question question = Question::gap;
    int value = 1;                              ///< 1 to 3: what it is worth
    char cost = 'S';                            ///< S, M or L
    Disposition proposed = Disposition::now;    ///< the reviewer's proposal; the guard decides
    bool operator==(const Finding&) const = default;
};

/// A statement of the node's contract and whether the reviewer found it met. `by` is written by the floor only (who vouches: the harness or the reviewer).
struct StatementCheck
{
    std::string id;
    bool met = false;
    std::string evidence;   ///< `test:NAME` of a test in the pass's verdict, or a harness artefact id; anything else is unverified
    std::string by;
    bool operator==(const StatementCheck&) const = default;
};

/// The reviewer's answer to "do you read this statement the way the author did?" (`critique.scope: reviewed`).
struct ScopeAnswer
{
    std::string id;
    bool sameMeaning = false;
    bool operator==(const ScopeAnswer&) const = default;
};

/// `review-1`.
struct Review
{
    std::string node;
    int pass = 1;
    std::string reviewer;                       ///< the actor (`reviewer:qwen3-6`)
    std::string independence = "other-engine";  ///< other-engine | fresh-context | mechanical
    std::string artefact;                       ///< the content id of the output reviewed
    std::string verdict = "accept";             ///< accept | revise
    bool scripted = false;
    int contractRev = 1;
    std::vector<StatementCheck> statements;
    std::vector<ScopeAnswer> scope;
    std::vector<Finding> findings;              ///< at most 20
    bool operator==(const Review&) const = default;
};

/// `scope-1`: what the author says it was asked, statement by statement, before it works.
struct Scope
{
    std::string node;
    int contractRev = 1;
    std::vector<std::pair<std::string, std::string>> statements;   ///< id and the author's own words
    std::vector<std::string> assumptions, exclusions, questions;
    bool operator==(const Scope&) const = default;
};

/// `arbitration-1`.
struct Arbitration
{
    std::string node;
    int pass = 1;
    std::string question;                       ///< conflict | dispute | converged | oscillation | ceiling | child-failed
    std::string decision;                       ///< uphold | overturn | accept-with-deficiencies | divide | ask-parent | continue | fail
    bool intent = false;                        ///< the decision settles what the owner meant: a non-blocking question goes to the owner with it as the default
    std::vector<std::string> reasons;
    std::map<std::string, std::string> findings;   ///< finding id to `uphold` or `overturn` (a dispute)
    bool operator==(const Arbitration&) const = default;
};

/// `contract-1` (`contract.json`): what a parent's `revise` job decided about a child's contract request. A revision names its changes by revisable path
/// (`revisablePaths()`), not a whole item: the daemon applies them with `revisedItem`, which raises the revision by one, so a contract changes in one way only (the design
/// said the job writes "a revised WorkItem"; the changes are the sounder form: nothing the revision may not touch can be in it, and the revision number is not the job's to
/// set). A declined request holds an `answer` only, as `answer.json` does.
struct ContractChange
{
    std::string node{};
    int pass = 1;
    std::string decision{};                           ///< revised | declined
    std::string answer{};                             ///< to the node: what was decided and why; the journal's reason, and the node's feedback
    std::map<std::string, FieldChange> changes{};   ///< revised only, at least one unless `amends`
    std::vector<std::string> amends{};              ///< `<old> | <new>` of a rule that cannot hold: made in the brief and design by the job, in every card by the daemon
    bool operator==(const ContractChange&) const = default;
};

/// A concern the scripted author raises (`kind` as a worker's CONCERN block: wrong, contradictory, underspecified, missing, too-big, better-idea).
struct ScriptedConcern
{
    std::string kind, text;
    bool operator==(const ScriptedConcern&) const = default;
};

/// `loop-script-1`: the scripted agents' whole input beyond `--inject`, by node and pass. A node or pass not named: reviews accept with no findings,
/// arbitrations fail, authors as `--inject` says. Review and arbitration entries hold no node and pass (the position says them).
struct LoopScript
{
    template <class T> using PerPass = std::map<std::string, std::map<int, T>>;
    PerPass<std::string> authors;                              ///< `ok` (the reference files), `bug` (the fixture's defect), `same` (the previous pass's files)
    PerPass<std::vector<ScriptedConcern>> concerns;
    PerPass<Review> reviews, panel2;
    PerPass<Arbitration> arbitrations;
    PerPass<std::map<std::string, FieldChange>> revisions;     ///< by revisable path (`revisablePaths()`)
    PerPass<std::string> rulings;                              ///< a judge's reply on the tests on trial at the pass (referee.hpp), as JSON
    bool operator==(const LoopScript&) const = default;

    [[nodiscard]] const std::string* author(std::string_view node, int pass) const { return at(authors, node, pass); }
    [[nodiscard]] const std::vector<ScriptedConcern>* concern(std::string_view node, int pass) const { return at(concerns, node, pass); }
    [[nodiscard]] const Review* review(std::string_view node, int pass) const { return at(reviews, node, pass); }
    [[nodiscard]] const Review* secondReview(std::string_view node, int pass) const { return at(panel2, node, pass); }
    [[nodiscard]] const Arbitration* arbitration(std::string_view node, int pass) const { return at(arbitrations, node, pass); }
    [[nodiscard]] const std::map<std::string, FieldChange>* revision(std::string_view node, int pass) const { return at(revisions, node, pass); }
    [[nodiscard]] const std::string* ruling(std::string_view node, int pass) const { return at(rulings, node, pass); }

private:
    template <class T> static const T* at(const PerPass<T>& m, std::string_view node, int pass)
    {
        const auto n = m.find(std::string{node});
        if (n == m.end()) return nullptr;
        const auto p = n->second.find(pass);
        return p == n->second.end() ? nullptr : &p->second;
    }
};

[[nodiscard]] std::string toJson(const Review& review);
[[nodiscard]] std::expected<Review, std::string> reviewFromJson(std::string_view text);
[[nodiscard]] std::string toJson(const Scope& scope);
[[nodiscard]] std::expected<Scope, std::string> scopeFromJson(std::string_view text);
[[nodiscard]] std::string toJson(const Arbitration& arbitration);
[[nodiscard]] std::expected<Arbitration, std::string> arbitrationFromJson(std::string_view text);
[[nodiscard]] std::string toJson(const ContractChange& change);
[[nodiscard]] std::expected<ContractChange, std::string> contractChangeFromJson(std::string_view text);
/// A model's reply as a contract change: the keys of `contract-1` without `schema`, `node` and `pass` (the job names them).
[[nodiscard]] std::expected<ContractChange, std::string> contractChangeFromReply(std::string_view text);
/// A model's reply as an arbitration: the keys of `arbitration-1` without `schema`, `node`, `pass` and `question` (the job names them); `decision` is required.
[[nodiscard]] std::expected<Arbitration, std::string> arbitrationFromReply(std::string_view text);
/// What a review and an arbitration put in their job's `result.json`, which the engine reads: `{"review": {"verdict", "now", "findings", "independence"}}` (`now`: the
/// findings the reviewer proposed to take now) and `{"arbitration": {"decision", "intent"}}`.
[[nodiscard]] std::string reviewSummary(const Review& review);
[[nodiscard]] std::string arbitrationSummary(const Arbitration& arbitration);
[[nodiscard]] std::string toJson(const LoopScript& script);
[[nodiscard]] std::expected<LoopScript, std::string> loopScriptFromJson(std::string_view text);

/// "" or the first thing `review` names that `item` and `plan` do not have: a statement or scope answer for a statement the item lacks, or a finding traced to a statement
/// the item lacks or a root clause the plan lacks. (A review is read in isolation by `reviewFromJson`; only the plan knows whose `a1` it is.)
[[nodiscard]] std::string reviewProblem(const Plan& plan, const WorkItem& item, const Review& review);

/// What an author is asked for before it works (`critique.scope` not `off`): its own words for each statement of its contract, in a block it writes before its files:
/// `=== SCOPE ===`, a line `a1: pressing W accelerates the car` per statement, optional `assume:`, `exclude:` and `ask:` lines, `=== END SCOPE ===`.
[[nodiscard]] std::string scopeSyntax(const WorkItem& item);
/// Takes the scope block out of `reply` (nullopt, and the reply untouched, when there is none) and reads it as `item`'s `scope-1`. A line it cannot read, or has no
/// room for, is left out and added to `dropped`:
/// the echo check (`scopeProblems`) reports the statement that is missing. A block after the first file header is file text, not a scope.
[[nodiscard]] std::optional<Scope> takeScope(std::string& reply, const WorkItem& item, std::vector<std::string>* dropped = nullptr);

/// What a finding is the same as: a hash (16 hex digits) of its text lower-cased, with the white space collapsed and without the line numbers it
/// names (they move with every edit; any other number is part of what is said), and of the file of its anchor
/// (the anchor up to the last `:`). A review that leaves `fingerprint` out gets this one.
[[nodiscard]] std::string fingerprintOf(std::string_view text, std::string_view anchor);

/// A finding set with its duplicates (the same fingerprint) merged into the first, and how many were merged: the register-flood rule's first line.
struct MergedFindings
{
    std::vector<Finding> findings;
    int duplicates = 0;
};
[[nodiscard]] MergedFindings mergeFindings(std::span<const Finding> findings);

/// What makes a reviewer's finding worth 1 polish: it does not turn the work into another pass. Left empty for a finding the harness made.
struct FindingStanding
{
    bool reviewAccepted = false;     ///< the review accepted the work, and did not propose the finding `now`
    bool statementsMet = false;      ///< the review found every statement of the node met
    bool registeredBefore = false;   ///< an earlier pass of the node registered the same finding
};

/// Whether an `evidence` finding says that its reviewer was not shown something, and names nothing that is missing from the work: a matter between the reviewer
/// and the harness, which no author can act on (calc-haiku-full-26: "the npm test script was not shown").
[[nodiscard]] bool saysNotShown(const Finding& finding);

/// `text`, said of the work of `of`, for somebody who has another card: the first mention of each of its statements says whose it is and what it says
/// (`a3 of 'dev-app' ("the total is shown")`). An id means a line of the card it was read off, and the receiver's own card has an `a3` too.
[[nodiscard]] std::string namingStatements(std::string_view text, const WorkItem& of);

/// The scope guard (the design's section 6): what the decide stage does with a finding, whatever the reviewer proposed.
/// `constraint` and `wrong` are always `now`, unless the reviewer traced them to `extra`: what nothing asked for is what its reviewer proposed, whatever it
/// is called (calc-haiku-qt-3: a remark worth 1, to be registered, was called `wrong` after a refused word, and reopened an accepted node). A finding traced to a statement, a root clause or `contract` is `now` when its cost fits what is left of the
/// token envelope (`tokensLeftPercent`: S needs 10, M 25, L 50), else `askParent`. Anything else (`extra`, or a trace that names nothing) is `registered`
/// (`declined` when the reviewer proposed so), except one per pass that costs S, is worth 3, with more than half the budget left, that changes no contract
/// outside the node: that one is `now`. No idea is dropped: registered and declined findings are recorded in the decision.
/// A `wrong` finding traced to `contract` that an accepting review only registered asks nothing of the author: work and contract differ and the reviewer took the
/// work, so the parent settles it (calc-haiku-full-22: the worker was sent back for it, could change nothing, and the node ended `converged`).
/// What a reviewer was not shown (`saysNotShown`) is `registered`, whatever else holds.
/// Ahead of all of that, a finding worth 1 that is not traced to `extra` is `registered`, as `standing` says of the pass it was raised in.
[[nodiscard]] Disposition guardDisposition(const Finding& finding, int tokensLeftPercent, bool extraTakenThisPass, bool changesOtherContract,
                                           const FindingStanding& standing = {});

/// The review of `node`'s pass as the decide stage settled it: its findings are those the next pass takes (`taken`), each `now`. It is kept beside the review
/// as the reviewer wrote it (`artefact::settledReview`), and is what the node's author is told: the guard is asked once, by whoever decides.
[[nodiscard]] Review settledReview(Review review, const std::string& node, int pass, std::vector<Finding> taken);

/// Whose file `path` is when it is not `item`'s: the id of the item that writes it, or "" when none does (the plan's scaffold or given files). nullopt when
/// `item` writes it, or the plan has no such file (a symbol, a kit's file): nothing then says it is another's.
[[nodiscard]] std::optional<std::string> fileOwner(const Plan& plan, const WorkItem& item, std::string_view path);

/// Whose files a finding of `item`'s review needs changed when `item` may not change them: the id of the item that owns them, or "" when none does (the
/// plan's scaffold or given files); nullopt when the change is `item`'s own to make. A finding anchored in another item's file, or in a supplied one, needs
/// that file; one that asks for evidence (a test) of an item that writes no tests needs its gate's tests, and so does one about a test itself, unless it is
/// anchored in `item`'s own file: it opens with the test's file or its title among `passing`, the names of the tests the pass passed (`Verdict::passing`). Such
/// a finding never revises `item`, which cannot act on it (calc-haiku-3: a developer was sent back twice for a test only its tester could write): it is
/// registered for that owner.
[[nodiscard]] std::optional<std::string> findingOwner(const Plan& plan, const WorkItem& item, const Finding& finding, const std::vector<std::string>& passing = {});

/// The echo check of a scope (`critique.scope`): the problems of `scope` as the author's reading of `item`, one text each; empty when it holds. Every statement
/// id of the item present and none twice or unknown, none empty, no exclusion that repeats a statement's words, and written against the revision in force.
/// Each problem becomes a `gap` finding of the next critique.
[[nodiscard]] std::vector<std::string> scopeProblems(const Scope& scope, const WorkItem& item);

/// What the floor reads. Everything is a fact the engine already has from the record; nothing is read from a file.
struct FloorInput
{
    AcceptanceParams acceptance;                ///< the process's
    std::vector<std::string> statements;        ///< the node's statement ids (`statementIds`)
    std::vector<std::string> coveredByTests;    ///< of those, the ones a PASSING test of the gate's verdict covers
    std::vector<std::string> passingTests;      ///< the names of the tests that passed in that verdict
    std::vector<std::string> harnessArtefacts;  ///< ids of harness artefacts (the verdicts of `kit-gate`, `regate`, `kit-integrate` jobs)
    bool gatePassed = false;                    ///< the gate's verdict passed (it applied the test-intent rule: floor point 3)
    bool trivial = false;                       ///< `critique.trivialWhen` held: reviewed mechanically
    bool reviewFailed = false;                  ///< a review was asked for and its job failed twice: nothing judged the pass (`unreviewed`, whatever `acceptance.reviewer`)
    std::string authorActor;                   ///< `author:qwen3-6`
    std::optional<Review> review;               ///< the last review of the pass, if one ran
    bool openBlocking = false, openNonBlocking = false;
    bool branch = false, integrationPassed = false, childrenAccepted = false;
    bool budgetSpent = false;
    int nowOpen = 0;                            ///< `now` findings still open after the guard
    std::vector<std::string> declinedRequests;  ///< ids of contract requests the parent declined
    bool restored = false;                      ///< an earlier pass's output stands
};

/// The acceptance floor (section 5.6).
struct Floor
{
    bool met = false;                           ///< every point holds and there is no deficiency
    bool holds = false;                         ///< the node cannot be accepted yet: the gate has not passed, a blocking request is open, or its children are not integrated
    int unverified = 0;                         ///< statements a review claims met without harness evidence (`evidence.unverified`)
    std::vector<std::string> deficiencies;      ///< `unevidenced:a2`, `unverified:a3`, `unreviewed`, `open-requests`, `budget-spent`, `contract-request-declined:r-4`, `restored`
    std::vector<std::string> marks;             ///< how it was reviewed, never a deficiency: `mechanical`, `fresh-context`, `scripted`
    std::vector<StatementCheck> statements;     ///< each statement of the node, with who vouches for it
};
[[nodiscard]] Floor floorOf(const FloorInput& in);

}  // namespace sub0squad
