#pragma once
/// @file fixtures.hpp
/// Fixtures: a known task with its hand-written plan and the files a model-free run delivers for it, correct or with one deliberate defect. The mock
/// planner, the mock worker, the scenarios and the block proving grounds use them; kits stay generic (docs/architecture/kit-core.md section 4.5).
///
/// `registry/fixtures/<name>/`, embedded at build time:
///   `fixture.json`   `{"schema": "fixture-1", "kit": "<kit id>", "default": bool, "bugs": [{"item", "file", "from", "to"}]}`
///   `plan.json`      the plan of the task `<name>`
///   `files/<path>`   the reference deliverables
///   `stubs/<path>`   stubs the old harness path lays over its kit's files (the default fixture only)
///   `brief.md`       what a worker is told of those stubs (the default fixture only; kit briefs name no fixture's files)

#include "sub0squad/kit.hpp"
#include "sub0squad/registry_files.hpp"

#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// One deliberate defect: the first `from` in `file` becomes `to`. It makes `item` fail its gate.
struct FixtureBug
{
    std::string item, file, from, to;
};

struct KitFixture
{
    std::string name;       ///< the task's name
    KitId kit;              ///< the kit its plan is built with
    bool isDefault = false; ///< this kit's mock project: its files are the mock worker's, its stubs the old path's
    std::string plan;       ///< `plan.json`
    std::string brief;      ///< `brief.md`: the stubs as a worker is told of them, after the kit's brief; empty when there is none
    FileTree files, stubs;
    std::vector<FixtureBug> bugs;
    std::vector<AcceptanceRun> acceptance;   ///< what the integrated project must do when the plan took this fixture's stubs

    /// The reference deliverable at `path`, with that file's defect when `buggy`; empty when the fixture has no such file.
    [[nodiscard]] std::string file(std::string_view path, bool buggy) const;
    /// The file the defect of `item` is in; empty when the item has none.
    [[nodiscard]] std::string bugTarget(std::string_view item) const;
};

/// Parse the directory of the fixture `name`. Refuses an unknown or repeated field, a wrong schema or kit id, a missing plan, a directory other than
/// `files/` and `stubs/`, an acceptance run with no arguments or with nothing to check, and a defect whose file is not there or does not hold its `from`, or that is the second of its item or file.
[[nodiscard]] std::expected<KitFixture, std::string> parseFixture(std::string_view name, const FileTree& tree);

/// The built-in fixtures, by name, read on first use. Throws std::runtime_error when one is wrong or a kit has two defaults: a broken build.
[[nodiscard]] std::span<const KitFixture> builtinFixtures();
/// The built-in fixture of the task `name`, or nullptr.
[[nodiscard]] const KitFixture* findFixture(std::string_view name);
/// The default fixture of the built-in kit `kitId`. Throws std::runtime_error when it has none.
[[nodiscard]] const KitFixture& defaultFixture(std::string_view kitId);
/// What a model-free run of the task `task` with the root kit `kitId` delivers: the task's own fixture when it is of that kit, else the kit's default;
/// nullptr when the kit has neither.
[[nodiscard]] const KitFixture* mockFixture(std::string_view task, std::string_view kitId);

}  // namespace sub0squad
