#include "DemoInspector.hpp"

#include "demos/UserCmd.hpp"
#include "demos/commands/DemoPacketCommand.hpp"
#include "demos/commands/DemoUserCommand.hpp"
#include "demos/commands/TimestampedDemoCommand.hpp"
#include "net/data/ServerInfo.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <limits>
#include <optional>
#include <sstream>
#include <string_view>
#include <vector>

namespace
{
	std::string ToLowerAscii(std::string_view input)
	{
		std::string out;
		out.reserve(input.size());
		for (char c : input)
			out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
		return out;
	}

	double WrapAngle180(double deg)
	{
		double w = std::fmod(deg + 180.0, 360.0);
		if (w < 0.0)
			w += 360.0;
		return w - 180.0;
	}

	double MaxWrappedAngleDiffDeg(const Vector& a, const Vector& b)
	{
		const double dx = std::abs(WrapAngle180(static_cast<double>(a.x) - static_cast<double>(b.x)));
		const double dy = std::abs(WrapAngle180(static_cast<double>(a.y) - static_cast<double>(b.y)));
		const double dz = std::abs(WrapAngle180(static_cast<double>(a.z) - static_cast<double>(b.z)));
		return std::max({ dx, dy, dz });
	}

	void AppendUniqueFix(std::vector<std::string>& fixes, const std::string& name)
	{
		if (std::find(fixes.begin(), fixes.end(), name) == fixes.end())
			fixes.push_back(name);
	}
}

DemoInspection DemoInspector::Inspect(const DemoFile& demo, float fallbackTickInterval)
{
	DemoInspection info{};
	info.m_WasTruncated = demo.WasTruncated();
	info.m_TickInterval = fallbackTickInterval;

	const auto& commands = demo.GetCommands();
	info.m_TotalCommands = commands.size();

	size_t syncIndex = std::numeric_limits<size_t>::max();
	size_t firstPacketIndex = std::numeric_limits<size_t>::max();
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
		else if (type == DemoCommandType::dem_signon)
			++info.m_SignonCommands;

		if (!info.m_FoundServerInfo && (type == DemoCommandType::dem_signon || type == DemoCommandType::dem_packet))
		{
			const auto& pkt = static_cast<const DemoPacketCommand&>(*cmd);
			if (pkt.TryReadServerInfo(serverInfo))
			{
				info.m_FoundServerInfo = true;
				if (serverInfo.m_TickInterval > 0.001f && serverInfo.m_TickInterval < 0.25f)
					info.m_TickInterval = serverInfo.m_TickInterval;
			}
		}
	}

	size_t postSyncStart = commands.size();
	if (syncIndex != std::numeric_limits<size_t>::max())
	{
		info.m_HadSyncTick = true;
		postSyncStart = syncIndex + 1;
	}
	else if (firstPacketIndex != std::numeric_limits<size_t>::max())
	{
		postSyncStart = firstPacketIndex;
	}

	struct UcSample
	{
		int32_t tick = 0;
		int32_t cmdNum = 0;
		Vector angles{};
	};

	std::vector<int32_t> packetTicks;
	std::vector<int32_t> packetAcks;
	std::vector<Vector> packetOrigins;
	std::vector<Vector> packetLocalAngles;
	std::vector<std::optional<int32_t>> serverTicks;
	std::vector<UcSample> userCmds;

	for (size_t i = postSyncStart; i < commands.size(); ++i)
	{
		const auto& cmd = commands[i];
		if (!cmd)
			continue;

		switch (cmd->GetType())
		{
			case DemoCommandType::dem_packet:
			{
				const auto& pkt = static_cast<const DemoPacketCommand&>(*cmd);
				++info.m_PostSyncPackets;
				packetTicks.push_back(pkt.GetTick());
				packetAcks.push_back(pkt.GetSequenceOut());
				packetOrigins.push_back(pkt.GetViewpoint().GetViewPos());
				packetLocalAngles.push_back(pkt.GetViewpoint().GetEffectiveLocalViewAngles());
				int32_t srvTick = 0;
				if (pkt.TryReadNetTick(srvTick))
				{
					++info.m_PacketsWithNetTick;
					serverTicks.push_back(srvTick);
				}
				else
				{
					serverTicks.push_back(std::nullopt);
				}
				break;
			}
			case DemoCommandType::dem_usercmd:
			{
				const auto& ucCmd = static_cast<const DemoUserCommand&>(*cmd);
				const UserCmd uc = ucCmd.DecodeUserCmd();
				++info.m_PostSyncUserCmds;
				const int32_t cmdNum = (uc.m_CommandNumber != 0)
					? static_cast<int32_t>(uc.m_CommandNumber)
					: ucCmd.GetOutgoingSequence();
				if (userCmds.empty() || cmdNum > userCmds.back().cmdNum)
					userCmds.push_back(UcSample{ ucCmd.GetTick(), cmdNum, uc.m_ViewAngles });
				break;
			}
			case DemoCommandType::dem_consolecmd:
				++info.m_PostSyncConsoleCmds;
				break;
			default:
				break;
		}
	}

	const std::string lowerClient = ToLowerAscii(demo.GetHeader().GetClientNameView());
	const bool clientNameLooksTV =
		lowerClient.find("sourcetv") != std::string::npos ||
		lowerClient.find("hltv") != std::string::npos ||
		lowerClient.find("gotv") != std::string::npos;

	info.m_IsSourceTV = (info.m_FoundServerInfo && serverInfo.m_IsHLTV) ||
		(info.m_PostSyncUserCmds == 0 && clientNameLooksTV);

	if (!packetTicks.empty())
	{
		info.m_FirstPacketTick = packetTicks.front();
		info.m_LastPacketTick = packetTicks.back();
	}

	// Analyze packet timing deltas
	if (packetTicks.size() >= 2)
	{
		const size_t n = packetTicks.size() - 1;
		double sum = 0.0;
		for (size_t i = 1; i < packetTicks.size(); ++i)
		{
			const int32_t dt = packetTicks[i] - packetTicks[i - 1];
			if (dt == 0)
				++info.m_ZeroDeltaPackets;
			else if (dt > 1)
				++info.m_MultiTickGaps;
			sum += static_cast<double>(dt);
		}
		const double mean = sum / static_cast<double>(n);
		double sq = 0.0;
		for (size_t i = 1; i < packetTicks.size(); ++i)
		{
			const double diff = static_cast<double>(packetTicks[i] - packetTicks[i - 1]) - mean;
			sq += diff * diff;
		}
		info.m_PacketDeltaStdDev = std::sqrt(sq / static_cast<double>(n));
	}

	// Detect isolated corrupt NET_Tick outliers and backwards server clock restarts
	std::vector<bool> outlier(serverTicks.size(), false);
	for (size_t i = 1; i + 1 < serverTicks.size(); ++i)
	{
		if (serverTicks[i - 1] && serverTicks[i] && serverTicks[i + 1])
		{
			if (*serverTicks[i - 1] <= *serverTicks[i + 1] &&
				(*serverTicks[i] < *serverTicks[i - 1] || *serverTicks[i] > *serverTicks[i + 1]))
			{
				outlier[i] = true;
				const int32_t dtPrev = packetTicks[i] - packetTicks[i - 1];
				const int32_t dtNext = packetTicks[i + 1] - packetTicks[i];
				if (dtPrev <= 0 || dtNext <= 0 || std::abs(dtNext - dtPrev) > 1)
					++info.m_CorruptNetTickOutliers;
			}
		}
	}

	std::optional<size_t> prevSrvIdx;
	for (size_t i = 0; i < serverTicks.size(); ++i)
	{
		if (outlier[i] || !serverTicks[i])
			continue;
		if (prevSrvIdx)
		{
			const int32_t srvDelta = *serverTicks[i] - *serverTicks[*prevSrvIdx];
			if (srvDelta < 0)
			{
				info.m_HasServerClockRestart = true;
				break;
			}
			const int32_t demoDelta = packetTicks[i] - packetTicks[*prevSrvIdx];
			if (demoDelta != srvDelta)
				++info.m_NetTickMismatches;
		}
		prevSrvIdx = i;
	}

	// Detect uplink ack stalls that actually freeze viewOrigin while the player is moving
	// (already-repaired demos have smooth viewOrigin progression even when raw m_SequenceOut repeats).
	bool hasAdvancingAcks = false;
	for (size_t i = 1; i < packetAcks.size(); ++i)
	{
		if (packetAcks[i] > packetAcks[i - 1])
		{
			hasAdvancingAcks = true;
			break;
		}
	}
	if (hasAdvancingAcks)
	{
		const int32_t minAck = *std::min_element(packetAcks.begin(), packetAcks.end());
		const int32_t maxAck = *std::max_element(packetAcks.begin(), packetAcks.end());

		for (size_t i = 1; i < packetAcks.size(); ++i)
		{
			if (packetAcks[i] != packetAcks[i - 1])
				continue;
			// Boundary acks before the first advance or at the final ack have no neighbor to interpolate toward.
			if (packetAcks[i] == minAck || packetAcks[i] == maxAck)
				continue;

			const bool originFrozen = packetOrigins[i].DistTo(packetOrigins[i - 1]) < 1e-4f;
			const bool movingBefore = (i >= 2) && (packetOrigins[i - 1].DistTo(packetOrigins[i - 2]) > 0.25f);
			const bool movingAfter = (i + 1 < packetOrigins.size()) && (packetOrigins[i + 1].DistTo(packetOrigins[i]) > 0.25f);
			if (originFrozen && (movingBefore || movingAfter))
				++info.m_AckStalls;
		}
	}

	// Detect short low-FPS hitch plateaus in dem_usercmd that actually freeze dem_packet camera angles
	// (already-repaired demos have smoothly resampled packet localViewAngles even if raw dem_usercmd
	// payloads still retain repeated angles and two adjacent usercmds round onto the same tick).
	constexpr size_t kMaxHitchPlateauLen = 8;
	for (size_t j = 0; j < userCmds.size(); )
	{
		size_t r = j;
		while (r + 1 < userCmds.size() &&
			userCmds[r + 1].tick == userCmds[j].tick &&
			MaxWrappedAngleDiffDeg(userCmds[r + 1].angles, userCmds[j].angles) <= 1e-4)
		{
			++r;
		}
		const size_t runLen = r - j + 1;
		if (runLen >= 2 && runLen <= kMaxHitchPlateauLen)
		{
			const bool turningBefore = (j > 0) && (MaxWrappedAngleDiffDeg(userCmds[j].angles, userCmds[j - 1].angles) > 1e-2);
			const bool turningAfter = (r + 1 < userCmds.size()) && (MaxWrappedAngleDiffDeg(userCmds[r + 1].angles, userCmds[r].angles) > 1e-2);
			if (turningBefore || turningAfter)
			{
				const int32_t tLo = userCmds[j].tick - 1;
				const int32_t tHi = userCmds[j].tick + static_cast<int32_t>(runLen);
				const auto it = std::lower_bound(packetTicks.begin(), packetTicks.end(), tLo);
				bool frozeCamera = packetTicks.empty();
				for (size_t p = static_cast<size_t>(it - packetTicks.begin());
					p < packetTicks.size() && packetTicks[p] <= tHi;
					++p)
				{
					if (p > 0 &&
						MaxWrappedAngleDiffDeg(packetLocalAngles[p], packetLocalAngles[p - 1]) < 1e-3 &&
						MaxWrappedAngleDiffDeg(packetLocalAngles[p], userCmds[j].angles) < 1e-2)
					{
						frozeCamera = true;
						break;
					}
				}
				if (frozeCamera)
					++info.m_AngleHitchPlateaus;
			}
		}
		j = r + 1;
	}

	info.m_HasZeroedHeader = (info.m_PostSyncPackets > 0) &&
		(demo.GetHeader().GetPlaybackTicks() <= 0 || demo.GetHeader().GetPlaybackFrames() <= 0);

	// Summarize actionable problems and recommended fixes
	if (!info.m_IsSourceTV && info.m_PostSyncPackets >= 4)
	{
		const bool hasJitter = info.m_ZeroDeltaPackets > 0 ||
			(info.m_PacketsWithNetTick >= 4
				? (info.m_NetTickMismatches > 0)
				: (info.m_PacketDeltaStdDev > 0.15));
		const bool hasStutterSignals =
			hasJitter || info.m_AckStalls > 0 || info.m_AngleHitchPlateaus > 0 || info.m_CorruptNetTickOutliers > 0;

		if (hasStutterSignals)
		{
			std::ostringstream desc;
			desc << std::fixed << std::setprecision(3);
			desc << "POV playback stutter indicators: ";
			bool first = true;
			auto sep = [&]()
			{
				if (!first)
					desc << ", ";
				first = false;
			};

			if (hasJitter)
			{
				sep();
				desc << "downlink jitter (" << info.m_ZeroDeltaPackets << " zero-tick bunches, "
				     << info.m_NetTickMismatches << " NET_Tick mismatches, dt stddev "
				     << info.m_PacketDeltaStdDev << " ticks)";
			}
			if (info.m_AckStalls > 0)
			{
				sep();
				desc << info.m_AckStalls << " uplink ack stalls";
			}
			if (info.m_AngleHitchPlateaus > 0)
			{
				sep();
				desc << info.m_AngleHitchPlateaus << " low-FPS angle hitch plateaus";
			}
			if (info.m_CorruptNetTickOutliers > 0)
			{
				sep();
				desc << info.m_CorruptNetTickOutliers << " corrupt NET_Tick outlier(s)";
			}

			info.m_Problems.push_back(DemoProblem{ "stutter", desc.str() });
			if (!info.m_HasServerClockRestart)
				AppendUniqueFix(info.m_RecommendedFixes, "stutter");
		}
	}

	if (info.m_HasServerClockRestart)
	{
		info.m_Problems.push_back(DemoProblem{
			"",
			"Server NET_Tick stepped backwards mid-demo (clock reset or map transition); use --start-tick / --end-tick to isolate a continuous segment before fixing stutter"
		});
	}

	if (info.m_WasTruncated || info.m_HasZeroedHeader)
	{
		std::string desc = info.m_WasTruncated
			? "Demo is truncated (missing dem_stop trailer or incomplete trailing command)"
			: "Header playback length/frame fields are zeroed or missing";
		info.m_Problems.push_back(DemoProblem{ "eof", std::move(desc) });
		AppendUniqueFix(info.m_RecommendedFixes, "eof");
	}

	return info;
}

std::string DemoInspector::FormatReport(
	const DemoFile& demo,
	const DemoInspection& info,
	const std::filesystem::path& inputPath,
	const char* programName)
{
	const DemoHeader& h = demo.GetHeader();
	std::ostringstream oss;
	oss << std::fixed << std::setprecision(3);
	oss << "Header:\n"
	    << "  Protocol:         demo v" << h.GetDemoProtocol() << ", network v" << h.GetNetworkProtocol() << "\n"
	    << "  Game / Map:       " << h.GetGameDirectoryView() << " / " << h.GetMapNameView() << "\n"
	    << "  Server:           " << h.GetServerNameView() << "\n"
	    << "  Client:           " << h.GetClientNameView() << "\n"
	    << "  Recording type:   " << (info.m_IsSourceTV ? "SourceTV/HLTV" : "POV client") << "\n"
	    << "  Tick interval:    " << (info.m_TickInterval * 1000.0f) << " ms ("
	    << std::setprecision(2) << (1.0f / info.m_TickInterval) << " Hz"
	    << (info.m_FoundServerInfo ? ", from SVC_SERVERINFO" : ", fallback") << ")\n"
	    << std::setprecision(3)
	    << "  Header length:    " << h.GetPlaybackTicks() << " ticks (" << h.GetPlaybackTime() << " s, "
	    << h.GetPlaybackFrames() << " frames, signon " << h.GetSignonLength() << " bytes)\n"
	    << "  EOF / dem_stop:   " << (info.m_WasTruncated ? "TRUNCATED (missing dem_stop or incomplete trailing cmd)" : "clean");

	if (demo.GetStopTick().has_value())
		oss << " (stop tick " << *demo.GetStopTick() << ")";
	oss << "\n";

	oss << "\nStream:\n"
	    << "  Total commands:   " << info.m_TotalCommands
	    << " (synctick: " << (info.m_HadSyncTick ? "yes" : "no") << ")\n"
	    << "  Post-sync cmds:   " << info.m_PostSyncPackets << " dem_packet ("
	    << info.m_PacketsWithNetTick << " with NET_Tick), "
	    << info.m_PostSyncUserCmds << " dem_usercmd, "
	    << info.m_PostSyncConsoleCmds << " dem_consolecmd\n";

	if (info.m_PostSyncPackets > 0)
	{
		oss << "  Packet tick span: " << info.m_FirstPacketTick << ".." << info.m_LastPacketTick << "\n"
		    << "  Packet dt stddev: " << info.m_PacketDeltaStdDev << " ticks\n"
		    << "  Zero-tick bunches:" << " " << info.m_ZeroDeltaPackets << "\n"
		    << "  Multi-tick gaps:  " << info.m_MultiTickGaps << "\n"
		    << "  Uplink ack stalls:" << " " << info.m_AckStalls << "\n"
		    << "  Angle hitches:    " << info.m_AngleHitchPlateaus << "\n";
	}

	oss << "\nDiagnostics:\n";
	if (info.m_Problems.empty())
	{
		oss << "  No problems detected.\n";
	}
	else
	{
		oss << "  Problems found:\n";
		for (const auto& p : info.m_Problems)
		{
			oss << "    - ";
			if (!p.m_FixName.empty())
				oss << "[" << p.m_FixName << "] ";
			oss << p.m_Description << "\n";
		}

		if (!info.m_RecommendedFixes.empty())
		{
			std::string fixCsv;
			for (size_t i = 0; i < info.m_RecommendedFixes.size(); ++i)
			{
				if (i > 0)
					fixCsv += ",";
				fixCsv += info.m_RecommendedFixes[i];
			}

			const std::string prog = (programName && programName[0] != '\0') ? programName : "dl2";
			const std::string inArg = inputPath.empty() ? "<input.dem>" : inputPath.string();
			std::string outArg = "<output.dem>";
			if (!inputPath.empty())
			{
				const std::filesystem::path ext = inputPath.has_extension() ? inputPath.extension() : std::filesystem::path(".dem");
				outArg = (inputPath.parent_path() / (inputPath.stem().string() + "_fixed" + ext.string())).string();
			}

			oss << "\n  Suggested fix:\n"
			    << "    " << prog << " rewrite --fix=" << fixCsv << " " << inArg << " " << outArg << "\n";
		}
	}

	return oss.str();
}
