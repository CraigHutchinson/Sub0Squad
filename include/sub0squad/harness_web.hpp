#pragma once
/// @file harness_web.hpp
/// The `web-static` project harness (SQUAD_UX_AND_HARNESS.md section 4 (archived: docs/ARCHIVE.md)): code that creates the workspace, scaffolding and stubs
/// itself so an agent only writes the deliverable files, plus the gate and the integrator for web projects. What it supplies is data: the kit
/// `web/app@1` and, for model-free runs, its default fixture (mock deliverables, correct or deliberately broken, and a hand-written plan).

#include "sub0squad/harness_common.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace sub0squad {

/// The files every web-static workspace starts with: package.json, serve.mjs, tests/helpers/browser.mjs (drives the installed Chrome), tests/helpers/dom-stub.mjs (a fake DOM) and a stub index.html. The stubs of a
/// project's own modules come from its plan's scaffold.
[[nodiscard]] const std::vector<HarnessFile>& webScaffold();
/// Total bytes of scaffold and stubs: work the harness did, so an agent did not have to.
[[nodiscard]] std::size_t webScaffoldBytes();
/// Short description of the harness for the fixed system block (what exists, how it is tested).
[[nodiscard]] std::string webHarnessBrief();

/// Mock deliverable for `path` (correct, or with the one defect that makes its item fail its gate); empty if unknown or the defect no longer matches.
[[nodiscard]] std::string webMockFile(const std::string& path, bool buggy);
[[nodiscard]] std::string webMockBugTarget(const std::string& item);
/// What an expert (the overseer, an architect, the owner) needs to know about how the web harness behaves: scaffold, stubs, gates, thresholds, formats.
[[nodiscard]] std::string webHarnessFacts();

/// The plan-2 of the fixture `name` when it builds with this harness's kit (empty otherwise).
[[nodiscard]] std::string blueprintJson(const std::string& name);

/// The feedback a worker gets from a `node --test` TAP report: each leaf failure with its message and, when the runner gives them, the expected and
/// actual values and the assertion's file (an empty string when nothing failed).
[[nodiscard]] std::string webFailureExcerpt(const std::string& tapOutput);

/// The plan-time check of a web plan: every .js module a developer writes has a stub in the plan's scaffold, and each stub parses. "" when sound, else what
/// the planner must fix.
[[nodiscard]] std::string checkWebPlanScaffold(const std::string& planJson);
/// Does each inline script of the page `root/rel` parse? "" when it does (or the file is not a page), else the script, the page's line and the token. A gate that
/// only reads the page as text passed local2's index page, which no browser could run.
[[nodiscard]] std::string pageScriptSyntax(const std::filesystem::path& root, const std::string& rel);
/// `harness-gate --workflow-dir D --item I --attempt N`
[[nodiscard]] int runHarnessGate(const std::vector<std::string>& args);
/// The precheck alone over candidate files (`--files-dir DIR`): "" when they pass, else the located diagnostic (the commit gate of a canvas transaction).
[[nodiscard]] std::string runWebPrecheck(const std::vector<std::string>& args);
/// `harness-integrate --workflow-dir D`
[[nodiscard]] int runHarnessIntegrate(const std::vector<std::string>& args);

}  // namespace sub0squad
