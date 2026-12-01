cmake_minimum_required(VERSION 3.22)
project(HybridLOD LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(HYBRIDLOD_BUILD_TESTS "Build host unit tests" OFF)

add_library(hybridlod_core STATIC
    src/lod/ChunkLod.cpp
    src/lod/LodWorker.cpp
    src/lod/LodManager.cpp
    src/cache/WorldCache.cpp
)
target_include_directories(hybridlod_core PUBLIC include)

if(HYBRIDLOD_BUILD_TESTS)
    enable_testing()
    add_executable(hybridlod_tests tests/CoreTests.cpp)
    target_link_libraries(hybridlod_tests PRIVATE hybridlod_core)
    add_test(NAME hybridlod_tests COMMAND hybridlod_tests)
endif()

if(NOT ANDROID)
    message(STATUS "Host build: core and tests only. Android mod target is configured with the NDK.")
    return()
endif()

set(MOD_ID "hybridlod" CACHE STRING "LeviLauncher package directory")
set(MOD_NAME "HybridLOD" CACHE STRING "LeviLauncher display name")
set(MOD_AUTHOR "theohnepixel1-blip" CACHE STRING "Mod author")
set(MOD_VERSION "0.5.0" CACHE STRING "Mod version")
set(MOD_LIBRARY_NAME "hybridlod" CACHE STRING "Native library name")
set(MOD_MINECRAFT_VERSIONS "[\"1.26.66\"]" CACHE STRING "Supported Bedrock versions")
set(MOD_ICON "" CACHE STRING "Optional icon path")
set(LEVI_PACKAGE_CONFIG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/config" CACHE PATH "Generated typed config directory")

include(FetchContent)
FetchContent_Declare(preloader_android
    GIT_REPOSITORY https://github.com/LiteLDev/preloader-android.git
    GIT_TAG 0.2.2
)
FetchContent_MakeAvailable(preloader_android)

add_library(hybridlod SHARED
    src/main.cpp
    src/mod/HybridLODMod.cpp
    src/mod/Config.cpp
    src/bridge/GameBridge.cpp
    src/config_generator.cpp
)
target_link_libraries(hybridlod PRIVATE hybridlod_core preloader_android)
target_include_directories(hybridlod PRIVATE include src)

# Levi package target is provided by preloader_android packaging helpers when available.
if(TARGET levi_package)
    add_dependencies(levi_package hybridlod)
endif()
