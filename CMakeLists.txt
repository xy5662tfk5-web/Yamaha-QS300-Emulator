cmake_minimum_required(VERSION 3.20)
project(YamahaQS300Emulator VERSION 0.1.0 LANGUAGES CXX)

option(QS300_BUILD_TESTS "Build QS300 core tests" ON)

add_library(qs300_core STATIC
    src/bundle.cpp
    src/crc32.cpp
    src/swp00_sample_stream.cpp
    src/swp00_voice_blocks.cpp
    src/swp00_voice_runtime.cpp
    src/swp00_device_core.cpp
    src/swp00_meg_register_file.cpp
)
target_include_directories(qs300_core PUBLIC include)
target_compile_features(qs300_core PUBLIC cxx_std_17)
set_target_properties(qs300_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(MSVC)
    target_compile_options(qs300_core PRIVATE /W4 /permissive-)
else()
    target_compile_options(qs300_core PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion)
endif()

add_executable(qs300_inspect tools/qs300_inspect.cpp)
target_link_libraries(qs300_inspect PRIVATE qs300_core)

add_executable(qs300_sample_probe tools/qs300_sample_probe.cpp)
target_link_libraries(qs300_sample_probe PRIVATE qs300_core)

add_executable(qs300_voice_probe tools/qs300_voice_probe.cpp)
target_link_libraries(qs300_voice_probe PRIVATE qs300_core)

if(QS300_BUILD_TESTS)
    enable_testing()
    add_executable(qs300_core_test tests/qs300_core_test.cpp)
    target_link_libraries(qs300_core_test PRIVATE qs300_core)
    add_test(NAME qs300_core_test COMMAND qs300_core_test)
endif()
