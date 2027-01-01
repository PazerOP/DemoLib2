cmake_minimum_required(VERSION 3.16)
project(DemoLib2 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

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

add_subdirectory(CommonConsole)
add_subdirectory(DemoLib2)

if(DEMOLIB2_BUILD_EXAMPLES)
	add_subdirectory(DemoLib2_Test)
	if(WIN32)
		add_subdirectory(TF2PubStats)
	endif()
endif()
