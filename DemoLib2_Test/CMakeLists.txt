file(GLOB_RECURSE DEMOLIB2_TEST_SOURCES LIST_DIRECTORIES false CONFIGURE_DEPENDS
	"${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
	"${CMAKE_CURRENT_SOURCE_DIR}/*.hpp"
	"${CMAKE_CURRENT_SOURCE_DIR}/*.h"
)

add_executable(DemoLib2_Test ${DEMOLIB2_TEST_SOURCES})
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${DEMOLIB2_TEST_SOURCES})

target_include_directories(DemoLib2_Test PRIVATE
	"${CMAKE_CURRENT_SOURCE_DIR}"
)

if(WIN32)
	target_include_directories(DemoLib2_Test PRIVATE
		"${CMAKE_SOURCE_DIR}/getopt"
	)
endif()

target_link_libraries(DemoLib2_Test PRIVATE
	DemoLib2
)

if(MSVC)
	target_compile_options(DemoLib2_Test PRIVATE /W4 /permissive-)
else()
	target_compile_options(DemoLib2_Test PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
