creact_grab_dep(
        NAME doctest
        TARGET doctest::doctest
)

get_target_property(_creact_runtime_dir creact SOURCE_DIR)

add_executable(creact_nx_tests
        main.cpp
        test_atlas_descriptors.cpp
        test_image_heap.cpp
        test_shader_contract.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/image_heap.cpp
)
target_include_directories(creact_nx_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src)
target_link_libraries(creact_nx_tests PRIVATE creact::creact doctest::doctest)
target_compile_features(creact_nx_tests PRIVATE cxx_std_20)
target_compile_definitions(creact_nx_tests PRIVATE
        CREACT_SHADER_SOURCE_DIR="${_creact_runtime_dir}/shaders"
        CREACT_NX_SHADER_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../shaders"
)
if (TARGET creact_glad OR CREACT_BACKEND_OPENGL)
    target_compile_definitions(creact_nx_tests PRIVATE CREACT_NX_HAS_GL_ADAPTER=1)
endif ()

add_test(NAME creact_nx_tests COMMAND creact_nx_tests)
