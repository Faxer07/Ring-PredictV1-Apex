# The two WebAssembly modules of the web version, built with Emscripten by web/tools/build-engine.sh:
#   odds    the session, the odds and the sentences: small, loaded with the page
#   reader  the map reader with OpenCV: larger, loaded in the background
#
# A build puts odds.js, odds.wasm, reader.js and reader.wasm into web/site/engine (RP_OUT).
cmake_minimum_required(VERSION 3.21)
project(RingPredictorWeb LANGUAGES CXX)

if(NOT EMSCRIPTEN)
  message(FATAL_ERROR "This folder is built with Emscripten: emcmake cmake -S web/engine ...")
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -DNDEBUG")
set(RP_OUT "${CMAKE_CURRENT_SOURCE_DIR}/../site/engine" CACHE PATH "Where the modules go")

# nlohmann/json is headers only. The system's copy is copied out of the system's include folder, which the browser's
# compiler must not see.
find_path(RP_JSON nlohmann/json.hpp PATHS /usr/include /usr/local/include NO_CMAKE_FIND_ROOT_PATH)
if(RP_JSON)
  file(COPY "${RP_JSON}/nlohmann" DESTINATION "${CMAKE_BINARY_DIR}/include")
else()
  include(FetchContent)
  FetchContent_Declare(json URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz)
  FetchContent_MakeAvailable(json)
  file(COPY "${json_SOURCE_DIR}/include/nlohmann" DESTINATION "${CMAKE_BINARY_DIR}/include")
endif()

set(SRC "${CMAKE_CURRENT_SOURCE_DIR}/../../src")
set(CORE ${SRC}/DataModels.cpp ${SRC}/PredictionEngine.cpp ${SRC}/Words.cpp ${SRC}/PoiStats.cpp ${SRC}/Session.cpp ${SRC}/Reading.cpp)

function(rp_module name)
  add_executable(${name} ${ARGN})
  target_include_directories(${name} PRIVATE ${SRC} ${CMAKE_CURRENT_SOURCE_DIR} SYSTEM "${CMAKE_BINARY_DIR}/include")
  target_compile_options(${name} PRIVATE -msimd128 -fwasm-exceptions -Wall -Wextra)
  target_link_options(${name} PRIVATE -msimd128 -fwasm-exceptions -O3
    -sMODULARIZE -sEXPORT_ES6 -sENVIRONMENT=worker,node -sFILESYSTEM=0 -sDYNAMIC_EXECUTION=0
    -sALLOW_MEMORY_GROWTH -sSTACK_SIZE=1MB
    -sEXPORTED_FUNCTIONS=_malloc,_free -sEXPORTED_RUNTIME_METHODS=HEAPU8,UTF8ToString,stringToNewUTF8)
  set_target_properties(${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${RP_OUT}")
endfunction()

rp_module(odds odds_main.cpp Odds.cpp ${SRC}/PoiPage.cpp ${CORE})

find_package(OpenCV REQUIRED COMPONENTS core imgproc features2d NO_CMAKE_FIND_ROOT_PATH)
rp_module(reader reader_main.cpp Reader.cpp ${SRC}/MapDetector.cpp ${SRC}/MapFinder.cpp ${SRC}/MapSheet.cpp ${SRC}/RingReader.cpp ${CORE})
target_include_directories(reader SYSTEM PRIVATE ${OpenCV_INCLUDE_DIRS})
target_compile_options(reader PRIVATE -Wno-deprecated-anon-enum-enum-conversion)
target_link_options(reader PRIVATE -sINITIAL_MEMORY=64MB)
target_link_libraries(reader PRIVATE ${OpenCV_LIBS})
