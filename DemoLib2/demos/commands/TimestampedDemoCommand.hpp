#pragma once

#include "demos/commands/IDemoCommand.hpp"

#include <cstdint>

class TimestampedDemoCommand : public IDemoCommand
{
public:
	virtual ~TimestampedDemoCommand() = default;

	int32_t GetTick() const { return m_Tick; }
	void SetTick(int32_t tick) { m_Tick = tick; }

protected:
	void ReadElementInternal(BitIOReader& reader) override;
	void WriteElementInternal(BitIOWriter& writer) const override;

	void ApplyWorldState(WorldState& world) const override;

private:
	int32_t m_Tick = 0;
};