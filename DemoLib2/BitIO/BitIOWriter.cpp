#include "BitIOWriter.hpp"

#include "BitIO/BitIOReader.hpp"
#include "net/data/SourceConstants.hpp"

#include <cmath>
#include <cstring>
#include <stdexcept>
#include <utility>

namespace
{
	constexpr size_t kWriterFastSlackBytes = 16;
	constexpr size_t kInitialAutoGrowBytes = 256;
}

BitIOWriter::BitIOWriter(bool autoGrow)
{
	if (autoGrow)
	{
		auto& sharedData = GetSharedData();
		sharedData.m_AutoGrowCapacity = kInitialAutoGrowBytes;
		sharedData.m_AutoGrowHandle.reset(static_cast<std::byte*>(malloc(sharedData.m_AutoGrowCapacity)));
		if (!sharedData.m_AutoGrowHandle)
			throw std::bad_alloc();
		sharedData.m_Base = sharedData.m_AutoGrowHandle.get();
		ResetReader(0);
		AttachWriterAtEnd();
	}
}

BitIOWriter::BitIOWriter(const std::shared_ptr<std::byte[]>& backingStorage, const BitPosition& length) :
	BitIOWriter(backingStorage, BitPosition::Zero(), length)
{
}

BitIOWriter::BitIOWriter(const std::shared_ptr<std::byte[]>& backingStorage, const BitPosition& minPos, const BitPosition& maxPos) :
	BitIOReader(backingStorage, minPos, maxPos)
{
}

BitIOWriter::BitIOWriter(const BitIOWriter& other) :
	BitIOReader((other.Flush(), static_cast<const BitIOReader&>(other)))
{
}

BitIOWriter& BitIOWriter::operator=(const BitIOWriter& other)
{
	if (this != &other)
	{
		Flush();
		other.Flush();
		BitIOReader::operator=(static_cast<const BitIOReader&>(other));
	}
	return *this;
}

BitIOWriter::BitIOWriter(BitIOWriter&& other) noexcept :
	BitIOReader((other.Flush(), std::move(static_cast<BitIOReader&>(other))))
{
}

BitIOWriter& BitIOWriter::operator=(BitIOWriter&& other) noexcept
{
	if (this != &other)
	{
		Flush();
		other.Flush();
		BitIOReader::operator=(std::move(static_cast<BitIOReader&>(other)));
	}
	return *this;
}

BitIOWriter::~BitIOWriter() noexcept
{
	Flush();
}

void BitIOWriter::Flush() const noexcept
{
	if (!m_Writer.has_value())
		return;

	m_Writer->flush();
	const size_t pos = m_Writer->position();
	m_Writer.reset();
	m_FastWriteLimitBits = 0;

	ResetReader(pos);
}

void BitIOWriter::AttachWriterAtEnd()
{
	assert(!m_Writer.has_value());
	auto& sharedData = GetSharedData();
	if (!sharedData.m_AutoGrowHandle || sharedData.m_Base == nullptr)
		return;

	const size_t curBit = m_Reader.position();
	const size_t capBytes = sharedData.m_AutoGrowCapacity;
	m_Writer.emplace(const_cast<std::byte*>(sharedData.m_Base), capBytes);
	if (curBit > 0)
		m_Writer->seek(curBit);

	m_FastWriteLimitBits = (capBytes >= kWriterFastSlackBytes)
		? (capBytes - kWriterFastSlackBytes) * 8
		: 0;
}

void BitIOWriter::Reserve(size_t bytes)
{
	auto& sharedData = GetSharedData();
	const size_t needed = bytes + kWriterFastSlackBytes;
	if (sharedData.m_AutoGrowHandle && needed > sharedData.m_AutoGrowCapacity)
	{
		const size_t curBit = static_cast<size_t>(GetPosition().TotalBits());
		Flush();

		auto* originalPtr = sharedData.m_AutoGrowHandle.get();
		void* newPtr = realloc(const_cast<std::byte*>(originalPtr), needed);
		if (!newPtr)
			throw std::bad_alloc();

		sharedData.m_AutoGrowHandle.release();
		sharedData.m_AutoGrowHandle.reset(static_cast<std::byte*>(newPtr));
		sharedData.m_Base = sharedData.m_AutoGrowHandle.get();
		sharedData.m_AutoGrowCapacity = needed;
		ResetReader(curBit);
	}
}

void BitIOWriter::EnsureCapacity(const BitPosition& length)
{
	auto& sharedData = GetSharedData();
	const BitPosition curPos = GetPosition();
	const BitPosition minLength = curPos + length - StartPosition();
	const size_t minLengthBytes = minLength.TotalBytes();

	assert(curPos >= m_StartPosition);
	assert(curPos <= m_EndPosition);

	if (sharedData.m_AutoGrowHandle)
	{
		const size_t requiredCap = minLengthBytes + kWriterFastSlackBytes;
		if (requiredCap > sharedData.m_AutoGrowCapacity)
		{
			const size_t curBit = static_cast<size_t>(curPos.TotalBits());
			Flush();

			auto* originalPtr = sharedData.m_AutoGrowHandle.get();
			const size_t newCapacity = std::max(sharedData.m_AutoGrowCapacity * 2, minLengthBytes + 64);
			void* newPtr = realloc(const_cast<std::byte*>(originalPtr), newCapacity);
			if (!newPtr)
				throw std::bad_alloc();

			sharedData.m_AutoGrowHandle.release();
			sharedData.m_AutoGrowHandle.reset(static_cast<std::byte*>(newPtr));
			sharedData.m_Base = sharedData.m_AutoGrowHandle.get();
			sharedData.m_AutoGrowCapacity = newCapacity;
			ResetReader(curBit);
		}
	}
	else if ((curPos + length) > EndPosition())
	{
		throw std::out_of_range(strfmt("Writing this much data ({0}:{1}) would overflow the buffer (remaining {2}:{3})",
			length.Bytes(), length.Bits(), Remaining().Bytes(), Remaining().Bits()));
	}
}

void BitIOWriter::WriteSlow(uint64_t raw, uint_fast8_t bits)
{
	const BitPosition writeLen = BitPosition::FromBits(bits);
	auto& sharedData = GetSharedData();

	// Fast append path: when appending at end of an auto-grow buffer, re-seat mh::bit_writer.
	if (sharedData.m_AutoGrowHandle && GetPosition() == EndPosition())
	{
		EnsureCapacity(writeLen);
		if (!m_Writer.has_value())
			AttachWriterAtEnd();

		m_Writer->write(raw, static_cast<unsigned>(bits));
		m_EndPosition = BitPosition::FromBits(m_Writer->position());
		return;
	}

	// Mid-buffer backpatch or fixed-size buffer write: preserve existing bits after cursor.
	Flush();
	EnsureCapacity(writeLen);

	const size_t curBit = m_Reader.position();
	WriteBits(const_cast<std::byte*>(GetBase() + (curBit >> 3)),
		reinterpret_cast<const std::byte*>(&raw),
		writeLen,
		static_cast<uint_fast8_t>(curBit & 7));

	const size_t newBit = curBit + bits;
	const BitPosition newPos = BitPosition::FromBits(newBit);
	if (newPos > m_EndPosition)
		m_EndPosition = newPos;
	ResetReader(newBit);
}

uint_fast8_t BitIOWriter::Write(float data)
{
	return Write(std::bit_cast<uint32_t>(data), 32);
}

uint_fast8_t BitIOWriter::Write(double data)
{
	return Write(std::bit_cast<uint64_t>(data), 64);
}

size_t BitIOWriter::Write(const std::string_view& str, size_t maxChars)
{
	assert(maxChars >= 2);
	size_t charsWritten = std::min(str.size(), maxChars - 1);
	WriteChars(str.data(), charsWritten);

	if (!str.size() || str[str.size() - 1] != '\0')
	{
		Write('\0');
		charsWritten += 1;
	}

	return charsWritten;
}

void BitIOWriter::Write(BitIOReader& reader)
{
	Write(reader, reader.Remaining());
}

void BitIOWriter::Write(BitIOReader& reader, const BitPosition& writeLength)
{
	if (writeLength.IsZero())
		return;

	if ((reader.GetPosition() + writeLength) > reader.EndPosition())
		throw std::out_of_range("BitIOWriter::Write: Attempted to read beyond reader end");

	EnsureCapacity(writeLength);

	// Fast path when both source and destination are byte-aligned.
	if (reader.GetPosition().IsByteAligned() && GetPosition().IsByteAligned() && writeLength.Bytes() > 0)
	{
		Flush();
		const size_t wholeBytes = writeLength.Bytes();
		const size_t dstByte = GetPosition().Bytes();
		const size_t srcByte = reader.GetPosition().Bytes();
		std::memcpy(const_cast<std::byte*>(GetBase() + dstByte),
			reader.GetBase() + srcByte,
			wholeBytes);

		const BitPosition byteDelta = BitPosition::FromBytes(wholeBytes);
		reader.Seek(byteDelta);
		const size_t newBit = static_cast<size_t>((GetPosition() + byteDelta).TotalBits());
		const BitPosition newPos = BitPosition::FromBits(newBit);
		if (newPos > m_EndPosition)
			m_EndPosition = newPos;
		ResetReader(newBit);

		if (const auto remBits = writeLength.Bits())
			Write(reader.ReadInline<uint_fast8_t>(remBits), remBits);
		return;
	}

	// Unaligned stream copy in 64-bit chunks through mh::bit_reader + mh::bit_writer.
	uint64_t remBits = writeLength.TotalBits();
	while (remBits >= 64)
	{
		const uint64_t word = reader.ReadInline<uint64_t>(64);
		Write<uint64_t>(word, 64);
		remBits -= 64;
	}
	if (remBits > 0)
	{
		const auto tailBits = static_cast<uint_fast8_t>(remBits);
		Write<uint64_t>(reader.ReadInline<uint64_t>(tailBits), tailBits);
	}
}

void BitIOWriter::WriteChars(const char* data, size_t chars)
{
	if (chars == 0)
		return;

	const BitPosition length = BitPosition::FromBytes(chars);
	EnsureCapacity(length);

	const BitPosition curPos = GetPosition();
	if (curPos.IsByteAligned())
	{
		Flush();
		std::memcpy(const_cast<std::byte*>(GetBase() + curPos.Bytes()), data, chars);
		const size_t newBit = static_cast<size_t>((curPos + length).TotalBits());
		const BitPosition newPos = BitPosition::FromBits(newBit);
		if (newPos > m_EndPosition)
			m_EndPosition = newPos;
		ResetReader(newBit);
		return;
	}

	auto& sharedData = GetSharedData();
	if (sharedData.m_AutoGrowHandle && curPos == EndPosition())
	{
		if (!m_Writer.has_value())
			AttachWriterAtEnd();
		m_Writer->write_n<8>(reinterpret_cast<const uint8_t*>(data), chars);
		m_EndPosition = BitPosition::FromBits(m_Writer->position());
		return;
	}

	Flush();
	WriteBits(const_cast<std::byte*>(GetBase() + curPos.Bytes()),
		reinterpret_cast<const std::byte*>(data),
		length, curPos.Bits());

	const size_t newBit = static_cast<size_t>((curPos + length).TotalBits());
	const BitPosition newPos = BitPosition::FromBits(newBit);
	if (newPos > m_EndPosition)
		m_EndPosition = newPos;
	ResetReader(newBit);
}

void BitIOWriter::PadToByte()
{
	if (const auto bits = GetPosition().Bits())
		Write<uint8_t>(0, static_cast<uint_fast8_t>(8 - bits));
}

uint_fast8_t BitIOWriter::WriteBitVec(const Vector& vec)
{
	Write(vec.x != 0);
	Write(vec.y != 0);
	Write(vec.z != 0);

	uint_fast8_t retVal = 3;

	if (vec.x != 0)
		retVal += WriteBitCoord(vec.x);
	if (vec.y != 0)
		retVal += WriteBitCoord(vec.y);
	if (vec.z != 0)
		retVal += WriteBitCoord(vec.z);

	return retVal;
}

uint_fast8_t BitIOWriter::WriteBitCoord(float val)
{
	const bool isNeg = std::signbit(val);
	if (isNeg)
		val = -val;

	float intValExact;
	float fractValExact = std::modf(val, &intValExact);

	uint_fast32_t intVal = intValExact - 1;
	uint_fast32_t fractVal = fractValExact / COORD_RESOLUTION;

	Write(intVal != 0);   // integer part flag
	Write(fractVal != 0); // fractional part flag

	uint_fast8_t retVal = 2;

	if (intVal != 0 || fractVal != 0)
	{
		retVal += Write(isNeg);  // Sign

		if (intVal != 0)
			retVal += Write(intVal, COORD_INTEGER_BITS);

		if (fractVal != 0)
			retVal += Write(fractVal, COORD_FRACTIONAL_BITS);
	}

	return retVal;
}

uint_fast8_t BitIOWriter::WriteBitAngle(float angle, uint_fast8_t bitCount)
{
	return Write<uint_fast32_t>(angle / (360.0f / (1 << bitCount)), bitCount);
}

uint_fast8_t BitIOWriter::WriteVarInt(uint_fast32_t value)
{
	uint32_t v = static_cast<uint32_t>(value);
	uint_fast8_t bitsWritten = 0;
	while (v > 0x7Fu)
	{
		bitsWritten += Write<uint8_t>(static_cast<uint8_t>((v & 0x7Fu) | 0x80u), 8);
		v >>= 7;
	}
	bitsWritten += Write<uint8_t>(static_cast<uint8_t>(v & 0x7Fu), 8);
	return bitsWritten;
}