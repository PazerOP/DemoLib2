#pragma once

#include "net/netmessages/INetMessage.hpp"

class NetTickMessage : public INetMessage
{
public:
	void GetDescription(std::ostream& description) const override;
	void ApplyWorldState(WorldState& world) const override;
	NetMessageType GetType() const override { return NetMessageType::NET_TICK; }

	uint_fast32_t GetTick() const { return m_Tick; }
	float GetFrameTime() const { return m_HostFrameTime; }
	float GetFrameTimeStdDev() const { return m_HostFrameTimeStdDev; }

	void SetTick(uint32_t tick) { m_Tick = tick; }
	void SetFrameTime(float frameTime) { m_HostFrameTime = frameTime; }
	void SetFrameTimeStdDev(float stdDev) { m_HostFrameTimeStdDev = stdDev; }

protected:
	void ReadElementInternal(BitIOReader& reader) override;
	void WriteElementInternal(BitIOWriter& writer) const override;
	IStreamElement* CreateNewInstance() const override { return new NetTickMessage(); }

private:
	static constexpr uint_fast8_t TICK_BITS = 32;
	static constexpr uint_fast8_t FLOAT_BITS = 16;
	static constexpr double NET_TICK_SCALEUP = 100000.0;

	uint32_t m_Tick = 0;
	float m_HostFrameTime = 0.0f;
	float m_HostFrameTimeStdDev = 0.0f;
};