#pragma once
#include "BitIOCore.hpp"
#include "BitPosition.hpp"
#include "misc/Vector.hpp"

#include <mh/data/bit_stream.hpp>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>

enum class Seek : uint_fast8_t
{
	// Sets the absolute position. GetPosition() should return the same value you passed into Seek().
	Set = SEEK_SET,
	Cur = SEEK_CUR,
	End = SEEK_END,

	// Seeks from the StartPosition(). GetPosition() should return StartPosition() after a call to Seek(0).
	Start,
};
static_assert(Seek::Start != Seek::Set && Seek::Start != Seek::Cur && Seek::Start != Seek::End);

// Only stores information related to position and backing storage ownership.
class BitIOBase : protected BitIOCore
{
public:
	BitIOBase(const std::shared_ptr<const std::byte[]>& baseHandle);

	__forceinline BitPosition GetPosition() const noexcept { return BitPosition::FromBits(m_Reader.position()); }
	__forceinline BitPosition GetLocalPosition() const { return GetPosition() - m_StartPosition; }
	__forceinline BitPosition StartPosition() const noexcept { return m_StartPosition; }
	__forceinline BitPosition EndPosition() const noexcept { return m_EndPosition; }
	__forceinline bool IsAtEnd() const noexcept { return m_Reader.position() == static_cast<size_t>(m_EndPosition.TotalBits()); }
	__forceinline bool HasData() const noexcept { return m_SharedData && m_SharedData->m_Base != nullptr; }

	__forceinline BitPosition Length() const { return m_EndPosition - m_StartPosition; }
	__forceinline BitPosition Remaining() const { return m_EndPosition - GetPosition(); }

	void Seek(const BitPosition& offset, ::Seek seekMode = ::Seek::Cur, bool backwards = false);
	void SeekBits(intmax_t offset, ::Seek seekMode = Seek::Cur);
	void SeekBytes(intmax_t offset, ::Seek seekMode = Seek::Cur);

protected:
	friend class BitIOWriter;

	const std::byte* GetBase() const noexcept { return m_SharedData ? m_SharedData->m_Base : nullptr; }

	void ResetReader(size_t posBit) const noexcept
	{
		const std::byte* base = GetBase();
		const size_t totalBytes = base ? m_EndPosition.TotalBytes() : 0;
		m_Reader = mh::bit_reader(base, totalBytes);
		if (posBit > 0)
			m_Reader.seek(posBit);
	}

	static void ArrayDeleter(const std::byte* p) { delete[] p; }
	static void PointerDeleter(const std::byte* p) { delete p; }
	static void PointerFree(const std::byte* p) { free(const_cast<std::byte*>(p)); }

	BitPosition m_StartPosition;
	BitPosition m_EndPosition;
	mutable mh::bit_reader m_Reader;

	template<class T> struct pointer_free
	{
		constexpr pointer_free() noexcept = default;
		void operator()(T* ptr) const { free((void*)ptr); }
	};

	struct SharedData
	{
		SharedData() : m_AutoGrowHandle(nullptr, pointer_free<const std::byte>())
		{
			m_Base = nullptr;
			m_AutoGrowCapacity = 0;
		}

		// Debatably faster access. Code that updates m_MemoryHandle or m_AutoGrowHandle
		// is expected to also update m_Base.
		const std::byte* m_Base;

		std::shared_ptr<const std::byte> m_MemoryHandle;
		std::unique_ptr<const std::byte, pointer_free<const std::byte>> m_AutoGrowHandle;
		size_t m_AutoGrowCapacity;
	};
	SharedData& GetSharedData() { return *m_SharedData; }
	const SharedData& GetSharedData() const { return *m_SharedData; }

	std::shared_ptr<SharedData> m_SharedData;
};