cmake_minimum_required(VERSION 3.1)
project(test_backend)

# googletest is made available by src/PoolFile/test

add_executable(test_backend test_backend.cpp test_dsp.cpp)
# opens up members declared with the PRIVATE:/PROTECTED: macros from config/common.h
target_compile_definitions(test_backend PRIVATE PRIVATE=public PROTECTED=public)

target_link_libraries(test_backend
	backend
	gtest_main
)

include(GoogleTest)
gtest_discover_tests(test_backend)
