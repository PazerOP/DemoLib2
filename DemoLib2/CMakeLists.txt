add_library(DemoLib2 STATIC
	BitIO/BitIOBase.cpp
	BitIO/BitIOCore.cpp
	BitIO/BitIOReader.cpp
	BitIO/BitIOWriter.cpp
	BitIO/BitPosition.cpp
	BitIO/IStreamElement.cpp
	demos/commands/DemoConsoleCommand.cpp
	demos/commands/DemoDataTablesCommand.cpp
	demos/commands/DemoPacketCommand.cpp
	demos/commands/DemoStringTablesCommand.cpp
	demos/commands/DemoSyncTickCommand.cpp
	demos/commands/DemoUserCommand.cpp
	demos/commands/TimestampedDemoCommand.cpp
	demos/DemoCommandType.cpp
	demos/DemoFile.cpp
	demos/DemoHeader.cpp
	demos/DemoViewpoint.cpp
	misc/Util.cpp
	net/data/GameEvent.cpp
	net/data/GameEventDataType.cpp
	net/data/SendProp.cpp
	net/data/SendPropDefinition.cpp
	net/data/SendPropFlags.cpp
	net/data/SendPropType.cpp
	net/data/SendTable.cpp
	net/data/ServerClass.cpp
	net/data/StringTable.cpp
	net/data/StringTableEntry.cpp
	net/data/StringTableUpdate.cpp
	net/data/UserInfo.cpp
	net/entities/Entity.cpp
	net/entities/EntityCoder.cpp
	net/entities/IBaseEntity.cpp
	net/entities/IPropertySet.cpp
	net/NetMessageCoder.cpp
	net/netmessages/INetMessage.cpp
	net/netmessages/NetBspDecalMessage.cpp
	net/netmessages/NetClassInfoMessage.cpp
	net/netmessages/NetCreateStringTableMessage.cpp
	net/netmessages/NetCrosshairAngleMessage.cpp
	net/netmessages/NetEntityMessage.cpp
	net/netmessages/NetFileMessage.cpp
	net/netmessages/NetFixAngleMessage.cpp
	net/netmessages/NetGameEventListMessage.cpp
	net/netmessages/NetGameEventMessage.cpp
	net/netmessages/NetGetCvarValueMessage.cpp
	net/netmessages/NetMessageType.cpp
	net/netmessages/NetPacketEntitiesMessage.cpp
	net/netmessages/NetPrefetchMessage.cpp
	net/netmessages/NetPrintMessage.cpp
	net/netmessages/NetServerInfoMessage.cpp
	net/netmessages/NetSetConVarMessage.cpp
	net/netmessages/NetSetPauseMessage.cpp
	net/netmessages/NetSetViewMessage.cpp
	net/netmessages/NetSignonStateMessage.cpp
	net/netmessages/NetSoundMessage.cpp
	net/netmessages/NetStringCmdMessage.cpp
	net/netmessages/NetTempEntitiesMessage.cpp
	net/netmessages/NetTickMessage.cpp
	net/netmessages/NetUpdateStringTableMessage.cpp
	net/netmessages/NetUsrMsgMessage.cpp
	net/netmessages/NetVoiceDataMessage.cpp
	net/netmessages/NetVoiceInitMessage.cpp
	net/worldstate/WorldEvents.cpp
	net/worldstate/WorldState.cpp
)

if(MSVC)
	target_sources(DemoLib2 PRIVATE
		misc/NatVis/BitIO.natvis
		misc/NatVis/DemoCommands.natvis
		misc/NatVis/Entity.natvis
		misc/NatVis/SendProp.natvis
		misc/NatVis/StringTable.natvis
		misc/NatVis/Vector.natvis
	)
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
