cmake_minimum_required(VERSION 3.16)
project(DemoLib2 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(DEMOLIB2_BUILD_CLI "Build unified dl2 CLI executable in cli/" ON)
option(DEMOLIB2_BUILD_TESTS "Build DemoLib2 automated test suite" ON)
option(DEMOLIB2_BUILD_EXAMPLES "Build DemoLib2_Test and TF2PubStats (Windows) example executables" ON)

include(cmake/get_cpm.cmake)

CPMAddPackage(
	NAME snappy
	GITHUB_REPOSITORY google/snappy
	GIT_TAG 1.3.1
	GIT_SUBMODULES ""
	OPTIONS
		"SNAPPY_BUILD_TESTS OFF"
		"SNAPPY_BUILD_BENCHMARKS OFF"
		"SNAPPY_INSTALL OFF"
)

if(TARGET Snappy::snappy AND NOT TARGET snappy)
	add_library(snappy ALIAS Snappy::snappy)
elseif(TARGET snappy)
	# Snappy's CMakeLists.txt forces -fno-rtti / /GR-, which omits typeinfo for
	# snappy::Source and snappy::Sink and breaks RTTI-enabled subclasses in DemoLib2.
	if(MSVC)
		target_compile_options(snappy PRIVATE /GR)
	else()
		target_compile_options(snappy PRIVATE -frtti)
	endif()
endif()

CPMAddPackage(
	NAME mh-stuff
	GITHUB_REPOSITORY PazerOP/stuff
	GIT_TAG e6ba5aabb079a5750740c51bf9518dfab55de52b
	DOWNLOAD_ONLY YES
)
add_library(mh_stuff_headers INTERFACE)
target_include_directories(mh_stuff_headers INTERFACE "${mh-stuff_SOURCE_DIR}/cpp/include")

add_subdirectory(CommonConsole)
add_subdirectory(DemoLib2)

if(DEMOLIB2_BUILD_CLI)
	add_subdirectory(cli)
endif()

if(DEMOLIB2_BUILD_EXAMPLES)
	add_subdirectory(DemoLib2_Test)
	if(WIN32)
		add_subdirectory(TF2PubStats)
	endif()
endif()

if(DEMOLIB2_BUILD_TESTS)
	enable_testing()
	add_subdirectory(tests)
endif()
