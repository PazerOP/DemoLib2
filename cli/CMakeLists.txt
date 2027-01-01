file(GLOB_RECURSE DL2_LIB_SOURCES LIST_DIRECTORIES false CONFIGURE_DEPENDS
	"${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
	"${CMAKE_CURRENT_SOURCE_DIR}/*.hpp"
	"${CMAKE_CURRENT_SOURCE_DIR}/*.h"
)
list(REMOVE_ITEM DL2_LIB_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/main.cpp")

add_library(dl2_lib STATIC ${DL2_LIB_SOURCES})
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${DL2_LIB_SOURCES})

target_include_directories(dl2_lib PUBLIC
	"${CMAKE_CURRENT_SOURCE_DIR}"
)

target_link_libraries(dl2_lib PUBLIC
	DemoLib2
)

if(MSVC)
	target_compile_options(dl2_lib PRIVATE /W4 /permissive-)
else()
	target_compile_options(dl2_lib PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(dl2
	main.cpp
)

target_link_libraries(dl2 PRIVATE
	dl2_lib
)

if(MSVC)
	target_compile_options(dl2 PRIVATE /W4 /permissive-)
else()
	target_compile_options(dl2 PRIVATE -Wall -Wextra -Wpedantic)
endif()
