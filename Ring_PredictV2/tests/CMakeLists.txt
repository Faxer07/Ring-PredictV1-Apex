find_package(Qt6 REQUIRED COMPONENTS Test)

# One executable per test file. Tests read the shipped data straight from the source tree.
# On Windows, Qt sends a test's words to the debugger when there is no console, as under CTest: the last variable
# brings them to where they can be read.
function(rp_test name)
  add_executable(${name} ${name}.cpp)
  target_link_libraries(${name} PRIVATE ringcore Qt6::Test ${ARGN})
  target_compile_definitions(${name} PRIVATE
    RP_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
    RP_DATA_DIR="${PROJECT_SOURCE_DIR}/data"
    RP_IMAGES_DIR="${PROJECT_SOURCE_DIR}/resources/images"
    RP_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
  add_test(NAME ${name} COMMAND ${name})
  set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1")
endfunction()

rp_test(tst_datamodels)
rp_test(tst_engine)
rp_test(tst_gamestate)
rp_test(tst_settings)
rp_test(tst_hotkeys)
rp_test(tst_poistats)
rp_test(tst_detector ringvision)
rp_test(tst_realscreens ringvision)
rp_test(tst_rings ringvision)
rp_test(tst_theme ringui)
rp_test(tst_maprenderer ringui)
rp_test(tst_widgets ringui)
rp_test(tst_home ringui)
rp_test(tst_maps ringui)
rp_test(tst_settingspage ringui)
rp_test(tst_hotkeybackend ringui)
rp_test(tst_overlay ringui)
rp_test(tst_screengrab ringui)
if(WIN32)
  rp_test(tst_desktop ringui)                      # on the desktop itself: is what was painted there in the picture?
  set_tests_properties(tst_desktop PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=windows;QT_FORCE_STDERR_LOGGING=1")
endif()
rp_test(tst_capture ringui)
rp_test(tst_captureflow ringui)
rp_test(tst_appwindow ringui)
rp_test(tst_app ringui)

# Not a test: writes the sample screenshots of docs/samples
add_executable(rp_samples samples.cpp)
target_link_libraries(rp_samples PRIVATE ringui)
target_compile_definitions(rp_samples PRIVATE RP_DATA_DIR="${PROJECT_SOURCE_DIR}/data")

# Not a test: paints the screens into PNG files, to look at them without a display
add_executable(rp_shots shots.cpp)
target_link_libraries(rp_shots PRIVATE ringui)
target_compile_definitions(rp_shots PRIVATE RP_DATA_DIR="${PROJECT_SOURCE_DIR}/data")
