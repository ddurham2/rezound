cmake_minimum_required(VERSION 3.16)
project(misc)

add_library(misc STATIC

	CPath.h
	endian_util.h
	#TMemoryPipe.cpp
	TMemoryPipe.h
	TTempVarSetter.h

	config/CDataTree.h
	config/CDataTree.cpp
	config/CConfigFile.h
	config/CConfigFile.cpp
)
target_link_libraries(misc nlohmann_json::nlohmann_json)

if (ENABLE_NLS)
	# for convenience, since misc is a dependency of everything, just make the INTL target a dependency of it
	target_include_directories(misc PUBLIC ${Intl_INCLUDE_DIRS})
	target_link_libraries(misc ${Intl_LIBRARIES})
endif()

