cmake_minimum_required(VERSION 3.21)
project(Ring_PredictV2 VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

option(RP_BUILD_TESTS "Build the unit tests" ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Concurrent)
find_package(OpenCV REQUIRED COMPONENTS core imgproc imgcodecs features2d)

# nlohmann/json: the system package when there is one, else fetched at configure time
find_package(nlohmann_json 3.10 QUIET)
if(NOT nlohmann_json_FOUND)
  include(FetchContent)
  FetchContent_Declare(json URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz)
  FetchContent_MakeAvailable(json)
endif()

if(MSVC)
  add_compile_options(/W4 /utf-8 /permissive- /bigobj)
  add_compile_definitions(_USE_MATH_DEFINES)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
  if(MINGW)
    add_compile_options(-Wa,-mbig-obj)
  endif()
endif()
if(WIN32)
  add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
endif()

# ---- ringcore: everything that is not a window. The tests link against this.
add_library(ringcore STATIC
  src/DataModels.cpp src/DataModels.h
  src/DataStore.cpp src/DataStore.h
  src/PredictionEngine.cpp src/PredictionEngine.h
  src/Words.cpp src/Words.h
  src/Session.cpp src/Session.h
  src/Reading.cpp src/Reading.h
  src/PoiStats.cpp src/PoiStats.h
  src/PoiPage.cpp src/PoiPage.h
  src/GameState.cpp src/GameState.h
  src/SettingsManager.cpp src/SettingsManager.h
  src/Hotkey.cpp src/Hotkey.h
  src/HotkeyManager.cpp src/HotkeyManager.h
  src/PoiCopy.cpp src/PoiCopy.h
)
target_include_directories(ringcore PUBLIC src)
target_link_libraries(ringcore PUBLIC Qt6::Core nlohmann_json::nlohmann_json)
# The data files the app starts from, and goes back to on "Reset Data to Defaults"
qt_add_resources(ringcore "defaults" PREFIX "/defaults" BASE data
  FILES data/maps.json data/zoneStats.json data/recordedGames.json data/README.md)

# ---- ringweb: what the phone version asks for in the browser (web/). Built here as well so that it is tested with the rest.
add_library(ringweb STATIC web/engine/Odds.cpp web/engine/Odds.h)
target_include_directories(ringweb PUBLIC web/engine)
target_link_libraries(ringweb PUBLIC ringcore)

# ---- ringvision: reading screenshots. Kept apart so the data and the math build without OpenCV.
add_library(ringvision STATIC
  src/MapDetector.cpp src/MapDetector.h
  src/MapFinder.cpp src/MapFinder.h
  src/MapSheet.cpp src/MapSheet.h
  src/RingReader.cpp src/RingReader.h
)
target_link_libraries(ringvision PUBLIC ringcore ${OpenCV_LIBS})
target_include_directories(ringvision PUBLIC ${OpenCV_INCLUDE_DIRS})

# ---- ringui: the windows. A library, so the tests can drive the same widgets the program shows.
add_library(ringui STATIC
  src/Theme.cpp src/Theme.h
  src/MapPictures.cpp src/MapPictures.h
  src/MapRenderer.cpp src/MapRenderer.h
  src/Widgets.cpp src/Widgets.h
  src/HomePage.cpp src/HomePage.h
  src/MapsPage.cpp src/MapsPage.h
  src/PoiDetailPage.cpp src/PoiDetailPage.h
  src/SettingsPage.cpp src/SettingsPage.h
  src/HotkeyBackends.cpp src/HotkeyBackends.h
  src/OverlayWindow.cpp src/OverlayWindow.h
  src/ScreenGrab.cpp src/ScreenGrab.h
  src/DesktopDuplication.cpp src/DesktopDuplication.h
  src/ScreenshotManager.cpp src/ScreenshotManager.h
  src/OwnWindows.cpp src/OwnWindows.h
  src/MakeWay.cpp src/MakeWay.h
  src/CaptureCards.cpp src/CaptureCards.h
  src/CaptureFlow.cpp src/CaptureFlow.h
  src/AppWindow.cpp src/AppWindow.h
  src/App.cpp src/App.h
)
target_link_libraries(ringui PUBLIC ringvision Qt6::Widgets Qt6::Concurrent)
if(WIN32)
  target_link_libraries(ringui PUBLIC
    dwmapi                                         # asks which windows are in front of this app's (src/OwnWindows.cpp)
    d3d11 dxgi dxguid)                             # the frame a monitor has just shown (src/DesktopDuplication.cpp)
endif()
# Fonts, the style sheet and the map pictures travel inside the program
file(GLOB RP_IMAGES CONFIGURE_DEPENDS resources/images/*.webp)
qt_add_resources(ringui "assets" PREFIX "/" BASE resources OPTIONS -no-compress
  FILES resources/fonts/Barlow-Regular.ttf resources/fonts/Barlow-Medium.ttf resources/fonts/Barlow-SemiBold.ttf
        resources/fonts/BarlowSemiCondensed-SemiBold.ttf resources/fonts/BarlowSemiCondensed-Bold.ttf
        resources/stylesheets/theme.qss ${RP_IMAGES})
if(WIN32)
  # How Qt draws text on Windows. In this library, so that the tests run with it as well.
  qt_add_resources(ringui "platform" PREFIX "/qt/etc" BASE resources FILES resources/qt.conf)
endif()

# ---- The program
qt_add_executable(Ring_PredictV2 WIN32 src/main.cpp)
target_link_libraries(Ring_PredictV2 PRIVATE ringui)
target_compile_definitions(Ring_PredictV2 PRIVATE RP_VERSION="${PROJECT_VERSION}")
if(WIN32)
  target_sources(Ring_PredictV2 PRIVATE resources/app.rc)    # the icon of the .exe
endif()

# ---- cmake --install <build> --prefix <folder>: the program with what it reads beside it
#   <folder>/bin/Ring_PredictV2(.exe)
#   <folder>/bin/data/                         maps.json, zoneStats.json, recordedGames.json and how to edit them
#   <folder>/bin/resources/stylesheets/        theme.qss: the colors, for those who want others
#   <folder>/bin/README.md, <folder>/bin/docs/ how to use it, the manual test and the pictures for it
# On Windows the Qt and OpenCV libraries and Qt's plugins are copied beside the program as well (see below), and with
# Visual Studio its runtime libraries too: the PC the folder is copied to may have none, or older ones, and with an
# older one the program can crash.
include(GNUInstallDirs)
install(TARGETS Ring_PredictV2 RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/maps.json data/zoneStats.json data/recordedGames.json data/README.md DESTINATION ${CMAKE_INSTALL_BINDIR}/data)
install(FILES resources/stylesheets/theme.qss DESTINATION ${CMAKE_INSTALL_BINDIR}/resources/stylesheets)
install(FILES README.md DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY docs DESTINATION ${CMAKE_INSTALL_BINDIR})
if(MSVC)
  set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ${CMAKE_INSTALL_BINDIR})
  include(InstallRequiredSystemLibraries)
endif()

# ---- Windows: the program starts from Explorer straight out of the build folder
# After each build, and again after an install, cmake/DeployWindows.cmake copies beside the program the libraries
# it links to (OpenCV, Qt) and runs Qt's windeployqt for the plugins. -DRP_DEPLOY=OFF leaves the build folder alone.
if(WIN32)
  option(RP_DEPLOY "Copy the Qt and OpenCV libraries beside the program after each build" ON)
  if(NOT RP_WINDEPLOYQT AND TARGET Qt6::qmake)
    get_target_property(rp_qmake Qt6::qmake IMPORTED_LOCATION)
    get_filename_component(rp_qt_bin "${rp_qmake}" DIRECTORY)
    find_program(RP_WINDEPLOYQT NAMES windeployqt windeployqt6 HINTS "${rp_qt_bin}")
  endif()
  set(rp_dll_list "${CMAKE_BINARY_DIR}/runtime-dlls-$<CONFIG>.txt")
  file(GENERATE OUTPUT "${rp_dll_list}" CONTENT "$<JOIN:$<TARGET_RUNTIME_DLLS:Ring_PredictV2>,\n>\n")
  # Visual Studio's runtime libraries are on the PC that builds, and are installed above
  set(rp_deploy "${CMAKE_COMMAND}" "-DRP_WINDEPLOYQT=${RP_WINDEPLOYQT}" "-DRP_DLL_LIST=${rp_dll_list}" "-DRP_HAS_RUNTIME=$<BOOL:${MSVC}>")
  if(RP_DEPLOY)
    add_custom_command(TARGET Ring_PredictV2 POST_BUILD
      COMMAND ${rp_deploy} "-DRP_EXE=$<TARGET_FILE:Ring_PredictV2>" -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/DeployWindows.cmake"
      COMMENT "Copying the Qt and OpenCV libraries beside the program"
      VERBATIM)
  endif()
  install(CODE "execute_process(COMMAND \"${CMAKE_COMMAND}\" \"-DRP_WINDEPLOYQT=${RP_WINDEPLOYQT}\" \"-DRP_DLL_LIST=${rp_dll_list}\" \"-DRP_HAS_RUNTIME=$<BOOL:${MSVC}>\"
    \"-DRP_EXE=\${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_BINDIR}/$<TARGET_FILE_NAME:Ring_PredictV2>\"
    -P \"${CMAKE_CURRENT_SOURCE_DIR}/cmake/DeployWindows.cmake\")")
endif()

if(RP_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
