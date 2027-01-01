file(GLOB_RECURSE DEMOLIB2_SOURCES LIST_DIRECTORIES false CONFIGURE_DEPENDS
	"${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
	"${CMAKE_CURRENT_SOURCE_DIR}/*.hpp"
	"${CMAKE_CURRENT_SOURCE_DIR}/*.h"
)

add_library(DemoLib2 STATIC ${DEMOLIB2_SOURCES})
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${DEMOLIB2_SOURCES})

if(MSVC)
	file(GLOB_RECURSE DEMOLIB2_NATVIS LIST_DIRECTORIES false CONFIGURE_DEPENDS
		"${CMAKE_CURRENT_SOURCE_DIR}/*.natvis"
	)
	target_sources(DemoLib2 PRIVATE ${DEMOLIB2_NATVIS})
	source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${DEMOLIB2_NATVIS})
endif()

target_include_directories(DemoLib2 PUBLIC
	"${CMAKE_CURRENT_SOURCE_DIR}"
)

target_link_libraries(DemoLib2 PUBLIC
	CommonConsole
	${DEMOLIB2_SNAPPY_TARGET}
)

if(MSVC)
	target_compile_options(DemoLib2 PUBLIC
		"/FI${CMAKE_SOURCE_DIR}/CommonConsole/CommonConsoleStream.hpp"
		"/FI${CMAKE_CURRENT_SOURCE_DIR}/misc/ForcedInclude.hpp"
	)
	target_compile_options(DemoLib2 PRIVATE /W4 /permissive-)
else()
	target_compile_options(DemoLib2 PUBLIC
		"SHELL:-include \"${CMAKE_SOURCE_DIR}/CommonConsole/CommonConsoleStream.hpp\""
		"SHELL:-include \"${CMAKE_CURRENT_SOURCE_DIR}/misc/ForcedInclude.hpp\""
	)
	target_compile_options(DemoLib2 PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
