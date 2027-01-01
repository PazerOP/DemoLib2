#pragma once

#include "misc/Vector.hpp"

#include <cstdint>

class BitIOReader;
class BitIOWriter;

struct UserCmd
{
	uint32_t m_CommandNumber = 0;
	uint32_t m_TickCount = 0;
	Vector m_ViewAngles{};
	float m_ForwardMove = 0.0f;
	float m_SideMove = 0.0f;
	float m_UpMove = 0.0f;
	uint32_t m_Buttons = 0;
	uint8_t m_Impulse = 0;
	uint16_t m_WeaponSelect = 0;
	uint8_t m_WeaponSubtype = 0;
	int16_t m_MouseDX = 0;
	int16_t m_MouseDY = 0;

	bool m_HasViewAngles[3] = { false, false, false };

	static constexpr uint_fast8_t WEAPON_SUBTYPE_BITS = 6;

	static UserCmd ReadDelta(BitIOReader& reader);
	static UserCmd ReadDelta(BitIOReader& reader, const UserCmd& from);
	static void WriteDelta(BitIOWriter& writer, const UserCmd& to);
	static void WriteDelta(BitIOWriter& writer, const UserCmd& to, const UserCmd& from);
};
