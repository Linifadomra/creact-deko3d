cmake_minimum_required(VERSION 3.21)

project(creact_nx
        VERSION 0.1.0
        DESCRIPTION "deko3d render backend for creact on Nintendo Switch"
        LANGUAGES C CXX
)

if (CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(CREACT_NX_STANDALONE TRUE)
else ()
    set(CREACT_NX_STANDALONE FALSE)
endif ()

option(CREACT_NX_BUILD_TESTS "Build creact-deko3d host unit tests" ${CREACT_NX_STANDALONE})
option(CREACT_NX_DEKO3D_VALIDATION
        "Link the validation-enabled libdeko3dd.a instead of libdeko3d.a" OFF)
set(CREACT_NX_CREACT_SOURCE "" CACHE PATH
        "creact checkout to build when no creact::creact target exists yet")

if (NOT TARGET creact::creact AND CREACT_NX_CREACT_SOURCE)
    add_subdirectory("${CREACT_NX_CREACT_SOURCE}" creact)
endif ()

if (NOT TARGET creact::creact)
    message(FATAL_ERROR
            "creact-deko3d: no creact::creact target. Add creact first, for example\n"
            "  CPMAddPackage(\"gh:getcreact/Creact@<version>\")\n"
            "  CPMAddPackage(\"gh:Linifadomra/creact-deko3d@<version>\")\n"
            "or point -DCREACT_NX_CREACT_SOURCE at a creact checkout.")
endif ()

include(cmake/deko3d.cmake)
include(cmake/shaders.cmake)

if (NINTENDO_SWITCH)
    creact_nx_find_deko3d()

    add_library(creact_nx STATIC
            src/device.cpp
            src/draw_recorder.cpp
            src/draw_recorder_effects.cpp
            src/draw_recorder_shadows.cpp
            src/glyph_atlas.cpp
            src/image_heap.cpp
            src/pipeline.cpp
            src/register.cpp
            src/render_targets.cpp
            src/renderer.cpp
            src/swapchain.cpp
            src/texture_cache.cpp
    )
    add_library(creact::nx ALIAS creact_nx)
    target_include_directories(creact_nx
            PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
            PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
    )
    target_link_libraries(creact_nx PUBLIC creact::creact creact_nx_deko3d)
    target_compile_features(creact_nx PUBLIC cxx_std_20)
    target_compile_options(creact_nx PRIVATE
            -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers
            -fno-fast-math -fno-finite-math-only)

    creact_nx_compile_shaders(creact_nx
            SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/shaders
            OUTPUT_DIR ${CMAKE_CURRENT_BINARY_DIR}/shaders
    )
elseif (NOT CREACT_NX_BUILD_TESTS)
    creact_nx_find_deko3d()
endif ()

if (CREACT_NX_BUILD_TESTS AND NOT NINTENDO_SWITCH)
    enable_testing()
    add_subdirectory(tests)
endif ()
