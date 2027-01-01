file(GLOB_RECURSE COMMON_CONSOLE_SOURCES LIST_DIRECTORIES false CONFIGURE_DEPENDS
	"${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
	"${CMAKE_CURRENT_SOURCE_DIR}/*.hpp"
	"${CMAKE_CURRENT_SOURCE_DIR}/*.h"
)

add_library(CommonConsole STATIC ${COMMON_CONSOLE_SOURCES})
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${COMMON_CONSOLE_SOURCES})

target_include_directories(CommonConsole PUBLIC
	"${CMAKE_CURRENT_SOURCE_DIR}"
)

if(MSVC)
	target_compile_options(CommonConsole PRIVATE /W4 /permissive-)
else()
	target_compile_options(CommonConsole PRIVATE -Wall -Wextra)
endif()
