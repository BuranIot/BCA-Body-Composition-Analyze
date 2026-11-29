cmake_minimum_required(VERSION 3.16)
project(mfbia_ui C)

# Pi:        cmake -B build && cmake --build build -j4          -> build/mfbia-ui
# PC window: cmake -B build-sim -DMFBIA_SIM=ON && cmake --build build-sim -j  -> build-sim/mfbia-sim
option(MFBIA_SIM "Build the PC simulator (SDL window) instead of the Pi framebuffer app" OFF)

set(CMAKE_C_STANDARD 11)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# LVGL, downloaded once into the build folder.
# Offline: -DFETCHCONTENT_SOURCE_DIR_LVGL=/path/to/lvgl (a v9.2.2 checkout)
set(LV_CONF_PATH ${CMAKE_CURRENT_SOURCE_DIR}/lv_conf.h CACHE STRING "" FORCE)
set(LV_CONF_BUILD_DISABLE_EXAMPLES ON CACHE BOOL "" FORCE)
set(LV_CONF_BUILD_DISABLE_DEMOS ON CACHE BOOL "" FORCE)
set(LV_CONF_BUILD_DISABLE_THORVG_INTERNAL ON CACHE BOOL "" FORCE)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW) # extracted files get the extraction time
endif()
include(FetchContent)
FetchContent_Declare(lvgl
    URL https://github.com/lvgl/lvgl/archive/refs/tags/v9.2.2.tar.gz
    URL_HASH SHA256=129b4e00e06639fa79d7e8a6cab3c1ecce2445b1a246652ccd34f22e7b17ad6f)
FetchContent_MakeAvailable(lvgl)

# src/          app: main, shared UI helpers, formulas, storage
# src/screens/  one file per screen
# src/drivers/  hardware and OS: LCD + touch input, touch calibration math, WiFi, analyzer link
file(GLOB APP_SOURCES CONFIGURE_DEPENDS src/*.c src/screens/*.c src/drivers/*.c)

if(MFBIA_SIM)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(SDL2 REQUIRED sdl2)
    target_compile_definitions(lvgl PUBLIC MFBIA_SIM=1)
    target_include_directories(lvgl PUBLIC ${SDL2_INCLUDE_DIRS})
    target_link_libraries(lvgl PUBLIC ${SDL2_LINK_LIBRARIES})
    set(APP_NAME mfbia-sim)
else()
    set(APP_NAME mfbia-ui)
endif()

add_executable(${APP_NAME} ${APP_SOURCES})
target_compile_options(${APP_NAME} PRIVATE -Wall -Wextra)
target_include_directories(${APP_NAME} PRIVATE src src/drivers)
target_link_libraries(${APP_NAME} PRIVATE lvgl m pthread)
