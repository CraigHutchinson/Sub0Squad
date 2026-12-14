#pragma once
// The "cli-ladder" scenario's fixtures, shared by test_e2e and test_kit_parity: an adapter whose first engine has no quota and whose second runs the mock
// agent once the test releases it, and a ladder of the two. POSIX only (the adapter is a script).
#include "e2e.hpp"

#include <filesystem>
#include <fstream>
#include <iomanip>

namespace e2e {

struct LadderFixture
{
    std::filesystem::path adapter, ladder;
};

/// Write the adapter and the ladder into the squad's home. The successful engine waits for `<home>/release-adapter`.
inline LadderFixture writeLadderFixture(const Squad& sq)
{
    const std::string& exe = sq.exe();
    const auto adapter = sq.home() / "adapter";
    const auto ladder = sq.home() / "ladder.json";
    std::ofstream(ladder) << R"({"schema":"ladder-1","roles":{"default":[{"level":0,"name":"local","candidates":["empty","ready"],"maxTaskAttempts":1}]}})";
    std::ofstream(adapter) << R"(#!/usr/bin/env python3
import json, subprocess, sys, time
from pathlib import Path
if sys.argv[1] == 'probe':
    print(json.dumps(dict(schema='adapter-probe-1', vendor='fixture', ready=True, missingPrereqs=[], capabilities={})))
    sys.exit(0)
task = json.loads(Path(sys.argv[3]).read_text())
attempt = Path(task['artifactsDir'])
failed = task['model'] == 'empty'
if not failed:
    release = Path(__file__).with_name('release-adapter')
    deadline = time.monotonic() + 15
    while not release.exists() and time.monotonic() < deadline:
        time.sleep(0.02)
    if not release.exists():
        sys.exit('test never released the successful adapter')
    subprocess.run([)" << std::quoted(exe) << R"(, 'mock-agent', '--workflow-dir', str(attempt.parents[2]),
                    '--item', attempt.parent.name, '--tier', 'local', '--attempt', attempt.name.split('-')[-1],
                    '--delay-ms', '0'], cwd=attempt, check=True)
Path(sys.argv[5]).write_text(json.dumps(dict(schema='agent-outcome-1', status='failed' if failed else 'ok',
    failureClass='quota_exhausted' if failed else None, identity=dict(vendor='fixture', model=task['model']))))
sys.exit(int(failed))
)";
    std::filesystem::permissions(adapter, std::filesystem::perms::owner_exec, std::filesystem::perm_options::add);
    return {adapter, ladder};
}

}  // namespace e2e
