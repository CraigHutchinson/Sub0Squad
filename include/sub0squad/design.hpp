#pragma once
// A module design (docs/sessions/design-first.md section 3): `design.md`, one `## <dotted.id>` section per module with fact lines and prose. The dots are the
// tree. Projecting it gives the modules that are built (every leaf, and each divided module that has code of its own), in the order their needs allow, which
// is what the planner writes a card pair for.
#include <expected>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

struct DesignModule
{
    std::string id;
    std::string provides, check, split, prose;
    std::string covers;                    // the design brief's obligations it meets (`R1, R3`); a projected module's include those of ancestors that have no code
    std::vector<std::string> needs;        // module ids; a divided module stands for itself and all its parts. A projected divided module's include its parts
    std::vector<std::string> observable;   // what a test or a person can see
    int size = 0;                          // estimated tokens of its implementation; 0: not stated
};

/// The levers. `0` means unlimited (no hardcoded scope cap). Crossing a non-zero lever never refuses the design: the module stays a leaf, or the leaf stays as it is, and a deficiency says which lever.
struct DesignLimits
{
    int maxDepth = 0;            // 0 = unlimited; non-zero stops division at that depth (root is 0)
    int maxChildren = 0;         // 0 = unlimited; non-zero caps direct children of a module
    int divideAt = 3500;         // token-capacity lever: a leaf estimated larger than this should divide further
    bool sharedCanvas = false;   // design.sharedCanvas: target one shared document with region claims

    /// A module estimated under this is one worker's whole: its separate responsibilities stay functions of it, whatever its `Split` says. Half the divide
    /// lever, so no division of a module that one worker writes comfortably (a test and a code item each) is made for its parts' sake.
    [[nodiscard]] int wholeUnder() const { return divideAt / 2; }
};

struct DesignProjection
{
    std::vector<DesignModule> modules;       // what is built, in dependency order, otherwise the document's: every leaf, and after its parts each divided
                                             // module that provides a function, type or file none of its parts provides
    std::vector<DesignModule> divided;       // the divided modules that are only their parts: nothing is built for one unless the plan review asks for it
    std::vector<std::string> deficiencies;   // "<id>: ..." naming the lever
};

/// One obligation of a design brief: its id (`R1`) and what it asks.
struct Obligation
{
    std::string id, text;
};

/// The obligations of a design brief (designer/frame-system.md numbers them): each line `R<n>: <text>`, bulleted or not, in order, each id once. The one
/// reading of them that the designer's check, the planner's cards and the validation report share, so an obligation has one owner and is never lost
/// between them (calc-haiku-8: "HTML, CSS and plain JavaScript" reached no module, card or check, and the page shipped with no style).
[[nodiscard]] std::vector<Obligation> obligationsOf(std::string_view brief);

/// The files a module of the design is written and tested in, which the harness names from its id: `app.arith` is `app-arith`, in `modulePath` (the kit's,
/// `src/{module}.js` when empty) and `tests/`. The one place those names are made.
[[nodiscard]] std::string moduleSlug(std::string_view id);
[[nodiscard]] std::string moduleSource(std::string_view modulePath, std::string_view slug);
[[nodiscard]] std::string moduleTest(std::string_view testSuffix, std::string_view slug);

/// `brief` with the harness's file names in place of the ones its author gave the modules (`arith.js`, `src/arith.js`, `test/arith.test.js` for `app.arith`).
/// The brief is written before the modules exist and goes whole to every author, so its own names contradicted every card (calc-haiku-9, calc-haiku-10,
/// although its prompt says file names are not its to give); so do the names in a design's own prose (calc-haiku-14). A path from the file that holds it
/// (`./arith.js`) stays one. A name two modules end in, or a file of the kit's (`kitFiles`), is left as it is. A divided module that is only its parts is named
/// too, where no module that is built has the word: the review may ask for it, and its file is then the harness's (calc-haiku-full-8: `src/page.js` in the
/// brief beside `src/app-page.js` on the cards).
[[nodiscard]] std::string withModuleFiles(std::string_view brief, const DesignProjection& design, std::string_view modulePath, std::string_view testSuffix,
                                          const std::set<std::string>& kitFiles = {});

/// Whether `word` ends as a file of source code does (`layout.hpp`, `src/math.js`).
[[nodiscard]] bool namesSourceFile(std::string_view word);

/// The obligation ids a `Covers:` value names, in order (`R1, R3`; any other word is dropped).
[[nodiscard]] std::vector<std::string> coveredIds(std::string_view covers);

/// The ids of `obligations` that none of `covers` (each a `Covers:` value) names: obligations no module owns.
[[nodiscard]] std::vector<std::string> unownedObligations(const std::vector<Obligation>& obligations, const std::vector<std::string>& covers);

/// One loop of the order in which the design's modules can be built, as the words of the design that make each step ("app.a needs app.b; app.b needs
/// app.a"): the whole wait graph, across divisions, as `projectDesign` builds it. "" when there is none. A need no module answers is no step.
[[nodiscard]] std::string needsLoop(std::string_view markdown, const DesignLimits& limits = {});

/// Errors, naming the module: no module, an id twice, a missing parent, a need nothing answers, needs that form a cycle, a leaf without a `Check`.
/// `existing` names modules that are already built (a run on an existing product): a need of one is answered without it being written here.
[[nodiscard]] std::expected<DesignProjection, std::string> projectDesign(std::string_view markdown, const DesignLimits& limits = {}, const std::set<std::string>& existing = {});

/// The one-document skeleton of a design (design-first.md 3.4, 3.8): an HTML page whose script holds one `// #region <id>` per module, nested as the tree,
/// in the modules' dependency order (a module's parts kept together, before what it adds itself), and one `@@ function name(args)` stub per name one `Provides`.
[[nodiscard]] std::string scriptSkeleton(const DesignProjection& design);

/// On a product that already exists, the new modules of a division that no changed existing module reaches by `Needs:`: nothing would ever call them.
/// Empty when the run has no existing modules.
[[nodiscard]] std::vector<std::string> uncalledNewModules(const std::vector<std::pair<std::string, std::vector<std::string>>>& idAndNeeds, const std::set<std::string>& existing);

/// The points of a polish round that say something `already` does not: a list entry whose words mostly repeat an earlier entry's is dropped, so a round that
/// restates the last one adds nothing. Every distinct point is kept whole. A reply with no list entries is returned as it is.
[[nodiscard]] std::string unsaidPoints(std::string_view already, std::string_view round);

/// A revision of a document, taken section by section (a section: a heading and what stands under it, up to the next heading).
struct Revision
{
    std::string text;                // the revision, with each section that lost something put back as the document had it
    /// What was lost, section by section, one entry each: a heading or a number the revision no longer holds, and a span in backticks one of whose identifiers
    /// stands nowhere in it (a span with none: the span itself). Empty: the revision stands whole.
    std::vector<std::string> lost;
};

/// `revised` with the sections of `document` that it lost something of put back: a heading that is gone, or a name in backticks or a number that stands
/// nowhere in `revised`. A heading renamed in place is replaced by the section it was. A reply that keeps fewer than half the headings is no revision of
/// the document: `document` is returned.
[[nodiscard]] Revision keepRevision(std::string_view document, std::string_view revised);

/// A designer's reply as the design brief alone: without the other parts of its request it wrote back (the kit's brief, the module design, the request, the
/// vision, the kits), which every later role is given on their own (tennis-haiku-full-2: 34,000 of the brief's 50,000 characters, in every request). A section of
/// the brief that stands under one of them stays.
[[nodiscard]] std::string briefAlone(std::string_view reply);

/// The reply of a division of `parent` with each id written too deep (`app.input.desktop` under `app`) made a child of it (`app.desktop`), in headings and
/// `Needs:` lines and prose alike. An id stays as written, for the refusal to name, where its short name is another module's (of this reply or `known`) or
/// the reply writes the level between as a module too. Test ids are left for the division to drop.
[[nodiscard]] std::string flattenedIds(std::string_view reply, const std::string& parent, const std::set<std::string>& known);

/// Where a module other than `modules[owner]` is said by the design to own or write `entryFile`, its section of `document` and its prose are told who does.
/// An earlier such note is replaced. Returns whether anything changed.
bool notePageOwner(std::string& document, std::vector<DesignModule>& modules, std::size_t owner, std::string_view entryFile);

}  // namespace sub0squad
