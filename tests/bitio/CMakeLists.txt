file(GLOB_RECURSE BITIO_TEST_SOURCES LIST_DIRECTORIES false CONFIGURE_DEPENDS
	"${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
	"${CMAKE_CURRENT_SOURCE_DIR}/*.hpp"
	"${CMAKE_CURRENT_SOURCE_DIR}/*.h"
)

add_executable(BitIOTests ${BITIO_TEST_SOURCES})
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${BITIO_TEST_SOURCES})

target_link_libraries(BitIOTests PRIVATE
	DemoLib2
)

if(MSVC)
	target_compile_options(BitIOTests PRIVATE /W4 /permissive-)
else()
	target_compile_options(BitIOTests PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_test(NAME BitIOTests COMMAND BitIOTests)
