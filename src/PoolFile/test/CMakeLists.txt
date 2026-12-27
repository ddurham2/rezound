cmake_minimum_required(VERSION 3.1)	
project(test_poolfile)

include(FetchContent)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/609281088cfefc76f9d0ce82e1ff6c30cc3591e5.zip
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
