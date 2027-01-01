#pragma once

#include "BitIO/BitIOReader.hpp"

#include <algorithm>
#include <bit>
#include <cassert>
#include <memory>
#include <optional>
#include <type_traits>

class BitIOReader;

class BitIOWriter final : public BitIOReader
{
public:
	BitIOWriter() = default;
	explicit BitIOWriter(bool autoGrow);
	BitIOWriter(const std::shared_ptr<std::byte[]>& backingStorage, const BitPosition& length);
	BitIOWriter(const std::shared_ptr<std::byte[]>& backingStorage, const BitPosition& minPos, const BitPosition& maxPos);

	BitIOWriter(const BitIOWriter& other);
	BitIOWriter& operator=(const BitIOWriter& other);
	BitIOWriter(BitIOWriter&& other) noexcept;
	BitIOWriter& operator=(BitIOWriter&& other) noexcept;
	~BitIOWriter() noexcept;

	// Flushes any buffered bits in the 64-bit write accumulator into backing memory and syncs m_Reader.
	void Flush() const noexcept;

	__forceinline BitPosition GetPosition() const noexcept
	{
		return m_Writer.has_value()
			? BitPosition::FromBits(m_Writer->position())
			: BitIOReader::GetPosition();
	}
	__forceinline BitPosition GetLocalPosition() const { return GetPosition() - m_StartPosition; }
	__forceinline BitPosition Remaining() const { return m_EndPosition - GetPosition(); }
	__forceinline bool IsAtEnd() const noexcept { return GetPosition() == m_EndPosition; }

	const std::byte* GetPtr() const
	{
		Flush();
		return BitIOReader::GetPtr();
	}

	void Seek(const BitPosition& offset, ::Seek seekMode = ::Seek::Cur, bool backwards = false)
	{
		Flush();
		BitIOBase::Seek(offset, seekMode, backwards);
	}
	void SeekBits(intmax_t offset, ::Seek seekMode = Seek::Cur)
	{
		Flush();
		BitIOBase::SeekBits(offset, seekMode);
	}
	void SeekBytes(intmax_t offset, ::Seek seekMode = Seek::Cur)
	{
		Flush();
		BitIOBase::SeekBytes(offset, seekMode);
	}

	BitIOReader Clone() const
	{
		Flush();
		return BitIOReader::Clone();
	}
	BitIOReader Span(const BitPosition& startPos, const BitPosition& endPos)
	{
		Flush();
		return BitIOReader::Span(startPos, endPos);
	}
	BitIOReader SpanLocal(const BitPosition& length)
	{
		Flush();
		return BitIOReader::SpanLocal(length);
	}
	BitIOReader SpanLocal(const BitPosition& startPos, const BitPosition& endPos)
	{
		Flush();
		return BitIOReader::SpanLocal(startPos, endPos);
	}
	BitIOReader TakeSpan(const BitPosition& length)
	{
		Flush();
		return BitIOReader::TakeSpan(length);
	}
	BitIOReader TakeSpan(const BitPosition& startPos, const BitPosition& endPos)
	{
		Flush();
		return BitIOReader::TakeSpan(startPos, endPos);
	}

	// Base template write functions
	template<class T, typename = std::enable_if_t<std::is_integral_v<T> || std::is_enum_v<T>>>
	__forceinline uint_fast8_t Write(const T& data, uint_fast8_t bits = sizeof(T) * 8);

	// Helpers
	__forceinline uint_fast8_t Write(bool data);
	uint_fast8_t Write(float data);
	uint_fast8_t Write(double data);
	void Write(BitIOReader& reader);
	void Write(BitIOReader& reader, const BitPosition& writeLength);
	void Write(BitIOWriter& other)
	{
		other.Flush();
		Write(static_cast<BitIOReader&>(other));
	}
	void Write(BitIOWriter& other, const BitPosition& writeLength)
	{
		other.Flush();
		Write(static_cast<BitIOReader&>(other), writeLength);
	}
	size_t Write(const std::string_view& str, size_t maxChars = std::string_view::npos);
	uint_fast8_t WriteVarInt(uint_fast32_t value);
	uint_fast8_t WriteBitVec(const Vector& vector);
	uint_fast8_t WriteBitAngle(float angle, uint_fast8_t bits);
	uint_fast8_t WriteBitCoord(float data);
	void WriteChars(const char* data, size_t chars);

	void Reserve(size_t bytes);
	void PadToByte(); // Adds zero bits until GetPosition().Bits() == 0

private:
	void AttachWriterAtEnd();
	void WriteSlow(uint64_t raw, uint_fast8_t bits);
	void EnsureCapacity(const BitPosition& length);

	mutable std::optional<mh::bit_writer> m_Writer;
	mutable size_t m_FastWriteLimitBits = 0;
};

template<class T, typename> __forceinline uint_fast8_t BitIOWriter::Write(const T& data, uint_fast8_t bits)
{
	static_assert(std::is_integral_v<T> || std::is_enum_v<T>);
	static_assert(!std::is_same_v<T, bool>);

	assert(bits > 0);
	if (bits > sizeof(T) * 8) [[unlikely]]
		throw std::invalid_argument("bits must be in the range [0, sizeof(T) * 8]");

	uint64_t raw = 0;
	std::memcpy(&raw, &data, sizeof(T));

	if (m_Writer.has_value()) [[likely]]
	{
		const size_t curBit = m_Writer->position();
		const size_t newBit = curBit + bits;
		if (newBit <= m_FastWriteLimitBits) [[likely]]
		{
			m_Writer->write(raw, static_cast<unsigned>(bits));
			m_EndPosition = BitPosition::FromBits(newBit);
			return bits;
		}
	}

	WriteSlow(raw, bits);
	return bits;
}

__forceinline uint_fast8_t BitIOWriter::Write(bool data)
{
	if (m_Writer.has_value()) [[likely]]
	{
		const size_t curBit = m_Writer->position();
		const size_t newBit = curBit + 1;
		if (newBit <= m_FastWriteLimitBits) [[likely]]
		{
			m_Writer->write_bit(data);
			m_EndPosition = BitPosition::FromBits(newBit);
			return 1;
		}
	}

	WriteSlow(data ? 1u : 0u, 1);
	return 1;
}