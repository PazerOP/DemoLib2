add_library(CommonConsole STATIC
	CommonConsoleStream.cpp
	CommonConsoleStream.hpp
)

target_include_directories(CommonConsole PUBLIC
	"${CMAKE_CURRENT_SOURCE_DIR}"
)

if(MSVC)
	target_compile_options(CommonConsole PRIVATE /W4 /permissive-)
else()
	target_compile_options(CommonConsole PRIVATE -Wall -Wextra)
endif()
