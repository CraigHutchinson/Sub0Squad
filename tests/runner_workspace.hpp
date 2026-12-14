#pragma once
// A tiny workspace made from a built-in kit, for the runner tests: the kit's own files and nothing else until the test puts more.
#include "check.hpp"
#include "sub0squad/runner.hpp"
#include "sub0squad/verdict.hpp"

#include <algorithm>
#include <string>
#include <vector>

struct KitWorkspace
{
    const sub0squad::KitManifest& kit;
    const sub0squad::IRunner* runner;
    std::filesystem::path root;

    KitWorkspace(const char* kitId, const char* tag) : kit(sub0squad::builtinKit(kitId)), runner(nullptr), root(makeTempDir(tag))
    {
        sub0squad::registerBuiltinRunners();
        runner = sub0squad::findRunner(kit.runner);
        if (!runner) { std::fprintf(stderr, "no runner %s\n", kit.runner.c_str()); std::exit(2); }
        for (const auto& f : kit.files) put(f.path, f.content);
    }
    KitWorkspace(const KitWorkspace&) = delete;
    KitWorkspace& operator=(const KitWorkspace&) = delete;
    ~KitWorkspace() { removeTree(root); }

    void put(const std::string& path, const std::string& text) const
    {
        std::filesystem::create_directories((root / path).parent_path());
        CHECK(sub0platform::writeFile(root / path, text).has_value());
    }
    [[nodiscard]] sub0squad::RunRequest request(std::vector<std::string> tests = {}) const
    {
        sub0squad::RunRequest req;
        req.kit = &kit;
        req.ws.root = root;
        req.tests = std::move(tests);
        req.deadline = sub0squad::Deadline{std::chrono::seconds(240)};
        return req;
    }
};

/// The verdict the judge gives a developer (or `role`) on a run of this kit.
inline sub0squad::Verdict judged(const KitWorkspace& ws, sub0squad::RunReport run, sub0squad::Role role = sub0squad::Role::developer)
{
    sub0squad::GateObservation seen;
    seen.item = "item";
    seen.role = role;
    seen.run = std::move(run);
    return sub0squad::judge(seen, ws.kit.judge);
}

inline const sub0squad::TestResult* testNamed(const sub0squad::RunReport& r, std::string_view name)
{
    const auto it = std::ranges::find(r.tests, name, &sub0squad::TestResult::name);
    return it == r.tests.end() ? nullptr : &*it;
}

/// probe() of the kit with nothing on PATH: every tool is `toolMissing`, and the environment is as before afterwards.
inline void checkProbe(const KitWorkspace& ws)
{
    CHECK(ws.runner->probe(ws.kit).empty());
    const std::string path = sub0platform::getEnvironment("PATH").value_or("");
    const auto cxx = sub0platform::getEnvironment("CXX");
    const auto empty = ws.root / "empty-path";
    std::filesystem::create_directories(empty);
    sub0platform::setEnvironment("PATH", empty.string());
    sub0platform::unsetEnvironment("CXX");
    const auto missing = ws.runner->probe(ws.kit);
    sub0platform::setEnvironment("PATH", path);
    if (cxx) sub0platform::setEnvironment("CXX", *cxx);
    CHECK(!missing.empty());
    for (const auto& d : missing)
        if (d.message.find("Chrome") == std::string::npos) CHECK(d.cls == sub0squad::FailureClass::toolMissing);
}
