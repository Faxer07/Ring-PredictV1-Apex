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
find_package(OpenCV REQUIRED COMPONENTS core imgproc imgcodecs features2d calib3d)

# nlohmann/json: the system package when there is one, else fetched at configure time
find_package(nlohmann_json 3.10 QUIET)
if(NOT nlohmann_json_FOUND)
  include(FetchContent)
  FetchContent_Declare(json URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz)
  FetchContent_MakeAvailable(json)
endif()

if(MSVC)
  add_compile_options(/W4 /utf-8 /permissive-)
  add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN _USE_MATH_DEFINES)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# ---- ringcore: everything that is not a window. The tests link against this.
add_library(ringcore STATIC
  src/DataModels.cpp src/DataModels.h
  src/PredictionEngine.cpp src/PredictionEngine.h
  src/GameState.cpp src/GameState.h
  src/SettingsManager.cpp src/SettingsManager.h
  src/Hotkey.cpp src/Hotkey.h
  src/HotkeyManager.cpp src/HotkeyManager.h
  src/PoiStats.cpp src/PoiStats.h
  src/PoiCopy.cpp src/PoiCopy.h
)
target_include_directories(ringcore PUBLIC src)
target_link_libraries(ringcore PUBLIC Qt6::Core nlohmann_json::nlohmann_json)
# The data files the app starts from, and goes back to on "Reset Data to Defaults"
qt_add_resources(ringcore "defaults" PREFIX "/defaults" BASE data
  FILES data/maps.json data/zoneStats.json data/recordedGames.json)

# ---- ringvision: reading screenshots. Kept apart so the data and the math build without OpenCV.
add_library(ringvision STATIC src/MapDetector.cpp src/MapDetector.h)
target_link_libraries(ringvision PUBLIC ringcore ${OpenCV_LIBS})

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
  src/ScreenshotManager.cpp src/ScreenshotManager.h
  src/OwnWindows.cpp src/OwnWindows.h
  src/CaptureFlow.cpp src/CaptureFlow.h
  src/AppWindow.cpp src/AppWindow.h
)
target_link_libraries(ringui PUBLIC ringvision Qt6::Widgets Qt6::Concurrent)
if(WIN32)
  target_link_libraries(ringui PUBLIC dwmapi)      # asks which windows are in front of this app's (src/OwnWindows.cpp)
endif()
# Fonts, the style sheet and the map pictures travel inside the program
file(GLOB RP_IMAGES CONFIGURE_DEPENDS resources/images/*.webp)
qt_add_resources(ringui "assets" PREFIX "/" BASE resources OPTIONS -no-compress
  FILES resources/fonts/Cousine-Regular.ttf resources/fonts/Cousine-Bold.ttf
        resources/stylesheets/theme.qss ${RP_IMAGES})

if(RP_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
