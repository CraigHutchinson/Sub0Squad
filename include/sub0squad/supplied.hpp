#pragma once
/// @file supplied.hpp
/// What a kit's supplied files (its instruments: helpers, runners, build files, vendored libraries) offer a test or a module, read from their code rather
/// than written beside it: what each file is for (its opening comment), what it exports and with which parameters, what an exported function's returned
/// object holds, and the one-line doc comment of each. The same reading serves the view every role is shown (`suppliedView`) and the gate rule that refuses a
/// test relying on something a supplied file does not provide (`unsuppliedUses`), so the two cannot disagree, and no brief has to keep a hand-written list
/// of a helper's methods in step with the helper.
///
/// The interface is read from the syntax tree (`sub0canvas::declarationsOf`), with one rule per kind of file:
///   - a script (`.js`, `.mjs`, `.cjs`, `.ts`): its exports; for an exported function that returns an object (a literal, or a local it builds and returns),
///     that object's members, and those of the class instance a member of it returns; for an exported class, its public fields and methods;
///   - Python: module-level functions and classes, and their methods, whose names do not start with `_`;
///   - C and C++: every declaration outside a `detail` namespace, and every function-like macro;
///   - anything else: what it is for only; a data file of at most `kSuppliedWholeAt` characters with no opening comment is shown whole.

#include "sub0squad/kit.hpp"
#include "sub0squad/refusal.hpp"

#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// One thing a supplied file offers: a function, class, method, member or macro.
struct SuppliedMember
{
    std::string name;        ///< as a caller writes it (`openPage`, `TapResult.startTest`, `CHECK_EQ`)
    std::string signature;   ///< its parameters as written (`({ html, url } = {})`), "" for a value
    std::string summary;     ///< the first line of its doc comment, "" when it has none
    /// What the function returns, when that is an object whose members are known: the members a caller may read on the result. For an object, its own.
    std::vector<SuppliedMember> returns = {};
};

/// One supplied file and what it offers.
struct SuppliedFile
{
    std::string path;                     ///< workspace path
    std::string purpose;                  ///< its opening comment, joined into one paragraph ("" when it opens with code)
    bool script = false;                  ///< an importable script: `members` is what it exports (none: nothing imports it)
    std::vector<SuppliedMember> members;  ///< what it offers, in file order
};

/// The supplied files of `kit` (every instrument, in path order) and what each offers. Read once per kit content and kept.
[[nodiscard]] const std::vector<SuppliedFile>& suppliedFiles(const KitManifest& kit);

/// How much of the interface a view shows.
enum class SuppliedDetail
{
    index,       ///< one line: each file and the names it exports: what a planner needs to name nothing that is not there
    names,       ///< each file's purpose and the names it offers, with the members of what a function returns: a worker's view folded to fit its room
    signatures,  ///< also every signature and doc line: what a test's or a module's author calls
};

/// The room a worker's view of the supplied files is fitted to: about the kit brief's own budget (test_kit), so a kit with a large vendored library
/// costs a worker no more than one with a few helpers.
inline constexpr std::size_t kSuppliedRoom = 6000;

/// The largest data file (a file that is no script, Python or C++) shown whole when it has no opening comment: a manifest, not a data set.
inline constexpr std::size_t kSuppliedWholeAt = 400;

/// The supplied files as a reader is shown them, under `room` characters (0: no limit). What does not fit is folded, never cut: the largest file's members
/// are reduced to their names, then to a count that says how to open the file, until the view fits.
[[nodiscard]] std::string suppliedView(const KitManifest& kit, SuppliedDetail detail, std::size_t room = 0);

/// What the file at `path` offers to whoever builds on it: each name with its signature and first doc line, a line each. "" for a language that is not read.
[[nodiscard]] std::string interfaceView(const std::string& path, const std::string& text);

/// What the script at `path` offers, read as a supplied script is: its exports, and the members of what an exported function returns.
[[nodiscard]] std::vector<SuppliedMember> scriptInterface(const std::string& path, const std::string& text);

/// The uses of supplied files in `source` (a test or a module at `path`) that the files do not provide: a name imported (statically or dynamically) that the
/// file does not export, or a member read on the result of a supplied function that its returned object does not have. One refusal each (rule
/// `supplied-uses`, refusal.hpp), whose message says what is provided instead. Empty when every use is provided, and for a language whose uses are not read
/// (only scripts and Python are).
[[nodiscard]] std::vector<Refusal> unsuppliedUses(const KitManifest& kit, const std::string& path, std::string_view source);

/// The prefix a supplied helper puts on the error it throws when a test calls it in a way no program can satisfy (`add('input-a')`): the test's own fault,
/// judged against its author although, against stubs, a failure was what was expected.
inline constexpr std::string_view kMisuseMarker = "S0Q-MISUSE:";

}  // namespace sub0squad
