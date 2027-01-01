#include "BitIO/BitIOReader.hpp"
#include "misc/Util.hpp"
#include "net/data/SourceConstants.hpp"

#include <algorithm>
#include <cassert>
#include <cinttypes>
#include <cstring>
#include <stdexcept>

BitIOBase::BitIOBase(const std::shared_ptr<const std::byte[]>& baseHandle)
{
	m_SharedData = std::make_shared<SharedData>();
	if (baseHandle)
	{
		m_SharedData->m_MemoryHandle = std::shared_ptr<const std::byte>(baseHandle, baseHandle.get());
		m_SharedData->m_Base = m_SharedData->m_MemoryHandle.get();
	}
}

void BitIOBase::Seek(const BitPosition& offset, ::Seek seekDir, bool backwards)
{
	BitPosition newPos = GetPosition();

	switch (seekDir)
	{
		case Seek::Set:
			if (backwards)
				throw std::invalid_argument("backwards mode not valid for Seek::Set");
			if (offset < StartPosition())
				throw std::invalid_argument("Attempted to seek beyond the start");
			if (offset > EndPosition())
				throw std::invalid_argument("Attempted to seek beyond the end");

			newPos = offset;
			break;

		case Seek::Cur:
			if (backwards)
			{
				newPos = newPos - offset;
				if (newPos < StartPosition())
					throw std::invalid_argument("Attempted to seek beyond the start");
			}
			else
			{
				newPos = newPos + offset;
				if (newPos > EndPosition())
					throw std::invalid_argument("Attempted to seek beyond the end");
			}
			break;

		case Seek::End:
			if (backwards)
				throw std::invalid_argument("backwards mode not valid for Seek::End");

			newPos = EndPosition() - offset;
			if (newPos < StartPosition())
				throw std::invalid_argument("Attempted to seek beyond the start");
			break;

		case Seek::Start:
			if (backwards)
				throw std::invalid_argument("backwards mode not valid for Seek::Start");

			newPos = StartPosition() + offset;
			if (newPos > EndPosition())
				throw std::invalid_argument("Attempted to seek beyond the end");
			break;

		default:
			throw std::invalid_argument("seekDir was not Seek::Set, Seek::Cur, Seek::End, or Seek::Start.");
	}

	m_Reader.seek(static_cast<size_t>(newPos.TotalBits()));
}

void BitIOBase::SeekBits(intmax_t offset, ::Seek seekDir)
{
	if (offset < 0)
		Seek(BitPosition::FromBits(-offset), seekDir, true);
	else
		Seek(BitPosition::FromBits(offset), seekDir, false);
}

void BitIOBase::SeekBytes(intmax_t offset, ::Seek seekDir)
{
	if (offset < 0)
		Seek(BitPosition::FromBytes(-offset), seekDir, true);
	else
		Seek(BitPosition::FromBytes(offset), seekDir, false);
}