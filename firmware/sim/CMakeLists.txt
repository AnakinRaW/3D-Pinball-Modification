# The Arcade's WebAssembly module: the firmware's lamps component and lighting driver, its screen
# component with LVGL, its video player, its touch driver and its game host with the host's screens
# and the built-in game, from firmware/src, with the simulated output stage,
# display and touch controller of fakes/ in place of the hardware, and the YAML tree that checks a
# machine config as the config component reads it.
# Built with Emscripten through emcmake, as tools/arcade's "npm run wasm" runs it.
cmake_minimum_required(VERSION 3.24)
project(pinball_simulator C CXX)

if(NOT EMSCRIPTEN)
    message(FATAL_ERROR "The simulator builds with Emscripten: emcmake cmake ...")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_EXTENSIONS ON)
set(FIRMWARE ${CMAKE_CURRENT_SOURCE_DIR}/..)

# FastLED at the version platformio.ini pins
include(FetchContent)
FetchContent_Declare(fastled
    GIT_REPOSITORY https://github.com/FastLED/FastLED.git
    GIT_TAG 3.10.10
    GIT_SHALLOW TRUE
    # the simulator lists FastLED's files itself, so FastLED's CMakeLists stays unread
    SOURCE_SUBDIR none)
FetchContent_MakeAvailable(fastled)
set(FASTLED_SRC ${fastled_SOURCE_DIR}/src)

# LVGL at the version platformio.ini pins, with the firmware's lv_conf.h
FetchContent_Declare(lvgl
    GIT_REPOSITORY https://github.com/lvgl/lvgl.git
    GIT_TAG v9.6.1
    GIT_SHALLOW TRUE
    # the simulator lists LVGL's files itself, so LVGL's CMakeLists stays unread
    SOURCE_SUBDIR none)
FetchContent_MakeAvailable(lvgl)
file(GLOB_RECURSE LVGL_SOURCES CONFIGURE_DEPENDS ${lvgl_SOURCE_DIR}/src/*.c)
add_library(lvgl STATIC ${LVGL_SOURCES})
target_include_directories(lvgl PUBLIC ${lvgl_SOURCE_DIR} ${FIRMWARE}/include)
target_compile_definitions(lvgl PUBLIC LV_CONF_INCLUDE_SIMPLE)
target_compile_options(lvgl PRIVATE -w -O2)

# ArduinoJson at the version platformio.ini pins, which writes the replays' JSON. It is headers only
FetchContent_Declare(arduinojson
    GIT_REPOSITORY https://github.com/bblanchon/ArduinoJson.git
    GIT_TAG v7.4.3
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR none)
FetchContent_MakeAvailable(arduinojson)
add_library(arduinojson INTERFACE)
target_include_directories(arduinojson INTERFACE ${arduinojson_SOURCE_DIR}/src)

# libyaml at the commit platformio.ini pins, with the version defines it takes there
FetchContent_Declare(libyaml
    GIT_REPOSITORY https://github.com/yaml/libyaml.git
    GIT_TAG 1ebd83d894d4fc476a23977e85a2164c28aadf6b
    # the simulator lists libyaml's files itself, so libyaml's own CMakeLists stays unread
    SOURCE_SUBDIR none)
FetchContent_MakeAvailable(libyaml)
# libyaml's input buffer at 1 KB, as the firmware's builds set it
find_package(Python3 REQUIRED COMPONENTS Interpreter)
execute_process(
    COMMAND ${Python3_EXECUTABLE} ${FIRMWARE}/tools/libyaml-buffers.py ${libyaml_SOURCE_DIR}/src/yaml_private.h
    COMMAND_ERROR_IS_FATAL ANY)
file(GLOB LIBYAML_SOURCES ${libyaml_SOURCE_DIR}/src/*.c)
add_library(yaml STATIC ${LIBYAML_SOURCES})
target_include_directories(yaml PUBLIC ${libyaml_SOURCE_DIR}/include)
target_compile_definitions(yaml
    PUBLIC YAML_DECLARE_STATIC
    PRIVATE YAML_VERSION_MAJOR=0 YAML_VERSION_MINOR=2 YAML_VERSION_PATCH=7
            YAML_VERSION_STRING="0.2.7")
target_compile_options(yaml PRIVATE -w -O2)

# FastLED builds as a few files that each include a part of the library
add_library(fastled STATIC
    ${FASTLED_SRC}/fl/build/src.cpp
    ${FASTLED_SRC}/fl/build/fl.stl+.cpp
    ${FASTLED_SRC}/fl/build/fl.gfx+.cpp
    ${FASTLED_SRC}/fl/build/fl.math+.cpp
    ${FASTLED_SRC}/fl/build/fl.system+.cpp
    ${FASTLED_SRC}/fl/build/fl.log+.cpp
    ${FASTLED_SRC}/fl/build/fl.channels+.cpp
    ${FASTLED_SRC}/fl/build/fl.task+.cpp)
target_include_directories(fastled PUBLIC ${FASTLED_SRC})
# the firmware's fake Arduino.h gives Serial, so FastLED leaves its Arduino emulation out
target_compile_definitions(fastled PUBLIC FASTLED_NO_ARDUINO_STUBS)
target_compile_options(fastled PRIVATE -w -O2)

# the host screens' fonts, which tools/fonts.py writes
file(GLOB HOST_FONTS CONFIGURE_DEPENDS ${FIRMWARE}/src/components/fonts/*.c)
file(GLOB_RECURSE HOST_VIEWS CONFIGURE_DEPENDS ${FIRMWARE}/src/host/views/*.cpp)
# the host and the host's screens, which run the built-in game
file(GLOB HOST_SOURCES CONFIGURE_DEPENDS ${FIRMWARE}/src/host/*.cpp)
# The game interpreter with its rules, which the built-in game runs on.
file(GLOB_RECURSE RULES_SOURCES CONFIGURE_DEPENDS ${FIRMWARE}/src/game/rules/*.cpp)
# The game check's rule analysis and its runs with random events, which the machine never runs.
file(GLOB ANALYSIS_SOURCES CONFIGURE_DEPENDS ${FIRMWARE}/analysis/*.cpp)
# The operator test, the status lines and the IR recorder reach the machine's drivers, which the
# Arcade has no part of. The test's pages show in the gallery and in the live view, which fill the
# test's views alone. The main task's helpers wait on FreeRTOS and feed the watchdog, which only
# the Teensy has.
list(REMOVE_ITEM HOST_SOURCES ${FIRMWARE}/src/host/operator-test.cpp
     ${FIRMWARE}/src/host/status-lines.cpp ${FIRMWARE}/src/host/main-helpers.cpp
     ${FIRMWARE}/src/host/ir-recorder.cpp)

add_executable(simulator
    simulator.cpp
    screen-simulator.cpp
    video-simulator.cpp
    host-simulator.cpp
    rule-trace.cpp
    fastled-platform.cpp
    ${HOST_SOURCES}
    ${FIRMWARE}/src/game/card-games.cpp
    ${FIRMWARE}/src/game/free-play.cpp
    ${FIRMWARE}/src/game/game-lights.cpp
    ${FIRMWARE}/src/game/players-strip.cpp
    ${FIRMWARE}/src/components/score-text.cpp
    ${FIRMWARE}/src/game/games.cpp
    ${FIRMWARE}/src/game/mode-stack.cpp
    ${RULES_SOURCES}
    ${ANALYSIS_SOURCES}
    ${FIRMWARE}/src/core/device-monitor.cpp
    ${FIRMWARE}/src/components/picture-memory.cpp
    ${FIRMWARE}/src/components/bumpers.cpp
    ${FIRMWARE}/src/components/hit-targets.cpp
    ${FIRMWARE}/src/components/config-settings-targets.cpp
    ${FIRMWARE}/src/drivers/contacts.cpp
    ${FIRMWARE}/src/io/port-expander.cpp
    ${FIRMWARE}/src/components/rotating-sea-lion.cpp
    ${FIRMWARE}/src/components/screen.cpp
    ${FIRMWARE}/src/components/flipper-focus.cpp
    ${FIRMWARE}/src/components/file-system.cpp
    ${FIRMWARE}/src/components/sounds.cpp
    ${FIRMWARE}/src/components/video-player.cpp
    ${FIRMWARE}/src/components/controls.cpp
    ${FIRMWARE}/src/components/slide.cpp
    ${FIRMWARE}/src/components/slide-reader.cpp
    ${FIRMWARE}/src/components/slide-files.cpp
    ${FIRMWARE}/src/drivers/sound-channel.cpp
    ${FIRMWARE}/src/core/event-queue.cpp
    ${FIRMWARE}/src/drivers/driver-base.cpp
    ${FIRMWARE}/src/drivers/storage-service.cpp
    ${FIRMWARE}/src/drivers/touch.cpp
    ${FIRMWARE}/src/drivers/backlight.cpp
    ${HOST_VIEWS}
    view-gallery.cpp
    layout-simulator.cpp
    game-schema.cpp
    game-check.cpp
    ${HOST_FONTS}
    ${FIRMWARE}/src/components/config.cpp
    ${FIRMWARE}/src/components/config-settings-lamps.cpp
    ${FIRMWARE}/src/components/lamps.cpp
    ${FIRMWARE}/src/components/lamp-effects.cpp
    ${FIRMWARE}/src/components/show-player.cpp
    ${FIRMWARE}/src/drivers/lighting.cpp
    ${FIRMWARE}/src/logging/debug-log.cpp
    ${FIRMWARE}/src/logging/debug-output.cpp
    ${FIRMWARE}/src/logging/debug-trace.cpp
    ${FIRMWARE}/src/logging/log-line.cpp
    ${FIRMWARE}/src/logging/logger.cpp
    ${FIRMWARE}/src/logging/warning-list.cpp
    ${FIRMWARE}/src/io/card-appender.cpp
    config-check.cpp
    ${FIRMWARE}/src/components/yaml-tree.cpp)
# A quoted include looks in fakes/ before src/, so the simulated output stage, display, I²C bus and
# PSRAM take the place of the hardware's, as the computer tests' fakes do.
target_compile_options(simulator PRIVATE
    -iquote ${CMAKE_CURRENT_SOURCE_DIR}/fakes
    -Wall -Wextra -Werror -fno-exceptions
    # optimized, so the module loads and runs fast, with the firmware's DEBUG_LOG() on as in its
    # debug build, which never defines NDEBUG
    -O2)
target_include_directories(simulator PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/fakes ${FIRMWARE}/src
    ${FIRMWARE})
target_compile_definitions(simulator PRIVATE DEBUG)
target_link_libraries(simulator PRIVATE fastled lvgl yaml arduinojson)
target_link_options(simulator PRIVATE
    -lembind
    -sMODULARIZE=1
    -sEXPORT_ES6=1
    -sEXPORT_NAME=createSimulator
    -sENVIRONMENT=web,node
    -sALLOW_MEMORY_GROWTH=1
    -O2
    -fno-exceptions)
set_target_properties(simulator PROPERTIES SUFFIX ".mjs")
