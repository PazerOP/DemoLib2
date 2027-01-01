#include "BitIO/BitIOReader.hpp"
#include "net/data/SourceConstants.hpp"

#include <algorithm>
#include <cinttypes>
#include <cstring>
#include <iostream>

BitIOReader::BitIOReader() : BitIOBase(nullptr)
{
	ResetReader(0);
}

BitIOReader::BitIOReader(const std::shared_ptr<const std::byte[]>& base, const BitPosition& length) :
	BitIOReader(base, BitPosition::Zero(), length) { }

BitIOReader::BitIOReader(const std::shared_ptr<const std::byte[]>& base, const BitPosition& startPos, const BitPosition& endPos) :
	BitIOBase(base)
{
	m_StartPosition = startPos;
	m_EndPosition = endPos;
	ResetReader(static_cast<size_t>(startPos.TotalBits()));
}

const std::byte* BitIOReader::GetPtr() const
{
	if (!StartPosition().IsByteAligned() || !Length().IsByteAligned())
		throw std::logic_error("BitIOReader must be byte-aligned to call GetPtr()");

	return GetBase() + StartPosition().Bytes();
}

size_t BitIOReader::ReadString(char* out, size_t maxChars, bool* reachedEnd)
{
	if (maxChars < 2)
		throw std::invalid_argument("maxChars must be at least 2 (leave room for null terminator)");

	if (reachedEnd)
		*reachedEnd = false;

	const size_t pos = m_Reader.position();
	const size_t endBit = static_cast<size_t>(m_EndPosition.TotalBits());
	const size_t maxLen = maxChars - 1;

	// Fast path when byte-aligned: scan directly with memchr and memcpy in one shot.
	if ((pos & 7) == 0)
	{
		const size_t availBytes = (endBit - pos) >> 3;
		const size_t scanLen = std::min<size_t>(maxLen, availBytes);
		const char* src = reinterpret_cast<const char*>(GetBase() + (pos >> 3));
		if (const void* nul = (scanLen > 0) ? std::memchr(src, '\0', scanLen) : nullptr)
		{
			const size_t charsRead = static_cast<size_t>(static_cast<const char*>(nul) - src);
			if (charsRead > 0)
				std::memcpy(out, src, charsRead);
			out[charsRead] = '\0';
			m_Reader.skip((charsRead + 1) * 8);
			if (reachedEnd)
				*reachedEnd = true;
			return charsRead;
		}

		if (availBytes < maxLen)
			throw std::out_of_range("BitIOReader::ReadString: Attempted to read beyond the end");

		if (maxLen > 0)
			std::memcpy(out, src, maxLen);
		out[maxLen] = '\0';
		m_Reader.skip(maxLen * 8);
		return maxLen;
	}

	size_t charsRead = 0;
	for (size_t i = 0; i < maxLen; ++i)
	{
		if (8 > endBit - m_Reader.position()) [[unlikely]]
			throw std::out_of_range("BitIOReader::ReadString: Attempted to read beyond the end");

		const char current = static_cast<char>(m_Reader.read<8>());
		out[charsRead] = current;

		if (!current)
		{
			if (reachedEnd)
				*reachedEnd = true;
			break;
		}
		++charsRead;
	}

	assert(charsRead < maxChars);
	out[charsRead] = '\0';
	return charsRead;
}

std::string BitIOReader::ReadString(size_t maxChars)
{
	std::string retVal;

	bool reachedEnd = false;
	while (!reachedEnd && maxChars > 0)
	{
		char buf[256];
		const size_t maxReadable = std::min<size_t>(std::size(buf) - 1, maxChars);
		const size_t charsRead = ReadString(buf, maxReadable + 1, &reachedEnd);
		retVal.append(buf, charsRead);
		maxChars -= std::min(maxChars, charsRead + (reachedEnd ? 1 : 0));
	}

	return retVal;
}

int_fast32_t BitIOReader::ReadVarInt()
{
	return ReadUVarInt();
}

int_fast32_t BitIOReader::PeekVarInt() const
{
	return PeekUVarInt();
}

uint_fast32_t BitIOReader::PeekUVarInt() const
{
	const size_t endBit = static_cast<size_t>(m_EndPosition.TotalBits());
	mh::bit_reader temp = m_Reader;
	uint_fast32_t retVal = 0;

	for (uint_fast8_t run = 0; run < 5; ++run)
	{
		if (8 > endBit - temp.position()) [[unlikely]]
			throw std::out_of_range("BitIOReader::PeekUVarInt: Attempted to peek beyond the end");

		const uint8_t oneByte = temp.read<8>();
		retVal |= (static_cast<uint_fast32_t>(oneByte & 0x7Fu) << (run * 7));

		if (!(oneByte & 0x80u))
			break;
	}

	return retVal;
}

uint_fast32_t BitIOReader::ReadUVarInt()
{
	const size_t endBit = static_cast<size_t>(m_EndPosition.TotalBits());
	uint_fast32_t retVal = 0;

	for (uint_fast8_t run = 0; run < 5; ++run)
	{
		if (8 > endBit - m_Reader.position()) [[unlikely]]
			throw std::out_of_range("BitIOReader::ReadUVarInt: Attempted to read beyond the end");

		const uint8_t oneByte = m_Reader.read<8>();
		retVal |= (static_cast<uint_fast32_t>(oneByte & 0x7Fu) << (run * 7));

		if (!(oneByte & 0x80u))
			break;
	}

	return retVal;
}

Vector BitIOReader::ReadBitVec()
{
	uint_fast8_t firstBits;
	Read(firstBits, 3);
	bool x = firstBits & (1 << 0);
	bool y = firstBits & (1 << 1);
	bool z = firstBits & (1 << 2);

	Vector retVal(0);

	if (x)
		retVal.x = ReadBitCoord();
	if (y)
		retVal.y = ReadBitCoord();
	if (z)
		retVal.z = ReadBitCoord();

	return retVal;
}
float BitIOReader::ReadBitCoord()
{
	bool intFlag = ReadBit();
	bool fractFlag = ReadBit();

	if (intFlag || fractFlag)
	{
		uint64_t intVal = 0;
		uint64_t fractVal = 0;

		bool isNegative = ReadBit();

		// If there's an integer, read it in
		if (intFlag)
			intVal = ReadInline<uint64_t>(COORD_INTEGER_BITS) + 1;

		// If there's a fraction, read it in
		if (fractFlag)
			fractVal = ReadInline<uint64_t>(COORD_FRACTIONAL_BITS);

		// Calculate the correct floating point value
		float retVal = intVal + (fractVal * COORD_RESOLUTION);

		// Handle negative values
		if (isNegative)
			retVal = -retVal;

		return retVal;
	}

	return 0;
}
float BitIOReader::ReadBitAngle(uint_fast8_t bitCount)
{
	return ReadInline<uint32_t>(bitCount) * (360.0f / (1 << bitCount));
}
bool BitIOReader::ReadBit(const char* debugName)
{
	if (GetBaseCmdArgs().m_PrintVars && GetBaseCmdArgs().m_PrintRaw && debugName)
		cc::out << STR_FILEBITS(*this) << cc::fg::yellow << cc::bold << "Beginning read of " << debugName << " (bool)..." << cc::endl;

	bool retVal = ReadBit();

	if (GetBaseCmdArgs().m_PrintVars && debugName)
		cc::out << STR_FILEBITS(*this) << cc::fg::yellow << "Read " << debugName << " (bool): " << std::boolalpha << retVal << cc::endl;

	return retVal;
}

BitIOReader BitIOReader::TakeSpan(const BitPosition& length)
{
	BitIOReader retVal = SpanLocal(length);
	Seek(length);
	return retVal;
}

BitIOReader BitIOReader::TakeSpan(const BitPosition& startPos, const BitPosition& endPos)
{
	BitIOReader retVal = SpanLocal(startPos, endPos);
	Seek(endPos, Seek::Set, false);
	return retVal;
}

BitIOReader BitIOReader::Span(const BitPosition& startPos, const BitPosition& endPos)
{
	if (startPos > endPos)
		throw std::out_of_range("startPos must be in the range [0, endPos]");
	if (startPos < StartPosition())
		throw std::out_of_range("startPos must be in the range [StartPosition(), endPos]");
	if (endPos > EndPosition())
		throw std::out_of_range("endPos must be in the range [startPos, EndPosition()]");

	BitIOReader copy = *this;
	copy.m_StartPosition = startPos;
	copy.m_EndPosition = endPos;
	copy.ResetReader(static_cast<size_t>(startPos.TotalBits()));
	return copy;
}

BitIOReader BitIOReader::SpanLocal(const BitPosition& length)
{
	return SpanLocal(BitPosition::Zero(), length);
}

BitIOReader BitIOReader::SpanLocal(const BitPosition& startPos, const BitPosition& endPos)
{
	return Span(GetPosition() + startPos, GetPosition() + endPos);
}

void BitIOReader::DebugFind(uintmax_t value, uint_fast8_t bits, uintmax_t bitsToSearch)
{
	for (uintmax_t i = 0; i < bitsToSearch; i++)
	{
		auto peekValue = PeekInline<uintmax_t>(BitPosition::FromBits(i), bits);
		if (peekValue == value)
			cc::out << "DebugFind: match (" << value << ") found at offset " << i << cc::endl;
		else
			cc::out << "DebugFind: no match found at offset " << i << cc::endl;
	}
}