#include "BitPosition.hpp"

BitPosition BitPosition::DebugSubtract(const BitPosition& other) const
{
	if (other > *this)
		throw std::domain_error("Negative BitPositions are not supported");

	return FromBits(m_TotalBits - other.m_TotalBits);
}