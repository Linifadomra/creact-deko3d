include_guard(GLOBAL)

function(_creact_nx_find_uam OUT_VAR)
    if (DEFINED CREACT_NX_UAM_EXE AND CREACT_NX_UAM_EXE)
        set(${OUT_VAR} "${CREACT_NX_UAM_EXE}" PARENT_SCOPE)
        return()
    endif ()

    set(_hints "")
    if (DEFINED ENV{DEVKITPRO})
        file(TO_CMAKE_PATH "$ENV{DEVKITPRO}" _dkp)
        list(APPEND _hints "${_dkp}/tools/bin" "${_dkp}/devkitA64/bin")
    endif ()

    find_program(CREACT_NX_UAM_EXE
            NAMES uam uam.exe
            HINTS ${_hints}
            NO_CMAKE_FIND_ROOT_PATH
            DOC "devkitPro uam CLI (compiles GLSL -> DKSH for deko3d)"
    )
    set(${OUT_VAR} "${CREACT_NX_UAM_EXE}" PARENT_SCOPE)
endfunction()

function(creact_nx_compile_shaders TARGET)
    set(_one_value SOURCE_DIR OUTPUT_DIR)
    cmake_parse_arguments(_cds "" "${_one_value}" "" ${ARGN})

    if (NOT _cds_SOURCE_DIR)
        set(_cds_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/shaders")
    endif ()
    if (NOT _cds_OUTPUT_DIR)
        set(_cds_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/shaders")
    endif ()

    _creact_nx_find_uam(_uam)
    if (NOT _uam)
        message(FATAL_ERROR
                "creact-nx: uam not found.\n"
                "  uam is its own devkitPro package, separate from switch-tools:\n"
                "    dkp-pacman -S uam\n"
                "  Then either put $DEVKITPRO/tools/bin on PATH or configure with\n"
                "    -DCREACT_NX_UAM_EXE=/path/to/uam")
    endif ()
    message(STATUS "creact-nx: uam = ${_uam}")

    file(MAKE_DIRECTORY "${_cds_OUTPUT_DIR}")

    file(GLOB _glsl_sources
            RELATIVE "${_cds_SOURCE_DIR}"
            "${_cds_SOURCE_DIR}/*.vert.glsl"
            "${_cds_SOURCE_DIR}/*.frag.glsl"
    )
    if (NOT _glsl_sources)
        message(FATAL_ERROR
                "creact_nx_compile_shaders: no .vert.glsl/.frag.glsl in ${_cds_SOURCE_DIR}")
    endif ()

    set(_all_outputs "")
    foreach (_src IN LISTS _glsl_sources)
        string(REGEX REPLACE "^([^.]+)\\.([^.]+)\\.glsl$" "\\1.\\2" _stem "${_src}")
        string(REGEX REPLACE "^([^.]+)\\.([^.]+)\\.glsl$" "\\2" _stage "${_src}")
        if (_stage STREQUAL "vert")
            set(_stage_arg "vert")
        elseif (_stage STREQUAL "frag")
            set(_stage_arg "frag")
        else ()
            message(WARNING "creact_nx_compile_shaders: ignoring '${_src}' (unknown stage '${_stage}')")
            continue()
        endif ()

        set(_out "${_cds_OUTPUT_DIR}/${_stem}.dksh")
        add_custom_command(
                OUTPUT "${_out}"
                COMMAND "${_uam}"
                -s "${_stage_arg}"
                -o "${_out}"
                "${_cds_SOURCE_DIR}/${_src}"
                DEPENDS "${_cds_SOURCE_DIR}/${_src}"
                COMMENT "creact-nx: uam ${_src} -> ${_stem}.dksh"
                VERBATIM
        )
        list(APPEND _all_outputs "${_out}")
    endforeach ()

    set(_driver "${TARGET}_shaders")
    add_custom_target(${_driver} ALL DEPENDS ${_all_outputs})
    add_dependencies(${TARGET} ${_driver})

    set_property(TARGET ${TARGET} APPEND PROPERTY
            CREACT_COMPILED_SHADERS "${_all_outputs}")
    set_property(TARGET ${TARGET} PROPERTY
            CREACT_COMPILED_SHADERS_DIR "${_cds_OUTPUT_DIR}")
endfunction()
