cmake_minimum_required(VERSION 3.16)
project(deprecated)

# Only for converting the files older ReZounds wrote (see convertLegacyConfig.h).
# Deleting this folder removes the need for bison and flex.

find_package(BISON)
BISON_TARGET(cfg_tab CNestedDataFile/cfg.y "${CMAKE_CURRENT_BINARY_DIR}/cfg.tab.cpp" COMPILE_FLAGS "-b cfg")

find_package(FLEX)
FLEX_TARGET(cfg_lex CNestedDataFile/cfg.l "${CMAKE_CURRENT_BINARY_DIR}/cfg.lex.cpp")
ADD_FLEX_BISON_DEPENDENCY(cfg_lex cfg_tab)

# gcc 11+ thinks bison's parser frees its on-stack state array (it only frees
# a heap copy made when the stack grows); a known false positive in generated code
if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
	set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/cfg.tab.cpp" PROPERTIES COMPILE_OPTIONS "-Wno-free-nonheap-object")
endif()

add_library(deprecated STATIC
	convertLegacyConfig.h
	convertLegacyConfig.cpp

	CNestedDataFile/CNestedDataFile.h
	CNestedDataFile/anytype.h
	CNestedDataFile/CNestedDataFile.cpp
	"${FLEX_cfg_lex_OUTPUTS}"
	"${BISON_cfg_tab_OUTPUTS}"
)
target_link_libraries(deprecated misc)
