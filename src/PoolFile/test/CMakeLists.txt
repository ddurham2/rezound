cmake_minimum_required(VERSION 3.10)
project(test_poolfile)

include(FetchContent)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/refs/tags/v1.17.0.zip
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

# For Windows: Prevent overriding the parent project's compiler/linker settings
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)


enable_testing()


add_executable(test_poolfile test_poolfile.cpp)
target_link_libraries(test_poolfile 
	PoolFile
	gtest_main
)

include(GoogleTest)
gtest_discover_tests(test_poolfile)
