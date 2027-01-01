#include "BitIOCore.hpp"

#include "BitIO/BitPosition.hpp"
#include "misc/Util.hpp"

#include <algorithm>
#include <cassert>
#include <cstring>
#include <stdexcept>

// #define EXTRA_DEBUG 1


void BitIOCore::WriteBits(std::byte* outBuffer, const std::byte* inData, const BitPosition& dataLength, uint_fast8_t writeBitOffset)
{
	if (writeBitOffset >= 8)
		throw std::invalid_argument("writeBitOffset must be in the range [0, 7]");

	if (dataLength.IsZero())
		return;

	const auto wholeBytes = dataLength.Bytes();

	if (writeBitOffset == 0)
	{
		// memcpy is likely to be more optimized than anything I could write
		if (wholeBytes > 0)
			std::memcpy(outBuffer, inData, wholeBytes);

		// Write the remaining bits
		if (dataLength.Bits())
		{
			const uint8_t read = static_cast<uint8_t>(inData[wholeBytes]);
			uint8_t target = static_cast<uint8_t>(outBuffer[wholeBytes]);

			const uint8_t mask = BitRange<uint8_t>(0, dataLength.Bits());
			target = static_cast<uint8_t>((target & ~mask) | (read & mask));
			outBuffer[wholeBytes] = static_cast<std::byte>(target);
		}
	}
	else
	{
		const uint8_t lowMask = static_cast<uint8_t>(0xFFu << writeBitOffset);
		const uint8_t highMask = static_cast<uint8_t>(~lowMask);
		const uint_fast8_t invShift = 8 - writeBitOffset;

		for (size_t i = 0; i < wholeBytes; i++)
		{
			const uint8_t src = static_cast<uint8_t>(inData[i]);
			uint8_t dst0 = static_cast<uint8_t>(outBuffer[i]);
			uint8_t dst1 = static_cast<uint8_t>(outBuffer[i + 1]);

			dst0 = static_cast<uint8_t>((dst0 & highMask) | ((src << writeBitOffset) & lowMask));
			dst1 = static_cast<uint8_t>((dst1 & lowMask) | (src >> invShift));

			outBuffer[i] = static_cast<std::byte>(dst0);
			outBuffer[i + 1] = static_cast<std::byte>(dst1);
		}

		if (const uint_fast8_t remBits = dataLength.Bits(); remBits > 0)
		{
			const uint8_t src = static_cast<uint8_t>(inData[wholeBytes]) & BitRange<uint8_t>(0, remBits);
			const uint_fast8_t firstBits = std::min<uint_fast8_t>(remBits, 8 - writeBitOffset);
			const uint8_t firstMask = static_cast<uint8_t>(BitRange<uint8_t>(0, firstBits) << writeBitOffset);

			uint8_t dst0 = static_cast<uint8_t>(outBuffer[wholeBytes]);
			dst0 = static_cast<uint8_t>((dst0 & ~firstMask) | ((src << writeBitOffset) & firstMask));
			outBuffer[wholeBytes] = static_cast<std::byte>(dst0);

			if (remBits > firstBits)
			{
				const uint_fast8_t secondBits = remBits - firstBits;
				const uint8_t secondMask = BitRange<uint8_t>(0, secondBits);
				uint8_t dst1 = static_cast<uint8_t>(outBuffer[wholeBytes + 1]);
				dst1 = static_cast<uint8_t>((dst1 & ~secondMask) | ((src >> firstBits) & secondMask));
				outBuffer[wholeBytes + 1] = static_cast<std::byte>(dst1);
			}
		}
	}
}