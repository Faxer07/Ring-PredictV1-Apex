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
rp_test(tst_reading)
rp_test(tst_web ringweb)
rp_test(tst_detector ringvision)
rp_test(tst_realscreens ringvision)
rp_test(tst_photos ringvision)
rp_test(tst_rings ringvision)
rp_test(tst_theme ringui)
rp_test(tst_maprenderer ringui)
rp_test(tst_widgets ringui)
rp_test(tst_home ringui)
rp_test(tst_maps ringui)
rp_test(tst_settingspage ringui)
rp_test(tst_hotkeybackend ringui)
rp_test(tst_overlay ringui)
rp_test(tst_makeway ringui)
rp_test(tst_screengrab ringui)
if(WIN32)
  # On the desktop itself, one after the other. tst_desktop: is what was painted there in the picture? tst_desktopapp: the
  # whole app beside a stand-in for the game, and once more as on a PC that shows everything half as big again.
  set(on_the_desktop "QT_QPA_PLATFORM=windows;QT_FORCE_STDERR_LOGGING=1")
  rp_test(tst_desktop ringui)
  rp_test(tst_desktopapp ringui)
  add_test(NAME tst_desktopapp_scaled COMMAND tst_desktopapp)
  set_tests_properties(tst_desktop tst_desktopapp PROPERTIES RUN_SERIAL ON ENVIRONMENT "${on_the_desktop}")
  set_tests_properties(tst_desktopapp_scaled PROPERTIES RUN_SERIAL ON ENVIRONMENT "${on_the_desktop};QT_SCALE_FACTOR=1.5")
endif()
rp_test(tst_capture ringui)
rp_test(tst_captureflow ringui)
rp_test(tst_appwindow ringui)
rp_test(tst_app ringui)
# These look at the clock: is the map seen on its way while it glides, is the overlay still there after 150 milliseconds, is
# a prediction there in time? On a machine that several programs share such a moment can pass unseen, so they run alone.
set_tests_properties(tst_engine tst_maprenderer tst_makeway PROPERTIES RUN_SERIAL ON)
if(WIN32)
  # Text on the Windows desktop, where Qt left to itself draws it in other ways than the tests above have it: are the
  # typefaces the right ones, does every letter stand in its place, is it smoothed in gray, and does all text find its room?
  function(rp_on_the_desktop_too name)
    add_test(NAME tst_desktop_${name} COMMAND tst_${name} ${ARGN})
    set_tests_properties(tst_desktop_${name} PROPERTIES RUN_SERIAL ON ENVIRONMENT "${on_the_desktop}")
  endfunction()
  rp_on_the_desktop_too(theme)
  add_test(NAME tst_desktop_theme_scaled COMMAND tst_theme)
  set_tests_properties(tst_desktop_theme_scaled PROPERTIES RUN_SERIAL ON ENVIRONMENT "${on_the_desktop};QT_SCALE_FACTOR=1.5")
  rp_on_the_desktop_too(overlay nothingIsCutAtAnySize)
  rp_on_the_desktop_too(home nothingIsCutOrCoveredAtAnySize theAlternativesStandBesideEachOtherWhereThereIsRoom
    otherHotkeysFindTheirRoomAtOnce theWholePageFitsTheWindowItOpensWith)
  rp_on_the_desktop_too(maps nothingOnTheMapsPageIsCutOrCoveredAtAnySize nothingOnTheLocationPageIsCutOrCoveredAtAnySize
    theMapGetsTheRoomThereIs)
  rp_on_the_desktop_too(settingspage nothingOnThePageIsCutOrCoveredAtAnySize)
  rp_on_the_desktop_too(captureflow theCardFitsEveryColumn theCardOfAMissFitsEveryColumn)
endif()

# Not a test: writes the sample screenshots of docs/samples
add_executable(rp_samples samples.cpp)
target_link_libraries(rp_samples PRIVATE ringui)
target_compile_definitions(rp_samples PRIVATE RP_DATA_DIR="${PROJECT_SOURCE_DIR}/data")

# Not a test: paints the screens into PNG files, to look at them without a display
add_executable(rp_shots shots.cpp)
target_link_libraries(rp_shots PRIVATE ringui)
target_compile_definitions(rp_shots PRIVATE RP_DATA_DIR="${PROJECT_SOURCE_DIR}/data")
