# Test tiers and areas (docs/dev/dev-setup.md "Test Tiers & CI"; the family's CI strategy, CraigHutchinson/.github docs/ci-strategy.md).
#
# Every ctest test carries exactly one TIER label and one AREA label:
#   smoke  the quick set: a few fast tests from every area, run on every change (`ctest -L smoke`, or `ctest --preset quick`);
#   full   everything else: the long suites, run at the quality gates (`ctest --preset full` runs smoke and full together).
# The family's `quick` preset is "everything not labelled full", so with one tier label per test it is exactly the smoke set.
#
# Areas: structure (layering, link proofs, test reporting), kernel (durable jobs), workflow (plan, policy, stages),
# harness (kits, runners and gates), agents (executors, canvas, fork, planner, mends), portal, e2e (real daemon and CLI scenarios).
# Include this file after every add_test; a test with no tier or no area fails the configure, so a new test cannot be left out.

set(SUB0SQUAD_TEST_TIERS smoke full)
set(SUB0SQUAD_TEST_AREAS structure kernel workflow harness agents portal e2e)

# Gives each named test the area and tier labels. A name that is not a test on this system (m0_graph_growth is POSIX only) is skipped.
function(sub0squad_label_tests area tier)
  foreach(test ${ARGN})
    if(TEST ${test})
      set_property(TEST ${test} APPEND PROPERTY LABELS ${area} ${tier})
    endif()
  endforeach()
endfunction()

# The top layer's link proof links every layer below it, so it is the smoke representative of all of them.
set(otherLinkProofs ${SUB0SQUAD_LINK_PROOFS})
list(REMOVE_ITEM otherLinkProofs link_presentation)

sub0squad_label_tests(structure smoke build_current layering test_reporting dependency_selftest link_presentation test_topic test_cli_docs test_scorecard test_plan_bench test_context_report test_run_kpis test_requirements_census test_select_tests test_dom_stub test_serve_static test_measure test_browser_keys test_portal_inbox_browser test_dependency_versions)
sub0squad_label_tests(workflow  smoke test_coverage test_run_store test_record_check test_run_document)
sub0squad_label_tests(structure full  ${otherLinkProofs})
sub0squad_label_tests(kernel    smoke test_job_spec test_journal test_layout test_footprint)
sub0squad_label_tests(kernel    full  test_job_store test_shim test_idle test_host_guard test_archive test_adapter m0_graph_growth)
sub0squad_label_tests(workflow  smoke test_policy test_workflow test_workflow_outcomes test_workflow_checkpoints test_plan test_backbone test_failure_class test_engine_ladder test_engine_health test_ladder_failover)
sub0squad_label_tests(workflow  smoke test_loop_process)
sub0squad_label_tests(workflow  full  test_nodes test_loop_engine test_trial)
sub0squad_label_tests(workflow  full  test_workflow_stages test_workflow_mends test_predicate test_stance test_clarify test_design)
sub0squad_label_tests(workflow  smoke test_findings test_finding_desk test_finding_replay test_work_findings)
sub0squad_label_tests(harness   smoke test_qa test_kit test_part test_kit_lint test_judge)
sub0squad_label_tests(harness   full  test_part_workflow test_part_development test_hosted_parts)
sub0squad_label_tests(harness   full  test_platforms test_project test_kit_process test_runner_node test_runner_ctest test_runner_unittest test_window_drive test_kit_gate)
sub0squad_label_tests(agents    smoke test_agent test_mends test_mends_harness test_fork_text test_cli_backend test_prompts)
sub0squad_label_tests(agents    full  test_reviewer test_validator test_window_validator test_last_verdict test_harness_diagnostics test_view test_context_scope test_context_desk review_parts test_canvas_agent test_fork test_planner test_module_planner test_ladder test_blocks test_stream test_agent_sandbox test_agent_multi_sandbox test_codex_ledger_shootout test_claude_shootout test_trace_analysis test_scenario_specs test_tiers test_qwen_smoke test_claude_bridge test_gemini_bridge test_human_engine test_shootout_store test_shootout_engine test_engine_adapter_schema test_codex_rollout_metrics test_canvas_prompts test_prompts_census prompts_census_test_agent prompts_census_test_canvas_agent prompts_census_test_fork prompts_census_test_planner prompts_census_test_module_planner prompts_census_test_reviewer)
sub0squad_label_tests(portal    smoke test_portal test_portal_page)
sub0squad_label_tests(portal    full  test_wizard)
sub0squad_label_tests(e2e       smoke test_e2e)
sub0squad_label_tests(e2e       full  test_kit_cases test_readme test_golden_run test_scenarios test_executors test_single_file test_heal test_nearpass test_thrash)
sub0squad_label_tests(e2e       full  test_loop_cases test_element_run test_calculator_qt_accept)

# Every test has exactly one tier and exactly one area.
get_property(allTests DIRECTORY PROPERTY TESTS)
set(unlabelled "")
foreach(test ${allTests})
  get_property(labels TEST ${test} PROPERTY LABELS)
  set(tiers ${labels})
  list(FILTER tiers INCLUDE REGEX "^(smoke|full)$")
  set(areas ${labels})
  list(FILTER areas INCLUDE REGEX "^(structure|kernel|workflow|harness|agents|portal|e2e)$")
  list(LENGTH tiers tierCount)
  list(LENGTH areas areaCount)
  if(NOT tierCount EQUAL 1 OR NOT areaCount EQUAL 1)
    list(APPEND unlabelled "${test} (labels: ${labels})")
  endif()
endforeach()
if(unlabelled)
  string(REPLACE ";" ", " msg "${unlabelled}")
  message(FATAL_ERROR "every test needs one tier label (${SUB0SQUAD_TEST_TIERS}) and one area label (${SUB0SQUAD_TEST_AREAS}) in cmake/TestTiers.cmake: ${msg}")
endif()
