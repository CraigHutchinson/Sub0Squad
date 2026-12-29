# The component layers (docs/architecture/components.md), one list of file stems per layer: the single source for BOTH the include check (CheckLayers.cmake) and
# the build (CMakeLists.txt makes one static library per list). A stem is a `src/<stem>.cpp`, an `include/sub0squad/<stem>.hpp`, or both.
# Operating-system code is not in these layers: it is Sub0Platform, the library below layer 0 (docs/architecture/components.md, docs/architecture/components.md).
set(SUB0SQUAD_LAYER_NAMES kernel runtime domain harnesses agents orchestration presentation)
set(LAYER0 build_id paths frame journal job_spec job_store progress event_channel call_usage reply host_guard footprint)
set(LAYER1 shim supervisor status mock_worker)
set(LAYER2 attempt_failure failure_class refusal clarify stance harness_diagnostics engine engine_ladder engine_health plan design division policy predicate mends contract composer scenario_compare moves loop_process node budget review termination plan_lint plan_checks brief_amend ledger workflow run_folder workflow_jobs loop_engine workflow_status orchestration_layer event_log run_store run_record run_artefacts record_check run_document coverage overseer briefing recall triage edits outline canvas doc_layers throughput qa registry_files prompts kit fixtures stubs supplied kit_snapshot test_report verdict drive_report surface last_verdict gate_records referee enhance findings run_history finding_replay)
set(LAYER3 base_product qt_install kit_process project_checks runner runner_node window_drive runner_ctest runner_unittest runner_mesh kit_gate kit_replay plan_scaffold item_checks sandbox)
set(LAYER4 llm_agent agent_card view model_calls canvas_agent fork architect reviewer planner planner_document planner_modules planner_review planner_slices designer judged_shots validator enhancer optimizer replay scenario blocks worker_contract cli_backend)
set(LAYER5 daemon daemon_impl daemon_jobs daemon_workflow daemon_governance daemon_mock_controls)
set(LAYER6 portal portal_impl portal_sampler portal_files portal_page portal_provider portal_work client cli cli_impl cli_jobs cli_project cli_record cli_tools cmd_process cmd_archive first_use wizard sub0squad)
