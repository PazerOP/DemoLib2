#pragma once

#include "BitIO/BitIOReader.hpp"
#include "demos/commands/TimestampedDemoCommand.hpp"
#include "net/data/SendTable.hpp"
#include "net/data/ServerClass.hpp"

#include <memory>
#include <vector>

class SendTable;
class ServerClass;

class DemoDataTablesCommand final : public TimestampedDemoCommand
{
public:
	DemoCommandType GetType() const override { return DemoCommandType::dem_datatables; }

	const BitIOReader& GetRawData() const { return m_RawData; }

	std::vector<std::shared_ptr<SendTable>>& GetSendTables()
	{
		EnsureDecoded();
		m_Dirty = true;
		return m_SendTables;
	}
	const std::vector<std::shared_ptr<SendTable>>& GetSendTables() const
	{
		EnsureDecoded();
		return m_SendTables;
	}

	std::vector<std::shared_ptr<ServerClass>>& GetServerClasses()
	{
		EnsureDecoded();
		m_Dirty = true;
		return m_ServerClasses;
	}
	const std::vector<std::shared_ptr<ServerClass>>& GetServerClasses() const
	{
		EnsureDecoded();
		return m_ServerClasses;
	}

protected:
	void ReadElementInternal(BitIOReader& reader) override;
	void WriteElementInternal(BitIOWriter& writer) const override;
	IStreamElement* CreateNewInstance() const override { return new DemoDataTablesCommand(); }

	void ApplyWorldState(WorldState& world) const override;

private:
	void EnsureDecoded() const;
	std::shared_ptr<const SendTable> FindSendTable(const std::string_view& name) const;

	BitIOReader m_RawData;
	mutable bool m_Decoded = true;
	bool m_Dirty = true;

	mutable std::vector<std::shared_ptr<SendTable>> m_SendTables;
	mutable std::vector<std::shared_ptr<ServerClass>> m_ServerClasses;
};