cmake_minimum_required(VERSION 3.16)
project(excalibur VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Options
option(EXCALIBUR_BUILD_TESTS "Build tests" ON)
option(EXCALIBUR_BUILD_EXAMPLES "Build examples" ON)

# Sources
set(EXCALIBUR_CORE_SOURCES
    src/core/string.c
    src/core/json.c
    src/core/config.c
    src/core/log.c
    src/core/gateway.c
    src/core/session.c
    src/core/plugin.c
    src/core/registry.c
)

set(EXCALIBUR_PROVIDER_SOURCES
    src/providers/openai.c
    src/providers/nvidia.c
    src/providers/anthropic.c
    src/providers/ollama.c
)

# Library
add_library(excalibur SHARED
    ${EXCALIBUR_CORE_SOURCES}
    ${EXCALIBUR_PROVIDER_SOURCES}
)
target_include_directories(excalibur PUBLIC include)
target_compile_definitions(excalibur PRIVATE EXCALIBUR_BUILD_DLL)

# Platform-specific
if(WIN32)
    target_link_libraries(excalibur PRIVATE ws2_32)
elseif(APPLE)
    target_link_libraries(excalibur PRIVATE "-framework CoreFoundation")
else()
    target_link_libraries(excalibur PRIVATE dl m)
endif()

# Tests
if(EXCALIBUR_BUILD_TESTS)
    enable_testing()
    add_executable(excalibur_test tests/test_core.c)
    target_link_libraries(excalibur_test excalibur)
    add_test(NAME core_test COMMAND excalibur_test)
endif()

# Examples
if(EXCALIBUR_BUILD_EXAMPLES)
    add_executable(excalibur_demo examples/demo.c)
    target_link_libraries(excalibur_demo excalibur)
endif()

# Install
install(TARGETS excalibur DESTINATION lib)
install(DIRECTORY include/excalibur DESTINATION include)
