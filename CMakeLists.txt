cmake_minimum_required(VERSION 3.24)
# WORKING TITLE: the final sub0* name is pending (docs/core/decisions.md). Keep the name in this file, cmake/, src/ and README.md only.
project(Sub0Squad VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(cmake/dependencies.cmake)

# A stale sub0 library fails the configure and every build (cmake/CheckDependencyVersions.cmake): a copy left in a build directory once went on being
# compiled, and gated, for as long as nobody looked. The siblings stand beside the main checkout, also for a linked worktree.
execute_process(COMMAND git -C ${CMAKE_CURRENT_SOURCE_DIR} rev-parse --path-format=absolute --git-common-dir OUTPUT_VARIABLE SUB0SQUAD_GIT_DIR
                OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
set(SUB0SQUAD_BESIDE "")
if(SUB0SQUAD_GIT_DIR)
  cmake_path(GET SUB0SQUAD_GIT_DIR PARENT_PATH SUB0SQUAD_MAIN_CHECKOUT)
  cmake_path(GET SUB0SQUAD_MAIN_CHECKOUT PARENT_PATH SUB0SQUAD_BESIDE)
endif()
set(SUB0SQUAD_COMPILED "")
foreach(name Sub0Canvas Sub0Pipeline Sub0Platform Sub0Pub)
  if(CPM_PACKAGE_${name}_SOURCE_DIR)
    list(APPEND SUB0SQUAD_COMPILED "${name}=${CPM_PACKAGE_${name}_SOURCE_DIR}")
  endif()
endforeach()
list(JOIN SUB0SQUAD_COMPILED "|" SUB0SQUAD_COMPILED)
set(SUB0SQUAD_DEPENDENCY_CHECK ${CMAKE_COMMAND} "-DCOMPILED=${SUB0SQUAD_COMPILED}" "-DBESIDE=${SUB0SQUAD_BESIDE}"
    -DMINIMUMS=${CMAKE_CURRENT_SOURCE_DIR}/cmake/dependency_minimums.txt -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/CheckDependencyVersions.cmake)
execute_process(COMMAND ${SUB0SQUAD_DEPENDENCY_CHECK} COMMAND_ERROR_IS_FATAL ANY)
add_custom_target(dependency_versions ALL COMMAND ${SUB0SQUAD_DEPENDENCY_CHECK} VERBATIM)

find_package(Threads REQUIRED)

set(SUB0SQUAD_STRICT -Wall -Wextra -Werror)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  # clang is the strict reference compiler. GCC 15 adds two flow-based diagnostics that are not errors here, so GCC can still build (WSL has only GCC):
  # -Warray-bounds fires inside simdjson's json_escape.h after inlining (a false positive in third-party code that SYSTEM includes do not suppress), and
  # -Wformat-truncation fires on snprintf into small line-number buffers whose values cannot reach the width it assumes. Both stay visible as warnings.
  list(APPEND SUB0SQUAD_STRICT -Wno-error=array-bounds -Wno-error=format-truncation)
endif()

# One static library per component layer (docs/architecture/components.md), made from the same lists the include check reads (cmake/Layers.cmake) and linked in
# layer order: a layer links only the layers below it, so an upward CALL is an unresolved symbol exactly as an upward include fails the layering test.
include(cmake/Layers.cmake)
if(WIN32)
  set(SUB0SQUAD_OS win32)
else()
  set(SUB0SQUAD_OS posix)
endif()
# Sub0Platform (cmake/dependencies.cmake) is the layer below the lowest Squad layer: every Squad layer links it through the chain below.
set(SUB0SQUAD_LOWER Sub0Platform::sub0platform)
set(layerIndex 0)
foreach(layerName ${SUB0SQUAD_LAYER_NAMES})
  set(layerSources "")
  foreach(stem ${LAYER${layerIndex}})
    # sub0squad.cpp is main(): the composition root is the executable, not part of a library.
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/src/${stem}.cpp AND NOT stem STREQUAL "sub0squad")
      list(APPEND layerSources src/${stem}.cpp)
    endif()
    # A platform stem has a backend per operating system (docs/architecture/components.md): src/<stem>_posix.cpp or src/<stem>_win32.cpp.
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/src/${stem}_${SUB0SQUAD_OS}.cpp)
      list(APPEND layerSources src/${stem}_${SUB0SQUAD_OS}.cpp)
    endif()
  endforeach()
  set(lib sub0squad_${layerName})
  add_library(${lib} STATIC ${layerSources})
  target_include_directories(${lib} PUBLIC include PRIVATE src)
  target_compile_options(${lib} PRIVATE ${SUB0SQUAD_STRICT})
  target_link_libraries(${lib} PUBLIC ${SUB0SQUAD_LOWER} Threads::Threads PRIVATE simdjson::simdjson)
  # The link-direction proof: this layer with EVERY object forced in must link against only the layers below it. The `link_<layer>` tests run them.
  add_executable(link_${layerName} tests/link_main.cpp)
  target_link_libraries(link_${layerName} PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,${lib}>" simdjson::simdjson)
  list(APPEND SUB0SQUAD_LINK_PROOFS link_${layerName})
  set(SUB0SQUAD_LOWER ${lib})
  math(EXPR layerIndex "${layerIndex} + 1")
endforeach()
# The canvas tooling is the Sub0Canvas library (cmake/dependencies.cmake); the domain layer's forwarding headers (outline, edits, canvas, doc_layers) and its turn_control name it.
target_link_libraries(sub0squad_domain PUBLIC sub0canvas::sub0canvas)
# The daemon's job graph and typed events are the Sub0 libraries; only the orchestration layer uses them.
target_link_libraries(sub0squad_orchestration PUBLIC Sub0Pipeline::Sub0Pipeline Sub0Pipeline::Priority Sub0Pub::Sub0Pub)
# The front door viewer shell (F1): Sub0Canvas UI assets plus Squad's extension manifest and bootstrapper, compiled in as strings.
set(SUB0SQUAD_PORTAL_WEB ${CMAKE_CURRENT_BINARY_DIR}/portal_web.cpp)
set(SUB0SQUAD_VIEWER_DEPENDS
  "${Sub0Canvas_SOURCE_DIR}/index.html"
  "${Sub0Canvas_SOURCE_DIR}/src/styles.css"
  "${Sub0Canvas_SOURCE_DIR}/src/local-session.js"
  "${Sub0Canvas_SOURCE_DIR}/src/model.js"
  "${Sub0Canvas_SOURCE_DIR}/src/block-reference.js"
  "${Sub0Canvas_SOURCE_DIR}/src/fold-model.js"
  "${Sub0Canvas_SOURCE_DIR}/src/commands.js"
  "${Sub0Canvas_SOURCE_DIR}/src/markdown.js"
  "${Sub0Canvas_SOURCE_DIR}/fixtures/demo.js"
  "${Sub0Canvas_SOURCE_DIR}/src/provider.js"
  "${Sub0Canvas_SOURCE_DIR}/src/extensions.js"
  "${Sub0Canvas_SOURCE_DIR}/src/graph.js"
  "${Sub0Canvas_SOURCE_DIR}/src/view.js"
  "${CMAKE_CURRENT_SOURCE_DIR}/web/squad-boot.js"
  "${CMAKE_CURRENT_SOURCE_DIR}/web/squad-extension.json"
  "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedText.cmake")
add_custom_command(OUTPUT ${SUB0SQUAD_PORTAL_WEB}
  COMMAND ${CMAKE_COMMAND} -DOUT=${SUB0SQUAD_PORTAL_WEB} -DNAMESPACE=sub0squad::portalweb
          "-DFILES=kIndexHtml=${Sub0Canvas_SOURCE_DIR}/index.html|kStylesCss=${Sub0Canvas_SOURCE_DIR}/src/styles.css|kLocalSessionJs=${Sub0Canvas_SOURCE_DIR}/src/local-session.js|kModelJs=${Sub0Canvas_SOURCE_DIR}/src/model.js|kBlockReferenceJs=${Sub0Canvas_SOURCE_DIR}/src/block-reference.js|kFoldModelJs=${Sub0Canvas_SOURCE_DIR}/src/fold-model.js|kCommandsJs=${Sub0Canvas_SOURCE_DIR}/src/commands.js|kMarkdownJs=${Sub0Canvas_SOURCE_DIR}/src/markdown.js|kDemoJs=${Sub0Canvas_SOURCE_DIR}/fixtures/demo.js|kProviderJs=${Sub0Canvas_SOURCE_DIR}/src/provider.js|kExtensionsJs=${Sub0Canvas_SOURCE_DIR}/src/extensions.js|kGraphJs=${Sub0Canvas_SOURCE_DIR}/src/graph.js|kViewJs=${Sub0Canvas_SOURCE_DIR}/src/view.js|kSquadBootJs=${CMAKE_CURRENT_SOURCE_DIR}/web/squad-boot.js|kSquadExtensionJson=${CMAKE_CURRENT_SOURCE_DIR}/web/squad-extension.json"
          -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedText.cmake
  DEPENDS ${SUB0SQUAD_VIEWER_DEPENDS}
  COMMENT "Embedding the Sub0Canvas viewer shell and Squad extension"
  VERBATIM)
target_sources(sub0squad_presentation PRIVATE ${SUB0SQUAD_PORTAL_WEB})

# The kits, their shared parts, fixtures and process-2 files (registry/kits, registry/parts, registry/fixtures, registry/findings, registry/processes/*@2.json) compiled in as bytes: one binary, no files to install (include/sub0squad/registry_files.hpp).
# The list of files is an input of its own, so adding or removing one regenerates the source. NOT by CONFIGURE_DEPENDS: that makes every `ninja -n`
# stop at "Re-running CMake", which blinds the build_current test. Each directory is a configure input instead: its time changes when a file is added or
# removed in it, and only then is CMake run again.
file(GLOB_RECURSE SUB0SQUAD_REGISTRY_ENTRIES LIST_DIRECTORIES true
  "${CMAKE_CURRENT_SOURCE_DIR}/registry/kits/*" "${CMAKE_CURRENT_SOURCE_DIR}/registry/parts/*" "${CMAKE_CURRENT_SOURCE_DIR}/registry/fixtures/*"
  "${CMAKE_CURRENT_SOURCE_DIR}/registry/prompts/*" "${CMAKE_CURRENT_SOURCE_DIR}/registry/findings/*")
# Only the process-2 files: the process-1 files beside them are checked against the code that builds them and leave with it (loop-core.md step 9).
file(GLOB SUB0SQUAD_PROCESS_FILES "${CMAKE_CURRENT_SOURCE_DIR}/registry/processes/*@2.json")
set(SUB0SQUAD_REGISTRY_FILES ${SUB0SQUAD_PROCESS_FILES} "${CMAKE_CURRENT_SOURCE_DIR}/registry/mends.json" "${CMAKE_CURRENT_SOURCE_DIR}/registry/diagnostics.json")
set(SUB0SQUAD_REGISTRY_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/registry/kits" "${CMAKE_CURRENT_SOURCE_DIR}/registry/parts" "${CMAKE_CURRENT_SOURCE_DIR}/registry/fixtures" "${CMAKE_CURRENT_SOURCE_DIR}/registry/processes" "${CMAKE_CURRENT_SOURCE_DIR}/registry/prompts" "${CMAKE_CURRENT_SOURCE_DIR}/registry/findings")
foreach(entry ${SUB0SQUAD_REGISTRY_ENTRIES})
  if(IS_DIRECTORY "${entry}")
    list(APPEND SUB0SQUAD_REGISTRY_DIRS "${entry}")
  else()
    list(APPEND SUB0SQUAD_REGISTRY_FILES "${entry}")
  endif()
endforeach()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${SUB0SQUAD_REGISTRY_DIRS})
set(SUB0SQUAD_REGISTRY_LIST ${CMAKE_CURRENT_BINARY_DIR}/registry-files.txt)
file(CONFIGURE OUTPUT ${SUB0SQUAD_REGISTRY_LIST} CONTENT "@SUB0SQUAD_REGISTRY_FILES@\n" @ONLY)
set(SUB0SQUAD_KIT_BUILTIN ${CMAKE_CURRENT_BINARY_DIR}/kit_builtin.cpp)
add_custom_command(OUTPUT ${SUB0SQUAD_KIT_BUILTIN}
  COMMAND ${CMAKE_COMMAND} -DOUT=${SUB0SQUAD_KIT_BUILTIN} -DROOT=${CMAKE_CURRENT_SOURCE_DIR}/registry -DLIST=${SUB0SQUAD_REGISTRY_LIST}
          -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedTree.cmake
  DEPENDS ${SUB0SQUAD_REGISTRY_FILES} ${SUB0SQUAD_REGISTRY_LIST} ${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedTree.cmake
  COMMENT "Embedding the kit, fixture and process registry"
  VERBATIM)
target_sources(sub0squad_domain PRIVATE ${SUB0SQUAD_KIT_BUILTIN})

add_executable(sub0squad src/sub0squad.cpp)
# Without a UTF-8 code page a Windows request with a character outside the system's one (a dash, an accent) reaches the daemon as invalid UTF-8 and is refused.
if(MINGW)
  enable_language(RC)
  target_sources(sub0squad PRIVATE src/utf8.rc)
  set_source_files_properties(src/utf8.rc PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/utf8.manifest")
  # The compiler links a default manifest of its own and two cannot be merged: this program finds an EMPTY default-manifest.o first (-B).
  set(SUB0SQUAD_NOMANIFEST "${CMAKE_CURRENT_BINARY_DIR}/nomanifest")
  file(CONFIGURE OUTPUT "${SUB0SQUAD_NOMANIFEST}/empty.c" CONTENT "")
  add_custom_command(OUTPUT "${SUB0SQUAD_NOMANIFEST}/default-manifest.o"
    COMMAND ${CMAKE_CXX_COMPILER} -x c -c "${SUB0SQUAD_NOMANIFEST}/empty.c" -o "${SUB0SQUAD_NOMANIFEST}/default-manifest.o" VERBATIM)
  add_custom_target(sub0squad_nomanifest DEPENDS "${SUB0SQUAD_NOMANIFEST}/default-manifest.o")
  add_dependencies(sub0squad sub0squad_nomanifest)
  target_link_options(sub0squad PRIVATE "-B${SUB0SQUAD_NOMANIFEST}/")
elseif(MSVC)
  target_sources(sub0squad PRIVATE src/utf8.manifest)
endif()
target_include_directories(sub0squad PRIVATE src)
target_link_libraries(sub0squad PRIVATE version::version)
target_compile_options(sub0squad PRIVATE ${SUB0SQUAD_STRICT})
target_link_libraries(sub0squad PRIVATE sub0squad_presentation simdjson::simdjson)

enable_testing()
add_test(NAME dependency_selftest COMMAND sub0squad --selftest)
add_test(NAME test_dependency_versions COMMAND ${CMAKE_COMMAND} -DSCRIPT=${CMAKE_SOURCE_DIR}/cmake/CheckDependencyVersions.cmake
         -DWORK=${CMAKE_BINARY_DIR}/test-tmp/dependency-versions -P ${CMAKE_SOURCE_DIR}/tests/dependency_versions_test.cmake)
add_test(NAME layering COMMAND ${CMAKE_COMMAND} -DSRC_DIR=${CMAKE_SOURCE_DIR} -P ${CMAKE_SOURCE_DIR}/cmake/CheckLayers.cmake)
foreach(proof ${SUB0SQUAD_LINK_PROOFS})
  add_test(NAME ${proof} COMMAND ${proof})
endforeach()
add_test(NAME test_reporting COMMAND ${CMAKE_COMMAND} -DSRC_DIR=${CMAKE_SOURCE_DIR} -P ${CMAKE_SOURCE_DIR}/cmake/CheckTests.cmake)
# The portal page's script, rendered against a recorded state with no browser. It needs node; without it the test is registered as DISABLED so the
# report says it did not run (it is never silently absent). test_portal checks the embedded page itself and always runs.
find_program(SUB0SQUAD_NODE NAMES node nodejs)
add_test(NAME test_portal_page COMMAND ${SUB0SQUAD_NODE} ${CMAKE_SOURCE_DIR}/tests/portal_page_test.js ${Sub0Canvas_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/web/squad-extension.json ${CMAKE_SOURCE_DIR}/web/squad-boot.js)
if(NOT SUB0SQUAD_NODE)
  set_tests_properties(test_portal_page PROPERTIES DISABLED TRUE)
  message(STATUS "node was not found: test_portal_page is disabled (the portal page script is not rendered by any test on this machine)")
endif()

function(sub0squad_add_test name layer)
  # A test links the HIGHEST layer it needs (and so every layer below it), never the whole program: a test of the kernel cannot reach the daemon.
  # Tests that exercise the multi-call binary receive its path as argv[1].
  add_executable(${name} tests/${name}.cpp)
  target_compile_options(${name} PRIVATE ${SUB0SQUAD_STRICT} -g)   # line numbers when a test crashes
  target_include_directories(${name} PRIVATE tests)
  target_link_libraries(${name} PRIVATE sub0squad_${layer} simdjson::simdjson ${ARGN})
  add_test(NAME ${name} COMMAND ${name} $<TARGET_FILE:sub0squad>)
  add_dependencies(${name} sub0squad)
endfunction()

sub0squad_add_test(test_portal presentation)
sub0squad_add_test(test_wizard presentation)
target_include_directories(test_wizard PRIVATE src)
set_tests_properties(test_wizard PROPERTIES TIMEOUT 600)
target_include_directories(test_portal PRIVATE src)
sub0squad_add_test(test_job_spec kernel)
sub0squad_add_test(test_layout kernel)
sub0squad_add_test(test_journal kernel)
sub0squad_add_test(test_job_store kernel)
sub0squad_add_test(test_failure_class domain)
# The kit core (docs/architecture/kit-core.md): the manifest, catalogue and fixtures (test_kit), the one TAP parser and the judge (pure).
sub0squad_add_test(test_kit harnesses)
target_compile_definitions(test_kit PRIVATE SUB0SQUAD_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
# The kit core's gate, integrator and plan-3, and what the engine does with a verdict: it starts python3, the C++ toolchain and the program.
sub0squad_add_test(test_kit_gate harnesses)
set_tests_properties(test_kit_gate PROPERTIES TIMEOUT 600)
sub0squad_add_test(test_judge domain)
target_compile_definitions(test_judge PRIVATE SUB0SQUAD_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
# The runners on tiny workspaces made from the built-in kits: they start node, the C++ toolchain and python3; and the drive of a window, which needs Qt 6 (without it
# only what needs none is tested, and the test says so).
foreach(t test_runner_node test_runner_ctest test_runner_unittest test_window_drive)
  sub0squad_add_test(${t} harnesses)
  set_tests_properties(${t} PROPERTIES TIMEOUT 600)
endforeach()
# runTree, Deadline and hostTool. The process trees it ends are made by a program of its own: a test never runs itself (status.md section 6).
add_executable(kit_process_child tests/kit_process_child.cpp)
target_compile_options(kit_process_child PRIVATE ${SUB0SQUAD_STRICT})
target_link_libraries(kit_process_child PRIVATE Sub0Platform::sub0platform)
add_executable(test_kit_process tests/test_kit_process.cpp)
target_compile_options(test_kit_process PRIVATE ${SUB0SQUAD_STRICT} -g)
target_include_directories(test_kit_process PRIVATE tests)
target_link_libraries(test_kit_process PRIVATE sub0squad_harnesses simdjson::simdjson)
add_test(NAME test_kit_process COMMAND test_kit_process $<TARGET_FILE:kit_process_child>)
add_dependencies(test_kit_process kit_process_child)
set_tests_properties(test_kit_process PROPERTIES TIMEOUT 300)
sub0squad_add_test(test_engine_ladder domain)
sub0squad_add_test(test_engine_health domain)
sub0squad_add_test(test_predicate domain)
# The topic test (GW10): the squad's code names no project of its own; the allowlist only shrinks.
sub0squad_add_test(test_coverage domain)
sub0squad_add_test(test_run_store domain)
sub0squad_add_test(test_record_check domain)
sub0squad_add_test(test_run_document presentation)
set_tests_properties(test_run_document PROPERTIES TIMEOUT 120)
sub0squad_add_test(test_topic domain)
target_compile_definitions(test_topic PRIVATE SUB0SQUAD_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
sub0squad_add_test(test_mends domain)
target_compile_definitions(test_mends PRIVATE SUB0SQUAD_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
sub0squad_add_test(test_mends_harness harnesses)
sub0squad_add_test(test_fork_text agents)
target_compile_definitions(test_fork_text PRIVATE SUB0SQUAD_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
sub0squad_add_test(test_cli_backend agents)
target_compile_definitions(test_cli_backend PRIVATE SUB0SQUAD_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
# process-2 (loop-core.md step 1): the built-in files, the format's refusals, the moves.
sub0squad_add_test(test_loop_process domain)
target_compile_definitions(test_loop_process PRIVATE SUB0SQUAD_REGISTRY_DIR="${CMAKE_CURRENT_SOURCE_DIR}/registry")
# Nodes, contracts, budgets, termination and the role records (loop-core.md step 2): pure.
sub0squad_add_test(test_nodes domain)
# Findings (docs/architecture/findings.md): the core over every registered type, and the replay of recorded runs against the hand grouping beside them.
sub0squad_add_test(test_findings domain)
sub0squad_add_test(test_finding_desk domain)
sub0squad_add_test(test_finding_replay domain)
target_compile_definitions(test_finding_replay PRIVATE SUB0SQUAD_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
sub0squad_add_test(test_clarify domain)
sub0squad_add_test(test_stance domain)
sub0squad_add_test(test_design domain)
target_compile_definitions(test_design PRIVATE SUB0SQUAD_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
set_tests_properties(test_clarify PROPERTIES TIMEOUT 600)
# The domain layer's tests, one program per unit; the three engine programs share tests/workflow_sim.hpp and the golden action logs in tests/data/actions.
sub0squad_add_test(test_plan harnesses)
sub0squad_add_test(test_policy harnesses)
sub0squad_add_test(test_ladder_failover harnesses)
sub0squad_add_test(test_qa domain)
foreach(t test_workflow test_workflow_outcomes test_workflow_checkpoints test_workflow_stages test_workflow_mends)
  sub0squad_add_test(${t} harnesses)
  target_compile_definitions(${t} PRIVATE SUB0SQUAD_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
endforeach()
# The loop engine's own scenarios (loop-core.md 12): the Sim over a journal in memory, scripted reviews written as the tools write them.
sub0squad_add_test(test_loop_engine harnesses)
target_compile_definitions(test_loop_engine PRIVATE SUB0SQUAD_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
# A check is on trial until some draft passes it (referee.hpp): the first gate failures of recorded runs, with scripted rulings.
sub0squad_add_test(test_work_findings agents)
target_compile_definitions(test_work_findings PRIVATE SUB0SQUAD_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
sub0squad_add_test(test_trial agents)
target_compile_definitions(test_trial PRIVATE SUB0SQUAD_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
# The loop core through a real daemon (loop-core.md 12.7, 12.11, B1): crash and resume at stage grain, a lost job, a budget read from a rebuilt ledger.
sub0squad_add_test(test_loop_cases agents)
target_compile_definitions(test_loop_cases PRIVATE SUB0SQUAD_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
set_tests_properties(test_loop_cases PROPERTIES TIMEOUT 1200)
sub0squad_add_test(test_backbone harnesses)
set_tests_properties(test_backbone PROPERTIES TIMEOUT 120)
sub0squad_add_test(test_host_guard kernel)
sub0squad_add_test(test_footprint kernel)
sub0squad_add_test(test_platforms harnesses)
target_compile_definitions(test_platforms PRIVATE SUB0SQUAD_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
set_tests_properties(test_platforms PROPERTIES TIMEOUT 300)
sub0squad_add_test(test_stream domain)
set_tests_properties(test_stream PROPERTIES TIMEOUT 60)
sub0squad_add_test(test_reviewer agents)
sub0squad_add_test(test_validator agents)
set_tests_properties(test_validator PROPERTIES TIMEOUT 300)
sub0squad_add_test(test_window_validator agents)
set_tests_properties(test_window_validator PROPERTIES TIMEOUT 600)
sub0squad_add_test(test_harness_diagnostics agents)
target_include_directories(test_harness_diagnostics PRIVATE src)
sub0squad_add_test(test_last_verdict agents)
set_tests_properties(test_last_verdict PROPERTIES TIMEOUT 300)
sub0squad_add_test(test_agent agents)
target_compile_definitions(test_agent PRIVATE SUB0SQUAD_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
sub0squad_add_test(test_ladder agents)
target_compile_definitions(test_ladder PRIVATE SUB0SQUAD_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}" SUB0SQUAD_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
set_tests_properties(test_ladder PROPERTIES TIMEOUT 900)
sub0squad_add_test(test_planner agents)
sub0squad_add_test(test_module_planner agents)
set_tests_properties(test_module_planner PROPERTIES TIMEOUT 300)
target_compile_definitions(test_planner PRIVATE SUB0SQUAD_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
set_tests_properties(test_planner PROPERTIES TIMEOUT 300)
# Every prompt the daemon builds, rendered over a matrix and compared with the files under tests/data/prompts/census (docs/architecture/prompt-sources.md).
sub0squad_add_test(test_prompts domain)
sub0squad_add_test(test_prompts_census agents)
target_include_directories(test_prompts_census PRIVATE src)
target_compile_definitions(test_prompts_census PRIVATE SUB0SQUAD_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data" SUB0SQUAD_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
# What the executors send to a fake engine, over the scenarios of the tests that already run them: every distinct message, compared with the census.
foreach(t test_agent test_canvas_agent test_fork test_planner test_module_planner test_reviewer)
  set(census_roles "")
  if(t STREQUAL "test_fork")
    set(census_roles system)   # the user turns of concurrent sections depend on which sibling was written first
  endif()
  add_test(NAME prompts_census_${t} COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:${t}> -DSUB0=$<TARGET_FILE:sub0squad> -DNAME=${t} -DROLES=${census_roles}
           -DCENSUS_DIR=${CMAKE_CURRENT_SOURCE_DIR}/tests/data/prompts/census -DWORK=${CMAKE_CURRENT_BINARY_DIR}/census -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/CheckCensus.cmake)
  set_tests_properties(prompts_census_${t} PROPERTIES TIMEOUT 900)
endforeach()
sub0squad_add_test(test_view agents)
sub0squad_add_test(test_context_scope agents)
sub0squad_add_test(test_context_desk agents)
target_include_directories(test_context_desk PRIVATE src)
target_include_directories(test_view PRIVATE src)
# What an engine profile makes of a kept review request, without a model (validation/plan_bench): a tool, run by its test on the kept case.
add_executable(review_parts validation/plan_bench/review_parts.cpp)
target_compile_options(review_parts PRIVATE ${SUB0SQUAD_STRICT})
target_include_directories(review_parts PRIVATE src)
target_link_libraries(review_parts PRIVATE sub0squad_agents simdjson::simdjson)
add_test(NAME review_parts COMMAND review_parts ${CMAKE_CURRENT_SOURCE_DIR}/validation/plan_bench/review/combat-1.input.txt
         "plan=http://127.0.0.1:1/v1,model=claude-haiku-5-5,ctx=200000,step=60000,cpt=2.6")
set_tests_properties(review_parts PROPERTIES PASS_REGULAR_EXPRESSION "cards part 3" FAIL_REGULAR_EXPRESSION "over the price step")
sub0squad_add_test(test_canvas_agent agents)
set_tests_properties(test_canvas_agent PROPERTIES TIMEOUT 300)
sub0squad_add_test(test_fork agents)
set_tests_properties(test_fork PROPERTIES TIMEOUT 300)
add_executable(test_blocks tests/test_blocks.cpp)
target_compile_options(test_blocks PRIVATE ${SUB0SQUAD_STRICT})
target_include_directories(test_blocks PRIVATE tests)
target_link_libraries(test_blocks PRIVATE sub0squad_agents simdjson::simdjson)
set(SUB0SQUAD_REPLY_FIXTURES "${Sub0Canvas_SOURCE_DIR}/fixtures/replies")
set_source_files_properties(src/blocks.cpp PROPERTIES
  COMPILE_DEFINITIONS "SUB0SQUAD_REPLY_FIXTURES=\"${SUB0SQUAD_REPLY_FIXTURES}\"")
add_test(NAME test_blocks COMMAND test_blocks $<TARGET_FILE:sub0squad> "${SUB0SQUAD_REPLY_FIXTURES}")
add_dependencies(test_blocks sub0squad)
set_tests_properties(test_blocks PROPERTIES TIMEOUT 300)
set_tests_properties(test_agent PROPERTIES TIMEOUT 300)
sub0squad_add_test(test_scenarios agents)
set_tests_properties(test_scenarios PROPERTIES TIMEOUT 600)
# The scripted ways a gate ends on every platform, and each platform's planted defect through the daemon.
add_executable(test_kit_cases tests/test_kit_cases.cpp)
target_compile_options(test_kit_cases PRIVATE ${SUB0SQUAD_STRICT} -g)
target_include_directories(test_kit_cases PRIVATE tests)
target_link_libraries(test_kit_cases PRIVATE sub0squad_agents Sub0Platform::sub0platform simdjson::simdjson)
add_test(NAME test_kit_cases COMMAND test_kit_cases $<TARGET_FILE:sub0squad>)
add_dependencies(test_kit_cases sub0squad)
target_compile_definitions(test_kit_cases PRIVATE SUB0SQUAD_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
set_tests_properties(test_kit_cases PROPERTIES TIMEOUT 900)
sub0squad_add_test(test_project harnesses)
target_compile_definitions(test_project PRIVATE SUB0SQUAD_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
add_executable(test_readme tests/test_readme.cpp)
target_compile_options(test_readme PRIVATE ${SUB0SQUAD_STRICT})
target_include_directories(test_readme PRIVATE tests)
target_link_libraries(test_readme PRIVATE Sub0Platform::sub0platform)   # its runner
add_test(NAME test_readme COMMAND test_readme $<TARGET_FILE:sub0squad> ${CMAKE_CURRENT_SOURCE_DIR}/README.md ${CMAKE_BINARY_DIR}/readme-home.txt)
add_dependencies(test_readme sub0squad)
set_tests_properties(test_readme PROPERTIES TIMEOUT 900 FIXTURES_SETUP readme_run)
set_tests_properties(test_project PROPERTIES TIMEOUT 600)
sub0squad_add_test(test_archive kernel)
sub0squad_add_test(test_executors agents)
sub0squad_add_test(test_heal agents)
set_tests_properties(test_heal PROPERTIES TIMEOUT 1200)
sub0squad_add_test(test_nearpass agents)
sub0squad_add_test(test_thrash agents)
set_tests_properties(test_thrash PROPERTIES TIMEOUT 1800)
set_tests_properties(test_nearpass PROPERTIES TIMEOUT 1800)
set_tests_properties(test_executors PROPERTIES TIMEOUT 900)
# One file, several writers: the smoke rungs S0 to S4 with scripted workers through the real daemon.
sub0squad_add_test(test_single_file agents)
target_compile_definitions(test_single_file PRIVATE SUB0SQUAD_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
set_tests_properties(test_single_file PROPERTIES TIMEOUT 600)
sub0squad_add_test(test_e2e kernel)
set_tests_properties(test_e2e PROPERTIES TIMEOUT 300)
sub0squad_add_test(test_idle kernel)
set_tests_properties(test_idle PROPERTIES TIMEOUT 120)
sub0squad_add_test(test_shim runtime)
add_executable(test_adapter tests/test_adapter.cpp)
target_compile_options(test_adapter PRIVATE ${SUB0SQUAD_STRICT})
target_include_directories(test_adapter PRIVATE tests)
target_link_libraries(test_adapter PRIVATE sub0squad_kernel simdjson::simdjson)
add_test(NAME test_adapter COMMAND test_adapter ${CMAKE_CURRENT_SOURCE_DIR}/tests/data/optimization-run-1-stalled.json)
set_tests_properties(test_shim PROPERTIES TIMEOUT 120)

# The M0 probe forks so a crash or a hang is an answer; it answered on Linux and stays a POSIX-only record (docs/architecture/components.md).
if(NOT WIN32)
  add_executable(m0_graph_growth tests/m0_graph_growth.cpp)
  target_compile_options(m0_graph_growth PRIVATE ${SUB0SQUAD_STRICT})
  target_link_libraries(m0_graph_growth PRIVATE Sub0Pipeline::Sub0Pipeline Sub0Pipeline::Priority Threads::Threads)
  add_test(NAME m0_graph_growth COMMAND m0_graph_growth)
endif()

# Codified CLI docs/links check + Antigravity Sub0Canvas agent workflow and concurrency sandboxes (docs/proving/block-proving-grounds.md).
find_package(Python3 COMPONENTS Interpreter QUIET)
add_test(NAME test_dom_stub COMMAND ${SUB0SQUAD_NODE} ${CMAKE_SOURCE_DIR}/tests/dom_stub_browser_rules.mjs)
set_tests_properties(test_dom_stub PROPERTIES TIMEOUT 30)
add_test(NAME test_kit_lint COMMAND ${SUB0SQUAD_NODE} --test ${CMAKE_SOURCE_DIR}/tests/kit_lint.mjs)
set_tests_properties(test_kit_lint PROPERTIES TIMEOUT 30)
add_test(NAME test_serve_static COMMAND ${SUB0SQUAD_NODE} ${CMAKE_SOURCE_DIR}/tests/serve_static.mjs)
set_tests_properties(test_serve_static PROPERTIES TIMEOUT 30)
add_test(NAME test_browser_keys COMMAND ${SUB0SQUAD_NODE} ${CMAKE_SOURCE_DIR}/tests/browser_keys.mjs)
set_tests_properties(test_browser_keys PROPERTIES TIMEOUT 120)
# The portal's inbox in real Chrome: a request's detail and its options as buttons that send their resolution (web/squad-boot.js).
add_test(NAME test_portal_inbox_browser COMMAND ${SUB0SQUAD_NODE} ${CMAKE_SOURCE_DIR}/tests/portal_inbox_browser.mjs ${CMAKE_SOURCE_DIR})
set_tests_properties(test_portal_inbox_browser PROPERTIES TIMEOUT 120)
add_test(NAME test_measure COMMAND ${SUB0SQUAD_NODE} ${CMAKE_SOURCE_DIR}/tests/measure_analysis.mjs)
set_tests_properties(test_measure PROPERTIES TIMEOUT 30)
# Chrome can push the daemon over its thread admission threshold for the entire
# failover observation window. Preserve the deadline and the host guard.
set_tests_properties(test_e2e test_browser_keys test_portal_inbox_browser test_measure
                     PROPERTIES RESOURCE_LOCK browser_threads)
if(Python3_Interpreter_FOUND)
  add_test(NAME test_part COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_part.py $<TARGET_FILE:sub0squad>)
  set_tests_properties(test_part PROPERTIES TIMEOUT 180)
  add_test(NAME test_part_workflow COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_part_workflow.py $<TARGET_FILE:sub0squad>)
  # This fixture starts its own daemon and Chrome. Avoid simultaneous browser suites exhausting the host thread budget.
  set_tests_properties(test_part_workflow PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE)
  add_test(NAME test_part_development COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_part_development.py $<TARGET_FILE:sub0squad>)
  set_tests_properties(test_part_development PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
  if(UNIX)
    add_test(NAME test_hosted_parts COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_hosted_parts.py $<TARGET_FILE:sub0squad>)
    set_tests_properties(test_hosted_parts PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE)
  endif()
  add_test(NAME test_cli_docs COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/validation/antigravity_sandbox/check_cli_docs.py)
  set_tests_properties(test_cli_docs PROPERTIES TIMEOUT 300)   # it reads every tracked file: minutes from a cold NTFS cache
  add_test(NAME test_context_report COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/validation/context_report.py selftest)
  add_test(NAME test_run_kpis COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/validation/run_kpis.py selftest)
  # The run the real writer wrote (test_readme's) against tests/data/golden-run, which the Python readers' tests read.
  add_test(NAME test_golden_run COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/validation/golden_run.py check ${CMAKE_BINARY_DIR}/readme-home.txt)
  set_tests_properties(test_golden_run PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED readme_run)
  # These read a run's record as every Python tool does, through the program (validation/run_record.py).
  set_tests_properties(test_run_kpis test_context_report PROPERTIES ENVIRONMENT "SUB0SQUAD_EXE=$<TARGET_FILE:sub0squad>" TIMEOUT 60)
  add_test(NAME test_select_tests COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/scripts/select_tests.py selftest)
  set_tests_properties(test_select_tests PROPERTIES TIMEOUT 30)
  add_test(NAME test_plan_bench COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/validation/plan_bench/bench.py selftest)
  set_tests_properties(test_plan_bench PROPERTIES TIMEOUT 60)
  add_test(NAME test_scorecard COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/validation/scorecard.py selftest)
  set_tests_properties(test_scorecard PROPERTIES TIMEOUT 60)
  add_test(NAME test_requirements_census COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/validation/requirements_census.py selftest)
  set_tests_properties(test_requirements_census PROPERTIES TIMEOUT 30)
  add_test(NAME test_codex_ledger_shootout COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/validation/antigravity_sandbox/test_codex_ledger_shootout.py)
  add_test(NAME test_shootout_engine COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/validation/antigravity_sandbox/test_shootout_engine.py)
  set_tests_properties(test_shootout_engine test_codex_ledger_shootout PROPERTIES ENVIRONMENT "SUB0SQUAD_EXE=$<TARGET_FILE:sub0squad>" TIMEOUT 120)
  add_test(NAME test_engine_adapter_schema COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/validation/antigravity_sandbox/test_engine_adapter_schema.py)
  set_tests_properties(test_engine_adapter_schema PROPERTIES TIMEOUT 120)
  add_test(NAME test_codex_rollout_metrics COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/validation/antigravity_sandbox/test_codex_rollout_metrics.py)
  set_tests_properties(test_codex_rollout_metrics PROPERTIES TIMEOUT 120)
  add_test(NAME test_shootout_store COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/validation/antigravity_sandbox/test_shootout_store.py)
  set_tests_properties(test_shootout_store PROPERTIES TIMEOUT 120)
  add_test(NAME test_claude_shootout COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/validation/antigravity_sandbox/test_claude_shootout.py)
  set_tests_properties(test_claude_shootout PROPERTIES TIMEOUT 120)
  add_test(NAME test_trace_analysis COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/validation/antigravity_sandbox/test_trace_analysis.py)
  add_test(NAME test_qwen_smoke COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/validation/antigravity_sandbox/test_qwen_smoke.py)
  set_tests_properties(test_qwen_smoke PROPERTIES ENVIRONMENT "SUB0SQUAD_EXE=$<TARGET_FILE:sub0squad>")
  add_test(NAME test_claude_bridge COMMAND ${Python3_EXECUTABLE} -W ignore ${CMAKE_CURRENT_SOURCE_DIR}/validation/engines/test_claude_bridge.py)
  set_tests_properties(test_claude_bridge PROPERTIES ENVIRONMENT "SUB0SQUAD_EXE=$<TARGET_FILE:sub0squad>" TIMEOUT 120)
  add_test(NAME test_gemini_bridge COMMAND ${Python3_EXECUTABLE} -W ignore ${CMAKE_CURRENT_SOURCE_DIR}/validation/engines/test_gemini_bridge.py)
  set_tests_properties(test_gemini_bridge PROPERTIES ENVIRONMENT "SUB0SQUAD_EXE=$<TARGET_FILE:sub0squad>" TIMEOUT 120)
  add_test(NAME test_element_run COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_element_run.py)
  set_tests_properties(test_element_run PROPERTIES ENVIRONMENT "SUB0SQUAD_EXE=$<TARGET_FILE:sub0squad>" TIMEOUT 300)
  # The usage test of the Qt calculator, on a reference product and on faults planted in it (it needs Qt 6 and says so without).
  add_test(NAME test_calculator_qt_accept COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/validation/plan_bench/test_calculator_qt_accept.py)
  set_tests_properties(test_calculator_qt_accept PROPERTIES TIMEOUT 600)
  # The T0 gate and the tier exercises (validation/tiers): their scoring and what they read of a run, no model.
  add_test(NAME test_tiers COMMAND ${Python3_EXECUTABLE} -B -m unittest test_gate_t0 test_t0_contract test_t0_self_format test_t0_tools
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/validation/tiers)
  set_tests_properties(test_tiers PROPERTIES ENVIRONMENT "SUB0SQUAD_EXE=$<TARGET_FILE:sub0squad>" TIMEOUT 120)
  add_test(NAME test_human_engine COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/human_engine_test.py)
  set_tests_properties(test_human_engine PROPERTIES TIMEOUT 120)
  add_test(NAME test_scenario_specs COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/validation/antigravity_sandbox/scenario_spec.py)
  add_test(NAME test_canvas_prompts COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/validation/antigravity_sandbox/test_canvas_prompts.py)
  set_tests_properties(test_canvas_prompts PROPERTIES TIMEOUT 120)
  if(TARGET sub0canvas_app)
    set(_s0c_mcp "${Sub0Canvas_SOURCE_DIR}/antigravity/bin/sub0canvas_mcp.py")
    set_tests_properties(test_canvas_prompts PROPERTIES
      ENVIRONMENT "SUB0CANVAS_EXE=$<TARGET_FILE:sub0canvas_app>;SUB0CANVAS_MCP=${_s0c_mcp}")
    add_test(NAME test_agent_sandbox COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/validation/antigravity_sandbox/harness.py selftest)
    set_tests_properties(test_agent_sandbox PROPERTIES
      ENVIRONMENT "SUB0CANVAS_EXE=$<TARGET_FILE:sub0canvas_app>;SUB0CANVAS_MCP=${_s0c_mcp}"
      TIMEOUT 120)
    add_test(NAME test_agent_multi_sandbox COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/validation/antigravity_sandbox/multi_agent_harness.py selftest --tier full)
    set_tests_properties(test_agent_multi_sandbox PROPERTIES
      ENVIRONMENT "SUB0CANVAS_EXE=$<TARGET_FILE:sub0canvas_app>;SUB0CANVAS_MCP=${_s0c_mcp}"
      TIMEOUT 120)
  endif()
endif()

# A failed link or an unbuilt edit leaves the OLD programs in place, and ctest would pass on them: every test requires the build to be current.
add_test(NAME build_current COMMAND ${CMAKE_COMMAND} -DBUILD_DIR=${CMAKE_BINARY_DIR} -P ${CMAKE_SOURCE_DIR}/cmake/CheckBuildCurrent.cmake)
get_property(builtTests DIRECTORY PROPERTY TESTS)
list(REMOVE_ITEM builtTests build_current)
set_property(TEST ${builtTests} APPEND PROPERTY FIXTURES_REQUIRED build_current)
set_tests_properties(build_current PROPERTIES FIXTURES_SETUP build_current)
# On Windows a running program cannot be replaced: say who holds it, just before the link that will fail.
if(WIN32)
  add_custom_command(TARGET sub0squad PRE_LINK
    COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:sub0squad>" -P "${CMAKE_SOURCE_DIR}/cmake/CheckNotInUse.cmake" VERBATIM)
endif()

# Every test's tier (smoke or full) and area labels, checked at configure; after the last add_test.
include(cmake/TestTiers.cmake)

# sub0perf benchmark (Sub0Perf tooling): Sub0Squad_Bench, plus _json, _runs, _check and _baseline targets.
# One executable, so one baseline per host (perf/baselines/<host>.json): the kernel's pairs and the platform primitives' (bench_platform.cpp).
sub0perf_add_benchmark(Sub0Squad_Bench benchmarks/bench_squad.cpp benchmarks/bench_platform.cpp)
target_include_directories(Sub0Squad_Bench PRIVATE include src)
target_link_libraries(Sub0Squad_Bench PRIVATE sub0squad_kernel Sub0Platform::sub0platform simdjson::simdjson)
if(WIN32)
  target_link_libraries(Sub0Squad_Bench PRIVATE ws2_32)   # the hand-written socket twin calls Winsock directly
endif()
