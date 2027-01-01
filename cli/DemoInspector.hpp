#pragma once

#include "demos/DemoFile.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

struct DemoProblem
{
	std::string m_FixName; // e.g., "stutter", "eof", or empty if manual intervention required
	std::string m_Description;
};

struct DemoInspection
{
	bool m_WasTruncated = false;
	bool m_HasZeroedHeader = false;
	bool m_HadSyncTick = false;
	bool m_FoundServerInfo = false;
	bool m_IsSourceTV = false;
	bool m_HasServerClockRestart = false;
	float m_TickInterval = 0.015f;

	size_t m_TotalCommands = 0;
	size_t m_SignonCommands = 0;
	size_t m_PostSyncPackets = 0;
	size_t m_PostSyncUserCmds = 0;
	size_t m_PostSyncConsoleCmds = 0;
	size_t m_PacketsWithNetTick = 0;

	int32_t m_FirstPacketTick = 0;
	int32_t m_LastPacketTick = 0;
	double m_PacketDeltaStdDev = 0.0;
	size_t m_ZeroDeltaPackets = 0;
	size_t m_MultiTickGaps = 0;
	size_t m_NetTickMismatches = 0;
	size_t m_CorruptNetTickOutliers = 0;
	size_t m_AckStalls = 0;
	size_t m_AngleHitchPlateaus = 0;

	std::vector<DemoProblem> m_Problems;
	std::vector<std::string> m_RecommendedFixes;
};

class DemoInspector
{
public:
	static DemoInspection Inspect(const DemoFile& demo, float fallbackTickInterval = 0.015f);
	static std::string FormatReport(
		const DemoFile& demo,
		const DemoInspection& info,
		const std::filesystem::path& inputPath = {},
		const char* programName = "dl2");
};
