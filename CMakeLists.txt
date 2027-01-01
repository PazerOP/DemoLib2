cmake_minimum_required(VERSION 3.16)
project(DemoLib2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(DEMOLIB2_BUILD_EXAMPLES "Build DemoLib2_Test and TF2PubStats (Windows) example executables" ON)

# ---------------------------------------------------------------------------
# Snappy dependency: prefer local submodule if initialized, else system snappy
# ---------------------------------------------------------------------------
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/snappy/CMakeLists.txt")
	if(NOT DEFINED CMAKE_POLICY_VERSION_MINIMUM)
		set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
	endif()
	set(SNAPPY_BUILD_TESTS OFF CACHE BOOL "" FORCE)
	set(SNAPPY_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
	add_subdirectory(snappy)
	set(DEMOLIB2_SNAPPY_TARGET snappy)
else()
	find_package(Snappy CONFIG QUIET)
	if(TARGET Snappy::snappy)
		set(DEMOLIB2_SNAPPY_TARGET Snappy::snappy)
	else()
		find_path(SNAPPY_INCLUDE_DIR snappy.h REQUIRED)
		find_library(SNAPPY_LIBRARY NAMES snappy REQUIRED)
		add_library(snappy_system UNKNOWN IMPORTED)
		set_target_properties(snappy_system PROPERTIES
			IMPORTED_LOCATION "${SNAPPY_LIBRARY}"
			INTERFACE_INCLUDE_DIRECTORIES "${SNAPPY_INCLUDE_DIR}"
		)
		set(DEMOLIB2_SNAPPY_TARGET snappy_system)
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
