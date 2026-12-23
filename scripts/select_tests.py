#!/usr/bin/env python3
"""The tests a change can affect: a map from changed files to tests, so that a change to documents or one test does not run every test.

  select_tests.py BUILD_DIR [--base REF]   the changed files are those of `git diff REF...HEAD` (default REF: origin/main) and of the working tree
  select_tests.py BUILD_DIR FILE...        the named files
  select_tests.py selftest

Prints `ctest` arguments: `-R ^(a|b)$`, or nothing when every test must run (and says why on standard error). Run as
`ctest --test-dir BUILD_DIR $(scripts/select_tests.py BUILD_DIR)`. It only ever prunes what it can show is unaffected: every test program is handed the
`sub0squad` binary, so a change to any source, header, build file, registry entry or shared test file runs everything."""
import json
import pathlib
import re
import subprocess
import sys

REPO = pathlib.Path(__file__).resolve().parent.parent
TEST_SOURCE = re.compile(r"^tests/(test_\w+)\.(?:cpp|js|py)$")


def select(files, tests):
    """`tests`: name to (command words, labels). The names to run, or None with the file that needs every test."""
    structure = {name for name, (_, labels) in tests.items() if "structure" in labels}
    chosen = set(structure)
    for path in files:
        if path.endswith(".md") and not path.startswith(("registry/", "tests/")):
            continue
        source = TEST_SOURCE.match(path)
        if source and source.group(1) in tests:
            chosen |= {source.group(1), "prompts_census_" + source.group(1)} & tests.keys()
            continue
        # A script or data file that only the tests naming it on their command line run.
        naming = {name for name, (command, _) in tests.items() if any(word.endswith("/" + path) for word in command)}
        if path.startswith(("validation/", "scripts/")) and naming:
            chosen |= naming
            continue
        return None, path
    return chosen, None


def configured(build):
    listed = json.loads(subprocess.run(["ctest", "--test-dir", build, "--show-only=json-v1"], capture_output=True, text=True, check=True).stdout)
    out = {}
    for test in listed["tests"]:
        labels = next((p["value"] for p in test.get("properties", []) if p["name"] == "LABELS"), [])
        out[test["name"]] = (test.get("command", []), labels)
    return out


def changed(base):
    def lines(*args):
        return subprocess.run(["git", "-C", str(REPO), *args], capture_output=True, text=True, check=True).stdout.split("\n")
    seen = lines("diff", "--name-only", f"{base}...HEAD") + lines("diff", "--name-only", "HEAD") + lines("ls-files", "--others", "--exclude-standard")
    return sorted({line for line in seen if line})


def selftest():
    tests = {"layering": (["cmake"], ["structure"]), "test_a": (["/b/test_a", "/b/sub0squad"], ["full"]),
             "prompts_census_test_a": (["cmake"], ["full"]), "test_report": (["python3", "-I", "/r/validation/report.py", "selftest"], ["full"])}
    assert select(["docs/x.md"], tests) == ({"layering"}, None)
    assert select(["tests/test_a.cpp"], tests) == ({"layering", "test_a", "prompts_census_test_a"}, None)
    assert select(["validation/report.py"], tests) == ({"layering", "test_report"}, None)
    assert select(["docs/x.md", "src/a.cpp"], tests) == (None, "src/a.cpp")
    assert select(["validation/unnamed.py"], tests)[0] is None
    assert select(["registry/prompts/a.md"], tests)[0] is None
    assert select(["tests/check.hpp"], tests)[0] is None
    print("select_tests selftest: ok")


def main(argv):
    if argv == ["selftest"]:
        selftest()
        return 0
    if not argv:
        print(__doc__, file=sys.stderr)
        return 2
    build, rest = argv[0], argv[1:]
    base = "origin/main"
    if rest[:1] == ["--base"] and len(rest) > 1:
        base, rest = rest[1], rest[2:]
    chosen, why = select(rest or changed(base), configured(build))
    if chosen is None:
        print(f"select_tests: every test ({why} can affect any of them)", file=sys.stderr)
        return 0
    print("-R ^(" + "|".join(sorted(chosen)) + ")$")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
