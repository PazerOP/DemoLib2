file(GLOB_RECURSE DL2_TEST_SOURCES LIST_DIRECTORIES false CONFIGURE_DEPENDS
	"${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
	"${CMAKE_CURRENT_SOURCE_DIR}/*.hpp"
	"${CMAKE_CURRENT_SOURCE_DIR}/*.h"
)

add_executable(DemoStutterFixTests ${DL2_TEST_SOURCES})
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${DL2_TEST_SOURCES})

target_link_libraries(DemoStutterFixTests PRIVATE
	dl2_lib
	DemoLib2
)

target_compile_definitions(DemoStutterFixTests PRIVATE
	DL2_EXE="$<TARGET_FILE:dl2>"
)

if(MSVC)
	target_compile_options(DemoStutterFixTests PRIVATE /W4 /permissive-)
else()
	target_compile_options(DemoStutterFixTests PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_test(NAME DemoStutterFixTests COMMAND DemoStutterFixTests)
