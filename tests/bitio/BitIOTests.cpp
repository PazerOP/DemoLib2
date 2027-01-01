#include "BitIO/BitIOCore.hpp"
#include "BitIO/BitIOReader.hpp"
#include "BitIO/BitIOWriter.hpp"
#include "interface/CmdArgs.hpp"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

const BaseCmdArgs& GetBaseCmdArgs()
{
	static const BaseCmdArgs s_Args{};
	return s_Args;
}

namespace
{
	int g_Failures = 0;

	void Check(bool cond, const char* expr, int line, const std::string& detail = {})
	{
		if (!cond)
		{
			++g_Failures;
			std::cerr << "[FAIL] Line " << line << ": " << expr;
			if (!detail.empty())
				std::cerr << " (" << detail << ")";
			std::cerr << "\n";
		}
	}

#define CHECK(expr) Check(static_cast<bool>(expr), #expr, __LINE__)
#define CHECK_MSG(expr, msg) Check(static_cast<bool>(expr), #expr, __LINE__, (msg))

	void TestBitIO()
	{
		std::cout << "Running BitIOTests...\n";

		// BitRange edge cases (0-bit and full-width)
		CHECK(BitRange<uint8_t>(0, 0) == 0);
		CHECK(BitRange<uint32_t>(0, 0) == 0);
		CHECK(BitRange<uint64_t>(0, 0) == 0);
		CHECK(BitRange<uint32_t>(0, 32) == 0xFFFFFFFFu);
		CHECK(BitRange<uint64_t>(0, 64) == 0xFFFFFFFFFFFFFFFFull);
		CHECK(BitRange<uint8_t>(3, 7) == 0x78u);

		// BitIOReader::GetPtr() on a non-zero-offset span
		BitIOWriter writer(true);
		for (uint8_t b = 0; b < 32; ++b)
			writer.Write<uint8_t>(b, 8);
		writer.Seek(BitPosition::Zero(), Seek::Start);
		BitIOReader baseReader = writer.Clone();
		baseReader.SeekBytes(10, Seek::Start);
		BitIOReader span = baseReader.TakeSpan(BitPosition::FromBytes(8));
		const std::byte* spanPtr = span.GetPtr();
		CHECK(static_cast<uint8_t>(spanPtr[0]) == 10);
		CHECK(static_cast<uint8_t>(spanPtr[7]) == 17);

		// ReadString edge lengths (0, 1, 2, 255, 256, 300)
		for (size_t len : { size_t(0), size_t(1), size_t(2), size_t(255), size_t(256), size_t(300) })
		{
			std::string expected(len, 'A');
			for (size_t i = 0; i < len; ++i)
				expected[i] = static_cast<char>('a' + (i % 26));

			BitIOWriter sw(true);
			sw.Write(expected);
			sw.Seek(BitPosition::Zero(), Seek::Start);
			BitIOReader sr = sw.Clone();
			const std::string got = sr.ReadString(len + 1);
			CHECK_MSG(got == expected, "ReadString length=" + std::to_string(len));
		}

		// ReadUVarInt / WriteVarInt across 1..5 byte values
		for (uint32_t v : { 0u, 1u, 127u, 128u, 16383u, 16384u, 2097151u, 268435455u, 0xFFFFFFFFu })
		{
			BitIOWriter vw(true);
			vw.WriteVarInt(v);
			vw.Write<uint8_t>(0x5Au, 8);
			vw.Seek(BitPosition::Zero(), Seek::Start);
			BitIOReader vr = vw.Clone();
			CHECK(vr.PeekUVarInt() == v);
			CHECK(vr.ReadUVarInt() == v);
			CHECK(vr.ReadInline<uint8_t>(8) == 0x5Au);
		}

		// Unaligned WriteChars + EnsureCapacity across > 64KB + PadToByte
		BitIOWriter bigW(true);
		bigW.Write(true);
		std::vector<uint8_t> sevenBytes = { 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77 };
		bigW.WriteChars(reinterpret_cast<const char*>(sevenBytes.data()), sevenBytes.size());
		bigW.Write(3.14159265f);
		bigW.Write(2.718281828459045);
		bigW.PadToByte();
		CHECK(bigW.GetPosition().IsByteAligned());
		for (uint32_t i = 0; i < 20000; ++i)
			bigW.Write<uint32_t>(i * 2654435761u, 32);

		bigW.Seek(BitPosition::Zero(), Seek::Start);
		BitIOReader bigR = bigW.Clone();
		CHECK(bigR.ReadBit() == true);
		uint8_t readSeven[7]{};
		bigR.ReadArray(readSeven, 7);
		CHECK(std::memcmp(readSeven, sevenBytes.data(), 7) == 0);
		CHECK(std::abs(bigR.ReadInline<float>() - 3.14159265f) < 1e-6f);
		CHECK(std::abs(bigR.ReadInline<double>() - 2.718281828459045) < 1e-12);
		bigR.SeekBits(7);
		CHECK(bigR.GetPosition().IsByteAligned());
		bool allSeqOk = true;
		for (uint32_t i = 0; i < 20000; ++i)
		{
			if (bigR.ReadInline<uint32_t>(32) != i * 2654435761u)
			{
				allSeqOk = false;
				break;
			}
		}
		CHECK(allSeqOk);

		// Exhaustive 1..64-bit widths at all sub-byte offsets (0..7)
		for (uint_fast8_t lead = 0; lead < 8; ++lead)
		{
			BitIOWriter aw(true);
			if (lead > 0)
				aw.Write<uint8_t>(static_cast<uint8_t>((1u << lead) - 1u), lead);

			for (uint_fast8_t bits = 1; bits <= 64; ++bits)
			{
				const uint64_t val = (0xA55A123456789ABCull ^ (static_cast<uint64_t>(bits) * 0x0101010101010101ull))
					& BitRange<uint64_t>(0, bits);
				aw.Write<uint64_t>(val, bits);
			}

			// Copy and move an unflushed writer before reading back
			BitIOWriter copyW = aw;
			BitIOWriter movedW = std::move(copyW);
			movedW.Seek(BitPosition::Zero(), Seek::Start);
			BitIOReader ar = movedW.Clone();
			if (lead > 0)
				CHECK(ar.ReadInline<uint8_t>(lead) == static_cast<uint8_t>((1u << lead) - 1u));

			for (uint_fast8_t bits = 1; bits <= 64; ++bits)
			{
				const uint64_t expected = (0xA55A123456789ABCull ^ (static_cast<uint64_t>(bits) * 0x0101010101010101ull))
					& BitRange<uint64_t>(0, bits);
				CHECK(ar.ReadInline<uint64_t>(bits) == expected);
			}
			CHECK(ar.IsAtEnd());
		}

		// Sub-byte span bounds enforcement
		{
			BitIOWriter spw(true);
			spw.Write<uint16_t>(0xABCDu, 16);
			spw.Seek(BitPosition::Zero(), Seek::Start);
			BitIOReader full = spw.Clone();
			full.SeekBits(3);
			BitIOReader sub = full.TakeSpan(BitPosition::FromBits(7));
			CHECK(sub.ReadInline<uint8_t>(7) == ((0xABCDu >> 3) & 0x7Fu));
			CHECK(sub.IsAtEnd());
			bool threw = false;
			try
			{
				(void)sub.ReadBit();
			}
			catch (const std::out_of_range&)
			{
				threw = true;
			}
			CHECK(threw);
		}

		// Mid-buffer backpatching (byte-aligned uint32 + unaligned 5-bit overwrite)
		{
			BitIOWriter pw(true);
			pw.Write<uint32_t>(0u, 32);
			pw.Write<uint8_t>(0b101u, 3);
			const BitPosition patchBitPos = pw.GetPosition();
			pw.Write<uint8_t>(0b00000u, 5);
			pw.Write<uint16_t>(0xBEEFu, 16);
			const BitPosition endPos = pw.GetPosition();

			pw.Seek(BitPosition::Zero(), Seek::Set);
			pw.Write<uint32_t>(0x12345678u, 32);
			pw.Seek(patchBitPos, Seek::Set);
			pw.Write<uint8_t>(0b11010u, 5);
			pw.Seek(endPos, Seek::Set);
			pw.Write<uint8_t>(0x42u, 8);

			pw.Seek(BitPosition::Zero(), Seek::Start);
			CHECK(pw.ReadInline<uint32_t>(32) == 0x12345678u);
			CHECK(pw.ReadInline<uint8_t>(3) == 0b101u);
			CHECK(pw.ReadInline<uint8_t>(5) == 0b11010u);
			CHECK(pw.ReadInline<uint16_t>(16) == 0xBEEFu);
			CHECK(pw.ReadInline<uint8_t>(8) == 0x42u);
			CHECK(pw.IsAtEnd());
		}

		// Unaligned 64-bit chunked BitIOWriter::Write(BitIOReader&, len) copy
		{
			BitIOWriter srcW(true);
			srcW.Write<uint8_t>(0b101u, 3);
			std::vector<uint8_t> payload(137);
			for (size_t i = 0; i < payload.size(); ++i)
				payload[i] = static_cast<uint8_t>((i * 37 + 13) & 0xFF);
			srcW.WriteChars(reinterpret_cast<const char*>(payload.data()), payload.size());
			srcW.Write<uint8_t>(0b11011u, 5);
			srcW.Seek(BitPosition::FromBits(3), Seek::Start);

			BitIOWriter dstW(true);
			dstW.Write<uint8_t>(0b1101u, 4);
			dstW.Write(srcW, BitPosition::FromBits(payload.size() * 8 + 5));
			dstW.Seek(BitPosition::Zero(), Seek::Start);

			CHECK(dstW.ReadInline<uint8_t>(4) == 0b1101u);
			std::vector<uint8_t> got(payload.size());
			dstW.ReadArray(got.data(), got.size());
			CHECK(got == payload);
			CHECK(dstW.ReadInline<uint8_t>(5) == 0b11011u);
			CHECK(dstW.IsAtEnd());
		}

		// Unaligned ReadString
		{
			BitIOWriter usw(true);
			usw.Write<uint8_t>(0b101u, 3);
			usw.Write(std::string_view("hello_unaligned_string"));
			usw.Seek(BitPosition::Zero(), Seek::Start);
			CHECK(usw.ReadInline<uint8_t>(3) == 0b101u);
			CHECK(usw.ReadString() == "hello_unaligned_string");
		}
	}
}

int main()
{
	try
	{
		TestBitIO();
	}
	catch (const std::exception& ex)
	{
		std::cerr << "[EXCEPTION] " << ex.what() << "\n";
		return 1;
	}

	if (g_Failures == 0)
	{
		std::cout << "All BitIO tests PASSED!\n";
		return 0;
	}

	std::cerr << g_Failures << " test check(s) FAILED!\n";
	return 1;
}
