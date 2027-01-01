#pragma once

#include "BitIO/BitIOReader.hpp"
#include "demos/commands/TimestampedDemoCommand.hpp"
#include "net/data/StringTableEntry.hpp"

#include <map>
#include <optional>
#include <vector>

class DemoStringTablesCommand : public TimestampedDemoCommand
{
public:
	DemoCommandType GetType() const override { return DemoCommandType::dem_stringtables; }

	const BitIOReader& GetRawData() const { return m_RawData; }

	std::map<std::string, std::vector<StringTableEntry>>& GetTables()
	{
		EnsureDecoded();
		m_Dirty = true;
		return m_Tables;
	}
	const std::map<std::string, std::vector<StringTableEntry>>& GetTables() const
	{
		EnsureDecoded();
		return m_Tables;
	}

protected:
	void ReadElementInternal(BitIOReader& reader) override;
	void WriteElementInternal(BitIOWriter& writer) const override;
	IStreamElement* CreateNewInstance() const override { return new DemoStringTablesCommand(); }

	void ApplyWorldState(WorldState& world) const override;

private:
	static constexpr uint_fast16_t ENTRY_MAX_LENGTH = 4096;
	static constexpr uint_fast16_t TABLENAME_MAX_LENGTH = 256;

	void EnsureDecoded() const;
	void DecodeStringTables(BitIOReader& reader) const;
	void DecodeStringTableEntry(BitIOReader& reader, std::vector<StringTableEntry>& entries) const;

	BitIOReader m_RawData;
	mutable bool m_Decoded = true;
	bool m_Dirty = true;

	mutable std::vector<std::string> m_TableOrder;
	mutable std::map<std::string, std::vector<StringTableEntry>> m_Tables;
	mutable std::map<std::string, std::vector<StringTableEntry>> m_ClientSideTables;
};