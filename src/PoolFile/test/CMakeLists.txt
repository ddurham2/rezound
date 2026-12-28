cmake_minimum_required(VERSION 3.16)
project(test_poolfile)

include(FetchContent)
if (POLICY CMP0135) # give extracted files the time of extraction; CMake 3.24+ warns if this is not set
	cmake_policy(SET CMP0135 NEW)
endif()
FetchContent_Declare(
  googletest
  # v1.17.0, pinned by commit and checked by hash so the download can't change under us
  URL https://github.com/google/googletest/archive/52eb8108c5bdec04579160ae17225d66034bd723.zip
  URL_HASH SHA256=9a56a54ae784394ff664cd55e8f4c9a03b503ebf0cb99576321c78ab3d87ca84
)

# For Windows: Prevent overriding the parent project's compiler/linker settings
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)
# googletest builds itself with -Werror; gcc 12 at -O2 reports -Wrestrict in its
# std::string use (GCC bug 105329, the same false positive ReZound's targets turn off)
if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 12 AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 13)
	foreach(t gtest gtest_main gmock gmock_main)
		if (TARGET ${t})
			target_compile_options(${t} PRIVATE -Wno-restrict)
		endif()
	endforeach()
endif()


enable_testing()


add_executable(test_poolfile test_poolfile.cpp test_cfile.cpp)
target_link_libraries(test_poolfile 
	PoolFile
	gtest_main
)

include(GoogleTest)
gtest_discover_tests(test_poolfile)
