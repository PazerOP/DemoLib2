#pragma once

#include "demos/DemoFile.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

struct EofFixOptions
{
	std::optional<int32_t> m_StartTick;
	std::optional<int32_t> m_EndTick;
	float m_FallbackTickInterval = 0.015f;
};

struct EofFixStats
{
	bool m_WasTruncated = false;
	bool m_HadSyncTick = false;
	float m_TickInterval = 0.015f;
	size_t m_TotalCommandsIn = 0;
	size_t m_TotalCommandsOut = 0;
	int32_t m_PlaybackTicks = 0;
	float m_PlaybackTime = 0.0f;
	int32_t m_PlaybackFrames = 0;
	int32_t m_SignonLength = 0;
	std::vector<std::string> m_Warnings;
};

class EofFix
{
public:
	static EofFixStats Apply(DemoFile& demo, const EofFixOptions& options = {});
	static std::string FormatReport(const EofFixStats& stats);
};
