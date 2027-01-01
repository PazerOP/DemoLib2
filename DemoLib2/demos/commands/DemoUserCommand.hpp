#pragma once

#include "BitIO/BitIOReader.hpp"
#include "demos/UserCmd.hpp"
#include "demos/commands/TimestampedDemoCommand.hpp"

class DemoUserCommand final : public TimestampedDemoCommand
{
public:
	DemoCommandType GetType() const override { return DemoCommandType::dem_usercmd; }

	int32_t GetOutgoingSequence() const { return m_OutgoingSequence; }
	void SetOutgoingSequence(int32_t outgoingSequence) { m_OutgoingSequence = outgoingSequence; }

	const BitIOReader& GetRawData() const { return m_Data; }
	void SetRawData(BitIOReader data) { m_Data = std::move(data); }

	UserCmd DecodeUserCmd() const;
	void EncodeUserCmd(const UserCmd& cmd);

protected:
	void ReadElementInternal(BitIOReader& reader) override;
	void WriteElementInternal(BitIOWriter& writer) const override;
	IStreamElement* CreateNewInstance() const override { return new DemoUserCommand(); }

	void ApplyWorldState(WorldState& world) const override;

private:
	int32_t m_OutgoingSequence = 0;

	BitIOReader m_Data;
};