#include "DemoConsoleCommand.hpp"

#include "BitIO/BitIOReader.hpp"
#include "BitIO/BitIOWriter.hpp"
#include "misc/Exceptions.hpp"
#include "net/worldstate/WorldState.hpp"

#include <iostream>

void DemoConsoleCommand::ReadElementInternal(BitIOReader& _fullReader)
{
	TimestampedDemoCommand::ReadElementInternal(_fullReader);

	const auto byteLength = _fullReader.ReadInline<uint32_t>();
	m_RawData = _fullReader.TakeSpan(BitPosition::FromBytes(byteLength));
	m_Dirty = false;

	if (byteLength > 0)
	{
		auto reader = m_RawData;
		reader.Seek(BitPosition::Zero(), Seek::Start);
		m_Command = reader.ReadString(byteLength);
	}
	else
	{
		m_Command.clear();
	}

	if (GetBaseCmdArgs().m_PrintDemo)
		cc::out << cc::fg::green << GetType() << ": " << m_Command << cc::endl;
}

void DemoConsoleCommand::WriteElementInternal(BitIOWriter& writer) const
{
	TimestampedDemoCommand::WriteElementInternal(writer);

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

	const auto size = m_Command.size() + 1;
	assert(size <= std::numeric_limits<uint32_t>::max());
	writer.Write<uint32_t>(static_cast<uint32_t>(size));
	const auto charsWritten = writer.Write(m_Command);

	assert(size == charsWritten);
	(void)charsWritten;
}

void DemoConsoleCommand::ApplyWorldState(WorldState& world) const
{
	TimestampedDemoCommand::ApplyWorldState(world);
}