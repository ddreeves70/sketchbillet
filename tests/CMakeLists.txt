add_executable(sb_tests
  core/test_id.cpp
  core/test_units.cpp
  model/test_document.cpp
  model/test_rebuild_stop.cpp
  model/test_assembly.cpp
  model/test_commands.cpp
  model/test_rebuild.cpp
  model/test_registry.cpp
  model/test_exploded.cpp
  model/test_drawings.cpp
  model/test_materials.cpp
  model/test_copy.cpp
  model/test_suppress.cpp
  model/test_folders.cpp
  model/test_move.cpp
  model/test_sketch_step.cpp
  model/test_extrude.cpp
  model/test_units_command.cpp
  model/test_parameters.cpp
  model/test_formulas.cpp
  model/test_incremental.cpp model/test_used_twice.cpp
  model/test_print_check.cpp
  io/test_sketchbillet_file.cpp
  io/test_assembly_file.cpp
  io/test_drawings_file.cpp
  io/test_drawing_export.cpp
  io/test_linked_parts.cpp
  io/test_three_mf.cpp
  io/test_reference_file.cpp
  kernel/test_mesh_tools.cpp
  kernel/test_placement.cpp
  plugin/test_event_bus.cpp
  plugin/test_manifest.cpp
  plugin/test_document_list.cpp
  plugin/test_plugin_host.cpp
  plugin/test_plugin_sharing.cpp
  plugin/test_selection.cpp
  plugin/test_settings.cpp
  plugin/test_overlays.cpp
  plugin/test_tiers.cpp
)
target_link_libraries(sb_tests PRIVATE Catch2::Catch2WithMain sb::core sb::model sb::io libzip::zip
  sb::plugin sb::plugin_modeling sb::sketch_planegcs)
if(WIN32)
  # sb_planegcs is a DLL: Windows finds it next to the .exe.
  add_custom_command(TARGET sb_tests POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:sb_tests> $<TARGET_FILE_DIR:sb_tests>
    COMMAND_EXPAND_LISTS)
endif()

# The sketch library and the PlaneGCS solver. PlaneGCS is a shared library
# (LGPL), so on Windows its DLL is copied next to the test program.
add_executable(sb_sketch_tests sketch/test_sketch.cpp sketch/test_planegcs.cpp sketch/test_profiles.cpp sketch/test_spline.cpp sketch/test_spline_constraints.cpp)
target_link_libraries(sb_sketch_tests PRIVATE Catch2::Catch2WithMain sb::sketch sb::sketch_planegcs)
sb_set_warnings(sb_sketch_tests)
if(WIN32)
  add_custom_command(TARGET sb_sketch_tests POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:sb_sketch_tests> $<TARGET_FILE_DIR:sb_sketch_tests>
    COMMAND_EXPAND_LISTS)
endif()
catch_discover_tests(sb_sketch_tests)

# Plugins built as shared libraries and loaded by the tests: the plugin guide's
# Hello plugin, and broken ones the host must refuse.
add_subdirectory(plugin/fixtures)
add_dependencies(sb_tests sb_test_plugin_noentry sb_test_plugin_oldapi sb_test_plugin_badname
  sb_test_plugin_warns)
target_compile_definitions(sb_tests PRIVATE SB_TEST_PLUGIN_FOLDER="${SB_TEST_PLUGIN_FOLDER}")
# The plugin guide's code blocks must match the files the tests build.
add_test(NAME docs.plugin_guide_code
  COMMAND ${CMAKE_COMMAND} -DGUIDE=${PROJECT_SOURCE_DIR}/docs/plugin-guide/hello-plugin.md
          -P ${PROJECT_SOURCE_DIR}/cmake/CheckGuideFiles.cmake)
add_test(NAME docs.plugin_guide_sharing_code
  COMMAND ${CMAKE_COMMAND} -DGUIDE=${PROJECT_SOURCE_DIR}/docs/plugin-guide/sharing.md
          -P ${PROJECT_SOURCE_DIR}/cmake/CheckGuideFiles.cmake)
if(TARGET sb_hello_plugin)
  target_sources(sb_tests PRIVATE plugin/test_hello_plugin.cpp plugin/test_sharing_example.cpp)
  add_dependencies(sb_tests sb_hello_plugin sb_example_ruler_plugin sb_example_tape_plugin)
  target_compile_definitions(sb_tests PRIVATE SB_PLUGIN_FOLDER="${CMAKE_BINARY_DIR}/sketchbillet-plugins")
endif()
# SketchBillet holds its own plugins to the rules: sb.modeling and the guide's example
# plugins load with no warnings at all, even with --strict. (The desktop app's
# built-in plugins are checked the same way in the app tests.)
if(TARGET sb_hello_plugin AND TARGET sketchbillet_cli)
  add_test(NAME cli.plugins_strict
    COMMAND sketchbillet_cli plugins --strict --plugins "${CMAKE_BINARY_DIR}/sketchbillet-plugins")
endif()
# Checked-in .sb files that every future version must still open.
target_compile_definitions(sb_tests PRIVATE SB_TEST_FILES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/files")

if(SB_WITH_OCCT)
  target_sources(sb_tests PRIVATE kernel/test_occt_kernel.cpp kernel/test_inputs_unchanged_occt.cpp plugin/test_background_occt.cpp kernel/test_elements.cpp kernel/test_distance_occt.cpp kernel/test_import_step_occt.cpp kernel/test_step_assembly_occt.cpp kernel/test_project_occt.cpp model/test_measure_occt.cpp model/test_naming.cpp model/test_fillet.cpp model/test_sketch_face.cpp model/test_extrude_join_cut.cpp model/test_revolve.cpp model/test_sweep.cpp model/test_loft.cpp model/test_rib.cpp model/test_draft.cpp model/test_taper.cpp model/test_thread.cpp model/test_hole.cpp model/test_pattern.cpp model/test_mirror.cpp model/test_plane.cpp model/test_shell.cpp model/test_timeline.cpp model/test_incremental_occt.cpp model/test_linked_copy_occt.cpp model/test_import_occt.cpp io/test_mesh_import_occt.cpp io/test_three_mf_occt.cpp io/test_assembly_export_occt.cpp model/test_print_check_occt.cpp model/test_rebuild_occt.cpp model/test_slide.cpp model/test_joints_occt.cpp model/test_overlaps_occt.cpp model/test_parts_list_occt.cpp model/test_reference_occt.cpp model/test_parts_from_bodies_occt.cpp model/test_drawing_layout_occt.cpp model/test_drawing_sizes_occt.cpp model/test_drawing_sections_occt.cpp model/test_drawing_threads_occt.cpp model/test_drawing_assembly_occt.cpp)
  target_link_libraries(sb_tests PRIVATE sb::kernel_occt)
endif()

sb_set_warnings(sb_tests)
# Geometry regression corpus: every tests/corpus/*.json file runs as its own test
# through sketchbillet_cli. Re-run CMake configure after adding a case.
if(TARGET sketchbillet_cli)
  file(GLOB SB_CORPUS_CASES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/corpus/*.json")
  foreach(case_file IN LISTS SB_CORPUS_CASES)
    get_filename_component(case_name "${case_file}" NAME_WE)
    add_test(NAME "corpus.${case_name}" COMMAND sketchbillet_cli regress "${case_file}")
  endforeach()
  # Open the checked-in .sb file and rebuild it with the real kernel.
  # The user's guide, CLI reference and tutorials: every marked example must print
  # exactly what the page shows, and every command must be documented.
  find_package(Python3 COMPONENTS Interpreter QUIET)
  if(Python3_FOUND)
    add_test(NAME docs.guides
      COMMAND Python3::Interpreter -I ${PROJECT_SOURCE_DIR}/tools/docs/check_docs.py
              --sketchbillet-cli $<TARGET_FILE:sketchbillet_cli> --build-dir ${CMAKE_BINARY_DIR} --repo ${PROJECT_SOURCE_DIR})
    add_test(NAME docs.checker
      COMMAND Python3::Interpreter -I ${PROJECT_SOURCE_DIR}/tools/docs/test_check_docs.py)
    # The load tests' table on CI's page (tools/load/summary.py).
    add_test(NAME tools.load_summary
      COMMAND Python3::Interpreter -I ${PROJECT_SOURCE_DIR}/tools/load/test_summary.py)
    # tools/load/frames.py: reading --time-frames' output, and its table.
    add_test(NAME tools.load_frames
      COMMAND Python3::Interpreter -I ${PROJECT_SOURCE_DIR}/tools/load/test_frames.py)
    # The reference parts (Phase 2's exit test): each one builds, matches its
    # hand-worked volumes, and still does after an early sketch dimension changes.
    file(GLOB SB_REFERENCE_PARTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/reference/*.json")
    foreach(part_file IN LISTS SB_REFERENCE_PARTS)
      get_filename_component(part_name "${part_file}" NAME_WE)
      add_test(NAME "reference.${part_name}"
        COMMAND Python3::Interpreter -I ${PROJECT_SOURCE_DIR}/tools/reference/check_parts.py
                --sketchbillet-cli $<TARGET_FILE:sketchbillet_cli> ${part_name})
    endforeach()
    # The reference assemblies (Phase 4): each one builds, and its placements, mass,
    # overlaps and warnings match values worked out by hand, before and after a change.
    file(GLOB SB_REFERENCE_ASSEMBLIES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/reference/assemblies/*.json")
    foreach(assembly_file IN LISTS SB_REFERENCE_ASSEMBLIES)
      get_filename_component(assembly_name "${assembly_file}" NAME_WE)
      add_test(NAME "reference.assembly.${assembly_name}"
        COMMAND Python3::Interpreter -I ${PROJECT_SOURCE_DIR}/tools/reference/check_assemblies.py
                --sketchbillet-cli $<TARGET_FILE:sketchbillet_cli> ${assembly_name})
    endforeach()
    add_test(NAME reference.assembly_checker
      COMMAND Python3::Interpreter -I ${PROJECT_SOURCE_DIR}/tools/reference/test_check_assemblies.py)
    # The reference drawings (Phase 4): sheets of reference parts and assemblies, each
    # scale, view size, size, balloon and parts list row matching values worked out by
    # hand, before and after a change to the model.
    file(GLOB SB_REFERENCE_DRAWINGS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/reference/drawings/*.json")
    foreach(drawing_file IN LISTS SB_REFERENCE_DRAWINGS)
      get_filename_component(drawing_name "${drawing_file}" NAME_WE)
      add_test(NAME "reference.drawing.${drawing_name}"
        COMMAND Python3::Interpreter -I ${PROJECT_SOURCE_DIR}/tools/reference/check_drawings.py
                --sketchbillet-cli $<TARGET_FILE:sketchbillet_cli> ${drawing_name})
    endforeach()
    add_test(NAME reference.drawing_checker
      COMMAND Python3::Interpreter -I ${PROJECT_SOURCE_DIR}/tools/reference/test_check_drawings.py)
    # The PDF and DXF exports, read back by outside programs (pypdf, ezdxf, and
    # qpdf if it's there). Skipped where they aren't installed; CI installs them.
    add_test(NAME drawings.exports
      COMMAND Python3::Interpreter ${PROJECT_SOURCE_DIR}/tools/drawings/check_exports.py
              --sketchbillet-cli $<TARGET_FILE:sketchbillet_cli>)
    set_tests_properties(drawings.exports PROPERTIES SKIP_RETURN_CODE 77)
    add_test(NAME reference.gallery
      COMMAND Python3::Interpreter -I ${PROJECT_SOURCE_DIR}/tools/reference/check_parts.py
              --gallery ${PROJECT_SOURCE_DIR}/docs/user-guide/reference-parts.md)
  else()
    message(STATUS "Python 3 not found: the docs.guides test is off")
  endif()
  add_test(NAME cli.open_schema1 COMMAND sketchbillet_cli open "${CMAKE_CURRENT_SOURCE_DIR}/files/schema1-keychain-tag.sb")
  set_tests_properties(cli.open_schema1 PROPERTIES PASS_REGULAR_EXPRESSION "Tag +ok +volume 7121.46 mm\\^3")
  add_test(NAME cli.open_schema2 COMMAND sketchbillet_cli open "${CMAKE_CURRENT_SOURCE_DIR}/files/schema2-car.sb" --components)
  set_tests_properties(cli.open_schema2 PROPERTIES PASS_REGULAR_EXPRESSION "Car: assembly, 3 components, 2 parts.*Mass in all: 46.41 g")
  add_test(NAME cli.open_schema3 COMMAND sketchbillet_cli open "${CMAKE_CURRENT_SOURCE_DIR}/files/schema3-bracket-drawing.sb" --sheets)
  set_tests_properties(cli.open_schema3 PROPERTIES PASS_REGULAR_EXPRESSION "Drawings, third-angle projection:.*drawn by Ana.*Iso +iso, at 220, 160 mm")
  add_test(NAME cli.open_schema2_linked COMMAND sketchbillet_cli open "${CMAKE_CURRENT_SOURCE_DIR}/files/schema2-linked-car.sb" --components)
  set_tests_properties(cli.open_schema2_linked PROPERTIES PASS_REGULAR_EXPRESSION "part.not_found.*Car: assembly, 3 components, 2 parts.*can't be found: using the copy saved on Nov 20, 2026")
endif()

# PRE_TEST discovery waits until ctest runs, after vcpkg has copied DLLs next to
# the test executable (needed on Windows).
catch_discover_tests(sb_tests DISCOVERY_MODE PRE_TEST)

# The 3D view: its plain logic everywhere, and its drawing where there is
# OpenGL. CI's Linux machine draws on a virtual screen (xvfb-run) with Mesa.
if(TARGET sb_view)
  add_executable(sb_view_tests view/test_layout.cpp view/test_handles.cpp view/test_choices.cpp
                              view/test_dimensions.cpp)
  target_link_libraries(sb_view_tests PRIVATE Catch2::Catch2WithMain sb::view)
  sb_set_warnings(sb_view_tests)
  if(WIN32)
    # Qt's and OCCT's DLLs next to the .exe, so it starts.
    add_custom_command(TARGET sb_view_tests POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:sb_view_tests> $<TARGET_FILE_DIR:sb_view_tests>
      COMMAND_EXPAND_LISTS)
  endif()
  catch_discover_tests(sb_view_tests DISCOVERY_MODE PRE_TEST)

  find_program(SB_XVFB_RUN xvfb-run)
  if(SB_XVFB_RUN)
    add_executable(sb_view_gl_tests view/main_gl.cpp view/test_view_gl.cpp)
    target_link_libraries(sb_view_gl_tests PRIVATE Catch2::Catch2 sb::view sb::kernel_occt)
    sb_set_warnings(sb_view_gl_tests)
    add_test(NAME view.gl COMMAND ${SB_XVFB_RUN} -a -s "-screen 0 1280x1024x24" $<TARGET_FILE:sb_view_gl_tests>)
    set_tests_properties(view.gl PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=xcb;LIBGL_ALWAYS_SOFTWARE=1")
  else()
    message(STATUS "xvfb-run not found: the view.gl test (3D drawing) is off")
  endif()
endif()

# The desktop shell and its panels, driven without a screen.
if(TARGET sb_app_core)
  add_executable(sb_app_tests app/main.cpp app/test_shell.cpp app/test_grid_plugin.cpp app/test_axes.cpp
  app/test_view_options.cpp app/test_constrain.cpp app/test_movehandles.cpp app/test_parameters_panel.cpp
  app/test_timeline_bar.cpp app/test_measure_tool.cpp app/test_samples.cpp app/test_updates.cpp app/test_crash_report.cpp
  app/test_background.cpp
  app/test_drawings.cpp)
  # The sketcher's constraint rules (Constrain.h) are tested on their own too.
  target_include_directories(sb_app_tests PRIVATE "${PROJECT_SOURCE_DIR}/plugins/sketcher")
  target_link_libraries(sb_app_tests PRIVATE Catch2::Catch2 sb_app_core sb::kernel_occt sb::view
    sb::plugin_modeling sb::plugin_featuretree sb::plugin_properties sb::plugin_viewoptions sb::plugin_axes sb::plugin_grid sb::plugin_viewer
    sb::plugin_sketcher sb::plugin_movehandles sb::plugin_parameters sb::plugin_timeline sb::plugin_measure sb::plugin_drawings sb::sketch_planegcs)
  sb_set_warnings(sb_app_tests)
  # File > Open Sample's designs, made by the build (cmake/SbSamples.cmake).
  if(TARGET sb_samples)
    add_dependencies(sb_app_tests sb_samples)
    target_compile_definitions(sb_app_tests PRIVATE SB_TEST_SAMPLES="${SB_SAMPLES_DIR}")
  endif()
  if(WIN32)
    # Qt's DLLs and plugins (including the offscreen platform) and ADS, next to the .exe.
    add_custom_command(TARGET sb_app_tests POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:sb_app_tests> $<TARGET_FILE_DIR:sb_app_tests>
      COMMAND_EXPAND_LISTS)
    if(SB_WINDEPLOYQT)
      add_custom_command(TARGET sb_app_tests POST_BUILD
        COMMAND "${SB_WINDEPLOYQT}" --no-translations --no-compiler-runtime "$<TARGET_FILE:sb_app_tests>"
        VERBATIM)
    endif()
    # windeployqt copies only the "windows" platform plugin, but the tests run
    # with QT_QPA_PLATFORM=offscreen: copy that plugin too, so the tests work
    # on any computer, not just where QT_PLUGIN_PATH points into Qt.
    if(TARGET Qt6::QOffscreenIntegrationPlugin)
      add_custom_command(TARGET sb_app_tests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:sb_app_tests>/platforms"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:Qt6::QOffscreenIntegrationPlugin>"
                "$<TARGET_FILE_DIR:sb_app_tests>/platforms"
        VERBATIM)
    endif()
  endif()
  catch_discover_tests(sb_app_tests DISCOVERY_MODE PRE_TEST
    PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
  # The desktop app with big designs open (tests/load/README.md): each design is
  # its own test, like load.*, timed against tests/load/budgets.json.
  if(SB_WITH_OCCT)
    add_executable(sb_app_load_tests load/app/main.cpp load/app/AppLoad.cpp load/app/test_app_pegboard.cpp
      load/app/test_app_robot.cpp load/LoadRun.cpp load/Designs.cpp)
    target_include_directories(sb_app_load_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/load")
    target_link_libraries(sb_app_load_tests PRIVATE Catch2::Catch2 sb_app_core sb::io sb::kernel_occt sb::view
      sb::plugin_modeling sb::plugin_featuretree sb::plugin_properties sb::plugin_viewoptions sb::plugin_axes
      sb::plugin_grid sb::plugin_viewer sb::plugin_sketcher sb::plugin_movehandles sb::plugin_parameters
      sb::plugin_timeline sb::plugin_measure sb::plugin_drawings sb::sketch_planegcs nlohmann_json::nlohmann_json)
    target_compile_definitions(sb_app_load_tests PRIVATE
      SB_LOAD_BUDGETS="${CMAKE_CURRENT_SOURCE_DIR}/load/budgets.json"
      SB_LOAD_RESULTS_DIR="${CMAKE_BINARY_DIR}/load")
    sb_set_warnings(sb_app_load_tests)
    if(WIN32)
      target_link_libraries(sb_app_load_tests PRIVATE psapi)
      add_custom_command(TARGET sb_app_load_tests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:sb_app_load_tests> $<TARGET_FILE_DIR:sb_app_load_tests>
        COMMAND_EXPAND_LISTS)
      if(SB_WINDEPLOYQT)
        add_custom_command(TARGET sb_app_load_tests POST_BUILD
          COMMAND "${SB_WINDEPLOYQT}" --no-translations --no-compiler-runtime "$<TARGET_FILE:sb_app_load_tests>"
          VERBATIM)
      endif()
      if(TARGET Qt6::QOffscreenIntegrationPlugin)
        add_custom_command(TARGET sb_app_load_tests POST_BUILD
          COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:sb_app_load_tests>/platforms"
          COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:Qt6::QOffscreenIntegrationPlugin>"
                  "$<TARGET_FILE_DIR:sb_app_load_tests>/platforms"
          VERBATIM)
      endif()
    endif()
    foreach(design app_pegboard app_robot)
      add_test(NAME load.${design} COMMAND sb_app_load_tests "[${design}]")
      set_tests_properties(load.${design} PROPERTIES LABELS load ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endforeach()
  endif()
  # The app tests tagged [gl] again, with the real 3D view, on a virtual screen
  # (SB_SCREEN keeps main.cpp from turning the screen off).
  if(SB_XVFB_RUN)
    add_test(NAME app.gl COMMAND ${SB_XVFB_RUN} -a -s "-screen 0 1280x1024x24" $<TARGET_FILE:sb_app_tests> "[gl]")
    set_tests_properties(app.gl PROPERTIES ENVIRONMENT "SB_SCREEN=1;QT_QPA_PLATFORM=xcb;LIBGL_ALWAYS_SOFTWARE=1")
  endif()
  # The tutorial videos' scripts (tools/videos/): each plays to the end on the
  # real app, fast, and makes what its guide page makes.
  if(SB_XVFB_RUN AND Python3_FOUND AND TARGET sketchbillet AND TARGET sketchbillet_cli)
    file(GLOB SB_VIDEO_SCRIPTS CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/tools/videos/scripts/*.json")
    foreach(script_file IN LISTS SB_VIDEO_SCRIPTS)
      get_filename_component(script_name "${script_file}" NAME_WE)
      add_test(NAME "videos.${script_name}"
        COMMAND Python3::Interpreter -I ${PROJECT_SOURCE_DIR}/tools/videos/make_videos.py --check
                --sketchbillet-app $<TARGET_FILE:sketchbillet> --sketchbillet-cli $<TARGET_FILE:sketchbillet_cli>
                ${script_name})
    endforeach()
  endif()
endif()

# Load and performance tests (docs/design/load-tests.md, tests/load/README.md):
# big designs, each at two sizes, against tests/load/budgets.json. Each design
# is its own ctest test, so its most memory used is its own. Small sizes run
# every time; SB_LOAD=full (ctest --preset load) runs the full ones.
if(SB_WITH_OCCT)
  add_executable(sb_load_tests load/LoadRun.cpp load/Designs.cpp load/test_pegboard.cpp
    load/test_pattern_plate.cpp load/test_traced_panel.cpp load/test_parameters.cpp load/test_robot.cpp
    load/test_drawing.cpp)
  target_link_libraries(sb_load_tests PRIVATE Catch2::Catch2WithMain sb::core sb::model sb::io sb::kernel_occt
    sb::sketch_planegcs nlohmann_json::nlohmann_json)
  if(WIN32)
    target_link_libraries(sb_load_tests PRIVATE psapi)
    add_custom_command(TARGET sb_load_tests POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:sb_load_tests> $<TARGET_FILE_DIR:sb_load_tests>
      COMMAND_EXPAND_LISTS)
  endif()
  target_compile_definitions(sb_load_tests PRIVATE
    SB_LOAD_BUDGETS="${CMAKE_CURRENT_SOURCE_DIR}/load/budgets.json"
    SB_LOAD_RESULTS_DIR="${CMAKE_BINARY_DIR}/load")
  sb_set_warnings(sb_load_tests)
  foreach(design pegboard pattern_plate traced_panel parameters robot drawing)
    add_test(NAME load.${design} COMMAND sb_load_tests "[${design}]")
    set_tests_properties(load.${design} PROPERTIES LABELS load)
  endforeach()
endif()
