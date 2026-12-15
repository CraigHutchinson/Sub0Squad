#pragma once
// Does each inline script of a page parse? The node runner's own cheap check, asked from a test.
#include "check.hpp"

#include "sub0squad/kit.hpp"
#include "sub0squad/runner.hpp"

#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

/// The runner's words about the page `rel` under `root`; "" when every script parses, or when `rel` is no page.
inline std::string pageScriptSyntax(const std::filesystem::path& root, const std::string& rel)
{
    if (!rel.ends_with(".html") && !rel.ends_with(".htm")) return {};
    const sub0squad::IRunner* node = sub0squad::findRunner("node-test");
    CHECK(node != nullptr);
    if (!node) return "no node-test runner";
    const sub0squad::CheckDirectory scratch;
    sub0squad::RunRequest req;
    req.kit = &sub0squad::builtinKit("web/app@1");
    req.ws.root = root;
    req.ws.scratch = scratch.path();
    req.perCheck = std::chrono::seconds(15);
    return node->faultText(node->check(req, std::vector<std::string>{rel}, false));
}
