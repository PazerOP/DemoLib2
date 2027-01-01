#pragma once

#include "demos/DemoFile.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

struct StutterFixOptions
{
	// Optional inclusive tick bounds.
	// Note: packets before m_StartTick are preserved unmodified so Source Engine's
	// delta-compressed entity state remains intact; commands strictly after m_EndTick are trimmed.
	std::optional<int32_t> m_StartTick;
	std::optional<int32_t> m_EndTick;

	// If true, only apply tick-range trimming without modifying packet ticks, viewpoints, or usercmd spacing.
	bool m_RawTrim = false;

	// Fine-grained toggles for individual repair passes.
	bool m_PreserveOrigin = false;
	bool m_PreserveAngles = false;
	bool m_PreserveUserCmdSpacing = false;

	// Odd Hann window size (in packets) used to estimate slow clock/ack/cmd drift (~201 = ~3s at 66.67 Hz).
	size_t m_SmoothWindow = 201;

	// Origin speed threshold (world units per ack/tick) above which a step is treated as a hard cut/teleport.
	double m_TeleportSpeedThreshold = 100.0;

	// Fallback tick interval (seconds/tick) if SVC_SERVERINFO is absent from dem_signon.
	float m_FallbackTickInterval = 0.015f;

	// By default, refuse SourceTV/HLTV demos since they don't suffer from client POV jitter.
	bool m_AllowSourceTV = false;
};

struct StutterFixStats
{
	bool m_IsSourceTV = false;
	bool m_WasTruncated = false;
	bool m_HadSyncTick = false;
	float m_TickInterval = 0.015f;

	size_t m_TotalCommandsIn = 0;
	size_t m_TotalCommandsOut = 0;
	size_t m_PostSyncPackets = 0;
	size_t m_RepairedPackets = 0;
	size_t m_PostSyncUserCmds = 0;

	size_t m_PacketsWithNetTick = 0;
	size_t m_CorruptNetTickOutliers = 0;
	size_t m_MissingNetTickInterpolated = 0;

	int32_t m_OriginalStartTick = 0;
	int32_t m_OriginalEndTick = 0;
	int32_t m_NewStartTick = 0;
	int32_t m_NewEndTick = 0;

	double m_PacketDeltaStdDevBefore = 0.0;
	double m_PacketDeltaStdDevAfter = 0.0;
	size_t m_ZeroDeltaPacketsBefore = 0;
	size_t m_ZeroDeltaPacketsAfter = 0;
	size_t m_MultiTickGapsBefore = 0;
	size_t m_MultiTickGapsAfter = 0;
	int32_t m_MaxPacketTickShift = 0;

	size_t m_UniqueOriginAcks = 0;
	size_t m_OriginHardCuts = 0;
	bool m_ResampledOrigin = false;

	bool m_ResampledAngles = false;
	bool m_UsedUserCmdAngles = false;
	double m_UserCmdAngleMatchRatio = 0.0;
	size_t m_AngleHitchPlateausCollapsed = 0;

	size_t m_UserCmdsRespaced = 0;
	size_t m_CausalReorders = 0;

	std::vector<std::string> m_Warnings;
};

class StutterFixer
{
public:
	static StutterFixStats FixDemo(DemoFile& demo, const StutterFixOptions& options = {});
	static StutterFixStats FixDemoFile(
		const std::filesystem::path& inputPath,
		const std::filesystem::path& outputPath,
		const StutterFixOptions& options = {},
		bool dryRun = false);
	static std::string FormatReport(const StutterFixStats& stats, const StutterFixOptions& options = {});
};
