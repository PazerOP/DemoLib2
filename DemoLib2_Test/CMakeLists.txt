add_executable(DemoLib2_Test
	CmdArgs.cpp
	ExtendedCmdArgs.hpp
	main.cpp
	reporters/GameEventReporter.cpp
	reporters/GameEventReporter.hpp
	reporters/UserReporter.cpp
	reporters/UserReporter.hpp
)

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
