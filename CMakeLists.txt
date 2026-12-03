file(GLOB_RECURSE sources_list "*.cpp")

add_library(quantum_stack STATIC ${sources_list})
add_library(quantum_stack_test STATIC ${sources_list})


set_target_properties(quantum_stack_test
    PROPERTIES
    COMPILE_FLAGS   "${COVERAGE_CFLAGS}"
    LINK_FLAGS      "${COVERAGE_LDFLAGS}"
)
