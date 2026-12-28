cmake_minimum_required(VERSION 3.16)
project(test_backend)

# googletest is made available by src/PoolFile/test

add_executable(test_backend test_backend.cpp test_dsp.cpp test_sample_types.cpp test_misc.cpp test_translators.cpp test_config.cpp)
# opens up members declared with the PRIVATE:/PROTECTED: macros from config/common.h
target_compile_definitions(test_backend PRIVATE PRIVATE=public PROTECTED=public TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")

target_link_libraries(test_backend
	backend
	gtest_main
)

include(GoogleTest)
gtest_discover_tests(test_backend)
