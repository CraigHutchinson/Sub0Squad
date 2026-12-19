#pragma once
// The model that designs (docs/sessions/design-first.md, D2): the request is the root module `app`; each module that divides gets one call, which writes its
// children as `design.md` sections. A child is divided in turn when its `Split` says so or its `Size` is over the lever.
#include <string>
#include <vector>

namespace sub0squad {

/// `llm-designer --workflow-dir DIR --engine PROFILE --request TEXT [--max-calls N] [--max-tokens N] [--timeout SEC] [--directives] [--core] [--frame] [--design-polish] [--ideation-rounds N]`
/// (`--directives`, off by default: the root sorts the request's clauses into `Directive:` lines and requirements): writes `<dir>/design.md` and, when a
/// lever acted, `<dir>/design-deficiencies.txt`. Exit 0 written, 1 no usable division of a module in two tries, 2 the engine failed, 64 usage.
[[nodiscard]] int runLlmDesigner(const std::vector<std::string>& args);

}  // namespace sub0squad
