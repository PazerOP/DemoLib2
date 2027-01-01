#include "NetServerInfoMessage.hpp"

#include "BitIO/BitIOReader.hpp"
#include "BitIO/BitIOWriter.hpp"
#include "misc/Exceptions.hpp"
#include "net/worldstate/WorldState.hpp"

#include <cassert>
#include <cstring>

void NetServerInfoMessage::ReadElementInternal(BitIOReader& reader)
{
  reader.Read("NetServerInfoMessage::m_Protocol", m_Info.m_Protocol);
  reader.Read("NetServerInfoMessage::m_ServerCount", m_Info.m_ServerCount);
  reader.Read("NetServerInfoMessage::m_IsHLTV", m_Info.m_IsHLTV);
  reader.Read("NetServerInfoMessage::m_IsDedicated", m_Info.m_IsDedicated);
  reader.Read("NetServerInfoMessage::m_ClientCRC", m_Info.m_ClientCRC);
  reader.Read("NetServerInfoMessage::m_MaxClasses", m_Info.m_MaxClasses);

  if (m_Info.m_Protocol >= 18)
  {
    reader.ReadArray(m_Info.m_MapMD5, std::size(m_Info.m_MapMD5));
  }
  else
  {
    std::memset(m_Info.m_MapMD5, 0, sizeof(m_Info.m_MapMD5));
    reader.ReadArray(m_Info.m_MapMD5, 4);
  }

  reader.Read("NetServerInfoMessage::m_PlayerSlot", m_Info.m_PlayerSlot);
  reader.Read<uint8_t>("NetServerInfoMessage::m_MaxClients", m_Info.m_MaxClients);
  reader.Read<float>("NetServerInfoMessage::m_TickInterval", m_Info.m_TickInterval);

  const auto os = reader.ReadInline<char>();
  switch (os)
  {
    case 'l':
    case 'L':
      m_Info.m_OS = OperatingSystem::Linux;
      break;

    case 'w':
    case 'W':
      m_Info.m_OS = OperatingSystem::Windows;
      break;

    case 'm':
    case 'M':
    case 'o':
    case 'O':
      m_Info.m_OS = OperatingSystem::MacOS;
      break;

    default:
      m_Info.m_OS = OperatingSystem::Unknown;
      break;
  }

  m_Info.m_GameDirectory = reader.ReadString("NetServerInfoMessage::m_GameDirectory");
  m_Info.m_MapName = reader.ReadString("NetServerInfoMessage::m_MapName");
  m_Info.m_SkyName = reader.ReadString("NetServerInfoMessage::m_SkyName");
  m_Info.m_Hostname = reader.ReadString("NetServerInfoMessage::m_Hostname");

  // IsReplay flag (present in protocol >= 21, e.g., TF2 protocol 24)
  if (m_Info.m_Protocol >= 21)
    reader.Read("NetServerInfoMessage::_unknown", m_Info._unknown);
  else
    m_Info._unknown = false;
}
void NetServerInfoMessage::WriteElementInternal(BitIOWriter& writer) const
{
  writer.Write(m_Info.m_Protocol);
  writer.Write(m_Info.m_ServerCount);
  writer.Write(m_Info.m_IsHLTV);
  writer.Write(m_Info.m_IsDedicated);
  writer.Write(m_Info.m_ClientCRC);
  writer.Write(m_Info.m_MaxClasses);

  if (m_Info.m_Protocol >= 18)
    writer.WriteChars(reinterpret_cast<const char*>(m_Info.m_MapMD5), std::size(m_Info.m_MapMD5));
  else
    writer.WriteChars(reinterpret_cast<const char*>(m_Info.m_MapMD5), 4);

  writer.Write(m_Info.m_PlayerSlot);
  writer.Write(m_Info.m_MaxClients);
  writer.Write(m_Info.m_TickInterval);

  if (m_Info.m_OS == OperatingSystem::Linux)
    writer.Write('l');
  else if (m_Info.m_OS == OperatingSystem::Windows)
    writer.Write('w');
  else if (m_Info.m_OS == OperatingSystem::MacOS)
    writer.Write('m');
  else
    writer.Write('?');  // Unknown operating system

  writer.Write(m_Info.m_GameDirectory);
  writer.Write(m_Info.m_MapName);
  writer.Write(m_Info.m_SkyName);
  writer.Write(m_Info.m_Hostname);

  if (m_Info.m_Protocol >= 21)
    writer.Write(m_Info._unknown);
}

void NetServerInfoMessage::GetDescription(std::ostream& description) const
{
  description << "svc_ServerInfo: game \"" << m_Info.m_GameDirectory <<
    "\", map \"" << m_Info.m_MapName << "\", max " << m_Info.m_MaxClients;
}
void NetServerInfoMessage::ApplyWorldState(WorldState& world) const
{
  world.m_ServerInfo = m_Info;
}