# Dependencies via CPM. During development the Sub0 libraries and Version.cmake follow their default branch (owner, 2026-12-01, and for Sub0Canvas too from
# 2026-12-02), so every fresh build verifies against the latest; a release pins tags. The Sub0 entries are NO_CACHE: CPM_SOURCE_CACHE would keep the first
# download of a branch for good (CI restores that cache between runs). Third-party code stays on an exact revision.
# For local development CPM honours CPM_<NAME>_SOURCE: when set, the package is taken from that directory and the pin is
# ignored (the Sub0 dev machine sets these for every checkout under the GitHub folder; see docs/dev/dev-setup.md).
# CPM prints "Using local source" when an override is in effect.
include_guard(GLOBAL)
include(${CMAKE_CURRENT_LIST_DIR}/get_cpm.cmake)

# Sub0Pipeline: C++23 DAG job scheduler (deferred completion, cancellation, remote sub-graphs). Remote sub-graphs stay OFF until milestone M1 needs them.
CPMAddPackage(NAME Sub0Pipeline
  GIT_REPOSITORY https://github.com/CraigHutchinson/Sub0Pipeline.git
  GIT_TAG main
  NO_CACHE TRUE
  OPTIONS "SUB0PIPELINE_BUILD_TESTING OFF" "SUB0PIPELINE_BUILD_EXAMPLES OFF" "SUB0PIPELINE_BUILD_BENCHMARKS OFF"
          "SUB0PIPELINE_BUILD_REMOTE OFF")

# Sub0Pub: typed publish/subscribe (v2.0.0-alpha, CI-tested, not field-tested).
CPMAddPackage(NAME Sub0Pub
  GIT_REPOSITORY https://github.com/CraigHutchinson/Sub0Pub.git
  GIT_TAG main
  NO_CACHE TRUE
  OPTIONS "SUB0PUB_BUILD_TESTING OFF" "SUB0PUB_BUILD_EXAMPLES OFF")

# Sub0Perf: the family's performance tooling (sub0perf: calibrated interleaved benchmark rounds, per-host baselines, the measuring
# lock, pre-push gate; CraigHutchinson/.github docs/PERFORMANCE.md). It moved out of Sub0Math (ADR 0004 in CraigHutchinson/.github).
CPMAddPackage(NAME Sub0Perf
  GIT_REPOSITORY https://github.com/CraigHutchinson/Sub0Perf.git
  GIT_TAG main
  NO_CACHE TRUE
  DOWNLOAD_ONLY YES)
# Off by default in this project: no git hooks installed and no benchmark run after every build; run the targets deliberately
# (cmake --build <dir> --target Sub0Squad_Bench_check) and enable the hooks only when ready (docs/dev/dev-setup.md).
set(SUB0PERF_ON_BUILD "OFF" CACHE STRING "")
set(SUB0PERF_GIT_HOOKS OFF CACHE BOOL "")
include("${Sub0Perf_SOURCE_DIR}/cmake/Sub0Perf.cmake")

# Sub0Platform: the operating-system layer of the Sub0 C++ projects (cpp/README.md there). It is the layer below Sub0Squad's kernel
# (docs/architecture/components.md): only it includes operating-system headers. Its own tests are off here.
CPMAddPackage(NAME Sub0Platform
  GIT_REPOSITORY https://github.com/CraigHutchinson/Sub0Platform.git
  GIT_TAG main
  NO_CACHE TRUE
  SOURCE_SUBDIR cpp
  OPTIONS "SUB0PLATFORM_BUILD_TESTS OFF" "SUB0PLATFORM_INSTALL OFF")

# simdjson 5.1.1 (Apache-2.0, released 2026-11-01): the one JSON library, as in Sub0Llm. Reads use the on-demand forward API;
# writes use simdjson::builder::string_builder (present since 5.x; Sub0Llm's notes still say "parse only", which is stale for 5.x).
# Keep simdjson types out of public headers (docs/core/decisions.md).
CPMAddPackage(NAME simdjson
  GIT_REPOSITORY https://github.com/simdjson/simdjson.git
  GIT_TAG 40a686ab89dc5ee58ec10d0514dd5c99abbc472b
  OPTIONS "SIMDJSON_DEVELOPER_MODE OFF")

# Sub0Canvas: the canvas tooling (folded views, edits, the revisioned canvas, stable block ids and layers; Sub0Canvas docs/INTEGRATION.md), split out of this
# repository on 2026-11-17 so it can serve other consumers. Sub0Squad is its first. Turn control and the reply applier live there; changes to that code are made there first
# (test_blocks' recorded replies exercise it, so they run against every new revision). It reuses the simdjson target above.
CPMAddPackage(NAME Sub0Canvas
  GIT_REPOSITORY https://github.com/CraigHutchinson/Sub0Canvas.git
  GIT_TAG main
  NO_CACHE TRUE
  OPTIONS "SUB0CANVAS_BUILD_TESTING OFF" "SUB0CANVAS_BUILD_CLI ON")

# Version.cmake (BareCpper org, same author): git describe -> version fields and a generated header, refreshed every configure.
# Provides version::version and Version.hpp: sub0squad::version::version_sha / version_full (…-dirty when the tree has changes).
set(VERSION_OUT_DIR "${CMAKE_BINARY_DIR}/generated/sub0squad")
set(VERSION_FALLBACK "0.0.0")
set(VERSION_H_FILENAME "Version.hpp")
set(VERSION_NAMESPACE "sub0squad::version")
# Version.cmake reads `describe --tags` and writes an empty header when the nearest tag is not a semantic version (the milestone tag `parked-v1`
# broke every build: docs/proving/interventions.md row 37). It is given a wrapper that describes only v<major>.<minor> tags, at configure time and in its
# build-time regeneration; with no such tag it falls back to 0.0.0-<commit count>-g<hash>.
# The package is fetched with plain git and only then added with the wrapper: FetchContent's own git calls must not go through it, because cmd.exe
# eats the `^` of `git rev-parse HEAD^0` and a fresh clone (an empty CPM cache, as in CI) fails on Windows.
CPMAddPackage(NAME Version.cmake
  GIT_REPOSITORY https://github.com/BareCpper/Version.cmake.git
  GIT_TAG master
  DOWNLOAD_ONLY YES)
if(CMAKE_HOST_WIN32)
  set(GIT_EXECUTABLE "${CMAKE_CURRENT_LIST_DIR}/git-semver.cmd")   # CMake cannot run a shell script on Windows
else()
  set(GIT_EXECUTABLE "${CMAKE_CURRENT_LIST_DIR}/git-semver.sh")
endif()
add_subdirectory(${Version.cmake_SOURCE_DIR} ${CMAKE_BINARY_DIR}/_deps/version.cmake-build)
unset(GIT_EXECUTABLE)
if(NOT VERSION_SET)
  message(FATAL_ERROR "Version.cmake could not derive a version (see the 'Git Describe' lines above): the generated Version.hpp would not compile")
endif()
