add_executable(TF2PubStats
	CmdArgs.cpp
	ExtendedCmdArgs.hpp
	MemoryManager.cpp
	MemoryManager.hpp
	TF2PubStats.cpp
	TF2PubStats.hpp
	data/DamageBits.hpp
	data/HeatmapFile.hpp
	data/RoundState.hpp
	data/TFClassType.hpp
	data/TFCond.cpp
	data/TFCond.hpp
	data/TFCustomKill.hpp
	data/TFDetailWeapon.cpp
	data/TFDetailWeapon.hpp
	data/TFTeam.hpp
	data/TFWeapon.cpp
	data/TFWeapon.hpp
	Listeners/PlayerPositionListener.cpp
	Listeners/PlayerPositionListener.hpp
	Listeners/RandomCritListener.cpp
	Listeners/RandomCritListener.hpp
	Listeners/ScoreboardListener.cpp
	Listeners/ScoreboardListener.hpp
)

if(MSVC)
	target_sources(TF2PubStats PRIVATE
		MemoryManager.natvis
	)
endif()

target_include_directories(TF2PubStats PRIVATE
	"${CMAKE_CURRENT_SOURCE_DIR}"
	"${CMAKE_SOURCE_DIR}/getopt"
)

target_compile_definitions(TF2PubStats PRIVATE
	_CRT_SECURE_NO_WARNINGS
)

target_link_libraries(TF2PubStats PRIVATE
	DemoLib2
)
