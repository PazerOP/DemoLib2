#pragma once

#include "misc/Util.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <ostream>
#include <stdexcept>
#include <type_traits>

class BitPosition
{
public:
	__forceinline constexpr BitPosition() noexcept : m_TotalBits(0) { }
	constexpr BitPosition(size_t bytes, uint_fast8_t bits) noexcept;
	constexpr BitPosition(const BitPosition& other) noexcept = default;
	constexpr BitPosition& operator=(const BitPosition& other) noexcept = default;

	constexpr bool operator==(const BitPosition& other) const noexcept { return m_TotalBits == other.m_TotalBits; }
	constexpr bool operator!=(const BitPosition& other) const noexcept { return m_TotalBits != other.m_TotalBits; }
	constexpr bool operator>(const BitPosition& other) const noexcept { return m_TotalBits > other.m_TotalBits; }
	constexpr bool operator>=(const BitPosition& other) const noexcept { return m_TotalBits >= other.m_TotalBits; }
	constexpr bool operator<(const BitPosition& other) const noexcept { return m_TotalBits < other.m_TotalBits; }
	constexpr bool operator<=(const BitPosition& other) const noexcept { return m_TotalBits <= other.m_TotalBits; }

	__forceinline constexpr BitPosition operator+(const BitPosition& other) const noexcept
	{
		return FromBits(m_TotalBits + other.m_TotalBits);
	}
	__forceinline constexpr BitPosition& operator+=(const BitPosition& other) noexcept
	{
		m_TotalBits += other.m_TotalBits;
		return *this;
	}
	__forceinline BitPosition operator-(const BitPosition& other) const
	{
		BitPosition retVal(*this);
		retVal -= other;
		return retVal;
	}
	__forceinline BitPosition& operator-=(const BitPosition& other)
	{
		if (other.m_TotalBits > m_TotalBits) [[unlikely]]
			throw std::domain_error("Negative BitPositions are not supported");

		m_TotalBits -= other.m_TotalBits;
		return *this;
	}
	template<class T> __forceinline constexpr BitPosition operator*(T scalar) const noexcept
	{
		return FromBits(m_TotalBits * static_cast<uint64_t>(scalar));
	}
	template<class T> __forceinline constexpr BitPosition& operator*=(T scalar) noexcept
	{
		m_TotalBits *= static_cast<uint64_t>(scalar);
		return *this;
	}

	__forceinline constexpr bool operator!() const noexcept { return m_TotalBits == 0; }

	static __forceinline constexpr BitPosition Zero() noexcept { return BitPosition(); }

	template<typename T, typename = std::enable_if_t<std::is_integral_v<T>>>
	static __forceinline constexpr BitPosition FromBits(T bits) noexcept
	{
		BitPosition p;
		p.m_TotalBits = static_cast<uint64_t>(bits);
		return p;
	}

	static __forceinline constexpr BitPosition FromBytes(size_t bytes) noexcept
	{
		BitPosition p;
		p.m_TotalBits = static_cast<uint64_t>(bytes) << 3;
		return p;
	}

	__forceinline constexpr uintmax_t TotalBits() const noexcept { return m_TotalBits; }
	__forceinline constexpr size_t TotalBytes() const noexcept { return static_cast<size_t>((m_TotalBits + 7) >> 3); }
	__forceinline constexpr uint_fast8_t Bits() const noexcept { return static_cast<uint_fast8_t>(m_TotalBits & 7); }
	__forceinline constexpr size_t Bytes() const noexcept { return static_cast<size_t>(m_TotalBits >> 3); }

	__forceinline constexpr bool IsZero() const noexcept { return m_TotalBits == 0; }
	__forceinline constexpr bool IsByteAligned() const noexcept { return (m_TotalBits & 7) == 0; }

private:
	BitPosition DebugSubtract(const BitPosition& other) const;

	uint64_t m_TotalBits;
};

__forceinline constexpr BitPosition::BitPosition(size_t bytes, uint_fast8_t bits) noexcept :
	m_TotalBits((static_cast<uint64_t>(bytes) << 3) + bits)
{
	assert(bits <= 7); // bits must be in the range [0, 7]
}

inline std::ostream& operator<<(std::ostream& str, const BitPosition& bp)
{
	return str << bp.Bytes() << ':' << +bp.Bits();
}