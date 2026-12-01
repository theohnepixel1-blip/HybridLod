cmake_minimum_required(VERSION 3.22)
project(HybridLOD LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(HYBRIDLOD_BUILD_TESTS "Build host core tests" ON)

find_package(Threads REQUIRED)
add_library(hybridlod_core STATIC
    src/cache/WorldCache.cpp
    src/lod/ChunkLod.cpp
    src/lod/LodWorker.cpp
    src/lod/LodManager.cpp
)
target_include_directories(hybridlod_core PUBLIC include)
target_link_libraries(hybridlod_core PUBLIC Threads::Threads)
target_compile_features(hybridlod_core PUBLIC cxx_std_20)
target_compile_options(hybridlod_core PRIVATE -Wall -Wextra -Wpedantic)

if(HYBRIDLOD_BUILD_TESTS AND NOT ANDROID)
    enable_testing()
    add_executable(hybridlod_tests tests/CoreTests.cpp)
    target_link_libraries(hybridlod_tests PRIVATE hybridlod_core)
    add_test(NAME hybridlod_tests COMMAND hybridlod_tests)
endif()

if(NOT ANDROID)
    message(STATUS "Host build: core and tests only. Android mod target is configured with the NDK.")
    return()
endif()

# NDK adds -Wl,--no-undefined which blocks LeviLauncher runtime symbols (pl::*).
# Only strip the exact flag; do NOT touch --no-undefined-version.
string(REGEX REPLACE "(^| )-Wl,--no-undefined( |$)" "\\1" CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS}")
string(REGEX REPLACE "(^| )--no-undefined( |$)" "\\1" CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS}")

set(MOD_ID "hybridlod" CACHE STRING "LeviLauncher package directory")
set(MOD_NAME "HybridLOD" CACHE STRING "LeviLauncher display name")
set(MOD_AUTHOR "theohnepixel1-blip" CACHE STRING "Mod author")
set(MOD_VERSION "0.5.2" CACHE STRING "Mod version")
set(MOD_LIBRARY_NAME "hybridlod" CACHE STRING "Native library name")
# LeviLauncher range syntax: ">=1.26.45" means 1.26.45 and every newer version.
set(MOD_MINECRAFT_VERSIONS "[\">=1.26.45\"]" CACHE STRING "Supported Bedrock versions")
set(MOD_ICON "" CACHE STRING "Optional icon path")
set(LEVI_PACKAGE_CONFIG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/config" CACHE PATH "Generated typed config directory")

include(FetchContent)
FetchContent_Declare(preloader_android
    GIT_REPOSITORY https://github.com/LiteLDev/preloader-android.git
    GIT_TAG 0.2.2
    SOURCE_SUBDIR cmake/preloader-sdk
)
FetchContent_Declare(nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3
)
FetchContent_Declare(boost_pfr
    GIT_REPOSITORY https://github.com/boostorg/pfr.git
    GIT_TAG boost-1.88.0
)
FetchContent_Declare(magic_enum
    GIT_REPOSITORY https://github.com/Neargye/magic_enum.git
    GIT_TAG v0.9.7
)
FetchContent_Declare(fmt
    GIT_REPOSITORY https://github.com/fmtlib/fmt.git
    GIT_TAG 11.2.0
)
set(FMT_DOC OFF CACHE BOOL "" FORCE)
set(FMT_TEST OFF CACHE BOOL "" FORCE)
set(FMT_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(preloader_android nlohmann_json boost_pfr magic_enum fmt)
FetchContent_GetProperties(preloader_android)
set(LEVI_PRELOADER_INCLUDE_DIR "${preloader_android_SOURCE_DIR}/include")

if(NOT EXISTS "${LEVI_PACKAGE_CONFIG_DIR}/config.json" OR NOT EXISTS "${LEVI_PACKAGE_CONFIG_DIR}/config.schema.json")
    message(FATAL_ERROR "Run scripts/package.sh to generate config before Android configure.")
endif()

add_library(hybridlod SHARED
    src/main.cpp
    src/mod/Config.cpp
    src/mod/HybridLODMod.cpp
    src/bridge/GameBridge.cpp
)
target_include_directories(hybridlod PRIVATE src include "${LEVI_PRELOADER_INCLUDE_DIR}")
target_link_libraries(hybridlod PRIVATE hybridlod_core nlohmann_json::nlohmann_json Boost::pfr magic_enum::magic_enum fmt::fmt)
if(TARGET preloader)
    target_link_libraries(hybridlod PRIVATE preloader)
endif()
find_library(android-log log REQUIRED)
target_link_libraries(hybridlod PRIVATE ${android-log})
target_compile_options(hybridlod PRIVATE -Wall -Wextra -Wpedantic -fvisibility=hidden -fvisibility-inlines-hidden)

target_link_options(hybridlod PRIVATE
    "-Wl,-z,max-page-size=16384"
    "-Wl,--allow-shlib-undefined"
)

configure_file(manifest.json.in "${CMAKE_CURRENT_BINARY_DIR}/manifest.json" @ONLY)
set(PACKAGE_DIR "${CMAKE_CURRENT_BINARY_DIR}/package/hybridlod")
set(PACKAGE_FILE "${CMAKE_CURRENT_BINARY_DIR}/hybridlod-${MOD_VERSION}-${ANDROID_ABI}.levipack")
add_custom_target(levi_package
    COMMAND ${CMAKE_COMMAND} -E rm -rf "${CMAKE_CURRENT_BINARY_DIR}/package"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${PACKAGE_DIR}/config"
    COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:hybridlod>" "${PACKAGE_DIR}/libhybridlod.so"
    COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_CURRENT_BINARY_DIR}/manifest.json" "${PACKAGE_DIR}/manifest.json"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${LEVI_PACKAGE_CONFIG_DIR}" "${PACKAGE_DIR}/config"
    COMMAND ${CMAKE_COMMAND} -E chdir "${CMAKE_CURRENT_BINARY_DIR}/package" ${CMAKE_COMMAND} -E tar cf "${PACKAGE_FILE}" --format=zip hybridlod
    DEPENDS hybridlod
    VERBATIM
)
