#pragma once
/// @file brief_amend.hpp
/// What a plan review changes in the design brief. A finding on the brief quotes the words that are wrong and gives the ones that take their place
/// (`REPLACE | <old> | <new>`), and the brief is edited: whoever reads it next is told one rule, not a rule and its correction. What cannot be edited in
/// (no quote, or one that is not there) is said ABOVE the brief, as is what a recurring disagreement was settled to. The history is the run record's: each
/// amended brief is a new revision of the artefact (run_artefacts.hpp).
///
/// The module design (`design.md`) is amended the same way: what a module's section says against the brief was read by its authors, its tests and the
/// validation as a rule of its own, reported by each of them and settled by none (calc-haiku-qt-3: `invalid input` in one observable, `enter two numbers`
/// in the brief). The brief is the one that holds.
///
/// A brief that has something above it reads: `## Decisions (...)`, `## Overrides (...)`, each a list, then `## Brief` and the brief itself.

#include "sub0squad/plan_checks.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// The two documents the plan is written to.
struct DesignTexts
{
    std::string brief, design;
};

/// The documents as the findings on the brief leave them, the outcome of each written to its `outcome`. An edit is refused, and what it says noted above the
/// brief, when its quote is not in the brief or is there more than once, or when it would lose what the harness reads there: a heading, an obligation's id,
/// the kit. A finding on a card may carry an edit too, which is made or dropped; an overruled finding changes nothing, and a minor one is never noted. An
/// edit that quotes the module design is made there too (`amendDesign`), against the brief as it then stands; one made in the design alone is not noted
/// above the brief, which was right.
[[nodiscard]] DesignTexts amendTexts(const DesignTexts& held, std::vector<PlanFinding>& findings);

/// The module design as `<old> | <new>` edits leave it, and what became of each.
struct DesignAmendment
{
    std::string design;
    std::vector<std::string> made;      ///< the new words of each edit that was made
    std::vector<std::string> refused;   ///< `<the edit as asked>: <why it was not made>`
};
/// `design` with `edits` (each `<old> | <new>`, as a `REPLACE` line gives them). One is refused when its quote is not there exactly once, when it would change
/// what the harness reads of a module (its heading, needs, provisions, coverage, size, how many observables it has) or the request the design opens with, and
/// when it states a value, a number or quoted words, that neither the brief nor the words it replaces hold: a contradiction is settled by the brief, not by
/// whoever noticed it.
[[nodiscard]] DesignAmendment amendDesign(std::string_view design, std::string_view brief, const std::vector<std::string>& edits);
/// The edits a reply gives as `REPLACE | <old> | <new>` lines of their own, which are taken out of `reply`: for a role whose reply is something else. Another
/// `key` marks the edits of another document.
[[nodiscard]] std::vector<std::string> takeEdits(std::string& reply, std::string_view key = "REPLACE");

/// The design brief as a polish leaves it.
struct BriefAmendment
{
    std::string brief;
    std::vector<std::string> refused;   ///< `<the edit as asked>: <why it was not made>`
};
/// `brief` with `replaced` (each `<old> | <new>`) and `added` (each `<heading> | <line>`: a line at the end of that section) made in it. One is refused when its
/// quote or heading is not there exactly once, when the brief says it already, when it changes what the harness reads there (a heading, an obligation, the kit),
/// and when it loses a name in backticks or a number (`lostFrom`).
[[nodiscard]] BriefAmendment polishBrief(std::string_view brief, const std::vector<std::string>& replaced, const std::vector<std::string>& added);

/// What a ruling on a contract, or a proof from running the product, changes where the documents ask for what cannot hold: its `<old> | <new>` edits made
/// in the brief and the design. One is refused when the brief holds its quote and cannot take it, when it rewords an obligation of the request (`R<n>`),
/// or when neither document nor `elsewhere` (the cards) holds the quote.
struct Ruling
{
    DesignTexts texts;
    std::vector<std::string> made;      ///< each edit that was made, as asked
    std::vector<std::string> refused;   ///< `<the edit as asked>: <why it was not made>`
};
[[nodiscard]] Ruling amendByRuling(const DesignTexts& held, const std::vector<std::string>& edits, std::string_view elsewhere = {});

/// `edits` (each `<old> | <new>`) made at every place `text` holds the old words; true when anything changed. For a work card, which may say one thing often.
bool amendText(std::string& text, const std::vector<std::string>& edits);

/// `amendText` over every card of `plan`.
void amendCards(Plan& plan, const std::vector<std::string>& edits);

/// `brief` with `rules` (one line each) among its decisions. An earlier decision about the same names as one of them is superseded, and goes.
[[nodiscard]] std::string decideInBrief(std::string_view brief, const std::vector<std::string>& rules);

/// The decisions a brief holds, heading and list; "" when it has none.
[[nodiscard]] std::string decisionsOf(std::string_view brief);

}  // namespace sub0squad
