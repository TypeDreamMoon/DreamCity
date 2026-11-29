// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

// The trodden ground's rules in C++ (DreamCityTrailsRules.ush, the plugin's Shaders/Shared): the same file the compute shader
// and the materials include, read here with what HLSL's intrinsics are, in floats, inside a namespace of its own -- so the
// CPU's twin works the map out by the very lines the GPU draws it by.
namespace DreamCityTrailsRules
{
#define DCT_INLINE inline
#define DCT_INOUT(Type) Type&
	using uint = uint32;
	inline float saturate(const float Value) { return FMath::Clamp(Value, 0.0f, 1.0f); }
	inline float max(const float A, const float B) { return A > B ? A : B; }
	inline float min(const float A, const float B) { return A < B ? A : B; }
	inline float sqrt(const float Value) { return FMath::Sqrt(Value); }
	inline float sin(const float Value) { return FMath::Sin(Value); }
	inline float floor(const float Value) { return FMath::FloorToFloat(Value); }
#include "DreamCityTrailsRules.ush"
#undef DCT_INLINE
#undef DCT_INOUT
}
