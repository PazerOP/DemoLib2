#include "DemoHeader.hpp"

#include "BitIO/BitIOReader.hpp"
#include "BitIO/BitIOWriter.hpp"

#include <algorithm>
#include <cstring>
#include <iterator>

namespace
{
	template<size_t N>
	void CopyFixedString(char (&dst)[N], std::string_view src)
	{
		std::memset(dst, 0, N);
		const size_t copyLen = std::min(src.size(), N - 1);
		if (copyLen > 0)
			std::memcpy(dst, src.data(), copyLen);
	}

	template<size_t N>
	std::string_view FixedStringView(const char (&src)[N])
	{
		const char* nul = static_cast<const char*>(std::memchr(src, '\0', N));
		return std::string_view(src, nul ? static_cast<size_t>(nul - src) : N);
	}
}

DemoHeader::DemoHeader()
{
	std::memcpy(m_MagicToken, "HL2DEMO\0", sizeof(m_MagicToken));
}

bool DemoHeader::IsValid() const
{
	return std::memcmp(m_MagicToken, "HL2DEMO\0", sizeof(m_MagicToken)) == 0;
}

std::string_view DemoHeader::GetServerNameView() const { return FixedStringView(m_ServerName); }
std::string_view DemoHeader::GetClientNameView() const { return FixedStringView(m_ClientName); }
std::string_view DemoHeader::GetMapNameView() const { return FixedStringView(m_MapName); }
std::string_view DemoHeader::GetGameDirectoryView() const { return FixedStringView(m_GameDirectory); }

void DemoHeader::SetServerName(std::string_view value) { CopyFixedString(m_ServerName, value); }
void DemoHeader::SetClientName(std::string_view value) { CopyFixedString(m_ClientName, value); }
void DemoHeader::SetMapName(std::string_view value) { CopyFixedString(m_MapName, value); }
void DemoHeader::SetGameDirectory(std::string_view value) { CopyFixedString(m_GameDirectory, value); }

void DemoHeader::ReadElementInternal(BitIOReader& reader)
{
	reader.ReadArray(m_MagicToken, std::size(m_MagicToken));
	reader.Read(m_DemoProtocol);
	reader.Read(m_NetworkProtocol);

	reader.ReadArray(m_ServerName, std::size(m_ServerName));
	reader.ReadArray(m_ClientName, std::size(m_ClientName));
	reader.ReadArray(m_MapName, std::size(m_MapName));
	reader.ReadArray(m_GameDirectory, std::size(m_GameDirectory));

	reader.Read(m_PlaybackTime);
	reader.Read(m_PlaybackTicks);
	reader.Read(m_PlaybackFrames);
	reader.Read(m_SignonLength);
}

void DemoHeader::WriteElementInternal(BitIOWriter& writer) const
{
	writer.WriteChars(m_MagicToken, std::size(m_MagicToken));
	writer.Write(m_DemoProtocol);
	writer.Write(m_NetworkProtocol);

	writer.WriteChars(m_ServerName, std::size(m_ServerName));
	writer.WriteChars(m_ClientName, std::size(m_ClientName));
	writer.WriteChars(m_MapName, std::size(m_MapName));
	writer.WriteChars(m_GameDirectory, std::size(m_GameDirectory));

	writer.Write(m_PlaybackTime);
	writer.Write(m_PlaybackTicks);
	writer.Write(m_PlaybackFrames);
	writer.Write(m_SignonLength);
}