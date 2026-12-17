# sketchbillet: the Qt desktop application. The shell (menus, panels, layouts, files)
# is a library so the app tests drive the same code; panels and menu items come
# from plugins. Panels dock through Qt ADS (cmake/SbAds.cmake).
qt_add_library(sb_app_core STATIC
  AppSettings.h
  AppUi.cpp
  AppUi.h
  CrashReport.cpp
  CrashReport.h
  Demo.cpp
  Demo.h
  Icons.cpp
  Icons.h
  Shell.cpp
  Shell.h
  Ribbon.cpp
  Ribbon.h
  Updates.cpp
  Updates.h
  ViewOverlay.cpp
  ViewOverlay.h
)
target_include_directories(sb_app_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(sb_app_core PUBLIC
  Qt6::Widgets Qt6::Svg Qt6::Network ads::qtadvanceddocking-qt6
  sb::core sb::kernel sb::model sb::io sb::plugin sb::ui)
sb_set_warnings(sb_app_core)

# Which builds Help > Check for Updates compares this one with (Updates.h): CI sets
# "release" for version tags and "preview" for main, and the commit it built.
# Copies built by hand have neither, so they never check by themselves.
set(SB_UPDATE_CHANNEL "" CACHE STRING "Update checks: release, preview, or empty for none")
set(SB_BUILD_COMMIT "" CACHE STRING "The commit this copy is built from (for preview update checks)")
if(SB_UPDATE_CHANNEL)
  if(NOT SB_UPDATE_CHANNEL MATCHES "^(release|preview)$")
    message(FATAL_ERROR "SB_UPDATE_CHANNEL must be release, preview or empty, not ${SB_UPDATE_CHANNEL}")
  endif()
  target_compile_definitions(sb_app_core PRIVATE SB_UPDATE_CHANNEL="${SB_UPDATE_CHANNEL}")
endif()
sb_embed_files(sb_app_core HEADER AppIcons.h NAMESPACE sb::icons::app
  FILES icons/new.svg icons/open.svg icons/save.svg icons/undo.svg icons/redo.svg
        icons/dock.svg icons/export.svg icons/check_print.svg icons/copy.svg icons/paste.svg
        icons/save_layout.svg icons/reset_layout.svg)
sb_embed_files(sb_app_core HEADER ImportIcon.h NAMESPACE sb::icons::modeling
  FILES ../../plugins/modeling/icons/import.svg)

# The app's icon: on the .exe on Windows (sketchbillet.rc), on the app in Finder on
# macOS. packaging/icons/ has how to remake them.
if(WIN32)
  set(sb_app_icon "${CMAKE_CURRENT_BINARY_DIR}/sketchbillet.rc")
  file(CONFIGURE OUTPUT "${sb_app_icon}"
    CONTENT "IDI_ICON1 ICON \"${PROJECT_SOURCE_DIR}/packaging/icons/sketchbillet.ico\"\n")
elseif(APPLE)
  set(sb_app_icon "${PROJECT_SOURCE_DIR}/packaging/icons/sketchbillet.icns")
  set_source_files_properties("${sb_app_icon}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
endif()
qt_add_executable(sketchbillet main.cpp FrameTimer.cpp FrameTimer.h ${sb_app_icon})
target_link_libraries(sketchbillet PRIVATE
  sb_app_core sb::kernel_occt sb::view sb::sketch_planegcs
  sb::plugin_modeling sb::plugin_featuretree sb::plugin_properties sb::plugin_viewoptions sb::plugin_axes sb::plugin_grid sb::plugin_viewer sb::plugin_sketcher sb::plugin_movehandles sb::plugin_parameters sb::plugin_timeline sb::plugin_measure sb::plugin_drawings)
sb_set_warnings(sketchbillet)
if(SB_BUILD_COMMIT)
  target_compile_definitions(sketchbillet PRIVATE SB_BUILD_COMMIT="${SB_BUILD_COMMIT}")
endif()

# File > Open Sample's designs, made from the reference parts (cmake/SbSamples.cmake).
if(TARGET sketchbillet_cli)
  include(SbSamples)
  add_dependencies(sketchbillet sb_samples)
  target_compile_definitions(sketchbillet PRIVATE SB_BUILD_SAMPLES="${SB_SAMPLES_DIR}")
endif()
sb_embed_files(sketchbillet HEADER AppLogo.h NAMESPACE sb::icons::app
  FILES ../../packaging/icons/sketchbillet.svg)

set_target_properties(sketchbillet PROPERTIES
  WIN32_EXECUTABLE ON
  MACOSX_BUNDLE ON
  MACOSX_BUNDLE_BUNDLE_NAME "SketchBillet"
  MACOSX_BUNDLE_GUI_IDENTIFIER "org.sketchbillet.SketchBillet"
  MACOSX_BUNDLE_ICON_FILE "sketchbillet.icns"
  MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
  MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
  MACOSX_BUNDLE_COPYRIGHT "SketchBillet contributors, Apache License 2.0"
)

# On Windows, copy Qt's DLLs and plugins next to sketchbillet.exe after each build,
# so the app runs without adding Qt to PATH.
if(WIN32)
  find_program(SB_WINDEPLOYQT windeployqt
    HINTS "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_BINS}" "${QT6_INSTALL_PREFIX}/bin")
  if(SB_WINDEPLOYQT)
    add_custom_command(TARGET sketchbillet POST_BUILD
      COMMAND "${SB_WINDEPLOYQT}" --no-translations --no-compiler-runtime "$<TARGET_FILE:sketchbillet>"
      COMMENT "Copying Qt runtime files next to sketchbillet.exe"
      VERBATIM)
  else()
    message(WARNING "windeployqt not found; run it on sketchbillet.exe by hand to launch the app")
  endif()
endif()

# Windows finds DLLs next to the .exe: copy the ones sketchbillet links (ADS, and Qt
# when it comes from a CMake package) there after each build.
if(WIN32)
  add_custom_command(TARGET sketchbillet POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:sketchbillet> $<TARGET_FILE_DIR:sketchbillet>
    COMMAND_EXPAND_LISTS
    COMMENT "Copying DLLs next to sketchbillet.exe")
  # windeployqt copies only the "windows" platform plugin, but the smoke test and
  # screenshots run with QT_QPA_PLATFORM=offscreen: copy that plugin too, so they work
  # on any computer, not just where QT_PLUGIN_PATH points into Qt.
  if(TARGET Qt6::QOffscreenIntegrationPlugin)
    add_custom_command(TARGET sketchbillet POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:sketchbillet>/platforms"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:Qt6::QOffscreenIntegrationPlugin>"
              "$<TARGET_FILE_DIR:sketchbillet>/platforms"
      VERBATIM)
  endif()
endif()

# Builds the main window without a screen and checks its panels and layouts.
if(SB_BUILD_TESTS)
  add_test(NAME app.smoke COMMAND sketchbillet --smoke-test --settings ${CMAKE_CURRENT_BINARY_DIR}/smoke-settings.ini)
  set_tests_properties(app.smoke PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
  # --trigger waits for menu items to catch up: Box picks the new box, so
  # Duplicate step (which needs a step picked) can be clicked straight after.
  add_test(NAME app.trigger_after_change
           COMMAND sketchbillet --trigger sb.modeling.box,sb.modeling.duplicate --smoke-test
                   --settings ${CMAKE_CURRENT_BINARY_DIR}/trigger-settings.ini)
  # ... and refuses a greyed-out item instead of quietly doing nothing.
  add_test(NAME app.trigger_greyed_out
           COMMAND sketchbillet --trigger sb.modeling.cut --smoke-test
                   --settings ${CMAKE_CURRENT_BINARY_DIR}/trigger-settings.ini)
  set_tests_properties(app.trigger_after_change app.trigger_greyed_out PROPERTIES ENVIRONMENT
                       "QT_QPA_PLATFORM=offscreen")
  set_tests_properties(app.trigger_greyed_out PROPERTIES PASS_REGULAR_EXPRESSION
                       "sb.modeling.cut is greyed out")
  # --time-frames (FrameTimer.h, tools/load/frames.py): without a screen there's
  # no 3D view to time, so it says so; a number it can't use gets an error; and on
  # a virtual screen with Mesa (like view.gl), it times them.
  add_test(NAME app.time_frames_flat
           COMMAND sketchbillet --time-frames 5 --settings ${CMAKE_CURRENT_BINARY_DIR}/frames-settings.ini)
  add_test(NAME app.time_frames_bad
           COMMAND sketchbillet --time-frames 0 --settings ${CMAKE_CURRENT_BINARY_DIR}/frames-settings.ini)
  set_tests_properties(app.time_frames_flat app.time_frames_bad PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
  set_tests_properties(app.time_frames_flat PROPERTIES PASS_REGULAR_EXPRESSION "there's no 3D view to time")
  set_tests_properties(app.time_frames_bad PROPERTIES PASS_REGULAR_EXPRESSION
                       "--time-frames 0 isn't a whole number from 1 to 10000")
  find_program(SB_XVFB_RUN xvfb-run)
  if(SB_XVFB_RUN)
    add_test(NAME app.time_frames
             COMMAND ${SB_XVFB_RUN} -a -s "-screen 0 1280x1024x24" $<TARGET_FILE:sketchbillet> --time-frames 5
                     --settings ${CMAKE_CURRENT_BINARY_DIR}/frames-gl-settings.ini)
    set_tests_properties(app.time_frames PROPERTIES
      ENVIRONMENT "QT_QPA_PLATFORM=xcb;LIBGL_ALWAYS_SOFTWARE=1"
      PASS_REGULAR_EXPRESSION "frames: 5 in [0-9.]+ s, [0-9]+ a second.*slowest frame: [0-9.]+ ms.*graphics: ")
  endif()
  # A crash writes a report the next start finds (tests/app/crash_report_test.cmake).
  foreach(how segfault abort exception)
    if(how STREQUAL "segfault")
      set(expect "What went wrong:** SketchBillet used memory it shouldn't have")
    elseif(how STREQUAL "abort")
      set(expect "What went wrong:** SketchBillet stopped itself")
    else()
      set(expect "What went wrong:** An error nobody caught: a test crash, from --crash-for-test")
    endif()
    add_test(NAME app.crash_report.${how}
             COMMAND ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:sketchbillet> -DDIR=${CMAKE_CURRENT_BINARY_DIR}/crash-${how}
                     -DHOW=${how} "-DEXPECT=${expect}" -P ${PROJECT_SOURCE_DIR}/tests/app/crash_report_test.cmake)
    set_tests_properties(app.crash_report.${how} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
  endforeach()
endif()
