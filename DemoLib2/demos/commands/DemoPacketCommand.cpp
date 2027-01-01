#include "demos/commands/DemoPacketCommand.hpp"

#include "BitIO/BitIOWriter.hpp"
#include "misc/Exceptions.hpp"
#include "net/NetMessageCoder.hpp"
#include "net/data/SourceConstants.hpp"
#include "net/netmessages/INetMessage.hpp"
#include "net/netmessages/NetServerInfoMessage.hpp"
#include "net/netmessages/NetTickMessage.hpp"
#include "net/worldstate/WorldState.hpp"

#include <cassert>
#include <cinttypes>
#include <iostream>
#include <limits>

void DemoPacketCommand::ReadElementInternal(BitIOReader& reader)
{
	TimestampedDemoCommand::ReadElementInternal(reader);

	m_Viewpoint.ReadElement(reader);

	reader.Read(m_SequenceIn);
	reader.Read(m_SequenceOut);

	const auto length = reader.ReadInline<uint32_t>();
	assert(reader.GetPosition().IsByteAligned());

	m_RawData = reader.TakeSpan(BitPosition::FromBytes(length));
	m_Messages.clear();
	m_Decoded = false;
	m_Dirty = false;

	if (GetBaseCmdArgs().m_PrintNet)
		EnsureDecoded();

	if (GetBaseCmdArgs().m_PrintDemo)
	{
		cc::out << STR_FILEBITS(reader) << cc::fg::green << cc::bold << GetType() << ": " <<
			"\n\tm_SequenceIn: " << m_SequenceIn <<
			"\n\tm_SequenceOut: " << m_SequenceOut <<
			"\n\tlength: " << length << cc::endl;
	}
}

void DemoPacketCommand::EnsureDecoded() const
{
	if (m_Decoded)
		return;

	m_Decoded = true;
	m_Messages.clear();

	if (m_RawData.Length().IsZero())
		return;

	auto data = m_RawData;
	data.Seek(BitPosition::Zero(), Seek::Start);
	m_Messages = NetMessageCoder::Decode(data);
}

bool DemoPacketCommand::TryReadNetTick(int32_t& outServerTick, float* outHostFrameTime, float* outHostFrameTimeStdDev) const
{
	if (m_Dirty || m_Decoded)
	{
		for (const auto& msg : m_Messages)
		{
			if (msg && msg->GetType() == NetMessageType::NET_TICK)
			{
				const auto& tickMsg = static_cast<const NetTickMessage&>(*msg);
				outServerTick = static_cast<int32_t>(tickMsg.GetTick());
				if (outHostFrameTime)
					*outHostFrameTime = tickMsg.GetFrameTime();
				if (outHostFrameTimeStdDev)
					*outHostFrameTimeStdDev = tickMsg.GetFrameTimeStdDev();
				return true;
			}
		}
		return false;
	}

	if (!m_RawData.HasData() || m_RawData.Length().TotalBits() < NETMSG_TYPE_BITS)
		return false;

	auto reader = m_RawData;
	reader.Seek(BitPosition::Zero(), Seek::Start);

	try
	{
		while (reader.Remaining().TotalBits() >= NETMSG_TYPE_BITS)
		{
			const auto type = reader.ReadInline<NetMessageType>(NETMSG_TYPE_BITS);
			if (type == NetMessageType::NET_NOOP)
				continue;

			if (type == NetMessageType::NET_TICK)
			{
				if (reader.Remaining().TotalBits() < 64)
					return false;

				NetTickMessage tickMsg;
				tickMsg.ReadElement(reader);
				outServerTick = static_cast<int32_t>(tickMsg.GetTick());
				if (outHostFrameTime)
					*outHostFrameTime = tickMsg.GetFrameTime();
				if (outHostFrameTimeStdDev)
					*outHostFrameTimeStdDev = tickMsg.GetFrameTimeStdDev();
				return true;
			}

			auto msg = NetMessageCoder::CreateNetMessage(type);
			msg->ReadElement(reader);
		}
	}
	catch (const std::exception&)
	{
		return false;
	}

	return false;
}

bool DemoPacketCommand::TryReadServerInfo(ServerInfo& outInfo) const
{
	if (m_Dirty || m_Decoded)
	{
		for (const auto& msg : m_Messages)
		{
			if (msg && msg->GetType() == NetMessageType::SVC_SERVERINFO)
			{
				outInfo = static_cast<const NetServerInfoMessage&>(*msg).GetInfo();
				return true;
			}
		}
		return false;
	}

	if (!m_RawData.HasData() || m_RawData.Length().TotalBits() < NETMSG_TYPE_BITS)
		return false;

	auto reader = m_RawData;
	reader.Seek(BitPosition::Zero(), Seek::Start);

	try
	{
		while (reader.Remaining().TotalBits() >= NETMSG_TYPE_BITS)
		{
			const auto type = reader.ReadInline<NetMessageType>(NETMSG_TYPE_BITS);
			if (type == NetMessageType::NET_NOOP)
				continue;

			if (type == NetMessageType::SVC_SERVERINFO)
			{
				NetServerInfoMessage infoMsg;
				infoMsg.ReadElement(reader);
				outInfo = infoMsg.GetInfo();
				return true;
			}

			auto msg = NetMessageCoder::CreateNetMessage(type);
			msg->ReadElement(reader);
		}
	}
	catch (const std::exception&)
	{
		return false;
	}

	return false;
}

void DemoPacketCommand::WriteElementInternal(BitIOWriter& writer) const
{
	TimestampedDemoCommand::WriteElementInternal(writer);

	m_Viewpoint.WriteElement(writer);

	writer.Write(m_SequenceIn);
	writer.Write(m_SequenceOut);

	if (!m_Dirty && m_RawData.HasData())
	{
		assert(m_RawData.Length().IsByteAligned());
		assert(m_RawData.Length().Bytes() <= std::numeric_limits<uint32_t>::max());
		writer.Write<uint32_t>(static_cast<uint32_t>(m_RawData.Length().Bytes()));
		if (!m_RawData.Length().IsZero())
		{
			auto clone = m_RawData;
			clone.Seek(BitPosition::Zero(), Seek::Start);
			writer.Write(clone);
		}
		return;
	}

	BitIOWriter tempWriter(true);
	NetMessageCoder::Encode(tempWriter, m_Messages);

	// Pad to nearest byte
	if (tempWriter.GetPosition().Bits())
	{
		const uint_fast8_t paddingBits = 8 - tempWriter.GetPosition().Bits();

		if (GetBaseCmdArgs().m_PrintDemo)
			cc::out << cc::fg::magenta << "Padding " << GetType() << " command with " << +paddingBits << " bits of zeros" << cc::endl;

		tempWriter.Write<uint_fast8_t>(0, paddingBits);
	}

	assert(tempWriter.Length().TotalBytes() <= std::numeric_limits<uint32_t>::max());
	writer.Write<uint32_t>(static_cast<uint32_t>(tempWriter.Length().TotalBytes()));

	if (!tempWriter.Length().IsZero())
	{
		tempWriter.Seek(BitPosition::Zero(), Seek::Start);
		assert(tempWriter.Length().IsByteAligned());
		writer.Write(tempWriter);
	}
}

void DemoPacketCommand::ApplyWorldState(WorldState& world) const
{
	TimestampedDemoCommand::ApplyWorldState(world);
	EnsureDecoded();

	world.m_DemoViewPos = m_Viewpoint.GetViewPos();

	for (const auto& msg : m_Messages)
	{
		if (!msg)
			continue;

		if (!world.m_Events.PreNetMessage(msg))
			continue;

		msg->ApplyWorldState(world);

		world.m_Events.PostNetMessage(msg);
	}
}