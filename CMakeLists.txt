cmake_minimum_required(VERSION 3.24)
project(AdultEnterprise VERSION 0.6.0 LANGUAGES C CXX)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR "Use a separate build directory, e.g. -B out/build")
endif()
if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "MSVC" OR NOT CMAKE_CXX_COMPILER_ARCHITECTURE_ID STREQUAL "x64")
    message(FATAL_ERROR "Use MSVC x64, e.g. -G \"Visual Studio 17 2022\" -A x64")
endif()

# Generate the import library locally. The checked-in SDK remains untouched.
set(import_dir "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(vicehook_def "${CMAKE_CURRENT_SOURCE_DIR}/sdk/ViceHook.def")
set(vicehook_lib "${import_dir}/ViceHook.lib")
add_custom_command(
    OUTPUT "${vicehook_lib}"
    BYPRODUCTS "${import_dir}/ViceHook.exp"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${import_dir}"
    COMMAND "${CMAKE_AR}" /nologo /machine:x64 "/def:${vicehook_def}" "/out:${vicehook_lib}"
    DEPENDS "${vicehook_def}"
    VERBATIM
)
add_custom_target(vicehook_import DEPENDS "${vicehook_lib}")

# Use the reviewed headers in a standalone checkout. A compatibility build
# can point at the two public headers from a specific developer SDK.
set(AE_GAMEUI_INCLUDE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/vise" CACHE PATH
    "Directory containing the matching vise.h and vise/game_ui.hpp")
if(NOT EXISTS "${AE_GAMEUI_INCLUDE}/vise.h" OR NOT EXISTS "${AE_GAMEUI_INCLUDE}/vise/game_ui.hpp")
    message(FATAL_ERROR "AE_GAMEUI_INCLUDE requires vise.h and vise/game_ui.hpp from one SDK")
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_library(ae_core STATIC src/ae/core/select.cpp src/ae/adapters/catalog.cpp)
target_sources(ae_core PRIVATE src/ae/core/session.cpp)
target_sources(ae_core PRIVATE src/ae/core/posture.cpp src/ae/core/activity.cpp)
target_sources(ae_core PRIVATE src/ae/core/playlist.cpp)
target_sources(ae_core PRIVATE src/ae/host/driver.cpp)
target_sources(ae_core PRIVATE src/ae/core/director.cpp)
target_include_directories(ae_core PUBLIC src include)
target_compile_features(ae_core PUBLIC cxx_std_20)
target_compile_options(ae_core PUBLIC /utf-8 /W4)

add_library(ae_runtime STATIC src/ae/runtime/service.cpp src/ae/runtime/onlygram.cpp src/ae/runtime/space.cpp
    src/ae/runtime/reservation.cpp src/ae/runtime/dance.cpp)
target_compile_features(ae_runtime PUBLIC cxx_std_20)
target_include_directories(ae_runtime PUBLIC include src)
target_compile_options(ae_runtime PUBLIC /utf-8 /W4)

add_library(AdultEnterprise MODULE src/OStimGTA.cpp src/ae/game/generation.cpp)
target_link_libraries(AdultEnterprise PRIVATE ae_core ae_runtime)
add_dependencies(AdultEnterprise vicehook_import)
set_target_properties(AdultEnterprise PROPERTIES
    PREFIX "" SUFFIX ".asi"
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
)
target_compile_features(AdultEnterprise PRIVATE cxx_std_20)
target_compile_options(AdultEnterprise PRIVATE /utf-8 /EHa /W4 /bigobj)
# MSVC embeds path-dependent anonymous namespace identifiers in C++ type names.
# Map the source root only for release builds on the toolset tested here.
if(MSVC_VERSION GREATER_EQUAL 1944)
    target_compile_options(AdultEnterprise PRIVATE
        "$<$<CONFIG:Release>:/experimental:deterministic>"
        "$<$<CONFIG:Release>:/pathmap:${CMAKE_CURRENT_SOURCE_DIR}=.>"
    )
endif()
target_include_directories(AdultEnterprise PRIVATE src sdk "${AE_GAMEUI_INCLUDE}")
target_link_libraries(AdultEnterprise PRIVATE "${vicehook_lib}" user32 kernel32)
target_link_options(AdultEnterprise PRIVATE /Brepro /INCREMENTAL:NO)

add_custom_target(ae_manifest ALL
    COMMAND "${CMAKE_COMMAND}" "-DASI=$<TARGET_FILE:AdultEnterprise>"
            "-DHEADER=${CMAKE_CURRENT_SOURCE_DIR}/include/ae/runtime.h" "-DVERSION=${PROJECT_VERSION}"
            "-DONLYGRAM=${CMAKE_CURRENT_SOURCE_DIR}/include/ae/onlygram.h"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Manifest.cmake"
    DEPENDS AdultEnterprise include/ae/runtime.h include/ae/onlygram.h cmake/Manifest.cmake
    VERBATIM
)
