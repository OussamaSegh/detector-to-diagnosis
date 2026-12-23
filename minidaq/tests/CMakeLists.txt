# The product build (CR-0029, preset product): no simulator in the server, so the tests that
# need one do not apply. It runs the product's own system tests, the UDP readout, which
# minidaq_send feeds as a board would, and the hardening check of the shipped programs.
find_package(Python3 COMPONENTS Interpreter)
if(NOT MINIDAQ_WITH_SIMULATOR)
  if(Python3_Interpreter_FOUND)
    foreach(name product readout)
      add_test(NAME system.${name}
               COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/system/test_${name}_system.py)
      set_tests_properties(system.${name} PROPERTIES LABELS "system" TIMEOUT 900
        ENVIRONMENT "MINIDAQ_APPS=$<TARGET_FILE_DIR:minidaq_server>;MINIDAQ_PRODUCT=1")
    endforeach()
    if(MINIDAQ_HARDENING)
      add_test(NAME build.hardening
        COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/check_hardening.py
                $<TARGET_FILE:minidaq_server> $<TARGET_FILE:minidaq_ctl> $<TARGET_FILE:minidaq_listmode>)
      set_tests_properties(build.hardening PROPERTIES LABELS "unit")
    endif()
  endif()
  return()
endif()

# Unit tests. Each test file carries requirement tags (REQ: ...) that
# tools/trace_matrix.py collects into the traceability matrix (Chapter 14).
add_executable(minidaq_unit_tests
  unit/test_quantity.cpp
  unit/test_parse_number.cpp
  unit/test_expected.cpp
  unit/test_geometry.cpp
  unit/test_raw_single.cpp
  unit/test_packed_single.cpp
  unit/test_readout_packet.cpp
  unit/test_readout_link_quantize.cpp
  unit/test_crc32.cpp
  unit/test_flight_recorder.cpp
  unit/test_crash_report.cpp
  unit/test_list_mode.cpp
  unit/test_listmode_sink.cpp
  unit/test_coincidence_sorter.cpp
  unit/test_sinogram.cpp
  unit/test_stream_merger.cpp
  unit/test_readout_nodes.cpp
  unit/test_time_markers.cpp
  unit/test_dead_time.cpp
  unit/test_count_rates.cpp
  unit/test_replay_source.cpp
  unit/test_spsc_ring.cpp
  unit/test_mpmc_queue.cpp
  unit/test_channel.cpp
  unit/test_pipeline.cpp
  unit/test_memory_model.cpp
  unit/test_latency_histogram.cpp
  unit/test_realtime.cpp
  unit/test_paced_source.cpp
  unit/test_energy_filter.cpp
  unit/test_calibration.cpp
  unit/test_timing_monitor.cpp
  unit/test_calibration_file.cpp
  unit/test_singles_counter.cpp
  unit/test_physics.cpp
  unit/test_detector_simulator.cpp
  unit/test_acquisition_state.cpp
  unit/test_config.cpp
  unit/test_acquisition_service.cpp
  unit/test_data_root.cpp
  unit/test_run_integrity.cpp
  unit/test_events.cpp
  unit/test_control_protocol.cpp
  unit/test_security.cpp
  unit/test_audit_log.cpp
  unit/test_udp_detector.cpp
  unit/test_host_counters.cpp
  unit/test_properties.cpp
  unit/test_service_interactions.cpp
  unit/test_hw_registers.cpp
  unit/test_slow_control.cpp
  unit/test_hardware_service.cpp
  unit/test_health.cpp
  unit/test_update.cpp
  unit/test_signing.cpp)
target_link_libraries(minidaq_unit_tests PRIVATE minidaq::control minidaq::sim minidaq::update OpenSSL::SSL OpenSSL::Crypto minidaq::warnings GTest::gtest_main GTest::gmock)
# Tests that read shipped files (configurations, profiles, architecture documents).
target_compile_definitions(minidaq_unit_tests PRIVATE MINIDAQ_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
  $<$<BOOL:${MINIDAQ_SANITIZERS}>:MINIDAQ_SANITIZED=1>)
# Test support shared by the unit tests and the exercises (support/property.hpp).
target_include_directories(minidaq_unit_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
# The fault reaction time (SRS-CTL-011, MDQ-PR-006) is a timing requirement: it runs alone, so
# that the other tests' load is not what it measures.
set(MINIDAQ_TIMED_TESTS "AcquisitionService.ASignalledFaultStopsTheRunWithoutWaitingForThePoll")
# A long test: 6,000 commands while a subscriber does not read, enough to fill the server's
# socket buffers and its queue (SRS-CTL-026). Under ThreadSanitizer and the stress run's load it
# takes about 100 s: it gets its own timeout, and the label "long" keeps it out of the stress run,
# which would repeat it 100 times (MDQ-PR-124). The tsan preset of every CI run still runs it.
set(MINIDAQ_LONG_TESTS "ControlServer.ASubscriberThatNeverReadsLosesEventsAndSlowsNobody")
gtest_discover_tests(minidaq_unit_tests TEST_FILTER "-${MINIDAQ_TIMED_TESTS}:${MINIDAQ_LONG_TESTS}"
                     PROPERTIES LABELS "unit")
gtest_discover_tests(minidaq_unit_tests TEST_FILTER "${MINIDAQ_TIMED_TESTS}"
                     PROPERTIES LABELS "unit" RUN_SERIAL TRUE)
gtest_discover_tests(minidaq_unit_tests TEST_FILTER "${MINIDAQ_LONG_TESTS}"
                     PROPERTIES LABELS "unit\;long" TIMEOUT 600)

# Separate binary: it replaces global operator new to count allocations.
# Not built under ASan, which needs its own allocator.
if(NOT MINIDAQ_SANITIZERS)
  add_executable(minidaq_alloc_tests unit/test_zero_alloc.cpp)
  target_link_libraries(minidaq_alloc_tests PRIVATE minidaq::sim minidaq::warnings GTest::gtest_main)
  gtest_discover_tests(minidaq_alloc_tests PROPERTIES LABELS "unit")
endif()

# Architecture rule: includes respect the layers (docs/architecture/layers.json).
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
  add_test(NAME architecture.layers COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/check_layers.py ${PROJECT_SOURCE_DIR})
  set_tests_properties(architecture.layers PROPERTIES LABELS "unit")
  # Chapter 14: every source file is in a classified software item, and the classes follow the rules.
  add_test(NAME architecture.items COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/check_items.py ${PROJECT_SOURCE_DIR})
  set_tests_properties(architecture.items PROPERTIES LABELS "unit")
  # Chapter 13: the regulatory file is complete, its links resolve, its map is current.
  add_test(NAME docs.regulatory COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/check_regulatory.py ${PROJECT_SOURCE_DIR})
  set_tests_properties(docs.regulatory PROPERTIES LABELS "unit")
  # Chapter 14: requirements in testable form, every requirement traced to its verification.
  add_test(NAME docs.srs COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/req_lint.py
                                 ${PROJECT_SOURCE_DIR}/docs/regulatory/srs.md)
  add_test(NAME docs.trace COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/trace_matrix.py ${PROJECT_SOURCE_DIR} --check)
  add_test(NAME docs.soup COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/check_soup.py ${PROJECT_SOURCE_DIR})
  add_test(NAME docs.anomalies COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/anomalies.py ${PROJECT_SOURCE_DIR} --check)
  # Chapter 15: the risk file follows its criteria, and every control is implemented and verified.
  add_test(NAME docs.risk COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/check_risk.py ${PROJECT_SOURCE_DIR})
  # Chapter 16: the design and development file, document control, change requests and CAPA.
  add_test(NAME docs.design_file COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/design_file.py ${PROJECT_SOURCE_DIR} --check)
  add_test(NAME docs.changes COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/check_changes.py ${PROJECT_SOURCE_DIR})
  add_test(NAME docs.capa COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/check_capa.py ${PROJECT_SOURCE_DIR})
  # Chapter 17: the threat model.
  add_test(NAME docs.threats COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/check_threats.py ${PROJECT_SOURCE_DIR})
  # Chapter 20: the tool list is complete and its table current.
  add_test(NAME docs.tools COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/check_tools.py ${PROJECT_SOURCE_DIR} --check)
  # Chapter 22: the register map header and its document are generated from hw/feb.toml.
  add_test(NAME docs.regmap COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/regmap_gen.py
                                    ${PROJECT_SOURCE_DIR}/hw/feb.toml --source-name hw/feb.toml --check
                                    --header ${PROJECT_SOURCE_DIR}/minidaq/include/minidaq/hw/feb_regs.hpp
                                    --doc ${PROJECT_SOURCE_DIR}/docs/hw/feb-register-map.md)
  add_test(NAME tools.regmap_gen COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_regmap_gen.py)
  # Chapter 24: the SystemVerilog listing of the board's output FIFO, simulated against its
  # testbench where Icarus Verilog is installed (tool TL-26, optional).
  find_program(IVERILOG_EXECUTABLE iverilog)
  find_program(VVP_EXECUTABLE vvp)
  if(IVERILOG_EXECUTABLE AND VVP_EXECUTABLE)
    add_test(NAME hw.rtl COMMAND sh -c "\"$0\" -g2012 -Wall -o \"$2/feb_out_fifo_tb\" \"$3/feb_out_fifo.sv\" \"$3/feb_out_fifo_tb.sv\" && \"$1\" \"$2/feb_out_fifo_tb\""
             ${IVERILOG_EXECUTABLE} ${VVP_EXECUTABLE} ${CMAKE_CURRENT_BINARY_DIR} ${PROJECT_SOURCE_DIR}/hw/rtl)
    set_tests_properties(hw.rtl PROPERTIES LABELS "unit" PASS_REGULAR_EXPRESSION "^PASS: " FAIL_REGULAR_EXPRESSION "FAIL")
  endif()
  set_tests_properties(docs.regmap tools.regmap_gen PROPERTIES LABELS "unit")
  # CAPA-0001: every sleep in a test states why (coding standard rule 5.5).
  add_test(NAME tests.waits COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/check_test_waits.py ${PROJECT_SOURCE_DIR})
  set_tests_properties(docs.srs docs.trace docs.soup docs.anomalies docs.risk docs.design_file docs.changes docs.capa
                       docs.threats docs.tools tests.waits PROPERTIES LABELS "unit")
endif()

# The book's own checks, where the book's sources are: the companion zip has no book/ (roadmap
# 3.0.0), and its tree must configure and pass its tests without it.
if(Python3_Interpreter_FOUND AND EXISTS ${PROJECT_SOURCE_DIR}/book/tools)
  # The book's figures: id, caption, alt text, sources, references, palette contrast.
  add_test(NAME book.figures COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/book/tools/figures.py check)
  # Review of 1.0.0 (finding H2): the book's index terms are well formed and none is dead.
  add_test(NAME book.index COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/book/tools/index_terms.py ${PROJECT_SOURCE_DIR})
  # Roadmap 2.0.0, Theme A: every "Chapter N", "Part X" and "Exercise N.M" points to what exists.
  add_test(NAME book.xrefs COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/book/tools/xrefs.py ${PROJECT_SOURCE_DIR})
  add_test(NAME book.xrefs_tool COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/book/tools/test_xrefs.py)
  # Roadmap 2.0.0, Theme A: the errata list is consistent with the released versions.
  add_test(NAME book.errata COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/book/tools/errata.py check ${PROJECT_SOURCE_DIR})
  add_test(NAME book.errata_tool COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/book/tools/test_errata.py)
  # Roadmap 2.0.0, Theme F: the web edition's builder and its check, on a small EPUB.
  add_test(NAME book.web_tool COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/book/tools/test_web.py)
  # Review of 1.2.0: the EPUB's figure numbers, in the chapters and the appendix (erratum E-009).
  add_test(NAME book.figure_numbers COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/book/tools/test_figure_numbers.py)
  # Roadmap 2.3.0, Theme I (CR-0039): the photo policy's checks, on photos made by the test.
  add_test(NAME book.photos_tool COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/book/tools/test_photos.py)
  # Roadmap 3.0.0, Theme K: the paperback's volumes in book.txt, and the tool that reads them.
  add_test(NAME book.volumes COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/book/tools/test_volumes.py)
  # MDQ-PR-126: every Part has its number, its color and its chapters, in the EPUB and the figures.
  add_test(NAME book.part_design COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/book/tools/test_part_design.py)
  # The book as a companion on the job: linked references, the EPUB's index and nested contents.
  add_test(NAME book.epub_navigation COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/book/tools/test_epub_navigation.py)
  # The download page's volume files, and the front cover cut from a volume's wrap.
  add_test(NAME book.site COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/book/tools/test_site.py)
  # The chapters' lookup cards: their data and book/filters/cards.lua (the design of 2026-12-06).
  add_test(NAME book.cards COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/book/tools/test_cards.py)
  # The prose limits of book/docs/STYLE.md, and every On the job box linked from Find it fast.
  add_test(NAME book.prose COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/book/tools/prose.py check)
  set_tests_properties(book.index book.xrefs book.xrefs_tool book.errata book.errata_tool book.web_tool
                       book.figure_numbers book.photos_tool book.volumes book.part_design book.epub_navigation
                       book.site book.cards book.prose
                       PROPERTIES LABELS "unit")
endif()

if(Python3_Interpreter_FOUND)
  # The SBOM is generated from cmake/Dependencies.cmake and must validate
  # against the vendored CycloneDX 1.5 schema (skipped without jsonschema).
  add_test(NAME tools.sbom COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/make_sbom.py --validate ${PROJECT_SOURCE_DIR})
  set_tests_properties(tools.sbom PROPERTIES LABELS "unit" SKIP_RETURN_CODE 77)
  # Chapter 17: the triage rules for the findings of the vulnerability scan.
  add_test(NAME tools.vuln_triage COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/test_vuln_triage.py)
  set_tests_properties(tools.vuln_triage PROPERTIES LABELS "unit")
  # Chapter 20: tools whose output is release evidence are tested like code. The perf gate is
  # the solution of Exercise 5.3; its acceptance tests run against the copy in tools/ too.
  add_test(NAME tools.release_bundle
           COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/test_release_bundle.py ${CMAKE_CXX_COMPILER})
  add_test(NAME tools.perf_gate
           COMMAND ${Python3_EXECUTABLE} -m unittest discover -s ${PROJECT_SOURCE_DIR}/exercises/ch05/e3_perf_gate/tests)
  set_tests_properties(tools.perf_gate PROPERTIES
    ENVIRONMENT "PYTHONPATH=${PROJECT_SOURCE_DIR}/tools;PYTHONDONTWRITEBYTECODE=1")
  set_tests_properties(tools.release_bundle tools.perf_gate PROPERTIES LABELS "unit")
  # Roadmap 3.0.0, "The deliverable": the companion zip, the same bytes from the same commit.
  add_test(NAME tools.companion_zip COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_companion_zip.py)
  set_tests_properties(tools.companion_zip PROPERTIES LABELS "unit")
  # The release checks themselves: no step may end the script early (MDQ-PR-029).
  add_test(NAME tools.release_checks COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_release_checks.py)
  set_tests_properties(tools.release_checks PROPERTIES LABELS "unit")
  # Chapter 21: the version the programs report (MDQ-PR-024), and the postmortem of a core dump.
  add_test(NAME docs.version COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/check_version.py ${PROJECT_SOURCE_DIR})
  add_test(NAME tools.check_version COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/test_check_version.py)
  add_test(NAME tools.postmortem
           COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/test_postmortem.py
                   $<TARGET_FILE:minidaq_server> $<TARGET_FILE:minidaq_ctl>)
  set_tests_properties(docs.version tools.check_version tools.postmortem PROPERTIES LABELS "unit")
  # Roadmap 2.0.0, Theme D: one command sets the version everywhere; the packages follow VERSION.
  add_test(NAME docs.package_versions
           COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/post_release.py ${PROJECT_SOURCE_DIR} --check)
  add_test(NAME tools.post_release COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_post_release.py)
  add_test(NAME tools.release_record COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_release_record.py)
  add_test(NAME tools.coverage COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_coverage_tool.py)
  set_tests_properties(docs.package_versions tools.post_release tools.release_record tools.coverage
                       PROPERTIES LABELS "unit")
  # Roadmap 2.2.0, Theme P1: the agent gate rejects each change of its known-bad library.
  add_test(NAME tools.agent_gate COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_agent_gate.py)
  # Roadmap 2.2.0, Theme P2: the agent files' check and the agent's hooks (CR-0036).
  add_test(NAME tools.check_agent_files COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_check_agent_files.py)
  add_test(NAME tools.agent_hooks COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_agent_hooks.py)
  add_test(NAME tools.agent_evals COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_agent_evals.py)
  add_test(NAME docs.agent_files
           COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/check_agent_files.py ${PROJECT_SOURCE_DIR})
  set_tests_properties(tools.agent_gate tools.check_agent_files tools.agent_hooks tools.agent_evals
                       docs.agent_files
                       PROPERTIES LABELS "unit")
  # Roadmap 3.0.0, Theme P (Chapter 44): the read-only tool server over the run records, the
  # tool behind the record commands, and the commands' own check.
  add_test(NAME tools.run_records_server COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_run_records_server.py)
  add_test(NAME tools.new_record COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_new_record.py)
  add_test(NAME tools.agent_commands COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_agent_commands.py)
  add_test(NAME tools.agent_eval_cases COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_agent_eval_cases.py)
  # Appendix C: each template of an agent file passes the check of its kind.
  add_test(NAME tools.agent_templates COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_agent_templates.py)
  set_tests_properties(tools.run_records_server tools.new_record tools.agent_commands tools.agent_eval_cases
                       tools.agent_templates PROPERTIES LABELS "unit")
  # Chapter 32: every configuration has its build, test and workflow presets.
  add_test(NAME docs.presets COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/check_presets.py ${PROJECT_SOURCE_DIR})
  add_test(NAME tools.check_presets COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/test_check_presets.py)
  set_tests_properties(docs.presets tools.check_presets PROPERTIES LABELS "unit")
  # Chapter 32: the formatting check of changed lines and the pre-commit hook (ADR 0027).
  add_test(NAME tools.check_format COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_check_format.py)
  add_test(NAME tools.pre_commit COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_pre_commit.py)
  set_tests_properties(tools.check_format tools.pre_commit PROPERTIES LABELS "unit" SKIP_RETURN_CODE 77)
  # Release 0.7.0: the known-vulnerability audit of the tools' Python lock file (SOUP list, section 2).
  add_test(NAME tools.lock_audit COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_lock_audit.py)
  set_tests_properties(tools.lock_audit PROPERTIES LABELS "unit")
  # Roadmap 3.0.0, Theme Q: the check of each audit exercise's record (TL-70), on its own cases.
  add_test(NAME tools.audit_exercises COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_audit_exercises.py)
  set_tests_properties(tools.audit_exercises PROPERTIES LABELS "unit")
  # Chapter 33: the acceptance specification's evaluator and the requirements freeze; Chapter 34:
  # the codebase survey.
  add_test(NAME tools.acceptance COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_acceptance.py)
  # CR-0038: the soak of the candidate against the previous release's, interleaved (ACC-10).
  add_test(NAME tools.soak_ab COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_soak_ab.py)
  # CR-0039: a change request may name a test of the book's build tools.
  add_test(NAME tools.check_changes COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_check_changes.py)
  # CAPA-0008: evidence names no absolute path of the machine that wrote it.
  add_test(NAME tools.evidence_paths COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_evidence_paths.py)
  add_test(NAME docs.evidence_paths COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/evidence_paths.py check
           ${PROJECT_SOURCE_DIR})
  # CR-0050: the classification follows the severity after the controls outside the software.
  add_test(NAME tools.check_risk COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_check_risk.py)
  add_test(NAME tools.req_baseline COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_req_baseline.py)
  add_test(NAME tools.survey COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_survey.py)
  add_test(NAME docs.baseline COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/req_baseline.py
           ${PROJECT_SOURCE_DIR} --check)
  set_tests_properties(tools.acceptance tools.soak_ab tools.check_changes tools.evidence_paths docs.evidence_paths
                       tools.check_risk tools.req_baseline tools.survey docs.baseline PROPERTIES
    LABELS "unit")
  # Chapter 40: the records of the maintenance plan (affected releases, SOUP end of support,
  # problem report trends; CR-0033).
  add_test(NAME tools.maintenance COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_maintenance.py)
  set_tests_properties(tools.maintenance PROPERTIES LABELS "unit")
  # The checks of the repository as a whole, which read its git history (the tracked files, the
  # commits a change request names) or the release evidence in measurements/ (the agent files
  # name release evidence too). They are unit
  # tests here; the companion zip (roadmap 3.0.0), which has neither, leaves them out with
  # -LE repository (tools/companion_check.sh).
  set_tests_properties(docs.risk docs.design_file docs.changes docs.capa docs.tools docs.evidence_paths
                       docs.agent_files PROPERTIES LABELS "unit;repository")
  # Chapter 35: the export of images to an archive (DICOM files, C-STORE, the outbox). Its
  # independent checks need pydicom and pynetdicom (analysis/requirements.lock); CI's job python
  # sets MINIDAQ_DICOM_ORACLE_REQUIRED=1 so that they cannot be skipped there.
  add_test(NAME tools.dicom COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_dicom.py)
  set_tests_properties(tools.dicom PROPERTIES LABELS "unit" SKIP_RETURN_CODE 77 TIMEOUT 120)
  # Chapter 36: the commit policy (tools/commit_policy.json), and this repository's history
  # from the policy's first commit when the clone has it.
  add_test(NAME tools.commits COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_check_commits.py)
  set_tests_properties(tools.commits PROPERTIES LABELS "unit")
  # Chapter 37: the provenance of assisted changes and the commit policy's rule assisted.
  add_test(NAME tools.ai_provenance COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_ai_provenance.py)
  set_tests_properties(tools.ai_provenance PROPERTIES LABELS "unit")
  # CR-0030: the migration of 1.x configurations to schema 2.0, and no request of another API
  # version or 1.x configuration left in the book and the exercises.
  add_test(NAME tools.migrate_config COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_migrate_config.py)
  add_test(NAME docs.interfaces COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/check_interfaces.py
           ${PROJECT_SOURCE_DIR})
  set_tests_properties(tools.migrate_config docs.interfaces PROPERTIES LABELS "unit")
  set_tests_properties(tools.postmortem PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
  # Chapter 25: update bundles built and signed by the release tool, installed by minidaq_update.
  add_test(NAME tools.make_update
           COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_make_update.py $<TARGET_FILE:minidaq_update>)
  add_test(NAME tools.platform_check COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_platform_check.py)
  add_test(NAME packaging.units COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/check_units.py ${PROJECT_SOURCE_DIR})
  set_tests_properties(tools.make_update tools.platform_check packaging.units PROPERTIES LABELS "unit")
  # Chapter 26: the calibration procedure, on a synthetic detector (about 30 s; needs numpy).
  add_test(NAME tools.calib COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_calib.py)
  set_tests_properties(tools.calib PROPERTIES LABELS "unit" SKIP_RETURN_CODE 77 TIMEOUT 300)
  # Chapter 27: the corrections, on synthetic data and one short simulated run (needs numpy).
  add_test(NAME tools.recon
           COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_recon.py $<TARGET_FILE_DIR:minidaq_sim>)
  set_tests_properties(tools.recon PROPERTIES LABELS "unit" SKIP_RETURN_CODE 77 TIMEOUT 300)
  # Chapter 12: the list-mode tools end to end (simulate, write, verify, damage, histogram).
  add_test(NAME tools.listmode
           COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/test_listmode_tools.py $<TARGET_FILE_DIR:minidaq_sim>)
  set_tests_properties(tools.listmode PROPERTIES LABELS "unit" TIMEOUT 300)
  # A hardened build must produce hardened binaries: read them, do not trust the flags.
  if(MINIDAQ_HARDENING)
    add_test(NAME build.hardening
      COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/check_hardening.py
              $<TARGET_FILE:minidaq_server> $<TARGET_FILE:minidaq_ctl> $<TARGET_FILE:minidaq_latency>
              $<TARGET_FILE:minidaq_jitter> $<TARGET_FILE:minidaq_listmode> $<TARGET_FILE:minidaq_unit_tests>)
    set_tests_properties(build.hardening PROPERTIES LABELS "unit")
  endif()
endif()

# Chapter 19: system tests. Each file runs the shipped programs (minidaq_server, minidaq_ctl,
# minidaq_send, minidaq_listmode) in their own processes, as an operator would.
if(Python3_Interpreter_FOUND)
  set(_time_factor 1)
  set(_sanitized "")
  if(MINIDAQ_SANITIZERS)
    set(_time_factor 10)  # sanitized programs run several times slower; the deadlines stretch
    set(_sanitized 1)
  endif()
  foreach(name control acquisition readout diagnostics hardware platform product)
    add_test(NAME system.${name}
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/system/test_${name}_system.py)
    set_tests_properties(system.${name} PROPERTIES LABELS "system" TIMEOUT 900
      ENVIRONMENT "MINIDAQ_APPS=$<TARGET_FILE_DIR:minidaq_server>;MINIDAQ_TEST_TIME_FACTOR=${_time_factor};MINIDAQ_SANITIZED=${_sanitized}")
  endforeach()
  # Chapter 33: the chain end to end, through the shipped programs, against the offline reference.
  add_test(NAME system.e2e
           COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/test_e2e.py $<TARGET_FILE_DIR:minidaq_server>)
  set_tests_properties(system.e2e PROPERTIES LABELS "system" TIMEOUT 900
    ENVIRONMENT "MINIDAQ_APPS=$<TARGET_FILE_DIR:minidaq_server>;MINIDAQ_TEST_TIME_FACTOR=${_time_factor};MINIDAQ_SANITIZED=${_sanitized}")
  # The statistics the system tests rely on, against tabulated values and for calibration.
  add_test(NAME system.stats COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/system/test_stats.py)
  set_tests_properties(system.stats PROPERTIES LABELS "unit")
endif()
