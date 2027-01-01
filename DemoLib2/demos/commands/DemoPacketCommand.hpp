#pragma once

#include "BitIO/BitIOReader.hpp"
#include "demos/DemoViewpoint.hpp"
#include "demos/commands/TimestampedDemoCommand.hpp"
#include "net/data/ServerInfo.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

class INetMessage;

class DemoPacketCommand : public TimestampedDemoCommand
{
public:
	virtual ~DemoPacketCommand() = default;

	DemoCommandType GetType() const override { return DemoCommandType::dem_packet; }

	DemoViewpoint& GetViewpoint() { return m_Viewpoint; }
	const DemoViewpoint& GetViewpoint() const { return m_Viewpoint; }

	int32_t GetSequenceIn() const { return m_SequenceIn; }
	void SetSequenceIn(int32_t seq) { m_SequenceIn = seq; }

	int32_t GetSequenceOut() const { return m_SequenceOut; }
	void SetSequenceOut(int32_t seq) { m_SequenceOut = seq; }

	const BitIOReader& GetRawData() const { return m_RawData; }
	void SetRawData(BitIOReader rawData)
	{
		m_RawData = std::move(rawData);
		m_Messages.clear();
		m_Decoded = false;
		m_Dirty = false;
	}

	bool IsDirty() const { return m_Dirty; }
	void MarkDirty() { m_Dirty = true; }

	std::vector<std::shared_ptr<INetMessage>>& GetMessages()
	{
		EnsureDecoded();
		m_Dirty = true;
		return m_Messages;
	}
	const std::vector<std::shared_ptr<INetMessage>>& GetMessages() const
	{
		EnsureDecoded();
		return m_Messages;
	}

	// Fast targeted netmessage inspection that does not require decoding the entire packet
	// (and tolerates unsupported/unknown messages later in the packet).
	bool TryReadNetTick(int32_t& outServerTick, float* outHostFrameTime = nullptr, float* outHostFrameTimeStdDev = nullptr) const;
	bool TryReadServerInfo(ServerInfo& outInfo) const;

protected:
	void ReadElementInternal(BitIOReader& reader) override;
	void WriteElementInternal(BitIOWriter& writer) const override;
	IStreamElement* CreateNewInstance() const override { return new DemoPacketCommand(); }

	void ApplyWorldState(WorldState& world) const override;

private:
	void EnsureDecoded() const;

	DemoViewpoint m_Viewpoint;

	int32_t m_SequenceIn = 0;
	int32_t m_SequenceOut = 0;

	BitIOReader m_RawData;
	mutable bool m_Decoded = true;
	bool m_Dirty = true;

	mutable std::vector<std::shared_ptr<INetMessage>> m_Messages;
};