#include "DemoInspector.hpp"
#include "FixPipeline.hpp"
#include "fixes/EofFix.hpp"
#include "fixes/StutterFix.hpp"

#include "BitIO/BitIOCore.hpp"
#include "BitIO/BitIOReader.hpp"
#include "BitIO/BitIOWriter.hpp"
#include "demos/DemoFile.hpp"
#include "demos/UserCmd.hpp"
#include "demos/commands/DemoConsoleCommand.hpp"
#include "demos/commands/DemoDataTablesCommand.hpp"
#include "demos/commands/DemoPacketCommand.hpp"
#include "demos/commands/DemoSignonCommand.hpp"
#include "demos/commands/DemoStringTablesCommand.hpp"
#include "demos/commands/DemoSyncTickCommand.hpp"
#include "demos/commands/DemoUserCommand.hpp"
#include "net/data/SourceConstants.hpp"
#include "net/netmessages/NetMessageType.hpp"
#include "net/netmessages/NetServerInfoMessage.hpp"
#include "net/netmessages/NetTickMessage.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
	int g_Failures = 0;

	void CheckImpl(bool cond, const char* expr, int line, const std::string& detail = {})
	{
		if (!cond)
		{
			++g_Failures;
			std::cerr << "[FAIL] Line " << line << ": " << expr;
			if (!detail.empty())
				std::cerr << " (" << detail << ")";
			std::cerr << "\n";
		}
	}

#define CHECK(expr) CheckImpl((expr), #expr, __LINE__)
#define CHECK_MSG(expr, msg) CheckImpl((expr), #expr, __LINE__, (msg))

	double WrapAngle180(double deg)
	{
		double w = std::fmod(deg + 180.0, 360.0);
		if (w < 0.0)
			w += 360.0;
		return w - 180.0;
	}

	double AngleDiffDeg(double a, double b)
	{
		return std::abs(WrapAngle180(a - b));
	}

	// Build a raw packet payload containing NET_Tick (optional) + an opaque SVC_CMDKEYVALUES (32) message
	// so we simultaneously verify TryReadNetTick AND lossless raw pass-through of unknown modern TF2 messages.
	BitIOReader MakeRawPacketPayload(
		std::optional<int32_t> serverTick,
		uint32_t opaqueTag,
		float frameTime = 0.004f,
		float frameTimeStdDev = 0.0005f)
	{
		BitIOWriter w(true);
		if (serverTick.has_value())
		{
			w.Write(NetMessageType::NET_NOOP, NETMSG_TYPE_BITS);
			w.Write(NetMessageType::NET_TICK, NETMSG_TYPE_BITS);
			NetTickMessage tickMsg;
			tickMsg.SetTick(static_cast<uint32_t>(*serverTick));
			tickMsg.SetFrameTime(frameTime);
			tickMsg.SetFrameTimeStdDev(frameTimeStdDev);
			tickMsg.WriteElement(w);
		}
		// Append an unsupported modern TF2 netmessage (SVC_CMDKEYVALUES = 32) with unique payload bytes.
		w.Write(NetMessageType::SVC_CMDKEYVALUES, NETMSG_TYPE_BITS);
		w.Write<uint32_t>(opaqueTag, 32);
		w.Write<uint32_t>(opaqueTag ^ 0xA5A55A5Au, 32);
		w.PadToByte();
		w.Seek(BitPosition::Zero(), Seek::Start);
		return static_cast<BitIOReader>(w);
	}

	std::shared_ptr<DemoSignonCommand> MakeSignonWithServerInfo(float tickInterval, bool isHLTV)
	{
		BitIOWriter w(true);
		w.Write(NetMessageType::NET_NOOP, NETMSG_TYPE_BITS);
		w.Write(NetMessageType::SVC_SERVERINFO, NETMSG_TYPE_BITS);

		NetServerInfoMessage infoMsg;
		ServerInfo& info = infoMsg.GetInfo();
		info.m_Protocol = 24;
		info.m_ServerCount = 1;
		info.m_IsHLTV = isHLTV;
		info.m_IsDedicated = true;
		info.m_ClientCRC = 0x12345678u;
		info.m_MaxClasses = 256;
		std::memset(info.m_MapMD5, 0x42, sizeof(info.m_MapMD5));
		info.m_PlayerSlot = 0;
		info.m_MaxClients = 24;
		info.m_TickInterval = tickInterval;
		info.m_OS = OperatingSystem::Linux;
		info.m_GameDirectory = "tf";
		info.m_MapName = "cp_process_f12";
		info.m_SkyName = "sky_tf2_04";
		info.m_Hostname = "Test TF2 Server";
		info._unknown = false;
		infoMsg.WriteElement(w);

		// Also append an unsupported SVC_CMDKEYVALUES after ServerInfo to test raw pass-through!
		w.Write(NetMessageType::SVC_CMDKEYVALUES, NETMSG_TYPE_BITS);
		w.Write<uint32_t>(0xCAFEBABEu, 32);
		w.PadToByte();
		w.Seek(BitPosition::Zero(), Seek::Start);

		auto cmd = std::make_shared<DemoSignonCommand>();
		cmd->SetTick(-1); // Verify signed negative pre-sync tick support!
		cmd->SetRawData(static_cast<BitIOReader>(w));
		return cmd;
	}

	std::vector<uint8_t> ExtractBytes(const BitIOReader& reader)
	{
		if (!reader.HasData() || reader.Length().IsZero())
			return {};
		const std::byte* ptr = reader.GetPtr();
		const size_t len = reader.Length().Bytes();
		std::vector<uint8_t> out(len);
		std::memcpy(out.data(), ptr, len);
		return out;
	}

	// -----------------------------------------------------------------------
	// Test 1: BitIO fixes
	// -----------------------------------------------------------------------
	void TestBitIOFixes()
	{
		std::cout << "Running TestBitIOFixes...\n";

		// BitRange UB fix when maxBit == 0 or full-width
		CHECK(BitRange<uint8_t>(0, 0) == 0);
		CHECK(BitRange<uint32_t>(0, 0) == 0);
		CHECK(BitRange<uint64_t>(0, 0) == 0);
		CHECK(BitRange<uint32_t>(0, 32) == 0xFFFFFFFFu);
		CHECK(BitRange<uint64_t>(0, 64) == 0xFFFFFFFFFFFFFFFFull);
		CHECK(BitRange<uint8_t>(3, 7) == 0x78u);

		// BitIOReader::GetPtr() on a non-zero-offset span
		BitIOWriter writer(true);
		for (uint8_t b = 0; b < 32; ++b)
			writer.Write<uint8_t>(b, 8);
		writer.Seek(BitPosition::Zero(), Seek::Start);
		BitIOReader baseReader = static_cast<BitIOReader>(writer);
		baseReader.SeekBytes(10, Seek::Start);
		BitIOReader span = baseReader.TakeSpan(BitPosition::FromBytes(8));
		const std::byte* spanPtr = span.GetPtr();
		CHECK(static_cast<uint8_t>(spanPtr[0]) == 10);
		CHECK(static_cast<uint8_t>(spanPtr[7]) == 17);

		// ReadString edge lengths (1, 2, 255, 256, 300)
		for (size_t len : { size_t(0), size_t(1), size_t(2), size_t(255), size_t(256), size_t(300) })
		{
			std::string expected(len, 'A');
			for (size_t i = 0; i < len; ++i)
				expected[i] = static_cast<char>('a' + (i % 26));

			BitIOWriter sw(true);
			sw.Write(expected);
			sw.Seek(BitPosition::Zero(), Seek::Start);
			BitIOReader sr = static_cast<BitIOReader>(sw);
			const std::string got = sr.ReadString(len + 1);
			CHECK_MSG(got == expected, "ReadString length=" + std::to_string(len));
		}

		// ReadUVarInt across 1..5 byte values
		for (uint32_t v : { 0u, 1u, 127u, 128u, 16383u, 16384u, 2097151u, 268435455u, 0xFFFFFFFFu })
		{
			BitIOWriter vw(true);
			vw.WriteVarInt(v);
			vw.Write<uint8_t>(0x5Au, 8); // Sentinel immediately after varint
			vw.Seek(BitPosition::Zero(), Seek::Start);
			BitIOReader vr = static_cast<BitIOReader>(vw);
			CHECK(vr.ReadUVarInt() == v);
			CHECK(vr.ReadInline<uint8_t>(8) == 0x5Au);
		}

		// Unaligned WriteBits & EnsureCapacity across > 64KB + exact 7-byte payload
		BitIOWriter bigW(true);
		bigW.Write(true); // 1-bit offset!
		std::vector<uint8_t> sevenBytes = { 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77 };
		bigW.WriteChars(reinterpret_cast<const char*>(sevenBytes.data()), sevenBytes.size());
		bigW.Write(3.14159265f);
		bigW.Write(2.718281828459045);
		bigW.PadToByte();
		CHECK(bigW.GetPosition().IsByteAligned());
		for (uint32_t i = 0; i < 20000; ++i)
			bigW.Write<uint32_t>(i * 2654435761u, 32);

		// Seek mid-buffer and verify PadToByte pads at current position, not end!
		bigW.Seek(BitPosition::Zero(), Seek::Start);
		BitIOReader bigR = static_cast<BitIOReader>(bigW);
		CHECK(bigR.ReadBit() == true);
		uint8_t readSeven[7]{};
		bigR.ReadArray(readSeven, 7);
		CHECK(std::memcmp(readSeven, sevenBytes.data(), 7) == 0);
		CHECK(std::abs(bigR.ReadInline<float>() - 3.14159265f) < 1e-6f);
		CHECK(std::abs(bigR.ReadInline<double>() - 2.718281828459045) < 1e-12);
		bigR.SeekBits(7); // PadToByte added 7 bits after 1-bit offset + whole bytes
		CHECK(bigR.GetPosition().IsByteAligned());
		bool allSeqOk = true;
		for (uint32_t i = 0; i < 20000; ++i)
		{
			if (bigR.ReadInline<uint32_t>(32) != i * 2654435761u)
			{
				allSeqOk = false;
				break;
			}
		}
		CHECK(allSeqOk);
	}

	// -----------------------------------------------------------------------
	// Test 2: NetTickMessage + UserCmd round-trip
	// -----------------------------------------------------------------------
	void TestNetTickAndUserCmd()
	{
		std::cout << "Running TestNetTickAndUserCmd...\n";

		BitIOWriter tw(true);
		NetTickMessage outTick;
		outTick.SetTick(424242u);
		outTick.SetFrameTime(0.01234f);
		outTick.SetFrameTimeStdDev(0.00321f);
		outTick.WriteElement(tw);
		tw.PadToByte();
		tw.Seek(BitPosition::Zero(), Seek::Start);

		BitIOReader tr = static_cast<BitIOReader>(tw);
		NetTickMessage inTick;
		inTick.ReadElement(tr);
		CHECK(inTick.GetTick() == 424242u);
		CHECK(std::abs(inTick.GetFrameTime() - 0.01234f) < 1e-4f);
		CHECK(std::abs(inTick.GetFrameTimeStdDev() - 0.00321f) < 1e-4f);

		// UserCmd full round-trip via DemoUserCommand
		UserCmd uc{};
		uc.m_CommandNumber = 51234;
		uc.m_TickCount = 98765;
		uc.m_ViewAngles = Vector(-12.5f, -179.25f, 0.75f);
		uc.m_ForwardMove = 450.0f;
		uc.m_SideMove = -450.0f;
		uc.m_UpMove = 0.0f;
		uc.m_Buttons = (1u << 0) | (1u << 11);
		uc.m_Impulse = 201;
		uc.m_WeaponSelect = 731;
		uc.m_WeaponSubtype = 5;
		uc.m_MouseDX = -42;
		uc.m_MouseDY = 17;

		DemoUserCommand cmd;
		cmd.SetTick(123);
		cmd.SetOutgoingSequence(51234);
		cmd.EncodeUserCmd(uc);

		const UserCmd decoded = cmd.DecodeUserCmd();
		CHECK(decoded.m_CommandNumber == uc.m_CommandNumber);
		CHECK(decoded.m_TickCount == uc.m_TickCount);
		CHECK(std::abs(decoded.m_ViewAngles.x - uc.m_ViewAngles.x) < 1e-6f);
		CHECK(std::abs(decoded.m_ViewAngles.y - uc.m_ViewAngles.y) < 1e-6f);
		CHECK(std::abs(decoded.m_ViewAngles.z - uc.m_ViewAngles.z) < 1e-6f);
		CHECK(std::abs(decoded.m_ForwardMove - uc.m_ForwardMove) < 1e-6f);
		CHECK(std::abs(decoded.m_SideMove - uc.m_SideMove) < 1e-6f);
		CHECK(decoded.m_Buttons == uc.m_Buttons);
		CHECK(decoded.m_Impulse == uc.m_Impulse);
		CHECK(decoded.m_WeaponSelect == uc.m_WeaponSelect);
		CHECK(decoded.m_WeaponSubtype == uc.m_WeaponSubtype);
		CHECK(decoded.m_MouseDX == uc.m_MouseDX);
		CHECK(decoded.m_MouseDY == uc.m_MouseDY);
	}

	// -----------------------------------------------------------------------
	// Test 3: DemoFile lossless round-trip + dem_stop tick + truncated EOF recovery
	// -----------------------------------------------------------------------
	void TestDemoFileRoundTripAndTruncation()
	{
		std::cout << "Running TestDemoFileRoundTripAndTruncation...\n";

		DemoFile demo;
		demo.GetHeader().SetGameDirectory("tf");
		demo.GetHeader().SetMapName("cp_process_f12");
		demo.GetHeader().SetServerName("127.0.0.1:27015");
		demo.GetHeader().SetClientName("Pazer");

		auto signon = MakeSignonWithServerInfo(0.015f, false);
		const std::vector<uint8_t> signonBytes = ExtractBytes(signon->GetRawData());
		demo.GetCommands().push_back(signon);

		auto sync = std::make_shared<DemoSyncTickCommand>();
		sync->SetTick(0);
		demo.GetCommands().push_back(sync);

		std::vector<std::vector<uint8_t>> pktRawBytes;
		for (int i = 0; i < 5; ++i)
		{
			auto pkt = std::make_shared<DemoPacketCommand>();
			pkt->SetTick(i);
			pkt->SetSequenceIn(100 + i);
			pkt->SetSequenceOut(50 + i);
			pkt->GetViewpoint().SetViewOrigin1(Vector(static_cast<float>(i * 10), 20.0f, 30.0f));
			pkt->GetViewpoint().SetViewOrigin2(Vector(static_cast<float>(i * 10), 20.0f, 30.0f));
			pkt->SetRawData(MakeRawPacketPayload(1000 + i, 0x1000u + static_cast<uint32_t>(i)));
			pktRawBytes.push_back(ExtractBytes(pkt->GetRawData()));
			demo.GetCommands().push_back(pkt);
		}
		demo.SetStopTick(777);

		BitIOWriter saved = demo.SaveToMemory();
		const size_t fullSize = saved.Length().Bytes();
		std::shared_ptr<std::byte[]> buf(new std::byte[fullSize]);
		std::memcpy(buf.get(), saved.GetPtr(), fullSize);

		// Reload full demo and verify exact round-trip
		DemoFile reloaded;
		reloaded.LoadFromMemory(buf, fullSize);
		CHECK(!reloaded.WasTruncated());
		CHECK(reloaded.GetStopTick().has_value() && *reloaded.GetStopTick() == 777);
		CHECK(reloaded.GetCommands().size() == demo.GetCommands().size());

		// Check signed negative tick on signon survived
		const auto& reSignon = static_cast<const DemoSignonCommand&>(*reloaded.GetCommands()[0]);
		CHECK(reSignon.GetTick() == -1);
		CHECK(ExtractBytes(reSignon.GetRawData()) == signonBytes);

		ServerInfo info{};
		CHECK(reSignon.TryReadServerInfo(info));
		CHECK(std::abs(info.m_TickInterval - 0.015f) < 1e-6f);
		CHECK(!info.m_IsHLTV);

		for (size_t i = 0; i < 5; ++i)
		{
			const auto& pkt = static_cast<const DemoPacketCommand&>(*reloaded.GetCommands()[2 + i]);
			CHECK(ExtractBytes(pkt.GetRawData()) == pktRawBytes[i]);
			int32_t srvTick = 0;
			CHECK(pkt.TryReadNetTick(srvTick));
			CHECK(srvTick == 1000 + static_cast<int32_t>(i));
		}

		// Truncate last 15 bytes (destroying dem_stop and tail of packet #4)
		DemoFile truncated;
		truncated.LoadFromMemory(buf, fullSize - 15);
		CHECK(truncated.WasTruncated());
		CHECK(!truncated.GetStopTick().has_value());
		// Signon + synctick + 4 complete packets = 6 commands recovered cleanly
		CHECK(truncated.GetCommands().size() == 6);
	}

	// -----------------------------------------------------------------------
	// Faithful Source Engine playback simulator:
	//   - CClockDriftMgr::SetServerTick() (cl_clock_correction)
	//   - CDemoPlayer::InterpolateViewpoint() at 60 fps
	// -----------------------------------------------------------------------
	struct PlaybackSimMetrics
	{
		size_t clockSnaps = 0;
		size_t originStallFrames = 0;
		size_t originJumpFrames = 0;
		double maxContinuousOriginError = 0.0;
		double maxContinuousYawStepDeg = 0.0;
		double minContinuousYawStepDeg = 999.0;
		size_t yawStallFrames = 0;
		size_t teleportSmearFrames = 0;
	};

	PlaybackSimMetrics SimulateSourceEnginePlayback(
		const DemoFile& demo,
		double tickInterval,
		double expectedSpeedPerTick,
		double expectedYawDegPerTick,
		int32_t steadyStartTick,
		int32_t steadyEndTick,
		const Vector& teleportBeforeOrigin,
		const Vector& teleportAfterOrigin,
		int32_t teleportApproxTick)
	{
		struct SimPacket
		{
			int32_t demoTick = 0;
			int32_t serverTick = 0;
			bool hasServerTick = false;
			bool noInterp = false;
			Vector origin{};
			Vector localAngles{};
			Vector viewAngles{};
		};

		std::vector<SimPacket> pkts;
		bool pastSync = false;
		for (const auto& cmd : demo.GetCommands())
		{
			if (!cmd)
				continue;
			if (cmd->GetType() == DemoCommandType::dem_synctick)
			{
				pastSync = true;
				continue;
			}
			if (!pastSync || cmd->GetType() != DemoCommandType::dem_packet)
				continue;

			const auto& p = static_cast<const DemoPacketCommand&>(*cmd);
			SimPacket sp{};
			sp.demoTick = p.GetTick();
			sp.hasServerTick = p.TryReadNetTick(sp.serverTick);
			sp.noInterp = p.GetViewpoint().HasFlag(DemoViewpointFlags::NoInterp);
			sp.origin = p.GetViewpoint().GetViewPos();
			sp.localAngles = p.GetViewpoint().GetEffectiveLocalViewAngles();
			sp.viewAngles = p.GetViewpoint().GetEffectiveViewAngles();
			pkts.push_back(sp);
		}

		PlaybackSimMetrics m{};
		if (pkts.size() < 4)
			return m;

		// 1. Simulate Source Engine CClockDriftMgr::SetServerTick() (sv_clockcorrection_msecs = 30ms => 2 ticks)
		constexpr double kMaxClockDriftTicks = 2.0; // 30ms / 15ms
		constexpr size_t kDriftWindow = 16;
		std::vector<double> driftBuf(kDriftWindow, 0.0);
		size_t driftCursor = 0;
		bool clockInit = false;
		double clientClockTick = 0.0;

		for (size_t i = 0; i < pkts.size(); ++i)
		{
			if (!pkts[i].hasServerTick)
				continue;

			if (!clockInit)
			{
				clientClockTick = static_cast<double>(pkts[i].serverTick);
				clockInit = true;
				continue;
			}

			const int32_t dtDemo = pkts[i].demoTick - pkts[i - 1].demoTick;
			clientClockTick += static_cast<double>(dtDemo);

			const double rawDiff = static_cast<double>(pkts[i].serverTick) - clientClockTick;
			driftBuf[driftCursor++ % kDriftWindow] = rawDiff;

			if (std::abs(rawDiff) > kMaxClockDriftTicks)
			{
				if (pkts[i].demoTick >= steadyStartTick && pkts[i].demoTick <= steadyEndTick)
					++m.clockSnaps;
				clientClockTick = static_cast<double>(pkts[i].serverTick);
				std::fill(driftBuf.begin(), driftBuf.end(), 0.0);
			}
			else if (driftCursor >= kDriftWindow)
			{
				double avg = 0.0;
				for (double d : driftBuf)
					avg += d;
				avg /= static_cast<double>(kDriftWindow);
				clientClockTick += avg * 0.1;
			}
		}

		// 2. Simulate CDemoPlayer::InterpolateViewpoint() at 60 fps (16.6667 ms per frame)
		const double frameDt = 1.0 / 60.0;
		const double ticksPerFrame = frameDt / tickInterval; // ~1.1111 ticks/frame
		const double expectedFrameDist = expectedSpeedPerTick * ticksPerFrame;
		const double expectedFrameYaw = expectedYawDegPerTick * ticksPerFrame;

		const double startTime = static_cast<double>(pkts.front().demoTick) * tickInterval;
		const double endTime = static_cast<double>(pkts.back().demoTick) * tickInterval;

		Vector prevOrigin{};
		double prevYaw = 0.0;
		bool havePrevSteady = false;

		size_t cursor = 0;
		for (double t = startTime; t <= endTime - frameDt; t += frameDt)
		{
			const double curTick = t / tickInterval;
			while (cursor + 1 < pkts.size() && static_cast<double>(pkts[cursor + 1].demoTick) <= curTick)
				++cursor;

			// Find the next packet with demoTick > pkts[cursor].demoTick (matches CDemoPlayer::ReadPacket)
			size_t next = cursor + 1;
			while (next < pkts.size() && pkts[next].demoTick == pkts[cursor].demoTick)
			{
				cursor = next;
				++next;
			}

			Vector camOrigin = pkts[cursor].origin;
			Vector camAngles = pkts[cursor].localAngles;
			if (next < pkts.size() && !pkts[next].noInterp && pkts[next].demoTick > pkts[cursor].demoTick)
			{
				const double frac = std::clamp(
					(curTick - static_cast<double>(pkts[cursor].demoTick)) /
					static_cast<double>(pkts[next].demoTick - pkts[cursor].demoTick),
					0.0,
					1.0);
				camOrigin = Vector::Lerp(pkts[cursor].origin, pkts[next].origin, static_cast<float>(frac));
				camAngles.x = static_cast<float>(WrapAngle180(
					pkts[cursor].localAngles.x + WrapAngle180(pkts[next].localAngles.x - pkts[cursor].localAngles.x) * frac));
				camAngles.y = static_cast<float>(WrapAngle180(
					pkts[cursor].localAngles.y + WrapAngle180(pkts[next].localAngles.y - pkts[cursor].localAngles.y) * frac));
				camAngles.z = static_cast<float>(WrapAngle180(
					pkts[cursor].localAngles.z + WrapAngle180(pkts[next].localAngles.z - pkts[cursor].localAngles.z) * frac));
			}

			// Check for midpoint smear near teleport!
			if (std::abs(curTick - static_cast<double>(teleportApproxTick)) < 5.0)
			{
				const double dBefore = (camOrigin - teleportBeforeOrigin).Length();
				const double dAfter = (camOrigin - teleportAfterOrigin).Length();
				// If camera is far from BOTH the pre-teleport path and post-teleport path, it smeared mid-air!
				if (dBefore > 200.0 && dAfter > 200.0)
					++m.teleportSmearFrames;
			}

			if (curTick >= steadyStartTick && curTick <= steadyEndTick)
			{
				if (havePrevSteady)
				{
					const double stepDist = (camOrigin - prevOrigin).Length();
					const double err = std::abs(stepDist - expectedFrameDist);
					if (err > m.maxContinuousOriginError)
						m.maxContinuousOriginError = err;
					if (stepDist < expectedFrameDist * 0.45)
						++m.originStallFrames;
					if (stepDist > expectedFrameDist * 1.55)
						++m.originJumpFrames;

					const double yawStep = AngleDiffDeg(camAngles.y, prevYaw);
					m.maxContinuousYawStepDeg = std::max(m.maxContinuousYawStepDeg, yawStep);
					m.minContinuousYawStepDeg = std::min(m.minContinuousYawStepDeg, yawStep);
					if (yawStep < expectedFrameYaw * 0.45)
						++m.yawStallFrames;
				}
				prevOrigin = camOrigin;
				prevYaw = camAngles.y;
				havePrevSteady = true;
			}
			else
			{
				havePrevSteady = false;
			}
		}

		return m;
	}

	// Build a realistic jittered Internet POV demo for testing.
	struct SyntheticDemoResult
	{
		DemoFile demo;
		std::vector<std::vector<uint8_t>> rawPacketPayloads;
		Vector teleportBeforeOrigin{};
		Vector teleportAfterOrigin{};
	};

	SyntheticDemoResult BuildJitteredPOVDemo(
		int32_t totalTicks,
		int32_t serverTickStep = 1,
		bool includePathologies = true)
	{
		SyntheticDemoResult res{};
		auto& demo = res.demo;
		demo.GetHeader().SetGameDirectory("tf");
		demo.GetHeader().SetMapName("cp_process_f12");
		demo.GetHeader().SetServerName("192.0.2.10:27015");
		demo.GetHeader().SetClientName("ScoutMain");

		demo.GetCommands().push_back(MakeSignonWithServerInfo(0.015f, false));
		auto sync = std::make_shared<DemoSyncTickCommand>();
		sync->SetTick(0);
		demo.GetCommands().push_back(sync);

		std::mt19937 rng(133742u);
		std::uniform_int_distribution<int> jitterDist(-2, 2);

		constexpr int32_t kServerBase = 10000;
		constexpr int32_t kCmdBase = 5000;
		constexpr int32_t kBaseRttTicks = 4; // 60ms RTT => ack trails current cmd by ~4 ticks
		constexpr double kSpeedPerTick = 4.5; // ~300 u/s Scout/Soldier run
		constexpr double kYawPerTick = 1.8;   // ~120 deg/s smooth pan crossing +-180 multiple times

		auto trueOriginAt = [&](int32_t cmdIdx) -> Vector
		{
			if (includePathologies && cmdIdx >= 750)
			{
				// Unflagged speed-cut teleport at cmd 750
				return Vector(5000.0f + static_cast<float>((cmdIdx - 750) * kSpeedPerTick), -1500.0f, 128.0f);
			}
			if (includePathologies && cmdIdx >= 500)
			{
				// Flagged FDEMO_NOINTERP teleport/respawn at cmd 500
				return Vector(2500.0f + static_cast<float>((cmdIdx - 500) * kSpeedPerTick), 800.0f, 64.0f);
			}
			return Vector(static_cast<float>(cmdIdx * kSpeedPerTick), 100.0f, 0.0f);
		};

		auto trueLocalAnglesAt = [&](int32_t cmdIdx) -> Vector
		{
			double yaw = 140.0 + static_cast<double>(cmdIdx) * kYawPerTick;
			if (includePathologies && cmdIdx >= 500)
				yaw += 140.0; // Respawn facing a new direction!
			return Vector(5.0f, static_cast<float>(WrapAngle180(yaw)), 0.0f);
		};

		res.teleportBeforeOrigin = trueOriginAt(499);
		res.teleportAfterOrigin = trueOriginAt(500);

		// Generate all usercmds first (with realistic low-FPS hitch plateaus every ~40 ticks!)
		struct GenUC
		{
			int32_t cmdIdx = 0;
			int32_t cmdNum = 0;
			int32_t oldTick = 0;
			Vector angles{};
		};
		std::vector<GenUC> genUCs;
		int32_t ucTick = 0;
		for (int32_t c = 0; c < totalTicks; ++c)
		{
			GenUC g{};
			g.cmdIdx = c;
			g.cmdNum = kCmdBase + c;
			g.angles = trueLocalAnglesAt(c);

			if (includePathologies && c >= 30 && c < 460 && (c % 30) >= 1 && (c % 30) <= 3)
			{
				// 4-tick low-FPS frame hitch: cmd c repeats cmd c-1's tick AND mouse angle!
				g.oldTick = genUCs.back().oldTick;
				g.angles = genUCs.back().angles;
			}
			else
			{
				g.oldTick = std::max(ucTick, c);
				ucTick = g.oldTick;
			}
			genUCs.push_back(g);
		}

		// Generate packets (with downlink jitter + uplink ack stalls/double-steps + view punch + corrupt NET_Tick)
		struct GenPkt
		{
			int32_t pktIdx = 0;
			int32_t oldTick = 0;
			int32_t srvTick = 0;
			bool hasNetTick = true;
			int32_t ackCmdIdx = 0;
			bool noInterp = false;
			Vector origin{};
			Vector localAngles{};
			Vector viewAngles{};
		};
		std::vector<GenPkt> genPkts;

		int32_t lastOldTick = 0;
		int32_t lastAckIdx = 0;
		int32_t pktCounter = 0;

		for (int32_t s = 0; s < totalTicks; s += serverTickStep)
		{
			GenPkt p{};
			p.pktIdx = pktCounter;
			p.srvTick = kServerBase + s;

			// Downlink arrival jitter (monotonically non-decreasing recording tick, creating 0-tick bunches & gaps!)
			int32_t arrival = s + jitterDist(rng);
			if (includePathologies && s >= 200 && s < 215)
				arrival += 6; // Brief lag spike
			if (arrival < lastOldTick)
				arrival = lastOldTick;
			p.oldTick = arrival;
			lastOldTick = arrival;

			// Uplink ack jitter (stalls and double-steps!)
			int32_t ackIdx = std::max<int32_t>(0, s - kBaseRttTicks + (jitterDist(rng) / 2));
			if (ackIdx < lastAckIdx)
				ackIdx = lastAckIdx;
			if (ackIdx >= totalTicks)
				ackIdx = totalTicks - 1;
			p.ackCmdIdx = ackIdx;

			// Flagged teleport at ack crossing 500
			if (includePathologies && lastAckIdx < 500 && ackIdx >= 500)
				p.noInterp = true;
			lastAckIdx = ackIdx;

			p.origin = trueOriginAt(ackIdx);

			// Inject corrupt NET_Tick outlier on packet 550 (tested by Pass 1 outlier filter),
			// and missing NET_Tick on packet 400 (tested by Pass 1 interpolation).
			if (includePathologies && pktCounter == 550)
				p.srvTick += 50000;
			if (includePathologies && pktCounter == 400)
				p.hasNetTick = false;

			genPkts.push_back(p);
			++pktCounter;
		}

		// Interleave genUCs and genPkts in original arrival tick order, populating each packet's localViewAngles
		// from the latest emitted usercmd (matching Source Engine CDemoRecorder::RecordPacket!)
		size_t ui = 0;
		size_t pi = 0;
		Vector currentLocalAngles = genUCs.front().angles;
		bool addedConsoleCmd = false;

		while (ui < genUCs.size() || pi < genPkts.size())
		{
			const bool emitUC = (ui < genUCs.size()) &&
				(pi >= genPkts.size() ||
				 genUCs[ui].oldTick < genPkts[pi].oldTick ||
				 (genUCs[ui].oldTick == genPkts[pi].oldTick && genUCs[ui].cmdIdx <= genPkts[pi].ackCmdIdx));

			if (emitUC)
			{
				const auto& g = genUCs[ui++];
				auto ucCmd = std::make_shared<DemoUserCommand>();
				ucCmd->SetTick(g.oldTick);
				ucCmd->SetOutgoingSequence(g.cmdNum);
				UserCmd rawUc{};
				rawUc.m_CommandNumber = static_cast<uint32_t>(g.cmdNum);
				rawUc.m_TickCount = static_cast<uint32_t>(kServerBase + g.cmdIdx);
				rawUc.m_ViewAngles = g.angles;
				ucCmd->EncodeUserCmd(rawUc);
				currentLocalAngles = g.angles;
				demo.GetCommands().push_back(std::move(ucCmd));
			}
			else
			{
				auto& gp = genPkts[pi++];
				auto pktCmd = std::make_shared<DemoPacketCommand>();
				pktCmd->SetTick(gp.oldTick);
				pktCmd->SetSequenceIn(1000 + gp.pktIdx);
				pktCmd->SetSequenceOut(kCmdBase + gp.ackCmdIdx);

				// Weapon recoil / view punch around ticks 120..140
				Vector punch{};
				if (includePathologies && gp.oldTick >= 120 && gp.oldTick <= 140)
					punch = Vector(-3.5f, 0.8f, 0.25f);

				DemoViewpoint& vp = pktCmd->GetViewpoint();
				if (gp.noInterp)
					vp.AddFlag(DemoViewpointFlags::NoInterp);
				vp.SetViewOrigin1(gp.origin);
				vp.SetViewOrigin2(gp.origin);
				vp.SetLocalViewAngles1(currentLocalAngles);
				vp.SetLocalViewAngles2(currentLocalAngles);
				const Vector viewAng = Vector(
					static_cast<float>(WrapAngle180(currentLocalAngles.x + punch.x)),
					static_cast<float>(WrapAngle180(currentLocalAngles.y + punch.y)),
					static_cast<float>(WrapAngle180(currentLocalAngles.z + punch.z)));
				vp.SetViewAngles1(viewAng);
				vp.SetViewAngles2(viewAng);

				std::optional<int32_t> optSrv = gp.hasNetTick ? std::optional<int32_t>(gp.srvTick) : std::nullopt;
				pktCmd->SetRawData(MakeRawPacketPayload(optSrv, 0x20000u + static_cast<uint32_t>(gp.pktIdx)));
				res.rawPacketPayloads.push_back(ExtractBytes(pktCmd->GetRawData()));

				demo.GetCommands().push_back(std::move(pktCmd));

				if (!addedConsoleCmd && gp.oldTick >= 100)
				{
					auto con = std::make_shared<DemoConsoleCommand>();
					con->SetTick(gp.oldTick);
					con->SetCommand("say hello world");
					demo.GetCommands().push_back(std::move(con));
					addedConsoleCmd = true;
				}
			}
		}

		demo.GetHeader().SetPlaybackTicks(lastOldTick);
		demo.GetHeader().SetPlaybackTime(static_cast<float>(lastOldTick * 0.015));
		demo.GetHeader().SetPlaybackFrames(static_cast<int32_t>(genPkts.size()));
		demo.SetStopTick(lastOldTick);
		return res;
	}

	// -----------------------------------------------------------------------
	// Test 4: Full 4-pass repair + Source Engine playback simulation verification
	// -----------------------------------------------------------------------
	void TestSourceEnginePlaybackSimulation()
	{
		std::cout << "Running TestSourceEnginePlaybackSimulation...\n";

		auto synth = BuildJitteredPOVDemo(900, 1, true);

		// Simulate BEFORE repair (steady segment: ticks 60..440, away from boundaries & teleport at 500)
		const auto before = SimulateSourceEnginePlayback(
			synth.demo, 0.015, 4.5, 1.8, 60, 440,
			synth.teleportBeforeOrigin, synth.teleportAfterOrigin, 504);

		CHECK_MSG(before.originStallFrames > 10, "Expected jittered demo to have origin stalls before repair");
		CHECK_MSG(before.yawStallFrames > 5, "Expected jittered demo to have yaw hitch/jitter stalls before repair");
		CHECK_MSG(before.clockSnaps > 0, "Expected jittered demo to trigger CClockDriftMgr snaps before repair");

		// Apply StutterFixer!
		StutterFixOptions opts{};
		const StutterFixStats stats = StutterFixer::FixDemo(synth.demo, opts);

		CHECK(stats.m_CorruptNetTickOutliers == 1);
		CHECK(stats.m_MissingNetTickInterpolated == 2); // 1 missing + 1 filtered outlier
		CHECK(stats.m_ZeroDeltaPacketsBefore > 50);
		CHECK(stats.m_ZeroDeltaPacketsAfter == 0);
		CHECK(stats.m_PacketDeltaStdDevBefore > 0.5);
		CHECK(stats.m_PacketDeltaStdDevAfter < 1e-6);
		CHECK(stats.m_ResampledOrigin);
		CHECK(stats.m_OriginHardCuts == 2); // flagged teleport at 500 + unflagged speed cut at 750
		CHECK(stats.m_ResampledAngles);
		CHECK(stats.m_UsedUserCmdAngles);
		CHECK(stats.m_UserCmdAngleMatchRatio >= 0.99);
		CHECK(stats.m_AngleHitchPlateausCollapsed >= 8);

		// Save and reload via binary stream to verify serialization + exact raw payload preservation
		BitIOWriter mem = synth.demo.SaveToMemory();
		std::shared_ptr<std::byte[]> memBuf(new std::byte[mem.Length().Bytes()]);
		std::memcpy(memBuf.get(), mem.GetPtr(), mem.Length().Bytes());

		DemoFile repaired;
		repaired.LoadFromMemory(memBuf, mem.Length().Bytes());
		CHECK(!repaired.WasTruncated());
		CHECK(repaired.GetStopTick().has_value() && *repaired.GetStopTick() == repaired.GetHeader().GetPlaybackTicks());

		// Verify invariants across the entire post-sync command stream:
		//  1) Monotonically non-decreasing demo ticks
		//  2) Every dem_usercmd with cmdNum <= packet.m_SequenceOut appears BEFORE that packet
		//  3) Every dem_packet raw payload is bit-for-bit identical to the original
		//  4) View punch around tick 130 is preserved!
		bool pastSync = false;
		int32_t prevTick = -1;
		int32_t maxUserCmdSeen = -1;
		size_t pktIdx = 0;
		bool monotonicOk = true;
		bool causalOk = true;
		bool rawPayloadsIdentical = true;
		bool punchPreserved = false;

		for (const auto& cmd : repaired.GetCommands())
		{
			if (!cmd)
				continue;
			if (cmd->GetType() == DemoCommandType::dem_synctick)
			{
				pastSync = true;
				continue;
			}
			if (!pastSync)
				continue;

			const auto* ts = dynamic_cast<const TimestampedDemoCommand*>(cmd.get());
			if (ts)
			{
				if (prevTick >= 0 && ts->GetTick() < prevTick)
					monotonicOk = false;
				prevTick = ts->GetTick();
			}

			if (cmd->GetType() == DemoCommandType::dem_usercmd)
			{
				const auto& uc = static_cast<const DemoUserCommand&>(*cmd);
				maxUserCmdSeen = std::max(maxUserCmdSeen, uc.GetOutgoingSequence());
			}
			else if (cmd->GetType() == DemoCommandType::dem_packet)
			{
				const auto& pkt = static_cast<const DemoPacketCommand&>(*cmd);
				if (pkt.GetSequenceOut() > maxUserCmdSeen)
					causalOk = false;

				if (pktIdx < synth.rawPacketPayloads.size())
				{
					if (ExtractBytes(pkt.GetRawData()) != synth.rawPacketPayloads[pktIdx])
						rawPayloadsIdentical = false;
				}
				++pktIdx;

				if (pkt.GetTick() >= 125 && pkt.GetTick() <= 135)
				{
					const Vector va = pkt.GetViewpoint().GetViewAngles1();
					const Vector la = pkt.GetViewpoint().GetLocalViewAngles1();
					const double pitchPunch = WrapAngle180(static_cast<double>(va.x) - static_cast<double>(la.x));
					if (std::abs(pitchPunch - (-3.5)) < 0.25)
						punchPreserved = true;
				}
			}
		}

		CHECK(pktIdx == synth.rawPacketPayloads.size());
		CHECK(monotonicOk);
		CHECK(causalOk);
		CHECK(rawPayloadsIdentical);
		CHECK(punchPreserved);

		// Simulate AFTER repair!
		const auto after = SimulateSourceEnginePlayback(
			repaired, 0.015, 4.5, 1.8, 60, 440,
			synth.teleportBeforeOrigin, synth.teleportAfterOrigin, 504);

		std::cout << "  Playback sim BEFORE: clockSnaps=" << before.clockSnaps
		          << ", originStalls=" << before.originStallFrames
		          << ", originJumps=" << before.originJumpFrames
		          << ", maxOriginErr=" << before.maxContinuousOriginError
		          << ", yawStalls=" << before.yawStallFrames << "\n";
		std::cout << "  Playback sim AFTER:  clockSnaps=" << after.clockSnaps
		          << ", originStalls=" << after.originStallFrames
		          << ", originJumps=" << after.originJumpFrames
		          << ", maxOriginErr=" << after.maxContinuousOriginError
		          << ", yawStalls=" << after.yawStallFrames
		          << ", teleportSmears=" << after.teleportSmearFrames << "\n";

		CHECK_MSG(after.clockSnaps == 0, "clockSnaps=" + std::to_string(after.clockSnaps));
		CHECK_MSG(after.originStallFrames == 0, "originStallFrames=" + std::to_string(after.originStallFrames));
		CHECK_MSG(after.originJumpFrames == 0, "originJumpFrames=" + std::to_string(after.originJumpFrames));
		CHECK_MSG(after.maxContinuousOriginError < 0.25, "maxOriginErr=" + std::to_string(after.maxContinuousOriginError));
		CHECK_MSG(after.yawStallFrames == 0, "yawStallFrames=" + std::to_string(after.yawStallFrames));
		CHECK_MSG(after.maxContinuousYawStepDeg < 2.3, "maxYawStep=" + std::to_string(after.maxContinuousYawStepDeg));
		CHECK_MSG(after.minContinuousYawStepDeg > 1.7, "minYawStep=" + std::to_string(after.minContinuousYawStepDeg));
		CHECK_MSG(after.teleportSmearFrames == 0, "teleportSmearFrames=" + std::to_string(after.teleportSmearFrames));
	}

	// -----------------------------------------------------------------------
	// Test 5: Low cl_updaterate (33 Hz -> 2-tick server spacing)
	// -----------------------------------------------------------------------
	void TestLowUpdaterateDemo()
	{
		std::cout << "Running TestLowUpdaterateDemo...\n";

		auto synth = BuildJitteredPOVDemo(400, 2, false);
		const StutterFixStats stats = StutterFixer::FixDemo(synth.demo);

		CHECK(stats.m_ZeroDeltaPacketsAfter == 0);
		CHECK_MSG(stats.m_PacketDeltaStdDevAfter < 1e-6, "stddev=" + std::to_string(stats.m_PacketDeltaStdDevAfter));

		// Confirm spacing is exact 2 ticks between every post-sync packet!
		std::vector<int32_t> pktTicks;
		bool pastSync = false;
		for (const auto& cmd : synth.demo.GetCommands())
		{
			if (cmd->GetType() == DemoCommandType::dem_synctick)
			{
				pastSync = true;
				continue;
			}
			if (pastSync && cmd->GetType() == DemoCommandType::dem_packet)
				pktTicks.push_back(static_cast<const DemoPacketCommand&>(*cmd).GetTick());
		}

		bool allDeltaTwo = pktTicks.size() >= 100;
		for (size_t i = 1; i < pktTicks.size(); ++i)
		{
			if (pktTicks[i] - pktTicks[i - 1] != 2)
				allDeltaTwo = false;
		}
		CHECK(allDeltaTwo);
	}

	// -----------------------------------------------------------------------
	// Test 6: SourceTV detection & rejection + override
	// -----------------------------------------------------------------------
	void TestSourceTVRejection()
	{
		std::cout << "Running TestSourceTVRejection...\n";

		DemoFile tvDemo;
		tvDemo.GetHeader().SetClientName("SourceTV Demo");
		tvDemo.GetCommands().push_back(MakeSignonWithServerInfo(0.015f, true));
		auto sync = std::make_shared<DemoSyncTickCommand>();
		sync->SetTick(0);
		tvDemo.GetCommands().push_back(sync);
		for (int i = 0; i < 10; ++i)
		{
			auto pkt = std::make_shared<DemoPacketCommand>();
			pkt->SetTick(i);
			pkt->SetRawData(MakeRawPacketPayload(500 + i, static_cast<uint32_t>(i)));
			tvDemo.GetCommands().push_back(pkt);
		}

		bool threw = false;
		try
		{
			StutterFixer::FixDemo(tvDemo);
		}
		catch (const std::runtime_error&)
		{
			threw = true;
		}
		CHECK(threw);

		StutterFixOptions allowOpts{};
		allowOpts.m_AllowSourceTV = true;
		const StutterFixStats stats = StutterFixer::FixDemo(tvDemo, allowOpts);
		CHECK(stats.m_IsSourceTV);
		CHECK(stats.m_RepairedPackets == 10);
	}

	// -----------------------------------------------------------------------
	// Test 7: Server clock restart rejection + range isolation
	// -----------------------------------------------------------------------
	void TestServerClockRestart()
	{
		std::cout << "Running TestServerClockRestart...\n";

		auto synth = BuildJitteredPOVDemo(200, 1, false);
		// Reset NET_Tick backwards starting at packet 100!
		size_t pktCount = 0;
		bool pastSync = false;
		for (auto& cmd : synth.demo.GetCommands())
		{
			if (cmd->GetType() == DemoCommandType::dem_synctick)
			{
				pastSync = true;
				continue;
			}
			if (pastSync && cmd->GetType() == DemoCommandType::dem_packet)
			{
				if (pktCount >= 100)
				{
					auto& pkt = static_cast<DemoPacketCommand&>(*cmd);
					pkt.SetRawData(MakeRawPacketPayload(100 + static_cast<int32_t>(pktCount - 100), 999u));
				}
				++pktCount;
			}
		}

		// Should throw on full demo
		bool threw = false;
		try
		{
			StutterFixer::FixDemo(synth.demo);
		}
		catch (const std::runtime_error&)
		{
			threw = true;
		}
		CHECK(threw);

		// Should succeed when trimmed to end before the restart!
		StutterFixOptions trimOpts{};
		trimOpts.m_EndTick = 80;
		const StutterFixStats stats = StutterFixer::FixDemo(synth.demo, trimOpts);
		CHECK(stats.m_NewEndTick <= 85);
		CHECK(stats.m_ZeroDeltaPacketsAfter == 0);
	}

	// -----------------------------------------------------------------------
	// Test 8: --start-tick, --end-tick, and --raw-trim
	// -----------------------------------------------------------------------
	void TestStartEndTickAndRawTrim()
	{
		std::cout << "Running TestStartEndTickAndRawTrim...\n";

		// Raw trim preserves exact ticks & viewpoints while trimming tail
		{
			auto synth = BuildJitteredPOVDemo(300, 1, false);
			StutterFixOptions opts{};
			opts.m_EndTick = 120;
			opts.m_RawTrim = true;
			const StutterFixStats stats = StutterFixer::FixDemo(synth.demo, opts);
			CHECK(stats.m_NewEndTick <= 120);
			CHECK(synth.demo.GetHeader().GetPlaybackTicks() <= 120);
			CHECK(synth.demo.GetStopTick().has_value() && *synth.demo.GetStopTick() <= 120);
		}

		// --start-tick retains pre-start packets unmodified and repairs [startTick, endTick]
		{
			auto synth = BuildJitteredPOVDemo(300, 1, false);
			std::vector<int32_t> origPreStartTicks;
			bool pastSync = false;
			for (const auto& cmd : synth.demo.GetCommands())
			{
				if (cmd->GetType() == DemoCommandType::dem_synctick)
				{
					pastSync = true;
					continue;
				}
				if (pastSync && cmd->GetType() == DemoCommandType::dem_packet)
				{
					const int32_t t = static_cast<const DemoPacketCommand&>(*cmd).GetTick();
					if (t < 80)
						origPreStartTicks.push_back(t);
					else
						break;
				}
			}

			StutterFixOptions opts{};
			opts.m_StartTick = 80;
			opts.m_EndTick = 220;
			const StutterFixStats stats = StutterFixer::FixDemo(synth.demo, opts);
			CHECK(stats.m_ZeroDeltaPacketsAfter == 0);
			CHECK(stats.m_PacketDeltaStdDevAfter < 1e-6);

			// Confirm pre-start packets are still present and unmodified
			std::vector<int32_t> afterPreStartTicks;
			pastSync = false;
			for (const auto& cmd : synth.demo.GetCommands())
			{
				if (cmd->GetType() == DemoCommandType::dem_synctick)
				{
					pastSync = true;
					continue;
				}
				if (pastSync && cmd->GetType() == DemoCommandType::dem_packet)
				{
					if (afterPreStartTicks.size() < origPreStartTicks.size())
						afterPreStartTicks.push_back(static_cast<const DemoPacketCommand&>(*cmd).GetTick());
				}
			}
			CHECK(afterPreStartTicks == origPreStartTicks);
		}
	}

	// -----------------------------------------------------------------------
	// Test 9: FixPipeline, EofFix, and DemoInspector
	// -----------------------------------------------------------------------
	void TestFixPipelineAndInspector()
	{
		std::cout << "Running TestFixPipelineAndInspector...\n";

		// ParseFixSpec validation, deduplication, and alias expansion
		std::vector<std::string> fixes;
		FixPipeline::ParseFixSpec("stutter, eof, stutter", fixes);
		CHECK(fixes.size() == 2 && fixes[0] == "stutter" && fixes[1] == "eof");

		fixes.clear();
		FixPipeline::ParseFixSpec("all", fixes);
		CHECK(fixes.size() >= 2 && fixes[0] == "stutter");

		bool threwUnknown = false;
		try
		{
			FixPipeline::ParseFixSpec("stutter,not_a_real_fix", fixes);
		}
		catch (const std::invalid_argument&)
		{
			threwUnknown = true;
		}
		CHECK(threwUnknown);

		// EofFix recovers truncated demo with zeroed header fields without touching packet timing
		auto synth = BuildJitteredPOVDemo(120, 1, false);
		synth.demo.GetHeader().SetPlaybackTicks(0);
		synth.demo.GetHeader().SetPlaybackTime(0.0f);
		synth.demo.GetHeader().SetPlaybackFrames(0);
		synth.demo.GetHeader().SetSignonLength(0);
		BitIOWriter raw = synth.demo.SaveToMemory();
		const size_t fullSize = raw.Length().Bytes();
		std::shared_ptr<std::byte[]> truncatedBuf(new std::byte[fullSize - 10]);
		std::memcpy(truncatedBuf.get(), raw.GetPtr(), fullSize - 10);

		DemoFile truncatedDemo;
		truncatedDemo.LoadFromMemory(truncatedBuf, fullSize - 10);
		CHECK(truncatedDemo.WasTruncated());

		const DemoInspection preInfo = DemoInspector::Inspect(truncatedDemo);
		CHECK(preInfo.m_WasTruncated);
		CHECK(!preInfo.m_IsSourceTV);
		CHECK(preInfo.m_PostSyncPackets > 100);
		CHECK(std::abs(preInfo.m_TickInterval - 0.015f) < 1e-6f);
		CHECK(preInfo.m_Problems.size() >= 2);
		CHECK(std::find(preInfo.m_RecommendedFixes.begin(), preInfo.m_RecommendedFixes.end(), "stutter") != preInfo.m_RecommendedFixes.end());
		CHECK(std::find(preInfo.m_RecommendedFixes.begin(), preInfo.m_RecommendedFixes.end(), "eof") != preInfo.m_RecommendedFixes.end());
		const std::string parseReport = DemoInspector::FormatReport(truncatedDemo, preInfo, "match.dem", "dl2");
		CHECK(parseReport.find("Problems found:") != std::string::npos);
		CHECK(parseReport.find("--fix=stutter,eof") != std::string::npos);

		FixPipelineOptions eofPipe{};
		eofPipe.m_Fixes = { "eof" };
		const FixPipelineResult eofRes = FixPipeline::Run(truncatedDemo, eofPipe);
		CHECK(eofRes.m_AppliedFixes.size() == 1 && eofRes.m_AppliedFixes[0] == "eof");
		CHECK(eofRes.m_EofStats.has_value());
		CHECK(truncatedDemo.GetHeader().GetPlaybackTicks() > 100);
		CHECK(truncatedDemo.GetHeader().GetPlaybackTime() > 1.5f);
		CHECK(truncatedDemo.GetHeader().GetPlaybackFrames() > 100);
		CHECK(truncatedDemo.GetHeader().GetSignonLength() > 0);
		CHECK(truncatedDemo.GetStopTick().has_value() && *truncatedDemo.GetStopTick() == truncatedDemo.GetHeader().GetPlaybackTicks());
	}

	// -----------------------------------------------------------------------
	// Test 10: End-to-end CLI invocation of unified dl2 executable
	// -----------------------------------------------------------------------
	void TestCLIEndToEnd()
	{
		std::cout << "Running TestCLIEndToEnd...\n";

		const std::filesystem::path tmpDir = std::filesystem::temp_directory_path() / "demolib2_dl2_cli_tests";
		std::filesystem::remove_all(tmpDir);
		std::filesystem::create_directories(tmpDir);

		const std::filesystem::path inFile = tmpDir / "sample.dem";
		const std::filesystem::path truncFile = tmpDir / "truncated.dem";
		const std::filesystem::path defaultOut = tmpDir / "sample_fixed.dem";
		const std::filesystem::path stutterOut = tmpDir / "stutter_out.dem";
		const std::filesystem::path multiFixOut = tmpDir / "multi_out.dem";
		const std::filesystem::path trimOut = tmpDir / "trim_out.dem";
		const std::filesystem::path eofOut = tmpDir / "eof_out.dem";

		auto synth = BuildJitteredPOVDemo(250, 1, true);
		synth.demo.SaveToFile(inFile);

		// Also create a truncated file on disk (missing dem_stop)
		{
			BitIOWriter mem = synth.demo.SaveToMemory();
			std::ofstream out(truncFile, std::ios::binary | std::ios::trunc);
			out.write(reinterpret_cast<const char*>(mem.GetPtr()), static_cast<std::streamsize>(mem.Length().Bytes() - 10));
		}

		const std::string exe = DL2_EXE;
#ifdef _WIN32
		const std::string nullDev = "NUL";
#else
		const std::string nullDev = "/dev/null";
#endif
		auto runCli = [&](const std::string& args, const std::string& redir = {}) -> int
		{
			std::string cmd = "\"" + exe + "\" " + args;
			if (!redir.empty())
				cmd += " " + redir;
#ifdef _WIN32
			cmd = "\"" + cmd + "\"";
#endif
			return std::system(cmd.c_str());
		};

		// Help and listing subcommands
		CHECK(runCli("--help", "> " + nullDev) == 0);
		CHECK(runCli("help parse", "> " + nullDev) == 0);
		CHECK(runCli("help rewrite", "> " + nullDev) == 0);
		CHECK(runCli("list-fixes", "> " + nullDev) == 0);

		// `dl2 parse input.dem` reports problems and recommends --fix=stutter
		const std::filesystem::path parseOutTxt = tmpDir / "parse_output.txt";
		CHECK(runCli("parse \"" + inFile.string() + "\"", "> \"" + parseOutTxt.string() + "\"") == 0);
		{
			std::ifstream ifs(parseOutTxt);
			std::ostringstream ss;
			ss << ifs.rdbuf();
			const std::string output = ss.str();
			CHECK(output.find("Problems found:") != std::string::npos);
			CHECK(output.find("rewrite --fix=stutter") != std::string::npos);
		}

		// `dl2 rewrite --fix=stutter input.dem --dry-run` does NOT write output
		CHECK(runCli("rewrite --fix=stutter \"" + inFile.string() + "\" --dry-run", "> " + nullDev) == 0);
		CHECK(!std::filesystem::exists(defaultOut));

		// Flagship syntax: `dl2 rewrite --fix=stutter input.dem output.dem`
		CHECK(runCli("rewrite --fix=stutter \"" + inFile.string() + "\" \"" + stutterOut.string() + "\" --quiet") == 0);
		CHECK(std::filesystem::exists(stutterOut));

		// Parsing the repaired demo reports no problems detected!
		const std::filesystem::path parseCleanTxt = tmpDir / "parse_clean.txt";
		CHECK(runCli("parse \"" + stutterOut.string() + "\"", "> \"" + parseCleanTxt.string() + "\"") == 0);
		{
			std::ifstream ifs(parseCleanTxt);
			std::ostringstream ss;
			ss << ifs.rdbuf();
			const std::string output = ss.str();
			if (output.find("No problems detected.") == std::string::npos)
				std::cerr << "Unexpected parse output on repaired demo:\n" << output << "\n";
			CHECK(output.find("No problems detected.") != std::string::npos);
		}

		// Comma-separated multi-fix: `dl2 rewrite --fix=stutter,eof input.dem output.dem --end-tick=200`
		CHECK(runCli("rewrite --fix=stutter,eof \"" + inFile.string() + "\" \"" + multiFixOut.string() + "\" --end-tick=200 --quiet") == 0);
		CHECK(std::filesystem::exists(multiFixOut));
		{
			DemoFile reloaded;
			reloaded.LoadFromFile(multiFixOut);
			CHECK(!reloaded.WasTruncated());
			CHECK(reloaded.GetHeader().GetPlaybackTicks() <= 205);
		}

		// Lossless trim without --fix: `dl2 rewrite --end-tick=180 input.dem trim_out.dem`
		CHECK(runCli("rewrite --end-tick=180 \"" + inFile.string() + "\" \"" + trimOut.string() + "\" --quiet") == 0);
		{
			DemoFile trimmed;
			trimmed.LoadFromFile(trimOut);
			CHECK(!trimmed.WasTruncated());
			CHECK(trimmed.GetHeader().GetPlaybackTicks() <= 180);
		}

		// Default output path: `dl2 rewrite --fix=stutter input.dem` -> sample_fixed.dem
		CHECK(runCli("rewrite --fix=stutter \"" + inFile.string() + "\" --quiet") == 0);
		CHECK(std::filesystem::exists(defaultOut));

		// `dl2 rewrite --fix=eof truncated.dem eof_out.dem`
		CHECK(runCli("rewrite --fix=eof \"" + truncFile.string() + "\" \"" + eofOut.string() + "\" --quiet") == 0);
		{
			DemoFile repairedEof;
			repairedEof.LoadFromFile(eofOut);
			CHECK(!repairedEof.WasTruncated());
			CHECK(repairedEof.GetStopTick().has_value());
		}

		// Error cases: read-only parse with --fix, unknown fix, unknown verb, missing verb, clobbering input in-place
		CHECK(runCli("parse --fix=stutter \"" + inFile.string() + "\"", "2> " + nullDev) != 0);
		CHECK(runCli("rewrite --fix=bogus \"" + inFile.string() + "\" \"" + stutterOut.string() + "\"", "2> " + nullDev) != 0);
		CHECK(runCli("unknown-verb \"" + inFile.string() + "\"", "2> " + nullDev) != 0);
		CHECK(runCli("--fix=stutter \"" + inFile.string() + "\" \"" + stutterOut.string() + "\"", "2> " + nullDev) != 0);
		CHECK(runCli("rewrite --fix=stutter \"" + inFile.string() + "\" \"" + inFile.string() + "\"", "2> " + nullDev) != 0);

		std::filesystem::remove_all(tmpDir);
	}
}

int main()
{
	try
	{
		TestBitIOFixes();
		TestNetTickAndUserCmd();
		TestDemoFileRoundTripAndTruncation();
		TestSourceEnginePlaybackSimulation();
		TestLowUpdaterateDemo();
		TestSourceTVRejection();
		TestServerClockRestart();
		TestStartEndTickAndRawTrim();
		TestFixPipelineAndInspector();
		TestCLIEndToEnd();
	}
	catch (const std::exception& ex)
	{
		std::cerr << "[EXCEPTION] " << ex.what() << "\n";
		return 1;
	}

	if (g_Failures == 0)
	{
		std::cout << "All DemoLib2 & dl2 CLI tests PASSED!\n";
		return 0;
	}

	std::cerr << g_Failures << " test check(s) FAILED!\n";
	return 1;
}
