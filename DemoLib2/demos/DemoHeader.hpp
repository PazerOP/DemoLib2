#pragma once

#include "BitIO/IStreamElement.hpp"
#include "net/data/SourceConstants.hpp"

#include <cstdint>
#include <string_view>

class DemoHeader : public IStreamElement
{
public:
	DemoHeader();

	bool IsValid() const;

	const char* GetMagicToken() const { return m_MagicToken; }
	int32_t GetDemoProtocol() const { return m_DemoProtocol; }
	int32_t GetNetworkProtocol() const { return m_NetworkProtocol; }

	const char* GetServerName() const { return m_ServerName; }
	const char* GetClientName() const { return m_ClientName; }
	const char* GetMapName() const { return m_MapName; }
	const char* GetGameDirectory() const { return m_GameDirectory; }

	std::string_view GetServerNameView() const;
	std::string_view GetClientNameView() const;
	std::string_view GetMapNameView() const;
	std::string_view GetGameDirectoryView() const;

	float GetPlaybackTime() const { return m_PlaybackTime; }
	int32_t GetPlaybackTicks() const { return m_PlaybackTicks; }
	int32_t GetPlaybackFrames() const { return m_PlaybackFrames; }
	int32_t GetSignonLength() const { return m_SignonLength; }

	void SetDemoProtocol(int32_t protocol) { m_DemoProtocol = protocol; }
	void SetNetworkProtocol(int32_t protocol) { m_NetworkProtocol = protocol; }
	void SetServerName(std::string_view value);
	void SetClientName(std::string_view value);
	void SetMapName(std::string_view value);
	void SetGameDirectory(std::string_view value);

	void SetPlaybackTime(float playbackTime) { m_PlaybackTime = playbackTime; }
	void SetPlaybackTicks(int32_t playbackTicks) { m_PlaybackTicks = playbackTicks; }
	void SetPlaybackFrames(int32_t playbackFrames) { m_PlaybackFrames = playbackFrames; }
	void SetSignonLength(int32_t signonLength) { m_SignonLength = signonLength; }

	static constexpr uint_fast16_t DEMO_HEADER_SIZE = 1072;

protected:
	void ReadElementInternal(BitIOReader& reader) override;
	void WriteElementInternal(BitIOWriter& writer) const override;
	IStreamElement* CreateNewInstance() const override { return new DemoHeader(); }

private:
	char m_MagicToken[8]{};
	int32_t m_DemoProtocol = 3;
	int32_t m_NetworkProtocol = 24;

	char m_ServerName[MAX_OSPATH]{};
	char m_ClientName[MAX_OSPATH]{};
	char m_MapName[MAX_OSPATH]{};
	char m_GameDirectory[MAX_OSPATH]{};

	float m_PlaybackTime = 0.0f;
	int32_t m_PlaybackTicks = 0;
	int32_t m_PlaybackFrames = 0;
	int32_t m_SignonLength = 0;
};