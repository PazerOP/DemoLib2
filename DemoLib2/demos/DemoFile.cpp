#include "DemoFile.hpp"

#include "BitIO/BitIOWriter.hpp"
#include "demos/DemoCommandType.hpp"
#include "demos/DemoHeader.hpp"
#include "demos/commands/DemoConsoleCommand.hpp"
#include "demos/commands/DemoDataTablesCommand.hpp"
#include "demos/commands/DemoPacketCommand.hpp"
#include "demos/commands/DemoSignonCommand.hpp"
#include "demos/commands/DemoStringTablesCommand.hpp"
#include "demos/commands/DemoSyncTickCommand.hpp"
#include "demos/commands/DemoUserCommand.hpp"
#include "demos/commands/TimestampedDemoCommand.hpp"

#include <cassert>
#include <fstream>
#include <iostream>
#include <stdexcept>

std::shared_ptr<IDemoCommand> DemoFile::CreateDemoCommand(DemoCommandType type)
{
	switch (type)
	{
		case DemoCommandType::dem_signon:
			return std::make_shared<DemoSignonCommand>();

		case DemoCommandType::dem_datatables:
			return std::make_shared<DemoDataTablesCommand>();

		case DemoCommandType::dem_packet:
			return std::make_shared<DemoPacketCommand>();

		case DemoCommandType::dem_synctick:
			return std::make_shared<DemoSyncTickCommand>();

		case DemoCommandType::dem_consolecmd:
			return std::make_shared<DemoConsoleCommand>();

		case DemoCommandType::dem_usercmd:
			return std::make_shared<DemoUserCommand>();

		case DemoCommandType::dem_stringtables:
			return std::make_shared<DemoStringTablesCommand>();

		case DemoCommandType::dem_stop:
			return nullptr;

		default:
			throw std::runtime_error("Unsupported demo command type: " + std::to_string(static_cast<int>(type)));
	};
}

std::shared_ptr<IDemoCommand> DemoFile::ReadCommand(BitIOReader& reader, int32_t* outStopTick, bool* outSawStop)
{
	if (outSawStop)
		*outSawStop = false;

	if (reader.Remaining().TotalBytes() < 1)
		return nullptr;

	const auto cmdType = reader.ReadInline<DemoCommandType>();
	if (cmdType == DemoCommandType::dem_stop)
	{
		if (outSawStop)
			*outSawStop = true;

		int32_t stopTick = 0;
		if (reader.Remaining().TotalBytes() >= 4)
			reader.Read(stopTick, 32);

		if (outStopTick)
			*outStopTick = stopTick;

		return nullptr;
	}

	if (GetBaseCmdArgs().m_PrintDemo)
		cc::out << STR_FILEBITS(reader) << cc::fg::green << cc::bold << "Beginning read of " << cmdType << "..." << cc::endl;

	auto cmd = CreateDemoCommand(cmdType);
	cmd->ReadElement(reader);
	return cmd;
}

DemoFile::DemoCmdVec& DemoFile::ReadCommands(BitIOReader& reader, DemoCmdVec& commands, std::optional<int32_t>* outStopTick, bool* outTruncated)
{
	if (outStopTick)
		outStopTick->reset();
	if (outTruncated)
		*outTruncated = false;

	while (true)
	{
		if (reader.Remaining().TotalBytes() < 1)
		{
			if (outTruncated)
				*outTruncated = true;
			break;
		}

		const BitPosition cmdStartPos = reader.GetPosition();
		try
		{
			int32_t stopTick = 0;
			bool sawStop = false;
			auto cmd = ReadCommand(reader, &stopTick, &sawStop);
			if (sawStop)
			{
				if (outStopTick)
					*outStopTick = stopTick;
				break;
			}
			if (!cmd)
			{
				if (outTruncated)
					*outTruncated = true;
				break;
			}
			commands.emplace_back(std::move(cmd));
		}
		catch (const std::out_of_range&)
		{
			// Gracefully recover from truncated/crash-cut demos by preserving all complete commands before EOF.
			reader.Seek(cmdStartPos, Seek::Set);
			if (outTruncated)
				*outTruncated = true;
			break;
		}
	}

	return commands;
}

void DemoFile::LoadFromFile(const std::filesystem::path& path)
{
	std::ifstream file(path, std::ios::binary | std::ios::ate);
	if (!file.good())
		throw std::runtime_error("Failed to open demo file for reading: " + path.string());

	const std::streamoff sizeOff = file.tellg();
	if (sizeOff < static_cast<std::streamoff>(DemoHeader::DEMO_HEADER_SIZE))
		throw std::runtime_error("Demo file is smaller than the 1072-byte Source Engine header: " + path.string());

	const size_t size = static_cast<size_t>(sizeOff);
	std::shared_ptr<std::byte[]> buffer(new std::byte[size]);
	file.seekg(0, std::ios::beg);
	file.read(reinterpret_cast<char*>(buffer.get()), static_cast<std::streamsize>(size));
	if (!file)
		throw std::runtime_error("Failed to read demo file contents: " + path.string());

	LoadFromMemory(std::move(buffer), size);
}

void DemoFile::LoadFromMemory(std::shared_ptr<const std::byte[]> data, size_t size)
{
	if (!data || size < DemoHeader::DEMO_HEADER_SIZE)
		throw std::runtime_error("Demo buffer is smaller than the 1072-byte Source Engine header");

	BitIOReader reader(std::move(data), BitPosition::FromBytes(size));
	ReadElement(reader);
}

BitIOWriter DemoFile::SaveToMemory() const
{
	// Estimate output size to minimize reallocations.
	size_t estimatedBytes = DemoHeader::DEMO_HEADER_SIZE + 16;
	for (const auto& cmd : m_Commands)
	{
		if (!cmd)
			continue;

		estimatedBytes += 16;
		switch (cmd->GetType())
		{
			case DemoCommandType::dem_signon:
			case DemoCommandType::dem_packet:
				estimatedBytes += 92 + static_cast<const DemoPacketCommand&>(*cmd).GetRawData().Length().Bytes();
				break;
			case DemoCommandType::dem_datatables:
				estimatedBytes += static_cast<const DemoDataTablesCommand&>(*cmd).GetRawData().Length().Bytes();
				break;
			case DemoCommandType::dem_stringtables:
				estimatedBytes += static_cast<const DemoStringTablesCommand&>(*cmd).GetRawData().Length().Bytes();
				break;
			case DemoCommandType::dem_usercmd:
				estimatedBytes += 8 + static_cast<const DemoUserCommand&>(*cmd).GetRawData().Length().Bytes();
				break;
			case DemoCommandType::dem_consolecmd:
				estimatedBytes += 4 + static_cast<const DemoConsoleCommand&>(*cmd).GetCommand().size() + 1;
				break;
			default:
				break;
		}
	}

	BitIOWriter writer(true);
	writer.Reserve(estimatedBytes);
	WriteElement(writer);
	writer.PadToByte();
	writer.Seek(BitPosition::Zero(), Seek::Start);
	return writer;
}

void DemoFile::SaveToFile(const std::filesystem::path& path) const
{
	BitIOWriter writer = SaveToMemory();

	std::ofstream out(path, std::ios::binary | std::ios::trunc);
	if (!out.good())
		throw std::runtime_error("Failed to open demo file for writing: " + path.string());

	out.write(reinterpret_cast<const char*>(writer.GetPtr()), static_cast<std::streamsize>(writer.Length().Bytes()));
	if (!out.good())
		throw std::runtime_error("Failed while writing demo file: " + path.string());
}

void DemoFile::ReadElementInternal(BitIOReader& reader)
{
	m_Commands.clear();
	m_StopTick.reset();
	m_Truncated = false;

	m_Header.ReadElement(reader);
	if (!m_Header.IsValid())
		throw std::runtime_error("Invalid demo header: expected HL2DEMO magic");

	if (GetBaseCmdArgs().m_PrintDemo)
	{
		cc::out << cc::fg::cyan << "Demo header: " << m_Header.GetMagicToken() << " (dem v" << m_Header.GetDemoProtocol() << ", net v" << m_Header.GetNetworkProtocol() << ")\n"
			<< "\tGame:    " << m_Header.GetGameDirectoryView() << '\n'
			<< "\tMap:     " << m_Header.GetMapNameView() << '\n'
			<< "\tServer:  " << m_Header.GetServerNameView() << '\n'
			<< "\tClient:  " << m_Header.GetClientNameView() << '\n'
			<< "\tLength (seconds): " << m_Header.GetPlaybackTime() << '\n'
			<< "\tLength (ticks):   " << m_Header.GetPlaybackTicks() << '\n'
			<< "\tLength (frames):  " << m_Header.GetPlaybackFrames() << '\n'
			<< "\tSignon length:    " << m_Header.GetSignonLength() << '\n'
			<< cc::endl;
	}

	ReadCommands(reader, m_Commands, &m_StopTick, &m_Truncated);

	if (GetBaseCmdArgs().m_PrintDemo)
		cc::out << STR_FILEBITS(reader) << cc::fg::green << cc::bold << "dem_stop" << cc::endl;
}

void DemoFile::WriteElementInternal(BitIOWriter& writer) const
{
	m_Header.WriteElement(writer);

	int32_t lastTick = 0;
	for (const auto& cmd : m_Commands)
	{
		if (!cmd)
			continue;

		writer.Write(cmd->GetType());
		cmd->WriteElement(writer);

		if (const auto* ts = dynamic_cast<const TimestampedDemoCommand*>(cmd.get()))
			lastTick = ts->GetTick();

		assert(writer.GetPosition().IsByteAligned());
	}

	// Source Engine's CDemoFile::WriteCmdHeader(dem_stop, tick) writes 1 byte cmd + 4 byte tick.
	writer.Write(DemoCommandType::dem_stop);
	writer.Write<int32_t>(m_StopTick.value_or(lastTick), 32);
}

void DemoFile::ApplyWorldState(WorldState& world) const
{
	for (const auto& cmd : m_Commands)
		cmd->ApplyWorldState(world);
}