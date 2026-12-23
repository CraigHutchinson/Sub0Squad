# Fails, loudly, when the build tree is not up to date: a link that failed, or a source edited and not rebuilt. Without it ctest runs the OLD binaries and
# passes (seen twice on 2026-12-01, when a running sub0squad.exe stopped the link). It is the test `build_current`, which every other test requires, and a
# script to call before anything else runs the binaries:
#     cmake -DBUILD_DIR=out/build/latest -P cmake/CheckBuildCurrent.cmake
# It builds nothing: Ninja's dry run says what a build would do. With another generator it says that nothing was checked.
if(NOT BUILD_DIR)
  message(FATAL_ERROR "CheckBuildCurrent: pass -DBUILD_DIR=<the build directory>")
endif()
if(NOT EXISTS "${BUILD_DIR}/CMakeCache.txt")
  message(FATAL_ERROR "CheckBuildCurrent: ${BUILD_DIR} is not a configured build directory")
endif()
load_cache("${BUILD_DIR}" READ_WITH_PREFIX cached_ CMAKE_GENERATOR CMAKE_MAKE_PROGRAM)
if(NOT cached_CMAKE_GENERATOR STREQUAL "Ninja")
  message(STATUS "BUILD FRESHNESS NOT CHECKED: only a Ninja build can be asked (this one is '${cached_CMAKE_GENERATOR}')")
  return()
endif()
execute_process(COMMAND "${cached_CMAKE_MAKE_PROGRAM}" -C "${BUILD_DIR}" -n OUTPUT_VARIABLE out ERROR_VARIABLE err RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "CheckBuildCurrent: ninja could not be asked (exit ${rc}):\n${out}${err}")
endif()
if(out MATCHES "ninja: no work to do")
  message(STATUS "the build is current: ${BUILD_DIR}")
  return()
endif()
# Version.cmake rewrites its header on every build, so a dry run always lists that step and, behind it, the program's own compile and link (a real build stops
# there when the header did not change). The list reads the same after an edit of sub0squad.cpp or a failed link, so when it is all that is left the file
# times decide: the program is no older than its object, and than every file that object was compiled from.
string(REGEX MATCHALL "\\[[0-9]+/[0-9]+\\] [^\r\n]*" steps "${out}")
list(FILTER steps EXCLUDE REGEX "Version\\.cmake: Generating")
# Sub0Canvas's toolchain gate (cmake/toolchain_gate.cmake there) is another step that runs on every build, so a dry run always lists it too.
list(FILTER steps EXCLUDE REGEX "toolchain_probe\\.cmake")
# So is Squad's own check that no sub0 library is stale (cmake/CheckDependencyVersions.cmake): it reads and builds nothing.
list(FILTER steps EXCLUDE REGEX "CheckDependencyVersions\\.cmake")
list(FILTER steps EXCLUDE REGEX "Building CXX object CMakeFiles/sub0squad\\.dir/src/sub0squad\\.cpp\\.o(bj)?$")
list(FILTER steps EXCLUDE REGEX "Linking CXX executable sub0squad(\\.exe)?$")
set(older "")
if(NOT steps)
  set(program "${BUILD_DIR}/sub0squad")
  set(object "CMakeFiles/sub0squad.dir/src/sub0squad.cpp.o")
  if(EXISTS "${program}.exe")
    string(APPEND program ".exe")
    string(APPEND object "bj")
  endif()
  execute_process(COMMAND "${cached_CMAKE_MAKE_PROGRAM}" -C "${BUILD_DIR}" -t deps "${object}" OUTPUT_VARIABLE deps RESULT_VARIABLE rc ERROR_QUIET)
  string(REGEX MATCHALL "\n    [^\r\n]+" inputs "${deps}")
  if(NOT rc EQUAL 0 OR NOT inputs OR NOT EXISTS "${program}")
    set(older "sub0squad: not built, or what it was built from is not recorded")
  endif()
  foreach(input "\n    ${object}" ${inputs})
    string(STRIP "${input}" input)
    get_filename_component(input "${input}" ABSOLUTE BASE_DIR "${BUILD_DIR}")
    # IS_NEWER_THAN is also true for equal times, so this is "the input is strictly newer than the program".
    if(NOT input MATCHES "/Version\\.hpp$" AND EXISTS "${input}" AND NOT "${program}" IS_NEWER_THAN "${input}")
      string(APPEND older "sub0squad is older than ${input}\n")
    endif()
  endforeach()
  if(NOT older)
    message(STATUS "the build is current: ${BUILD_DIR}")
    return()
  endif()
endif()
string(SUBSTRING "${older}${out}" 0 1500 first)
message(FATAL_ERROR
  "\n"
  "################################################################################\n"
  "#  STALE BUILD: the binaries are OLDER than the sources. Results from them     #\n"
  "#  say nothing about the code as it is now.                                    #\n"
  "################################################################################\n"
  "Build first, and READ the result (a failed link leaves the old program in place):\n"
  "    cmake --build ${BUILD_DIR}\n"
  "What a build would still do:\n${first}\n")
