#include "fixes/StutterFix.hpp"

#include "demos/UserCmd.hpp"
#include "demos/commands/DemoPacketCommand.hpp"
#include "demos/commands/DemoUserCommand.hpp"
#include "demos/commands/TimestampedDemoCommand.hpp"
#include "misc/Vector.hpp"
#include "net/data/ServerInfo.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <numeric>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace
{
	constexpr double kPi = 3.14159265358979323846;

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

	Vector WrapAngleVec180(const Vector& v)
	{
		return Vector(
			static_cast<float>(WrapAngle180(v.x)),
			static_cast<float>(WrapAngle180(v.y)),
			static_cast<float>(WrapAngle180(v.z)));
	}

	double MaxWrappedAngleDiffDeg(const Vector& a, const Vector& b)
	{
		const double dx = std::abs(WrapAngle180(static_cast<double>(a.x) - static_cast<double>(b.x)));
		const double dy = std::abs(WrapAngle180(static_cast<double>(a.y) - static_cast<double>(b.y)));
		const double dz = std::abs(WrapAngle180(static_cast<double>(a.z) - static_cast<double>(b.z)));
		return std::max({ dx, dy, dz });
	}

	double Round1e6(double v)
	{
		return std::round(v * 1e6) * 1e-6;
	}

	std::vector<double> HanningSmooth(const std::vector<double>& values, size_t maxWindow)
	{
		const size_t n = values.size();
		if (n <= 1 || maxWindow <= 1)
			return values;

		size_t window = std::min(maxWindow, n);
		if (window > 1 && (window % 2) == 0)
			window -= 1;
		if (window <= 1)
			return values;

		std::vector<double> weights(window);
		double weightSum = 0.0;
		for (size_t j = 0; j < window; ++j)
		{
			// Strictly positive symmetric Hann weights so endpoints contribute and sum > 0 for all odd window >= 1.
			const double w = 0.5 * (1.0 - std::cos(2.0 * kPi * static_cast<double>(j + 1) / static_cast<double>(window + 1)));
			weights[j] = w;
			weightSum += w;
		}

		const ptrdiff_t half = static_cast<ptrdiff_t>(window / 2);
		const ptrdiff_t lastIdx = static_cast<ptrdiff_t>(n - 1);
		std::vector<double> smoothed(n, 0.0);

		for (size_t i = 0; i < n; ++i)
		{
			double acc = 0.0;
			const ptrdiff_t center = static_cast<ptrdiff_t>(i);
			for (ptrdiff_t k = -half; k <= half; ++k)
			{
				const ptrdiff_t idx = std::clamp<ptrdiff_t>(center + k, 0, lastIdx);
				acc += weights[static_cast<size_t>(k + half)] * values[static_cast<size_t>(idx)];
			}
			smoothed[i] = acc / weightSum;
		}

		return smoothed;
	}

	int64_t ComputeMedianInt64(std::vector<int64_t> values)
	{
		if (values.empty())
			return 0;

		const size_t mid = values.size() / 2;
		std::nth_element(values.begin(), values.begin() + static_cast<ptrdiff_t>(mid), values.end());
		if ((values.size() % 2) == 1)
			return values[mid];

		const int64_t upper = values[mid];
		const int64_t lower = *std::max_element(values.begin(), values.begin() + static_cast<ptrdiff_t>(mid));
		return (lower + upper) / 2;
	}

	void ComputeTickDeltaStats(
		const std::vector<int32_t>& ticks,
		double& outStdDev,
		size_t& outZeroDeltas,
		size_t& outMultiTickGaps)
	{
		outStdDev = 0.0;
		outZeroDeltas = 0;
		outMultiTickGaps = 0;

		if (ticks.size() < 2)
			return;

		const size_t count = ticks.size() - 1;
		double sum = 0.0;
		for (size_t i = 1; i < ticks.size(); ++i)
		{
			const int32_t dt = ticks[i] - ticks[i - 1];
			if (dt == 0)
				++outZeroDeltas;
			else if (dt > 1)
				++outMultiTickGaps;
			sum += static_cast<double>(dt);
		}

		const double mean = sum / static_cast<double>(count);
		double sqSum = 0.0;
		for (size_t i = 1; i < ticks.size(); ++i)
		{
			const double diff = static_cast<double>(ticks[i] - ticks[i - 1]) - mean;
			sqSum += diff * diff;
		}

		outStdDev = std::sqrt(sqSum / static_cast<double>(count));
	}

	struct Vec3D
	{
		double x = 0.0;
		double y = 0.0;
		double z = 0.0;

		static Vec3D FromVector(const Vector& v) { return Vec3D{ v.x, v.y, v.z }; }
		Vector ToVector() const { return Vector(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)); }

		static Vec3D Lerp(const Vec3D& a, const Vec3D& b, double t)
		{
			return Vec3D{
				a.x + (b.x - a.x) * t,
				a.y + (b.y - a.y) * t,
				a.z + (b.z - a.z) * t
			};
		}

		double DistanceTo(const Vec3D& o) const
		{
			const double dx = x - o.x;
			const double dy = y - o.y;
			const double dz = z - o.z;
			return std::sqrt(dx * dx + dy * dy + dz * dz);
		}
	};

	double InterpolateMonotoneScalar(
		const std::vector<double>& xs,
		const std::vector<double>& ys,
		double x)
	{
		if (xs.empty())
			return 0.0;
		if (xs.size() == 1 || x <= xs.front())
			return ys.front();
		if (x >= xs.back())
			return ys.back();

		const auto it = std::upper_bound(xs.begin(), xs.end(), x);
		const size_t hi = static_cast<size_t>(it - xs.begin());
		if (hi == 0)
			return ys.front();
		const size_t lo = hi - 1;
		const double span = xs[hi] - xs[lo];
		if (span <= 1e-12)
			return ys[lo];

		const double t = (x - xs[lo]) / span;
		return ys[lo] + (ys[hi] - ys[lo]) * t;
	}

	Vec3D InterpolateMonotoneVec3(
		const std::vector<double>& xs,
		const std::vector<Vec3D>& ys,
		double x)
	{
		if (xs.empty())
			return Vec3D{};
		if (xs.size() == 1 || x <= xs.front())
			return ys.front();
		if (x >= xs.back())
			return ys.back();

		const auto it = std::upper_bound(xs.begin(), xs.end(), x);
		const size_t hi = static_cast<size_t>(it - xs.begin());
		if (hi == 0)
			return ys.front();
		const size_t lo = hi - 1;
		const double span = xs[hi] - xs[lo];
		if (span <= 1e-12)
			return ys[lo];

		const double t = (x - xs[lo]) / span;
		return Vec3D::Lerp(ys[lo], ys[hi], t);
	}

	struct SegmentedSample
	{
		double key = 0.0;
		Vec3D value{};
		size_t segmentId = 0;
	};

	Vec3D ResampleSegmentedVec3(
		const std::vector<SegmentedSample>& samples,
		double targetKey,
		size_t& outSegmentId)
	{
		if (samples.empty())
		{
			outSegmentId = 0;
			return Vec3D{};
		}
		if (samples.size() == 1 || targetKey <= samples.front().key)
		{
			outSegmentId = samples.front().segmentId;
			return samples.front().value;
		}
		if (targetKey >= samples.back().key)
		{
			outSegmentId = samples.back().segmentId;
			return samples.back().value;
		}

		const auto it = std::upper_bound(
			samples.begin(),
			samples.end(),
			targetKey,
			[](double val, const SegmentedSample& s) { return val < s.key; });

		const size_t hi = static_cast<size_t>(it - samples.begin());
		if (hi == 0)
		{
			outSegmentId = samples.front().segmentId;
			return samples.front().value;
		}

		const size_t lo = hi - 1;
		const SegmentedSample& a = samples[lo];
		const SegmentedSample& b = samples[hi];

		if (a.segmentId != b.segmentId)
		{
			// Never smear across a teleport/respawn hard cut: snap cleanly to the closer side.
			if ((targetKey - a.key) < (b.key - targetKey))
			{
				outSegmentId = a.segmentId;
				return a.value;
			}
			outSegmentId = b.segmentId;
			return b.value;
		}

		const double span = b.key - a.key;
		outSegmentId = a.segmentId;
		if (span <= 1e-12)
			return a.value;

		const double t = (targetKey - a.key) / span;
		return Vec3D::Lerp(a.value, b.value, t);
	}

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

	struct PacketEntry
	{
		std::shared_ptr<DemoPacketCommand> cmd;
		size_t origOrder = 0;
		int32_t oldTick = 0;
		int32_t newTick = 0;
		int32_t ack = 0;
		std::optional<int32_t> serverTick;
		bool origNoInterp = false;
		Vector oldOrigin{};
		Vector oldViewAngles{};
		Vector oldLocalViewAngles{};
		int32_t lastUserCmdBefore = -1; // index into userCmds vector, or -1 if none
	};

	struct UserCmdEntry
	{
		std::shared_ptr<DemoUserCommand> cmd;
		size_t origOrder = 0;
		int32_t oldTick = 0;
		int32_t newTick = 0;
		int32_t cmdNum = 0;
		Vector viewAngles{};
	};

	struct OtherCmdEntry
	{
		std::shared_ptr<IDemoCommand> cmd;
		size_t origOrder = 0;
		int32_t oldTick = 0;
		int32_t newTick = 0;
		size_t prevPacketIdx = std::numeric_limits<size_t>::max();
		size_t nextPacketIdx = std::numeric_limits<size_t>::max();
	};
}

StutterFixStats StutterFixer::FixDemo(DemoFile& demo, const StutterFixOptions& options)
{
	if (options.m_StartTick.has_value() && options.m_EndTick.has_value() &&
		*options.m_StartTick > *options.m_EndTick)
	{
		throw std::invalid_argument("--start-tick must be <= --end-tick");
	}

	StutterFixStats stats{};
	stats.m_WasTruncated = demo.WasTruncated();
	stats.m_TickInterval = options.m_FallbackTickInterval;

	auto& commands = demo.GetCommands();
	stats.m_TotalCommandsIn = commands.size();

	if (stats.m_WasTruncated)
	{
		stats.m_Warnings.push_back(
			"Input demo was truncated (missing dem_stop or incomplete trailing command); preserved all complete commands before EOF.");
	}

	// -----------------------------------------------------------------------
	// Step 0: Locate dem_synctick, inspect SVC_SERVERINFO, detect SourceTV
	// -----------------------------------------------------------------------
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
		{
			syncIndex = i;
		}
		else if (type == DemoCommandType::dem_packet && firstPacketIndex == std::numeric_limits<size_t>::max())
		{
			firstPacketIndex = i;
		}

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

	size_t postSyncStart = 0;
	if (syncIndex != std::numeric_limits<size_t>::max())
	{
		stats.m_HadSyncTick = true;
		postSyncStart = syncIndex + 1;
	}
	else if (firstPacketIndex != std::numeric_limits<size_t>::max())
	{
		stats.m_HadSyncTick = false;
		postSyncStart = firstPacketIndex;
		stats.m_Warnings.push_back("Demo has no dem_synctick command; treating first dem_packet as start of gameplay.");
	}
	else
	{
		throw std::runtime_error("Demo contains no gameplay dem_packet commands.");
	}

	size_t totalPostSyncPackets = 0;
	size_t totalPostSyncUserCmds = 0;
	for (size_t i = postSyncStart; i < commands.size(); ++i)
	{
		if (!commands[i])
			continue;
		if (commands[i]->GetType() == DemoCommandType::dem_packet)
			++totalPostSyncPackets;
		else if (commands[i]->GetType() == DemoCommandType::dem_usercmd)
			++totalPostSyncUserCmds;
	}

	stats.m_PostSyncPackets = totalPostSyncPackets;
	stats.m_PostSyncUserCmds = totalPostSyncUserCmds;

	const std::string lowerClient = ToLowerAscii(demo.GetHeader().GetClientNameView());
	const bool clientNameLooksTV =
		lowerClient.find("sourcetv") != std::string::npos ||
		lowerClient.find("hltv") != std::string::npos ||
		lowerClient.find("gotv") != std::string::npos;

	stats.m_IsSourceTV = (foundServerInfo && serverInfo.m_IsHLTV) ||
		(totalPostSyncUserCmds == 0 && clientNameLooksTV);

	if (stats.m_IsSourceTV && !options.m_AllowSourceTV)
	{
		throw std::runtime_error(
			"Detected a SourceTV/HLTV demo (not a POV client recording). SourceTV demos are recorded directly by the "
			"server/proxy and do not suffer from client network jitter. Pass --allow-sourcetv to force processing.");
	}

	if (totalPostSyncPackets == 0)
		throw std::runtime_error("Demo contains no post-synctick dem_packet commands.");

	// -----------------------------------------------------------------------
	// Partition commands into:
	//   [0, postSyncStart)             : pre-sync signon + dem_synctick (always untouched)
	//   [postSyncStart, repairBegin)   : post-sync before --start-tick (untouched, preserves delta state)
	//   [repairBegin, repairEnd)       : commands inside [--start-tick, --end-tick]
	//   [repairEnd, end)               : commands strictly after --end-tick (trimmed)
	// -----------------------------------------------------------------------
	DemoFile::DemoCmdVec prefixCommands;
	prefixCommands.reserve(commands.size());
	for (size_t i = 0; i < postSyncStart; ++i)
	{
		if (commands[i])
			prefixCommands.push_back(commands[i]);
	}

	int32_t lastPrefixTick = 0;
	bool sawStartRange = !options.m_StartTick.has_value();

	std::vector<PacketEntry> packets;
	std::vector<UserCmdEntry> userCmds;
	std::vector<OtherCmdEntry> otherCmds;
	DemoFile::DemoCmdVec rawTrimRangeCommands;

	size_t origOrderCounter = 0;
	for (size_t i = postSyncStart; i < commands.size(); ++i)
	{
		const auto& cmd = commands[i];
		if (!cmd)
			continue;

		const auto* ts = dynamic_cast<const TimestampedDemoCommand*>(cmd.get());
		const int32_t tick = ts ? ts->GetTick() : lastPrefixTick;

		if (options.m_EndTick.has_value() && tick > *options.m_EndTick)
			break;

		if (!sawStartRange)
		{
			if (tick < *options.m_StartTick)
			{
				prefixCommands.push_back(cmd);
				lastPrefixTick = std::max(lastPrefixTick, tick);
				continue;
			}
			sawStartRange = true;
		}

		if (options.m_RawTrim)
		{
			rawTrimRangeCommands.push_back(cmd);
			continue;
		}

		const size_t order = origOrderCounter++;
		if (cmd->GetType() == DemoCommandType::dem_packet)
		{
			auto pktPtr = std::static_pointer_cast<DemoPacketCommand>(cmd);
			PacketEntry entry{};
			entry.cmd = std::move(pktPtr);
			entry.origOrder = order;
			entry.oldTick = entry.cmd->GetTick();
			entry.newTick = entry.oldTick;
			entry.ack = entry.cmd->GetSequenceOut();
			entry.origNoInterp = entry.cmd->GetViewpoint().HasFlag(DemoViewpointFlags::NoInterp);
			entry.oldOrigin = entry.cmd->GetViewpoint().GetViewPos();
			entry.oldViewAngles = entry.cmd->GetViewpoint().GetEffectiveViewAngles();
			entry.oldLocalViewAngles = entry.cmd->GetViewpoint().GetEffectiveLocalViewAngles();
			entry.lastUserCmdBefore = userCmds.empty() ? -1 : static_cast<int32_t>(userCmds.size() - 1);

			int32_t srvTick = 0;
			if (entry.cmd->TryReadNetTick(srvTick))
			{
				entry.serverTick = srvTick;
				++stats.m_PacketsWithNetTick;
			}

			packets.push_back(std::move(entry));
		}
		else if (cmd->GetType() == DemoCommandType::dem_usercmd)
		{
			auto ucPtr = std::static_pointer_cast<DemoUserCommand>(cmd);
			const UserCmd decoded = ucPtr->DecodeUserCmd();

			UserCmdEntry entry{};
			entry.cmd = std::move(ucPtr);
			entry.origOrder = order;
			entry.oldTick = entry.cmd->GetTick();
			entry.newTick = entry.oldTick;
			entry.cmdNum = (decoded.m_CommandNumber != 0)
				? static_cast<int32_t>(decoded.m_CommandNumber)
				: entry.cmd->GetOutgoingSequence();
			entry.viewAngles = decoded.m_ViewAngles;

			userCmds.push_back(std::move(entry));
		}
		else
		{
			OtherCmdEntry entry{};
			entry.cmd = cmd;
			entry.origOrder = order;
			entry.oldTick = tick;
			entry.newTick = tick;
			entry.prevPacketIdx = packets.empty() ? std::numeric_limits<size_t>::max() : (packets.size() - 1);
			otherCmds.push_back(std::move(entry));
		}
	}

	// Raw-trim fast path: keep everything unmodified up to --end-tick.
	if (options.m_RawTrim)
	{
		if (options.m_StartTick.has_value())
		{
			stats.m_Warnings.push_back(
				"With --raw-trim, commands before --start-tick are retained intact to preserve delta-compressed entity state.");
		}

		DemoFile::DemoCmdVec out = std::move(prefixCommands);
		out.insert(out.end(), rawTrimRangeCommands.begin(), rawTrimRangeCommands.end());

		int32_t lastTick = 0;
		size_t pktCount = 0;
		for (size_t i = postSyncStart; i < out.size(); ++i)
		{
			if (const auto* ts = dynamic_cast<const TimestampedDemoCommand*>(out[i].get()))
				lastTick = std::max(lastTick, ts->GetTick());
			if (out[i]->GetType() == DemoCommandType::dem_packet)
				++pktCount;
		}

		demo.GetHeader().SetPlaybackTicks(std::max<int32_t>(0, lastTick));
		demo.GetHeader().SetPlaybackTime(static_cast<float>(static_cast<double>(std::max<int32_t>(0, lastTick)) * stats.m_TickInterval));
		demo.GetHeader().SetPlaybackFrames(static_cast<int32_t>(pktCount));
		if (demo.GetHeader().GetSignonLength() <= 0 && stats.m_HadSyncTick)
			demo.GetHeader().SetSignonLength(ComputeSignonByteLength(out, syncIndex));
		demo.SetStopTick(std::max<int32_t>(0, lastTick));

		stats.m_TotalCommandsOut = out.size();
		stats.m_NewEndTick = std::max<int32_t>(0, lastTick);
		commands = std::move(out);
		return stats;
	}

	if (packets.empty())
		throw std::runtime_error("No dem_packet commands found inside the selected tick range.");

	// Fill nextPacketIdx for otherCmds
	for (auto& other : otherCmds)
	{
		if (other.prevPacketIdx == std::numeric_limits<size_t>::max())
			other.nextPacketIdx = 0;
		else if (other.prevPacketIdx + 1 < packets.size())
			other.nextPacketIdx = other.prevPacketIdx + 1;
	}

	const size_t numPackets = packets.size();
	stats.m_RepairedPackets = numPackets;
	stats.m_OriginalStartTick = packets.front().oldTick;
	stats.m_OriginalEndTick = packets.back().oldTick;

	std::vector<int32_t> oldPacketTicks(numPackets);
	for (size_t i = 0; i < numPackets; ++i)
		oldPacketTicks[i] = packets[i].oldTick;

	ComputeTickDeltaStats(
		oldPacketTicks,
		stats.m_PacketDeltaStdDevBefore,
		stats.m_ZeroDeltaPacketsBefore,
		stats.m_MultiTickGapsBefore);

	const int64_t tickFloor = std::max<int64_t>(0, lastPrefixTick);

	// -----------------------------------------------------------------------
	// Pass 1: Packet timing from authoritative NET_Tick server ticks
	// -----------------------------------------------------------------------
	if (stats.m_PacketsWithNetTick == 0)
	{
		stats.m_Warnings.push_back("No NET_Tick messages found in dem_packet commands; keeping original packet ticks.");
	}
	else
	{
		// Filter isolated single-packet corrupt NET_Tick outliers.
		std::vector<bool> outlier(numPackets, false);
		for (size_t i = 1; i + 1 < numPackets; ++i)
		{
			if (packets[i - 1].serverTick && packets[i].serverTick && packets[i + 1].serverTick)
			{
				const int32_t prevSrv = *packets[i - 1].serverTick;
				const int32_t curSrv = *packets[i].serverTick;
				const int32_t nextSrv = *packets[i + 1].serverTick;
				if (prevSrv <= nextSrv && (curSrv < prevSrv || curSrv > nextSrv))
					outlier[i] = true;
			}
		}
		for (size_t i = 0; i < numPackets; ++i)
		{
			if (outlier[i])
			{
				packets[i].serverTick.reset();
				++stats.m_CorruptNetTickOutliers;
			}
		}

		// Validate remaining server ticks against clock restarts / severe discontinuities.
		size_t prevValidIdx = std::numeric_limits<size_t>::max();
		size_t largeDriftWarnings = 0;
		for (size_t i = 0; i < numPackets; ++i)
		{
			if (!packets[i].serverTick)
				continue;

			if (prevValidIdx != std::numeric_limits<size_t>::max())
			{
				const int64_t dSrv = static_cast<int64_t>(*packets[i].serverTick) - static_cast<int64_t>(*packets[prevValidIdx].serverTick);
				const int64_t dOld = static_cast<int64_t>(packets[i].oldTick) - static_cast<int64_t>(packets[prevValidIdx].oldTick);

				if (dSrv < 0)
				{
					throw std::runtime_error(
						"Server NET_Tick stepped backwards between packet " + std::to_string(prevValidIdx) +
						" (demo tick " + std::to_string(packets[prevValidIdx].oldTick) +
						", server tick " + std::to_string(*packets[prevValidIdx].serverTick) +
						") and packet " + std::to_string(i) +
						" (demo tick " + std::to_string(packets[i].oldTick) +
						", server tick " + std::to_string(*packets[i].serverTick) +
						"). Use --start-tick / --end-tick to repair a single continuous segment.");
				}
				if (dSrv > 60000)
				{
					throw std::runtime_error(
						"Extreme server NET_Tick discontinuity (+" + std::to_string(dSrv) +
						" ticks) at demo tick " + std::to_string(packets[i].oldTick) +
						". Use --start-tick / --end-tick to isolate a continuous segment.");
				}
				if (std::abs(dSrv - dOld) > 300)
				{
					++largeDriftWarnings;
				}
			}

			prevValidIdx = i;
		}

		if (largeDriftWarnings > 0)
		{
			stats.m_Warnings.push_back(
				"Detected " + std::to_string(largeDriftWarnings) +
				" large gap(s) where |dServerTick - dDemoTick| > 300 (e.g., long client freeze or pause).");
		}

		// Collect (srv - oldTick) over originally valid NET_Tick packets for median offset.
		std::vector<int64_t> offsets;
		offsets.reserve(numPackets);
		for (size_t i = 0; i < numPackets; ++i)
		{
			if (packets[i].serverTick)
				offsets.push_back(static_cast<int64_t>(*packets[i].serverTick) - static_cast<int64_t>(packets[i].oldTick));
		}

		// Interpolate any missing/filtered server ticks.
		std::vector<int64_t> resolvedSrv(numPackets, 0);
		std::vector<size_t> validIndices;
		validIndices.reserve(numPackets);
		for (size_t i = 0; i < numPackets; ++i)
		{
			if (packets[i].serverTick)
			{
				resolvedSrv[i] = static_cast<int64_t>(*packets[i].serverTick);
				validIndices.push_back(i);
			}
		}

		if (!validIndices.empty())
		{
			for (size_t i = 0; i < numPackets; ++i)
			{
				if (packets[i].serverTick)
					continue;

				const auto it = std::upper_bound(validIndices.begin(), validIndices.end(), i);
				if (it == validIndices.begin())
				{
					const size_t r = *it;
					resolvedSrv[i] = resolvedSrv[r] - (static_cast<int64_t>(packets[r].oldTick) - static_cast<int64_t>(packets[i].oldTick));
				}
				else if (it == validIndices.end())
				{
					const size_t l = *(it - 1);
					resolvedSrv[i] = resolvedSrv[l] + (static_cast<int64_t>(packets[i].oldTick) - static_cast<int64_t>(packets[l].oldTick));
				}
				else
				{
					const size_t r = *it;
					const size_t l = *(it - 1);
					const double frac = static_cast<double>(i - l) / static_cast<double>(r - l);
					resolvedSrv[i] = static_cast<int64_t>(std::llround(
						static_cast<double>(resolvedSrv[l]) + frac * static_cast<double>(resolvedSrv[r] - resolvedSrv[l])));
				}
				++stats.m_MissingNetTickInterpolated;
			}
		}

		int64_t medianOffset = ComputeMedianInt64(std::move(offsets));

		// Shift medianOffset down if the very first packet would otherwise pile up on tickFloor.
		if (!resolvedSrv.empty() && (resolvedSrv.front() - medianOffset) < tickFloor)
			medianOffset = resolvedSrv.front() - tickFloor;

		int64_t runningMax = tickFloor;
		for (size_t i = 0; i < numPackets; ++i)
		{
			int64_t candidate = resolvedSrv[i] - medianOffset;
			if (candidate < runningMax)
				candidate = runningMax;
			runningMax = candidate;
			packets[i].newTick = static_cast<int32_t>(candidate);

			const int32_t shift = std::abs(packets[i].newTick - packets[i].oldTick);
			if (shift > stats.m_MaxPacketTickShift)
				stats.m_MaxPacketTickShift = shift;
		}
	}

	std::vector<int32_t> newPacketTicks(numPackets);
	for (size_t i = 0; i < numPackets; ++i)
		newPacketTicks[i] = packets[i].newTick;

	ComputeTickDeltaStats(
		newPacketTicks,
		stats.m_PacketDeltaStdDevAfter,
		stats.m_ZeroDeltaPacketsAfter,
		stats.m_MultiTickGapsAfter);

	stats.m_NewStartTick = packets.front().newTick;
	stats.m_NewEndTick = packets.back().newTick;

	// Track hard-cut segment boundaries discovered by Pass 2 so Pass 3 can avoid smearing angles across respawns/teleports.
	std::vector<size_t> packetOriginSegment(numPackets, 0);
	std::vector<bool> packetIsHardCut(numPackets, false);

	// -----------------------------------------------------------------------
	// Pass 2: Resample viewOrigin along smooth server command_ack progression
	// -----------------------------------------------------------------------
	if (!options.m_PreserveOrigin && numPackets >= 2)
	{
		struct UniqueAckSample
		{
			int32_t ack = 0;
			Vec3D origin{};
			bool noInterp = false;
		};

		std::vector<UniqueAckSample> uniqueAcks;
		uniqueAcks.reserve(numPackets);

		for (size_t i = 0; i < numPackets; ++i)
		{
			const int32_t ack = packets[i].ack;
			if (uniqueAcks.empty() || ack > uniqueAcks.back().ack)
			{
				uniqueAcks.push_back(UniqueAckSample{
					ack,
					Vec3D::FromVector(packets[i].oldOrigin),
					packets[i].origNoInterp
				});
			}
			else if (ack == uniqueAcks.back().ack && packets[i].origNoInterp)
			{
				uniqueAcks.back().noInterp = true;
			}
		}

		stats.m_UniqueOriginAcks = uniqueAcks.size();

		if (uniqueAcks.size() >= 2)
		{
			std::vector<double> rawAckDrift(numPackets);
			for (size_t i = 0; i < numPackets; ++i)
				rawAckDrift[i] = static_cast<double>(packets[i].newTick) - static_cast<double>(packets[i].ack);

			const std::vector<double> smoothAckDrift = HanningSmooth(rawAckDrift, options.m_SmoothWindow);

			std::vector<double> wantAck(numPackets);
			double runningMaxAck = 0.0;
			for (size_t i = 0; i < numPackets; ++i)
			{
				const double candidate = static_cast<double>(packets[i].newTick) - smoothAckDrift[i];
				runningMaxAck = (i == 0) ? candidate : std::max(runningMaxAck, candidate);
				wantAck[i] = Round1e6(runningMaxAck);
			}

			// Segment unique ack samples at FDEMO_NOINTERP or teleport speed threshold.
			std::vector<SegmentedSample> originSamples(uniqueAcks.size());
			size_t curSeg = 0;
			for (size_t k = 0; k < uniqueAcks.size(); ++k)
			{
				if (k > 0)
				{
					const double dAck = static_cast<double>(uniqueAcks[k].ack - uniqueAcks[k - 1].ack);
					const double dist = uniqueAcks[k].origin.DistanceTo(uniqueAcks[k - 1].origin);
					const bool speedCut = (dAck > 0.0) && ((dist / dAck) > options.m_TeleportSpeedThreshold);
					if (uniqueAcks[k].noInterp || speedCut)
					{
						++curSeg;
						++stats.m_OriginHardCuts;
					}
				}

				originSamples[k] = SegmentedSample{
					static_cast<double>(uniqueAcks[k].ack),
					uniqueAcks[k].origin,
					curSeg
				};
			}

			for (size_t i = 0; i < numPackets; ++i)
			{
				size_t segId = 0;
				const Vec3D resampled = ResampleSegmentedVec3(originSamples, wantAck[i], segId);
				packetOriginSegment[i] = segId;

				const Vector newOrigin = resampled.ToVector();
				DemoViewpoint& vp = packets[i].cmd->GetViewpoint();
				vp.SetViewOrigin1(newOrigin);
				vp.SetViewOrigin2(newOrigin);

				if (i > 0 && segId != packetOriginSegment[i - 1])
				{
					packetIsHardCut[i] = true;
					vp.AddFlag(DemoViewpointFlags::NoInterp);
				}
				else if (packets[i].origNoInterp)
				{
					// Clear relocated NoInterp if origin didn't cut here and angles didn't jump sharply.
					const double angleStep = (i > 0)
						? MaxWrappedAngleDiffDeg(packets[i].oldLocalViewAngles, packets[i - 1].oldLocalViewAngles)
						: 0.0;
					if (angleStep < 45.0)
						vp.RemoveFlag(DemoViewpointFlags::NoInterp);
					else
						packetIsHardCut[i] = true;
				}
			}

			stats.m_ResampledOrigin = true;
		}
	}

	// -----------------------------------------------------------------------
	// Match dem_usercmd entries against packets (used by Pass 3 and Pass 4)
	// -----------------------------------------------------------------------
	std::vector<double> packetHaveCmd(numPackets, 0.0);
	bool haveUserCmdMapping = false;

	if (!userCmds.empty())
	{
		size_t checked = 0;
		size_t matched = 0;

		for (size_t i = 0; i < numPackets; ++i)
		{
			const int32_t prevUcIdx = packets[i].lastUserCmdBefore;
			int32_t chosenIdx = prevUcIdx;

			if (prevUcIdx >= 0)
			{
				++checked;
				const double diffPrev = MaxWrappedAngleDiffDeg(
					packets[i].oldLocalViewAngles,
					userCmds[static_cast<size_t>(prevUcIdx)].viewAngles);

				bool ok = (diffPrev <= 0.01);
				if (!ok && static_cast<size_t>(prevUcIdx + 1) < userCmds.size() &&
					userCmds[static_cast<size_t>(prevUcIdx + 1)].oldTick == packets[i].oldTick)
				{
					const double diffNext = MaxWrappedAngleDiffDeg(
						packets[i].oldLocalViewAngles,
						userCmds[static_cast<size_t>(prevUcIdx + 1)].viewAngles);
					if (diffNext <= 0.01)
					{
						chosenIdx = prevUcIdx + 1;
						ok = true;
					}
				}

				if (ok)
					++matched;
			}
			else
			{
				chosenIdx = 0;
			}

			packetHaveCmd[i] = static_cast<double>(userCmds[static_cast<size_t>(chosenIdx)].cmdNum);
		}

		if (checked > 0)
			stats.m_UserCmdAngleMatchRatio = static_cast<double>(matched) / static_cast<double>(checked);

		// Verify usercmd command numbers are predominantly sequential/increasing.
		size_t sequentialSteps = 0;
		for (size_t u = 1; u < userCmds.size(); ++u)
		{
			if (userCmds[u].cmdNum > userCmds[u - 1].cmdNum)
				++sequentialSteps;
		}
		const bool userCmdsOrdered = (userCmds.size() >= 2) &&
			(static_cast<double>(sequentialSteps) / static_cast<double>(userCmds.size() - 1) >= 0.95);

		haveUserCmdMapping = userCmdsOrdered && (checked >= 2);
	}

	// Smooth command-number <-> demo-tick mapping (shared by Pass 3 and Pass 4).
	std::vector<double> smoothCmdDrift;
	std::vector<double> wantCmd;
	if (haveUserCmdMapping)
	{
		std::vector<double> rawCmdDrift(numPackets);
		for (size_t i = 0; i < numPackets; ++i)
			rawCmdDrift[i] = static_cast<double>(packets[i].newTick) - packetHaveCmd[i];

		smoothCmdDrift = HanningSmooth(rawCmdDrift, options.m_SmoothWindow);
		wantCmd.resize(numPackets);

		double runningMaxCmd = 0.0;
		for (size_t i = 0; i < numPackets; ++i)
		{
			const double candidate = static_cast<double>(packets[i].newTick) - smoothCmdDrift[i];
			runningMaxCmd = (i == 0) ? candidate : std::max(runningMaxCmd, candidate);
			wantCmd[i] = Round1e6(runningMaxCmd);
		}
	}

	// Smooth tick drift (newTick - oldTick) for mapping residuals and fallback angles.
	std::vector<double> rawTickDrift(numPackets);
	for (size_t i = 0; i < numPackets; ++i)
		rawTickDrift[i] = static_cast<double>(packets[i].newTick - packets[i].oldTick);
	const std::vector<double> smoothTickDrift = HanningSmooth(rawTickDrift, options.m_SmoothWindow);

	// -----------------------------------------------------------------------
	// Pass 3: Resample localViewAngles & viewAngles (with punch/shake preserved)
	// -----------------------------------------------------------------------
	if (!options.m_PreserveAngles && numPackets >= 2)
	{
		// Build deduplicated (oldTick, punchResidual) timeline.
		std::vector<double> punchKeys;
		std::vector<Vec3D> punchVals;
		punchKeys.reserve(numPackets);
		punchVals.reserve(numPackets);
		bool hasNonZeroPunch = false;

		for (size_t i = 0; i < numPackets; ++i)
		{
			const Vector punch = WrapAngleVec180(packets[i].oldViewAngles - packets[i].oldLocalViewAngles);
			if (std::abs(punch.x) > 1e-5f || std::abs(punch.y) > 1e-5f || std::abs(punch.z) > 1e-5f)
				hasNonZeroPunch = true;

			const double key = static_cast<double>(packets[i].oldTick);
			if (punchKeys.empty() || key > punchKeys.back())
			{
				punchKeys.push_back(key);
				punchVals.push_back(Vec3D::FromVector(punch));
			}
		}

		const bool useUserCmdAngles = haveUserCmdMapping && (stats.m_UserCmdAngleMatchRatio >= 0.95);
		std::vector<Vec3D> resampledLocalAngles(numPackets);

		if (useUserCmdAngles)
		{
			stats.m_UsedUserCmdAngles = true;

			// Deduplicate strictly increasing usercmd numbers.
			struct UniqueUserCmd
			{
				int32_t cmdNum = 0;
				int32_t oldTick = 0;
				Vector angles{};
			};

			std::vector<UniqueUserCmd> uniqueUcs;
			uniqueUcs.reserve(userCmds.size());
			for (const auto& uc : userCmds)
			{
				if (uniqueUcs.empty() || uc.cmdNum > uniqueUcs.back().cmdNum)
				{
					uniqueUcs.push_back(UniqueUserCmd{ uc.cmdNum, uc.oldTick, uc.viewAngles });
				}
			}

			// Collapse short low-FPS hitch plateaus (2..8 consecutive usercmds sharing same oldTick and identical angles).
			std::vector<UniqueUserCmd> knots;
			knots.reserve(uniqueUcs.size());
			constexpr size_t kMaxHitchPlateauLen = 8;

			for (size_t j = 0; j < uniqueUcs.size(); )
			{
				size_t r = j;
				while (r + 1 < uniqueUcs.size() &&
					uniqueUcs[r + 1].oldTick == uniqueUcs[j].oldTick &&
					MaxWrappedAngleDiffDeg(uniqueUcs[r + 1].angles, uniqueUcs[j].angles) <= 1e-4)
				{
					++r;
				}

				const size_t runLen = r - j + 1;
				if (runLen >= 2 && runLen <= kMaxHitchPlateauLen)
				{
					knots.push_back(uniqueUcs[j]);
					if (r == uniqueUcs.size() - 1)
						knots.push_back(uniqueUcs[r]);
					++stats.m_AngleHitchPlateausCollapsed;
				}
				else
				{
					for (size_t m = j; m <= r; ++m)
						knots.push_back(uniqueUcs[m]);
				}

				j = r + 1;
			}

			// Map hard-cut command thresholds from packets so respawn/teleport yaw snaps don't smear.
			std::vector<double> hardCutCmds;
			for (size_t i = 1; i < numPackets; ++i)
			{
				if (packetIsHardCut[i])
					hardCutCmds.push_back(packetHaveCmd[i]);
			}
			std::sort(hardCutCmds.begin(), hardCutCmds.end());

			// Unwrap knot angles within each continuous segment.
			std::vector<SegmentedSample> angleSamples(knots.size());
			size_t curSeg = 0;
			size_t cutCursor = 0;
			Vec3D unwrapped{};

			for (size_t k = 0; k < knots.size(); ++k)
			{
				const double cKey = static_cast<double>(knots[k].cmdNum);
				bool crossedCut = false;
				while (cutCursor < hardCutCmds.size() && cKey >= hardCutCmds[cutCursor])
				{
					crossedCut = true;
					++cutCursor;
				}

				if (k == 0 || crossedCut)
				{
					if (k > 0)
						++curSeg;
					unwrapped = Vec3D::FromVector(WrapAngleVec180(knots[k].angles));
				}
				else
				{
					unwrapped.x += WrapAngle180(static_cast<double>(knots[k].angles.x) - static_cast<double>(knots[k - 1].angles.x));
					unwrapped.y += WrapAngle180(static_cast<double>(knots[k].angles.y) - static_cast<double>(knots[k - 1].angles.y));
					unwrapped.z += WrapAngle180(static_cast<double>(knots[k].angles.z) - static_cast<double>(knots[k - 1].angles.z));
				}

				angleSamples[k] = SegmentedSample{ cKey, unwrapped, curSeg };
			}

			for (size_t i = 0; i < numPackets; ++i)
			{
				size_t segId = 0;
				resampledLocalAngles[i] = ResampleSegmentedVec3(angleSamples, wantCmd[i], segId);
			}
		}
		else
		{
			// Fallback: unwrap and resample recorded localViewAngles over deduplicated oldTick.
			struct UniqueAngleSample
			{
				double key = 0.0;
				Vector angles{};
				bool hardCut = false;
			};

			std::vector<UniqueAngleSample> uniqueAngles;
			uniqueAngles.reserve(numPackets);
			for (size_t i = 0; i < numPackets; ++i)
			{
				const double key = static_cast<double>(packets[i].oldTick);
				if (uniqueAngles.empty() || key > uniqueAngles.back().key)
				{
					uniqueAngles.push_back(UniqueAngleSample{ key, packets[i].oldLocalViewAngles, packetIsHardCut[i] });
				}
				else if (packetIsHardCut[i])
				{
					uniqueAngles.back().hardCut = true;
				}
			}

			std::vector<SegmentedSample> angleSamples(uniqueAngles.size());
			size_t curSeg = 0;
			Vec3D unwrapped{};
			for (size_t k = 0; k < uniqueAngles.size(); ++k)
			{
				if (k == 0 || uniqueAngles[k].hardCut)
				{
					if (k > 0)
						++curSeg;
					unwrapped = Vec3D::FromVector(WrapAngleVec180(uniqueAngles[k].angles));
				}
				else
				{
					unwrapped.x += WrapAngle180(static_cast<double>(uniqueAngles[k].angles.x) - static_cast<double>(uniqueAngles[k - 1].angles.x));
					unwrapped.y += WrapAngle180(static_cast<double>(uniqueAngles[k].angles.y) - static_cast<double>(uniqueAngles[k - 1].angles.y));
					unwrapped.z += WrapAngle180(static_cast<double>(uniqueAngles[k].angles.z) - static_cast<double>(uniqueAngles[k - 1].angles.z));
				}

				angleSamples[k] = SegmentedSample{ uniqueAngles[k].key, unwrapped, curSeg };
			}

			double runningMaxTick = 0.0;
			for (size_t i = 0; i < numPackets; ++i)
			{
				const double candidate = static_cast<double>(packets[i].newTick) - smoothTickDrift[i];
				runningMaxTick = (i == 0) ? candidate : std::max(runningMaxTick, candidate);
				const double wantOld = Round1e6(runningMaxTick);

				size_t segId = 0;
				resampledLocalAngles[i] = ResampleSegmentedVec3(angleSamples, wantOld, segId);
			}
		}

		// Combine resampled localViewAngles + punch/shake residual, wrap to [-180, 180), and write back.
		double runningMaxPunchKey = 0.0;
		for (size_t i = 0; i < numPackets; ++i)
		{
			const double candidateKey = static_cast<double>(packets[i].newTick) - smoothTickDrift[i];
			runningMaxPunchKey = (i == 0) ? candidateKey : std::max(runningMaxPunchKey, candidateKey);

			const Vec3D punch = hasNonZeroPunch
				? InterpolateMonotoneVec3(punchKeys, punchVals, Round1e6(runningMaxPunchKey))
				: Vec3D{};

			const Vector newLocal = WrapAngleVec180(resampledLocalAngles[i].ToVector());
			const Vector newView = WrapAngleVec180(Vector(
				static_cast<float>(resampledLocalAngles[i].x + punch.x),
				static_cast<float>(resampledLocalAngles[i].y + punch.y),
				static_cast<float>(resampledLocalAngles[i].z + punch.z)));

			DemoViewpoint& vp = packets[i].cmd->GetViewpoint();
			vp.SetLocalViewAngles1(newLocal);
			vp.SetLocalViewAngles2(newLocal);
			vp.SetViewAngles1(newView);
			vp.SetViewAngles2(newView);
		}

		stats.m_ResampledAngles = true;
	}

	// -----------------------------------------------------------------------
	// Pass 4: dem_usercmd 1-per-tick spacing & causal re-interleaving
	// -----------------------------------------------------------------------
	// Precompute prefix-max ack across packets so we can find the earliest packet acking any cmdNum in O(log N).
	std::vector<int32_t> prefixMaxAck(numPackets);
	for (size_t p = 0; p < numPackets; ++p)
		prefixMaxAck[p] = (p == 0) ? packets[p].ack : std::max(prefixMaxAck[p - 1], packets[p].ack);

	if (!userCmds.empty())
	{
		// Compute per-usercmd causal upper bound: must appear at or before the earliest packet whose ack >= cmdNum.
		std::vector<int32_t> maxAllowedTick(userCmds.size(), std::numeric_limits<int32_t>::max());
		for (size_t u = 0; u < userCmds.size(); ++u)
		{
			const auto it = std::lower_bound(prefixMaxAck.begin(), prefixMaxAck.end(), userCmds[u].cmdNum);
			if (it != prefixMaxAck.end())
			{
				const size_t pktIdx = static_cast<size_t>(it - prefixMaxAck.begin());
				maxAllowedTick[u] = packets[pktIdx].newTick;
			}
		}

		// Backward suffix-min guarantees maxAllowedTick is non-decreasing even if an input cmdNum was out of order.
		for (size_t u = userCmds.size() - 1; u > 0; --u)
			maxAllowedTick[u - 1] = std::min(maxAllowedTick[u - 1], maxAllowedTick[u]);

		// Build monotone (wantCmd, smoothCmdDrift) table for respacing usercmds smoothly 1-per-tick.
		std::vector<double> mapCmdKeys;
		std::vector<double> mapDriftVals;
		if (haveUserCmdMapping && !options.m_PreserveUserCmdSpacing)
		{
			mapCmdKeys.reserve(numPackets);
			mapDriftVals.reserve(numPackets);
			for (size_t i = 0; i < numPackets; ++i)
			{
				if (mapCmdKeys.empty() || wantCmd[i] > mapCmdKeys.back())
				{
					mapCmdKeys.push_back(wantCmd[i]);
					mapDriftVals.push_back(smoothCmdDrift[i]);
				}
			}
		}

		int64_t prevUcTick = tickFloor;
		for (size_t u = 0; u < userCmds.size(); ++u)
		{
			int64_t targetTick = static_cast<int64_t>(userCmds[u].oldTick);

			if (!options.m_PreserveUserCmdSpacing && !mapCmdKeys.empty())
			{
				const double drift = InterpolateMonotoneScalar(
					mapCmdKeys,
					mapDriftVals,
					static_cast<double>(userCmds[u].cmdNum));
				targetTick = static_cast<int64_t>(std::llround(static_cast<double>(userCmds[u].cmdNum) + drift));
			}

			// Enforce monotonic non-decreasing ticks and causal bound <= maxAllowedTick[u].
			if (targetTick < prevUcTick)
				targetTick = prevUcTick;
			if (targetTick > static_cast<int64_t>(maxAllowedTick[u]))
				targetTick = static_cast<int64_t>(maxAllowedTick[u]);
			if (targetTick < tickFloor)
				targetTick = tickFloor;
			if (targetTick < prevUcTick)
				prevUcTick = targetTick; // Only possible if tickFloor > maxAllowedTick (impossible in valid streams)

			userCmds[u].newTick = static_cast<int32_t>(targetTick);
			if (userCmds[u].newTick != userCmds[u].oldTick)
				++stats.m_UserCmdsRespaced;
			prevUcTick = targetTick;
		}
	}

	// Map non-packet, non-usercmd commands (e.g., dem_consolecmd) onto the new packet tick timeline.
	int32_t prevOtherTick = static_cast<int32_t>(tickFloor);
	for (auto& other : otherCmds)
	{
		int64_t mapped = other.oldTick;
		const bool hasPrev = (other.prevPacketIdx != std::numeric_limits<size_t>::max());
		const bool hasNext = (other.nextPacketIdx != std::numeric_limits<size_t>::max());

		if (hasPrev && hasNext)
		{
			const auto& pPrev = packets[other.prevPacketIdx];
			const auto& pNext = packets[other.nextPacketIdx];
			const int64_t dOld = static_cast<int64_t>(pNext.oldTick) - static_cast<int64_t>(pPrev.oldTick);
			if (dOld > 0)
			{
				const double frac = std::clamp(
					static_cast<double>(other.oldTick - pPrev.oldTick) / static_cast<double>(dOld),
					0.0,
					1.0);
				mapped = static_cast<int64_t>(std::llround(
					static_cast<double>(pPrev.newTick) + frac * static_cast<double>(pNext.newTick - pPrev.newTick)));
			}
			else
			{
				mapped = pPrev.newTick;
			}
		}
		else if (hasPrev)
		{
			const auto& pPrev = packets[other.prevPacketIdx];
			mapped = static_cast<int64_t>(pPrev.newTick) + std::max<int64_t>(0, static_cast<int64_t>(other.oldTick) - pPrev.oldTick);
		}
		else if (hasNext)
		{
			const auto& pNext = packets[other.nextPacketIdx];
			mapped = static_cast<int64_t>(pNext.newTick) - std::max<int64_t>(0, static_cast<int64_t>(pNext.oldTick) - other.oldTick);
		}

		if (mapped < prevOtherTick)
			mapped = prevOtherTick;
		other.newTick = static_cast<int32_t>(mapped);
		prevOtherTick = other.newTick;
	}

	// Merge packets, userCmds, and otherCmds into a single stream with:
	//   (1) monotonically non-decreasing demo ticks across all commands
	//   (2) every dem_usercmd with cmdNum <= packet.m_SequenceOut emitted strictly BEFORE that packet
	DemoFile::DemoCmdVec merged = std::move(prefixCommands);
	merged.reserve(merged.size() + packets.size() + userCmds.size() + otherCmds.size());

	size_t pi = 0;
	size_t ui = 0;
	size_t oi = 0;
	int32_t lastEmittedTick = static_cast<int32_t>(tickFloor);
	size_t lastEmittedOrigOrder = 0;
	bool emittedAny = false;

	auto emitPacket = [&]()
	{
		auto& p = packets[pi++];
		if (p.newTick < lastEmittedTick)
			p.newTick = lastEmittedTick;
		p.cmd->SetTick(p.newTick);
		lastEmittedTick = p.newTick;
		if (emittedAny && p.origOrder < lastEmittedOrigOrder)
			++stats.m_CausalReorders;
		lastEmittedOrigOrder = p.origOrder;
		emittedAny = true;
		merged.push_back(std::move(p.cmd));
	};

	auto emitUserCmd = [&]()
	{
		auto& u = userCmds[ui++];
		if (u.newTick < lastEmittedTick)
			u.newTick = lastEmittedTick;
		u.cmd->SetTick(u.newTick);
		lastEmittedTick = u.newTick;
		if (emittedAny && u.origOrder < lastEmittedOrigOrder)
			++stats.m_CausalReorders;
		lastEmittedOrigOrder = u.origOrder;
		emittedAny = true;
		merged.push_back(std::move(u.cmd));
	};

	auto emitOther = [&]()
	{
		auto& o = otherCmds[oi++];
		if (o.newTick < lastEmittedTick)
			o.newTick = lastEmittedTick;
		if (auto* ts = dynamic_cast<TimestampedDemoCommand*>(o.cmd.get()))
			ts->SetTick(o.newTick);
		lastEmittedTick = o.newTick;
		if (emittedAny && o.origOrder < lastEmittedOrigOrder)
			++stats.m_CausalReorders;
		lastEmittedOrigOrder = o.origOrder;
		emittedAny = true;
		merged.push_back(std::move(o.cmd));
	};

	while (pi < packets.size() || ui < userCmds.size() || oi < otherCmds.size())
	{
		const bool hasP = pi < packets.size();
		const bool hasU = ui < userCmds.size();
		const bool hasO = oi < otherCmds.size();

		// Determine if next usercmd must precede next packet.
		auto userCmdBeforePacket = [&]() -> bool
		{
			if (!hasU)
				return false;
			if (!hasP)
				return true;
			const auto& u = userCmds[ui];
			const auto& p = packets[pi];
			if (u.newTick < p.newTick)
				return true;
			if (u.newTick > p.newTick)
				return false;
			// Same tick: causal ack rule takes precedence, then original stream order.
			if (u.cmdNum <= p.ack)
				return true;
			return u.origOrder < p.origOrder;
		};

		auto otherBeforePacket = [&]() -> bool
		{
			if (!hasO)
				return false;
			if (!hasP)
				return true;
			const auto& o = otherCmds[oi];
			const auto& p = packets[pi];
			if (o.newTick < p.newTick)
				return true;
			if (o.newTick > p.newTick)
				return false;
			return o.origOrder < p.origOrder;
		};

		const bool uReady = userCmdBeforePacket();
		const bool oReady = otherBeforePacket();

		if (uReady && oReady)
		{
			const auto& u = userCmds[ui];
			const auto& o = otherCmds[oi];
			if (u.newTick < o.newTick || (u.newTick == o.newTick && u.origOrder < o.origOrder))
				emitUserCmd();
			else
				emitOther();
		}
		else if (uReady)
		{
			emitUserCmd();
		}
		else if (oReady)
		{
			emitOther();
		}
		else if (hasP)
		{
			emitPacket();
		}
		else if (hasU)
		{
			emitUserCmd();
		}
		else
		{
			emitOther();
		}
	}

	// -----------------------------------------------------------------------
	// Update DemoHeader and dem_stop tick
	// -----------------------------------------------------------------------
	int32_t finalTick = 0;
	size_t finalPacketCount = 0;
	for (size_t i = postSyncStart; i < merged.size(); ++i)
	{
		if (const auto* ts = dynamic_cast<const TimestampedDemoCommand*>(merged[i].get()))
			finalTick = std::max(finalTick, ts->GetTick());
		if (merged[i]->GetType() == DemoCommandType::dem_packet)
			++finalPacketCount;
	}

	demo.GetHeader().SetPlaybackTicks(finalTick);
	demo.GetHeader().SetPlaybackTime(static_cast<float>(static_cast<double>(finalTick) * static_cast<double>(stats.m_TickInterval)));
	demo.GetHeader().SetPlaybackFrames(static_cast<int32_t>(finalPacketCount));
	if (demo.GetHeader().GetSignonLength() <= 0 && stats.m_HadSyncTick)
		demo.GetHeader().SetSignonLength(ComputeSignonByteLength(merged, syncIndex));
	demo.SetStopTick(finalTick);

	stats.m_TotalCommandsOut = merged.size();
	stats.m_NewEndTick = finalTick;
	commands = std::move(merged);

	return stats;
}

StutterFixStats StutterFixer::FixDemoFile(
	const std::filesystem::path& inputPath,
	const std::filesystem::path& outputPath,
	const StutterFixOptions& options,
	bool dryRun)
{
	DemoFile demo;
	demo.LoadFromFile(inputPath);
	StutterFixStats stats = FixDemo(demo, options);

	if (!dryRun)
		demo.SaveToFile(outputPath);

	return stats;
}

std::string StutterFixer::FormatReport(const StutterFixStats& stats, const StutterFixOptions& options)
{
	std::ostringstream oss;
	oss << std::fixed << std::setprecision(3);
	oss << "[fix:stutter]\n"
	    << "  Tick interval:       " << (stats.m_TickInterval * 1000.0f) << " ms ("
	    << std::setprecision(2) << (1.0f / stats.m_TickInterval) << " Hz)\n"
	    << std::setprecision(3)
	    << "  Commands:            " << stats.m_TotalCommandsIn << " in -> " << stats.m_TotalCommandsOut << " out"
	    << " (" << stats.m_PostSyncPackets << " dem_packet, " << stats.m_PostSyncUserCmds << " dem_usercmd)\n";

	if (options.m_RawTrim)
	{
		oss << "  Mode:                raw trim only (final tick: " << stats.m_NewEndTick << ")\n";
		return oss.str();
	}

	oss << "  Pass 1 (NET_Tick timing):\n"
	    << "    Repaired packets:    " << stats.m_RepairedPackets
	    << " (" << stats.m_PacketsWithNetTick << " had NET_Tick, "
	    << stats.m_CorruptNetTickOutliers << " outlier(s) filtered, "
	    << stats.m_MissingNetTickInterpolated << " interpolated)\n"
	    << "    Demo tick range:     " << stats.m_OriginalStartTick << ".." << stats.m_OriginalEndTick
	    << " -> " << stats.m_NewStartTick << ".." << stats.m_NewEndTick << "\n"
	    << "    Packet delta stddev: " << stats.m_PacketDeltaStdDevBefore
	    << " -> " << stats.m_PacketDeltaStdDevAfter << " ticks\n"
	    << "    Zero-tick bunches:   " << stats.m_ZeroDeltaPacketsBefore
	    << " -> " << stats.m_ZeroDeltaPacketsAfter << "\n"
	    << "    Multi-tick gaps:     " << stats.m_MultiTickGapsBefore
	    << " -> " << stats.m_MultiTickGapsAfter << "\n"
	    << "    Max tick shift:      " << stats.m_MaxPacketTickShift << " ticks\n"
	    << "  Pass 2 (viewOrigin resampling):\n"
	    << "    Status:              " << (stats.m_ResampledOrigin ? "applied" : "skipped") << "\n"
	    << "    Unique ack samples:  " << stats.m_UniqueOriginAcks << "\n"
	    << "    Hard cuts/teleports: " << stats.m_OriginHardCuts << "\n"
	    << "  Pass 3 (viewAngles & localViewAngles resampling):\n"
	    << "    Status:              " << (stats.m_ResampledAngles ? "applied" : "skipped") << "\n"
	    << "    Angle source:        " << (stats.m_UsedUserCmdAngles ? "dem_usercmd" : "recorded packet angles (fallback)")
	    << " (usercmd match: " << std::setprecision(1) << (stats.m_UserCmdAngleMatchRatio * 100.0) << "%)\n"
	    << std::setprecision(3)
	    << "    Hitch plateaus fix:  " << stats.m_AngleHitchPlateausCollapsed << "\n"
	    << "  Pass 4 (UserCmd spacing & causal interleaving):\n"
	    << "    UserCmds respaced:   " << stats.m_UserCmdsRespaced << "\n"
	    << "    Causal reorders:     " << stats.m_CausalReorders << "\n";

	return oss.str();
}
