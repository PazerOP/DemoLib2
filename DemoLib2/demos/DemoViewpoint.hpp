#pragma once

#include "BitIO/IStreamElement.hpp"
#include "demos/DemoViewpointFlags.hpp"
#include "misc/Vector.hpp"

class DemoViewpoint final : public IStreamElement
{
public:
	DemoViewpointFlags GetFlags() const { return m_Flags; }
	void SetFlags(DemoViewpointFlags flags) { m_Flags = flags; }
	bool HasFlag(DemoViewpointFlags flag) const { return ::HasFlag(m_Flags, flag); }
	void AddFlag(DemoViewpointFlags flag) { m_Flags |= flag; }
	void RemoveFlag(DemoViewpointFlags flag) { m_Flags &= ~flag; }

	const Vector& GetViewOrigin1() const { return m_ViewOrigin1; }
	void SetViewOrigin1(const Vector& v) { m_ViewOrigin1 = v; }
	const Vector& GetViewAngles1() const { return m_ViewAngles1; }
	void SetViewAngles1(const Vector& v) { m_ViewAngles1 = v; }
	const Vector& GetLocalViewAngles1() const { return m_LocalViewAngles1; }
	void SetLocalViewAngles1(const Vector& v) { m_LocalViewAngles1 = v; }

	const Vector& GetViewOrigin2() const { return m_ViewOrigin2; }
	void SetViewOrigin2(const Vector& v) { m_ViewOrigin2 = v; }
	const Vector& GetViewAngles2() const { return m_ViewAngles2; }
	void SetViewAngles2(const Vector& v) { m_ViewAngles2 = v; }
	const Vector& GetLocalViewAngles2() const { return m_LocalViewAngles2; }
	void SetLocalViewAngles2(const Vector& v) { m_LocalViewAngles2 = v; }

	const Vector& GetViewPos() const { return HasFlag(DemoViewpointFlags::UseOrigin2) ? m_ViewOrigin2 : m_ViewOrigin1; }
	const Vector& GetEffectiveViewAngles() const { return HasFlag(DemoViewpointFlags::UseAngles2) ? m_ViewAngles2 : m_ViewAngles1; }
	const Vector& GetEffectiveLocalViewAngles() const { return HasFlag(DemoViewpointFlags::UseAngles2) ? m_LocalViewAngles2 : m_LocalViewAngles1; }

protected:
	void ReadElementInternal(BitIOReader& reader) override;
	void WriteElementInternal(BitIOWriter& writer) const override;
	IStreamElement* CreateNewInstance() const override { return new DemoViewpoint(); }

private:
	DemoViewpointFlags m_Flags = DemoViewpointFlags::None;

	Vector m_ViewOrigin1{};
	Vector m_ViewAngles1{};
	Vector m_LocalViewAngles1{};

	Vector m_ViewOrigin2{};
	Vector m_ViewAngles2{};
	Vector m_LocalViewAngles2{};
};