#include "demos/UserCmd.hpp"

#include "BitIO/BitIOReader.hpp"
#include "BitIO/BitIOWriter.hpp"
#include "net/data/SourceConstants.hpp"

namespace
{
	bool HasBits(const BitIOReader& reader, uint_fast8_t bits)
	{
		return reader.Remaining().TotalBits() >= bits;
	}
}

UserCmd UserCmd::ReadDelta(BitIOReader& reader)
{
	return ReadDelta(reader, UserCmd{});
}

UserCmd UserCmd::ReadDelta(BitIOReader& reader, const UserCmd& from)
{
	UserCmd move = from;
	move.m_HasViewAngles[0] = false;
	move.m_HasViewAngles[1] = false;
	move.m_HasViewAngles[2] = false;

	if (!HasBits(reader, 1))
		return move;
	if (reader.ReadBit())
	{
		if (!HasBits(reader, 32))
			return move;
		move.m_CommandNumber = reader.ReadInline<uint32_t>(32);
	}
	else
	{
		move.m_CommandNumber = from.m_CommandNumber + 1;
	}

	if (!HasBits(reader, 1))
		return move;
	if (reader.ReadBit())
	{
		if (!HasBits(reader, 32))
			return move;
		move.m_TickCount = reader.ReadInline<uint32_t>(32);
	}
	else
	{
		move.m_TickCount = from.m_TickCount + 1;
	}

	// View angles (pitch, yaw, roll)
	if (!HasBits(reader, 1))
		return move;
	if (reader.ReadBit())
	{
		if (!HasBits(reader, 32))
			return move;
		move.m_ViewAngles.x = reader.ReadInline<float>(32);
		move.m_HasViewAngles[0] = true;
	}

	if (!HasBits(reader, 1))
		return move;
	if (reader.ReadBit())
	{
		if (!HasBits(reader, 32))
			return move;
		move.m_ViewAngles.y = reader.ReadInline<float>(32);
		move.m_HasViewAngles[1] = true;
	}

	if (!HasBits(reader, 1))
		return move;
	if (reader.ReadBit())
	{
		if (!HasBits(reader, 32))
			return move;
		move.m_ViewAngles.z = reader.ReadInline<float>(32);
		move.m_HasViewAngles[2] = true;
	}

	// Movement
	if (!HasBits(reader, 1))
		return move;
	if (reader.ReadBit())
	{
		if (!HasBits(reader, 32))
			return move;
		move.m_ForwardMove = reader.ReadInline<float>(32);
	}

	if (!HasBits(reader, 1))
		return move;
	if (reader.ReadBit())
	{
		if (!HasBits(reader, 32))
			return move;
		move.m_SideMove = reader.ReadInline<float>(32);
	}

	if (!HasBits(reader, 1))
		return move;
	if (reader.ReadBit())
	{
		if (!HasBits(reader, 32))
			return move;
		move.m_UpMove = reader.ReadInline<float>(32);
	}

	// Buttons
	if (!HasBits(reader, 1))
		return move;
	if (reader.ReadBit())
	{
		if (!HasBits(reader, 32))
			return move;
		move.m_Buttons = reader.ReadInline<uint32_t>(32);
	}

	// Impulse
	if (!HasBits(reader, 1))
		return move;
	if (reader.ReadBit())
	{
		if (!HasBits(reader, 8))
			return move;
		move.m_Impulse = reader.ReadInline<uint8_t>(8);
	}

	// Weapon select / subtype
	if (!HasBits(reader, 1))
		return move;
	if (reader.ReadBit())
	{
		if (!HasBits(reader, MAX_EDICT_BITS))
			return move;
		move.m_WeaponSelect = reader.ReadInline<uint16_t>(MAX_EDICT_BITS);

		if (!HasBits(reader, 1))
			return move;
		if (reader.ReadBit())
		{
			if (!HasBits(reader, WEAPON_SUBTYPE_BITS))
				return move;
			move.m_WeaponSubtype = reader.ReadInline<uint8_t>(WEAPON_SUBTYPE_BITS);
		}
	}

	// Mouse deltas
	if (!HasBits(reader, 1))
		return move;
	if (reader.ReadBit())
	{
		if (!HasBits(reader, 16))
			return move;
		move.m_MouseDX = reader.ReadInline<int16_t>(16);
	}

	if (!HasBits(reader, 1))
		return move;
	if (reader.ReadBit())
	{
		if (!HasBits(reader, 16))
			return move;
		move.m_MouseDY = reader.ReadInline<int16_t>(16);
	}

	return move;
}

void UserCmd::WriteDelta(BitIOWriter& writer, const UserCmd& to)
{
	WriteDelta(writer, to, UserCmd{});
}

void UserCmd::WriteDelta(BitIOWriter& writer, const UserCmd& to, const UserCmd& from)
{
	if (to.m_CommandNumber != (from.m_CommandNumber + 1))
	{
		writer.Write(true);
		writer.Write<uint32_t>(to.m_CommandNumber, 32);
	}
	else
	{
		writer.Write(false);
	}

	if (to.m_TickCount != (from.m_TickCount + 1))
	{
		writer.Write(true);
		writer.Write<uint32_t>(to.m_TickCount, 32);
	}
	else
	{
		writer.Write(false);
	}

	if (to.m_ViewAngles.x != from.m_ViewAngles.x)
	{
		writer.Write(true);
		writer.Write(to.m_ViewAngles.x);
	}
	else
	{
		writer.Write(false);
	}

	if (to.m_ViewAngles.y != from.m_ViewAngles.y)
	{
		writer.Write(true);
		writer.Write(to.m_ViewAngles.y);
	}
	else
	{
		writer.Write(false);
	}

	if (to.m_ViewAngles.z != from.m_ViewAngles.z)
	{
		writer.Write(true);
		writer.Write(to.m_ViewAngles.z);
	}
	else
	{
		writer.Write(false);
	}

	if (to.m_ForwardMove != from.m_ForwardMove)
	{
		writer.Write(true);
		writer.Write(to.m_ForwardMove);
	}
	else
	{
		writer.Write(false);
	}

	if (to.m_SideMove != from.m_SideMove)
	{
		writer.Write(true);
		writer.Write(to.m_SideMove);
	}
	else
	{
		writer.Write(false);
	}

	if (to.m_UpMove != from.m_UpMove)
	{
		writer.Write(true);
		writer.Write(to.m_UpMove);
	}
	else
	{
		writer.Write(false);
	}

	if (to.m_Buttons != from.m_Buttons)
	{
		writer.Write(true);
		writer.Write<uint32_t>(to.m_Buttons, 32);
	}
	else
	{
		writer.Write(false);
	}

	if (to.m_Impulse != from.m_Impulse)
	{
		writer.Write(true);
		writer.Write<uint8_t>(to.m_Impulse, 8);
	}
	else
	{
		writer.Write(false);
	}

	if (to.m_WeaponSelect != from.m_WeaponSelect)
	{
		writer.Write(true);
		writer.Write<uint16_t>(to.m_WeaponSelect, MAX_EDICT_BITS);

		if (to.m_WeaponSubtype != from.m_WeaponSubtype)
		{
			writer.Write(true);
			writer.Write<uint8_t>(to.m_WeaponSubtype, WEAPON_SUBTYPE_BITS);
		}
		else
		{
			writer.Write(false);
		}
	}
	else
	{
		writer.Write(false);
	}

	if (to.m_MouseDX != from.m_MouseDX)
	{
		writer.Write(true);
		writer.Write<uint16_t>(static_cast<uint16_t>(to.m_MouseDX), 16);
	}
	else
	{
		writer.Write(false);
	}

	if (to.m_MouseDY != from.m_MouseDY)
	{
		writer.Write(true);
		writer.Write<uint16_t>(static_cast<uint16_t>(to.m_MouseDY), 16);
	}
	else
	{
		writer.Write(false);
	}
}
