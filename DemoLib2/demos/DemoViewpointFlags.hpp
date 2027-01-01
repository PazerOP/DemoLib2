#pragma once

#include <cstdint>

enum class DemoViewpointFlags : int32_t
{
	None = 0,
	UseOrigin2 = (1 << 0),
	UseAngles2 = (1 << 1),
	NoInterp = (1 << 2),
};

inline constexpr DemoViewpointFlags operator|(DemoViewpointFlags a, DemoViewpointFlags b)
{
	return static_cast<DemoViewpointFlags>(static_cast<int32_t>(a) | static_cast<int32_t>(b));
}

inline constexpr DemoViewpointFlags operator&(DemoViewpointFlags a, DemoViewpointFlags b)
{
	return static_cast<DemoViewpointFlags>(static_cast<int32_t>(a) & static_cast<int32_t>(b));
}

inline constexpr DemoViewpointFlags operator~(DemoViewpointFlags a)
{
	return static_cast<DemoViewpointFlags>(~static_cast<int32_t>(a));
}

inline constexpr DemoViewpointFlags& operator|=(DemoViewpointFlags& a, DemoViewpointFlags b)
{
	a = a | b;
	return a;
}

inline constexpr DemoViewpointFlags& operator&=(DemoViewpointFlags& a, DemoViewpointFlags b)
{
	a = a & b;
	return a;
}

inline constexpr bool HasFlag(DemoViewpointFlags value, DemoViewpointFlags flag)
{
	return (static_cast<int32_t>(value) & static_cast<int32_t>(flag)) != 0;
}