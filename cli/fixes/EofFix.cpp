#include "fixes/EofFix.hpp"

#include "demos/commands/DemoPacketCommand.hpp"
#include "demos/commands/TimestampedDemoCommand.hpp"
#include "net/data/ServerInfo.hpp"

#include <algorithm>
#include <iomanip>
#include <limits>
#include <sstream>
#include <stdexcept>

namespace
{
	int32_t ComputeSignonByteLength(const DemoFile::DemoCmdVec& commands, size_t preSyncEnd)
	{
		BitIOWriter scratch(true);
		for (size_t i = 0; i < preSyncEnd; ++i)
		{
			if (!commands[i])
				continue;
			scratch.Write(commands[i]->GetType());
			commands[i]->WriteElement(scratch);
		}
		return static_cast<int32_t>(scratch.Length().Bytes());
	}
}

EofFixStats EofFix::Apply(DemoFile& demo, const EofFixOptions& options)
{
	if (options.m_StartTick.has_value() && options.m_EndTick.has_value() &&
		*options.m_StartTick > *options.m_EndTick)
	{
		throw std::invalid_argument("--start-tick must be <= --end-tick");
	}

	EofFixStats stats{};
	stats.m_WasTruncated = demo.WasTruncated();
	stats.m_TickInterval = options.m_FallbackTickInterval;

	auto& commands = demo.GetCommands();
	stats.m_TotalCommandsIn = commands.size();

	size_t syncIndex = std::numeric_limits<size_t>::max();
	size_t firstPacketIndex = std::numeric_limits<size_t>::max();
	bool foundServerInfo = false;
	ServerInfo serverInfo{};

	for (size_t i = 0; i < commands.size(); ++i)
	{
		const auto& cmd = commands[i];
		if (!cmd)
			continue;

		const DemoCommandType type = cmd->GetType();
		if (type == DemoCommandType::dem_synctick && syncIndex == std::numeric_limits<size_t>::max())
			syncIndex = i;
		else if (type == DemoCommandType::dem_packet && firstPacketIndex == std::numeric_limits<size_t>::max())
			firstPacketIndex = i;

		if (!foundServerInfo && (type == DemoCommandType::dem_signon || type == DemoCommandType::dem_packet))
		{
			const auto& pkt = static_cast<const DemoPacketCommand&>(*cmd);
			if (pkt.TryReadServerInfo(serverInfo))
			{
				foundServerInfo = true;
				if (serverInfo.m_TickInterval > 0.001f && serverInfo.m_TickInterval < 0.25f)
					stats.m_TickInterval = serverInfo.m_TickInterval;
			}
		}
	}

	size_t postSyncStart = commands.size();
	if (syncIndex != std::numeric_limits<size_t>::max())
	{
		stats.m_HadSyncTick = true;
		postSyncStart = syncIndex + 1;
	}
	else if (firstPacketIndex != std::numeric_limits<size_t>::max())
	{
		postSyncStart = firstPacketIndex;
	}

	if (options.m_StartTick.has_value())
	{
		stats.m_Warnings.push_back(
			"Commands before --start-tick are retained intact to preserve delta-compressed entity state.");
	}

	DemoFile::DemoCmdVec out;
	out.reserve(commands.size());
	for (size_t i = 0; i < std::min(postSyncStart, commands.size()); ++i)
	{
		if (commands[i])
			out.push_back(commands[i]);
	}

	int32_t lastTick = 0;
	size_t packetCount = 0;
	for (size_t i = postSyncStart; i < commands.size(); ++i)
	{
		const auto& cmd = commands[i];
		if (!cmd)
			continue;

		const auto* ts = dynamic_cast<const TimestampedDemoCommand*>(cmd.get());
		const int32_t tick = ts ? ts->GetTick() : lastTick;
		if (options.m_EndTick.has_value() && tick > *options.m_EndTick)
			break;

		lastTick = std::max(lastTick, tick);
		if (cmd->GetType() == DemoCommandType::dem_packet)
			++packetCount;

		out.push_back(cmd);
	}

	const int32_t playbackTicks = std::max<int32_t>(0, lastTick);
	const float playbackTime = static_cast<float>(static_cast<double>(playbackTicks) * static_cast<double>(stats.m_TickInterval));
	const int32_t playbackFrames = static_cast<int32_t>(packetCount);

	demo.GetHeader().SetPlaybackTicks(playbackTicks);
	demo.GetHeader().SetPlaybackTime(playbackTime);
	demo.GetHeader().SetPlaybackFrames(playbackFrames);
	if (demo.GetHeader().GetSignonLength() <= 0 && stats.m_HadSyncTick)
		demo.GetHeader().SetSignonLength(ComputeSignonByteLength(out, syncIndex));
	demo.SetStopTick(playbackTicks);

	stats.m_TotalCommandsOut = out.size();
	stats.m_PlaybackTicks = playbackTicks;
	stats.m_PlaybackTime = playbackTime;
	stats.m_PlaybackFrames = playbackFrames;
	stats.m_SignonLength = demo.GetHeader().GetSignonLength();
	commands = std::move(out);

	return stats;
}

std::string EofFix::FormatReport(const EofFixStats& stats)
{
	std::ostringstream oss;
	oss << std::fixed << std::setprecision(3);
	oss << "[fix:eof]\n"
	    << "  Input truncated:  " << (stats.m_WasTruncated ? "yes (reconstructed header & dem_stop)" : "no") << "\n"
	    << "  Commands:         " << stats.m_TotalCommandsIn << " -> " << stats.m_TotalCommandsOut << "\n"
	    << "  Header updated:   " << stats.m_PlaybackTicks << " ticks (" << stats.m_PlaybackTime << " s, "
	    << stats.m_PlaybackFrames << " frames, signon " << stats.m_SignonLength << " bytes)\n";
	return oss.str();
}
