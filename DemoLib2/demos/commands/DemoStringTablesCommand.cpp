#include "DemoStringTablesCommand.hpp"

#include "BitIO/BitIOWriter.hpp"
#include "net/data/StringTable.hpp"
#include "net/worldstate/WorldState.hpp"

#include <algorithm>

void DemoStringTablesCommand::ReadElementInternal(BitIOReader& reader)
{
	TimestampedDemoCommand::ReadElementInternal(reader);

	const auto length = reader.ReadInline<uint32_t>("DemoStringTablesCommand length");
	m_RawData = reader.TakeSpan(BitPosition::FromBytes(length));
	m_TableOrder.clear();
	m_Tables.clear();
	m_ClientSideTables.clear();
	m_Decoded = false;
	m_Dirty = false;

	if (GetBaseCmdArgs().m_PrintDemo)
		cc::out << STR_FILEBITS(reader) << cc::fg::green << ' ' << GetType() << ": length " << length << cc::endl;
}

void DemoStringTablesCommand::EnsureDecoded() const
{
	if (m_Decoded)
		return;

	m_Decoded = true;
	m_TableOrder.clear();
	m_Tables.clear();
	m_ClientSideTables.clear();

	if (m_RawData.Length().IsZero())
		return;

	auto data = m_RawData;
	data.Seek(BitPosition::Zero(), Seek::Start);
	DecodeStringTables(data);
}

void DemoStringTablesCommand::WriteElementInternal(BitIOWriter& writer) const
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

	auto writeEntries = [&writer](const std::vector<StringTableEntry>& entries)
	{
		assert(entries.size() <= std::numeric_limits<uint16_t>::max());
		writer.Write<uint16_t>(static_cast<uint16_t>(entries.size()));
		for (const auto& entry : entries)
		{
			writer.Write(entry.GetString(), ENTRY_MAX_LENGTH);

			auto userdata = entry.GetUserDataReader();
			assert(userdata.GetLocalPosition().IsZero());
			if (!userdata.Length().IsZero())
			{
				writer.Write(true);
				assert(userdata.Length().TotalBytes() <= std::numeric_limits<uint16_t>::max());
				writer.Write<uint16_t>(static_cast<uint16_t>(userdata.Length().TotalBytes()));
				writer.Write(userdata);

				// Pad with zeros so we always have full bytes
				if (userdata.Length().Bits())
					writer.Write(0, 8 - userdata.Length().Bits());
			}
			else
				writer.Write(false);
		}
	};

	const auto dataPosition = writer.GetPosition();
	writer.Write<uint32_t>(0);

	const auto startPos = writer.GetPosition();

	// Preserve original table order for existing tables, then append any newly added tables.
	std::vector<std::string> orderedNames;
	orderedNames.reserve(m_Tables.size());
	for (const auto& name : m_TableOrder)
	{
		if (m_Tables.find(name) != m_Tables.end())
			orderedNames.push_back(name);
	}
	for (const auto& kv : m_Tables)
	{
		if (std::find(orderedNames.begin(), orderedNames.end(), kv.first) == orderedNames.end())
			orderedNames.push_back(kv.first);
	}

	assert(orderedNames.size() <= std::numeric_limits<uint8_t>::max());
	writer.Write<uint8_t>(static_cast<uint8_t>(orderedNames.size()));
	for (const auto& tableName : orderedNames)
	{
		writer.Write(tableName, TABLENAME_MAX_LENGTH);
		writeEntries(m_Tables.at(tableName));

		const auto clientIt = m_ClientSideTables.find(tableName);
		if (clientIt != m_ClientSideTables.end())
		{
			writer.Write(true);
			writeEntries(clientIt->second);
		}
		else
		{
			writer.Write(false);
		}
	}

	writer.PadToByte();

	const auto endPos = writer.GetPosition();
	assert((endPos - startPos).IsByteAligned());
	writer.Seek(dataPosition, Seek::Set);

	assert((endPos - startPos).TotalBytes() <= std::numeric_limits<uint32_t>::max());
	writer.Write<uint32_t>(static_cast<uint32_t>((endPos - startPos).TotalBytes()));
	writer.Seek(endPos, Seek::Set);
}

void DemoStringTablesCommand::ApplyWorldState(WorldState& world) const
{
	TimestampedDemoCommand::ApplyWorldState(world);
	EnsureDecoded();

	for (const auto& tableData : m_Tables)
	{
		const auto& table = world.FindStringTable(tableData.first);
		assert(table);

		// We have solid evidence now that dem_stringtables commands clear any pre-existing
		// strings in the target stringtable.
		for (auto& entry : *table)
			entry.Clear();

		const auto& entries = tableData.second;
		for (uint_fast16_t i = 0; i < entries.size(); i++)
			table->Get(i) = entries[i];
	}
}

void DemoStringTablesCommand::DecodeStringTables(BitIOReader& reader) const
{
	m_TableOrder.clear();
	m_Tables.clear();
	m_ClientSideTables.clear();

	const auto tableCount = reader.ReadInline<uint8_t>("String table count");
	for (uint_fast8_t t = 0; t < tableCount; t++)
	{
		std::string tableName = reader.ReadString(TABLENAME_MAX_LENGTH);
		m_TableOrder.push_back(tableName);
		auto& tableEntries = m_Tables[tableName];

		auto entries = reader.ReadInline<uint16_t>();
		for (uint_fast16_t i = 0; i < entries; i++)
			DecodeStringTableEntry(reader, tableEntries);

		if (reader.ReadBit())
		{
			// Clientside entries
			auto& clientEntries = m_ClientSideTables[tableName];
			auto clientsideEntries = reader.ReadInline<uint16_t>();
			for (uint_fast16_t i = 0; i < clientsideEntries; i++)
				DecodeStringTableEntry(reader, clientEntries);
		}
	}
}

void DemoStringTablesCommand::DecodeStringTableEntry(BitIOReader& reader, std::vector<StringTableEntry>& entries) const
{
	auto& entry = entries.emplace_back();
	entry.GetString() = reader.ReadString(ENTRY_MAX_LENGTH);

	if (reader.ReadBit())
	{
		auto dataLength = reader.ReadInline<uint16_t>();
		entry.SetUserData(reader.TakeSpan(BitPosition::FromBytes(dataLength)));
	}
}
