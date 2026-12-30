#pragma once
/// @file prompts.hpp
/// Every authored prompt text of the daemon lives in a file under `registry/prompts/` (embedded like the kits, registry_files.hpp); code passes values and
/// renders. The template language is a strict subset of Mustache (docs/architecture/prompt-sources.md section 3):
///
/// | `{{name}}`            | the text value `name`, inserted verbatim                                          |
/// | `{{> id}}`            | the rendered text of prompt `id`, with the same values                            |
/// | `{{#name}}..{{/name}}` | the body when `name` is true or non-empty; once per item for a list (`{{.}}`)     |
/// | `{{^name}}..{{/name}}` | the body when `name` is false or empty                                            |
/// | `{{name/join ", "}}`  | a list joined by the quoted separator (`\n` and `\t` escapes)                      |
/// | `{{! note }}`         | never rendered                                                                    |
/// | `{{{{}}`              | a literal `{{`                                                                    |
///
/// A line holding only a section, partial or comment tag is removed with its line end, and one trailing LF of each file is dropped.

#include "sub0squad/registry_files.hpp"

#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace sub0squad {

/// A prompt that cannot be rendered: a missing value, an unknown prompt or partial, a value no tag reads, a partial cycle or a malformed template.
class PromptError : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

using PromptValue = std::variant<std::string, bool, std::vector<std::string>>;
using PromptValues = std::map<std::string, PromptValue, std::less<>>;

/// One prompt and the value names its tags read (partials followed), sorted.
struct PromptInfo
{
    std::string id;
    std::vector<std::string> variables;
};

/// Renders prompt `id` (a path under `registry/prompts` without ".md") with `values`. Throws PromptError.
[[nodiscard]] std::string renderPrompt(std::string_view id, const PromptValues& values = {});

/// The same over any set of files whose paths are `prompts/<id>.md`: what a test renders without the embedded tree.
[[nodiscard]] std::string renderPrompt(std::span<const EmbeddedFile> files, std::string_view id, const PromptValues& values = {});

/// Every embedded prompt, sorted by id.
[[nodiscard]] std::vector<PromptInfo> listPrompts();
[[nodiscard]] std::vector<PromptInfo> listPrompts(std::span<const EmbeddedFile> files);

/// The scope lever: how far a run may go beyond its request. It words every prompt that can widen a request and caps the rounds that do the widening, so the
/// two cannot disagree. `asked`, `relevant` (the default) or `ambitious`.
struct ScopeLevel
{
    std::string name, wording;
    int ideationRounds = 0, designPolishRounds = 0, planPolishRounds = 0, enhanceRounds = 0;   ///< the most each may run
};
inline constexpr std::string_view kDefaultScope = "relevant";
[[nodiscard]] bool knownScope(std::string_view name);
/// The level of that name; the default for "" or an unknown one.
[[nodiscard]] ScopeLevel scopeLevel(std::string_view name);

/// The polish lever: how deeply a run critiques and refines its validated draft. Orthogonal to `ScopeLevel` (feature breadth).
/// `none`, `standard`, `high`, or `max`; empty derives from `scopeFallback` for backward compatibility.
struct PolishLevel
{
    std::string name;
    int critiqueRounds = 0;    ///< active fresh-context craft critique + rebuild cycles after validation
    int minValue = 2;          ///< minimum finding value (1..3) to act on
    int maxNodesPerRound = 3;  ///< worst-first blast-radius cap per enhancement round (0 = unlimited)
    bool allowRebuild = false; ///< permit discarding and rebuilding weak components rather than micro-tweaking
    bool finalAudit = false;   ///< record honest remaining weaknesses / unchecked areas in report.md
};
[[nodiscard]] bool knownPolish(std::string_view name);
/// Resolves `name` (`none`, `standard`, `high`, `max`); when empty or unknown, derives from `scopeFallback`.
[[nodiscard]] PolishLevel polishLevel(std::string_view name, std::string_view scopeFallback = kDefaultScope);

/// `text` as it can be shown in about `room` bytes without ending anything part-way. It is returned unchanged if it fits; else trailing space and runs of
/// blank lines go; else whole lines leave from the middle, so what began and what ended it (a command's error is at either end) stay, and the number left out
/// is said. A single line longer than the room is cut at a space. The room is a target: the note about what was left out is extra. When `readPath` is set and
/// text is cut, the note names `=== READ: <readPath> ===` (B4).
[[nodiscard]] std::string fitText(std::string_view text, std::size_t room, std::string_view readPath = {});

/// The room, in characters, that one part of a prompt may take as a 1/`share` of a model's window (about three characters a token); never under 1,500. A part
/// is fitted to the model that reads it (`fitText`), not cut at a number that a small task never meets and a large one always does.
[[nodiscard]] std::size_t windowRoom(int contextTokens, int share);

}  // namespace sub0squad
