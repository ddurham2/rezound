cmake_minimum_required(VERSION 3.16)
project(rezound)


# consider that we don't even need this file if the top-level sets the parameters
set(REZOUND_PACKAGE "rezound")
SET(VERSION_MAJOR "0")
SET(VERSION_MINOR "13")
SET(VERSION_PATCH "1")
set(REZOUND_VERSION "${VERSION_MAJOR}.${VERSION_MINOR}.${VERSION_PATCH}")
set(PACKAGE_BUGREPORT "https://github.com/ddurham2/rezound/issues")
set(PACKAGE_URL "https://sourceforge.net/p/rezound/bugs/")
#set(INSTALL_PREFIX "/usr/local" CACHE STRING "The the installation prefix (/usr/local by default)")
set(DATA_DIR "${CMAKE_INSTALL_PREFIX}/share" CACHE STRING "The directory where ancillary data files are found")
set(SOURCE_DIR "${CMAKE_CURRENT_LIST_DIR}")


# define SRC_ROOT as the absolute path to the top of the tree
get_filename_component(SRC_ROOT "${CMAKE_CURRENT_LIST_DIR}" REALPATH)


set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} "${CMAKE_CURRENT_LIST_DIR}/cmake/Modules")

include (CheckIncludeFile)
include(PkgImportModule)
find_package(PkgConfig)


set(CMAKE_VERBOSE_MAKEFILE TRUE)
set(CMAKE_COLOR_MAKEFILE TRUE)

if (NOT CMAKE_BUILD_TYPE)
	message(STATUS "Setting CMAKE_BUILD_TYPE to Debug by default")
	set(CMAKE_BUILD_TYPE Debug)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fPIC") # for qt6
set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_LDFLAGS_FLAGS} -Xlinker --allow-multiple-definition")

#add_compile_definitions(QT_DISABLE_DEPRECATED_BEFORE=0x060200)

	# TODO see about eliminating all but this first one and let everything include src/...
include_directories("${SRC_ROOT}")
include_directories("${SRC_ROOT}/src/misc") # for istring and config
include_directories("${SRC_ROOT}/src/deprecated") # for the legacy CNestedDataFile, read only to convert old files
include_directories("${SRC_ROOT}/src/PoolFile")
include_directories("${SRC_ROOT}/src/backend")

# where we'll put generated files (e.g. config/config.h)
include_directories("${CMAKE_CURRENT_BINARY_DIR}/include")

# warn if this is building on a 32bit OS.. not well supported
if (NOT "${CMAKE_SYSTEM_PROCESSOR}" STREQUAL "x86_64")
	message(WARNING "Architectures other than x86_64 are NOT recommended.  Particularly 32bit architectures may not be able to open large files")
endif()


execute_process(COMMAND which cdrdao OUTPUT_VARIABLE x OUTPUT_STRIP_TRAILING_WHITESPACE)
if ("${x}" STREQUAL "")
	message(WARNING "cdrdao not found on \$PATH -- this is necessary for burning audio files to disc -- http://cdrdao.sourceforge.net (install: cdrdao)")
endif()

include (TestBigEndian)
TEST_BIG_ENDIAN(WORDS_BIGENDIAN)

# internal data type for audio samples
set(SAMPLE_TYPE "float" CACHE STRING "The internal data-type used to represent an audio sample")
set(SAMPLE_TYPE_S16 OFF)
set(SAMPLE_TYPE_FLOAT OFF)
set_property(CACHE SAMPLE_TYPE PROPERTY STRINGS int16 float)

if ("${SAMPLE_TYPE}" STREQUAL "int16")
	message(STATUS "setting the internal sample type to signed 16 bit")
	set(SAMPLE_TYPE_S16 ON)
elseif ("${SAMPLE_TYPE}" STREQUAL "float")
	message(STATUS "setting the internal sample type to signed 32 bit floating point")
	set(SAMPLE_TYPE_FLOAT ON)
else()
	message(FATAL_ERROR "sample-type must be defined as int16 or float -- \"${sampleType}\" is invalid")
endif()


### NLS #############################################################

set(ENABLE_NLS OFF CACHE INTERNAL "")
set(HAVE_LIBINTL OFF CACHE INTERNAL "")
include(FindIntl)
if (Intl_FOUND)
	set(ENABLE_NLS ON)
	set(HAVE_LIBINTL ON)
	message(STATUS "libintl found.  Internaltionalization will be enabled")

else()
	set(ENABLE_NLS OFF)
	set(HAVE_LIBINTL OFF)
	message(WARNING "libintl not found.  Internaltionalization will not be enabled (install: gettext)")
endif()






# nlohmann/json, for the settings and data files (src/misc/config).  v3.12.0's
# release archive, checked by hash so the download can't change under us; its
# json.hpp is the same as the one in the tagged commit (55f93686).
include(FetchContent)
if (POLICY CMP0135) # give extracted files the time of extraction; CMake 3.24+ warns if this is not set
	cmake_policy(SET CMP0135 NEW)
endif()
FetchContent_Declare(
  nlohmann_json
  URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
  URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
)
FetchContent_MakeAvailable(nlohmann_json)
# its header is not ours to keep free of warnings
get_target_property(_nlohmann_json_includes nlohmann_json INTERFACE_INCLUDE_DIRECTORIES)
set_target_properties(nlohmann_json PROPERTIES INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${_nlohmann_json_includes}")

add_subdirectory(po)
add_subdirectory(src/misc)
add_subdirectory(src/deprecated)
add_subdirectory(src/PoolFile)
add_subdirectory(src/backend)
add_subdirectory(src/qt)

add_subdirectory(src/PoolFile/test)
add_subdirectory(src/backend/test)

# ReZound's own code builds without warnings; keep it that way.  Turn this off
# if a newer compiler than the ones tested (gcc 11, 12, 16) warns about something.
# Applied per target so fetched code (googletest) isn't affected.
foreach(t misc PoolFile backend rezound test_poolfile test_backend)
	target_compile_options(${t} PRIVATE -Wall -Wextra -Wpedantic -Wshadow)
endforeach()
option(REZOUND_WERROR "Treat compiler warnings as errors in ReZound's own code" ON)
if (REZOUND_WERROR)
	foreach(t misc PoolFile backend rezound test_poolfile test_backend)
		target_compile_options(${t} PRIVATE -Werror)
	endforeach()
endif()
# gcc 12 at -O2 reports -Wrestrict inside std::string for plain concatenations
# (GCC bug 105329), dozens of times; nothing in ReZound to fix
if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 12 AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 13)
	foreach(t misc PoolFile backend rezound test_poolfile test_backend)
		target_compile_options(${t} PRIVATE -Wno-restrict)
	endforeach()
endif()

configure_file(${CMAKE_CURRENT_LIST_DIR}/config/config.h.in ${CMAKE_CURRENT_BINARY_DIR}/include/config/config.h)


# ### local install #########################################################

# installation (other than the binary in the frontend src folder)
install(
	FILES 
		share/presets.json
		share/menu.json
		share/key_bindings.json
		share/impulse_hall1.wav
		src/qt/images/icon_logo_32.png
	DESTINATION share/${REZOUND_PACKAGE}
)

install(
	FILES 
		docs/AUTHORS
		LICENSE
		docs/NEWS
		docs/README
		docs/FrontendFeatures.txt
		docs/Features.txt
	DESTINATION doc/${REZOUND_PACKAGE}
)

# TODO create kde desktop files like Makefile.am used to do .. use files in packaging/generic_rpm/ ... do gnome too

# uninstall target
configure_file(
    "${CMAKE_CURRENT_LIST_DIR}/cmake/uninstall.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/uninstall.cmake"
    IMMEDIATE @ONLY)

add_custom_target(uninstall
    COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_BINARY_DIR}/uninstall.cmake
)


# ### packaging ##############################################

set(CPACK_GENERATOR "STGZ;DEB")

set(CPACK_PACKAGE_NAME "${REZOUND_PACKAGE}")
set(CPACK_PACKAGE_VERSION_MAJOR ${VERSION_MAJOR})
set(CPACK_PACKAGE_VERSION_MINOR ${VERSION_MINOR})
set(CPACK_PACKAGE_VERSION_PATCH ${VERSION_PATCH})
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "ReZound audio file editor")
set(CPACK_PACKAGE_DESCRIPTION_FILE "${CMAKE_CURRENT_SOURCE_DIR}/README")
set(CPACK_PACKAGE_VENDOR "Me, myself, and I") # determine
set(CPACK_PACKAGE_CONTACT "me@example.com") # determine
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "CMake ${CMake_VERSION_MAJOR}.${CMake_VERSION_MINOR}")
set(CPACK_STRIP_FILES "bin/MyExecutable")
set(CPACK_SOURCE_STRIP_FILES "")
set(CPACK_PACKAGE_EXECUTABLES "MyExecutable" "My Executable")

set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "amd64") # obtained from `dpkg --print-architecture` .. 32bit builds are not recommended any longer
#set(CPACK_DEBIAN_PACKAGE_DEPENDS "libc6 (>= 2.0), libgcc1 (>= 1:3.4.2-12)")  TODO figure out a way to use dpkg-shlibdeps  or  continue working on my shell script compute_deb_deps.sh
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "cdrdao")

# TODO this cpack stuff is totally cool.. but I will need to work out how the rezound binary can locate the data-dir since these packages all seem to assume relocatability.. perhaps there's a configuration that it writes as to where it installed stuff
include(CPack)


# source tarball (tar up all the files tracked by git in the current checkout)
add_custom_target(tarball
	cd "${SRC_ROOT}" \;
	git ls-files . -z | tar -cvj --exclude WORK --transform 's|^|${REZOUND_PACKAGE}-${REZOUND_VERSION}/|' --null --files-from=- -f "${CMAKE_CURRENT_BINARY_DIR}/${REZOUND_PACKAGE}-${REZOUND_VERSION}.tar.bz2"
)


