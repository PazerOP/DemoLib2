#pragma once

#include "BitIO/BitIOReader.hpp"
#include "demos/commands/TimestampedDemoCommand.hpp"

#include <string>

class DemoConsoleCommand final : public TimestampedDemoCommand
{
public:
	IStreamElement* CreateNewInstance() const override { return new DemoConsoleCommand(); }

	DemoCommandType GetType() const override { return DemoCommandType::dem_consolecmd; }

	const std::string& GetCommand() const { return m_Command; }
	void SetCommand(std::string command)
	{
		m_Command = std::move(command);
		m_Dirty = true;
	}

	const BitIOReader& GetRawData() const { return m_RawData; }

protected:
	void ReadElementInternal(BitIOReader& reader) override;
	void WriteElementInternal(BitIOWriter& writer) const override;

	void ApplyWorldState(WorldState& world) const override;

private:
	BitIOReader m_RawData;
	std::string m_Command;
	bool m_Dirty = true;
};