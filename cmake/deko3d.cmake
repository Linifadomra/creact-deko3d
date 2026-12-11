include_guard(GLOBAL)

function(creact_nx_find_deko3d)
    if (TARGET creact_nx_deko3d)
        return()
    endif ()

    if (NOT NINTENDO_SWITCH)
        message(FATAL_ERROR
                "creact-nx: this is not a devkitA64 Nintendo Switch configuration.\n"
                "  Configure with the devkitPro toolchain file:\n"
                "    cmake -S . -B build-switch \\\n"
                "      -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/Switch.cmake")
    endif ()

    if (NOT DEFINED ENV{DEVKITPRO})
        message(FATAL_ERROR "creact-nx: DEVKITPRO is not set in the environment.")
    endif ()
    file(TO_CMAKE_PATH "$ENV{DEVKITPRO}" _dkp)

    find_path(CREACT_NX_DEKO3D_INCLUDE_DIR
            NAMES deko3d.h
            HINTS "${_dkp}/portlibs/switch/include" "${_dkp}/libnx/include"
            NO_CMAKE_FIND_ROOT_PATH
            DOC "Directory containing deko3d.h / deko3d.hpp")

    find_library(CREACT_NX_DEKO3D_LIBRARY
            NAMES deko3d
            HINTS "${_dkp}/portlibs/switch/lib" "${_dkp}/libnx/lib"
            NO_CMAKE_FIND_ROOT_PATH
            DOC "libdeko3d.a")

    find_library(CREACT_NX_DEKO3D_LIBRARY_DEBUG
            NAMES deko3dd
            HINTS "${_dkp}/portlibs/switch/lib" "${_dkp}/libnx/lib"
            NO_CMAKE_FIND_ROOT_PATH
            DOC "libdeko3dd.a (validation-enabled deko3d)")

    find_path(CREACT_NX_LIBNX_INCLUDE_DIR
            NAMES switch.h
            HINTS "${_dkp}/libnx/include"
            NO_CMAKE_FIND_ROOT_PATH
            DOC "Directory containing libnx's switch.h")

    find_library(CREACT_NX_LIBNX_LIBRARY
            NAMES nx
            HINTS "${_dkp}/libnx/lib"
            NO_CMAKE_FIND_ROOT_PATH
            DOC "libnx.a")

    if (NOT CREACT_NX_DEKO3D_INCLUDE_DIR OR NOT CREACT_NX_DEKO3D_LIBRARY)
        message(FATAL_ERROR
                "creact-nx: deko3d not found under ${_dkp}/portlibs/switch or ${_dkp}/libnx.\n"
                "  Install it with:  dkp-pacman -S switch-dev deko3d uam")
    endif ()
    if (NOT CREACT_NX_LIBNX_INCLUDE_DIR OR NOT CREACT_NX_LIBNX_LIBRARY)
        message(FATAL_ERROR
                "creact-nx: libnx not found under ${_dkp}/libnx.\n"
                "  Install it with:  dkp-pacman -S switch-dev")
    endif ()

    set(_lib "${CREACT_NX_DEKO3D_LIBRARY}")
    if (CREACT_NX_DEKO3D_VALIDATION AND CREACT_NX_DEKO3D_LIBRARY_DEBUG)
        set(_lib "${CREACT_NX_DEKO3D_LIBRARY_DEBUG}")
    endif ()

    add_library(creact_nx_deko3d INTERFACE IMPORTED GLOBAL)
    target_include_directories(creact_nx_deko3d INTERFACE
            "${CREACT_NX_DEKO3D_INCLUDE_DIR}"
            "${CREACT_NX_LIBNX_INCLUDE_DIR}")
    target_link_libraries(creact_nx_deko3d INTERFACE
            "${_lib}"
            "${CREACT_NX_LIBNX_LIBRARY}")

    message(STATUS "creact-nx: deko3d = ${_lib}")
    message(STATUS "creact-nx: libnx  = ${CREACT_NX_LIBNX_LIBRARY}")
endfunction()

option(CREACT_NX_DEKO3D_VALIDATION
        "Link the validation-enabled libdeko3dd.a instead of libdeko3d.a" OFF)
