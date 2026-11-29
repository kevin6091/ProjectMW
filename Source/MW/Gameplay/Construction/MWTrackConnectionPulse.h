#pragma once

#include "Math/UnrealMathUtility.h"

namespace MWTrackConnectionPulse
{
	// 접합 후 첫 확대, 절반 크기의 되튐, 세 번째 반동 순으로 잦아든다.
	inline double Evaluate(double Progress)
	{
		constexpr double Keys[] = {0.0, 1.0, 0.0, -0.5, 0.0, 1.0 / 3.0, 0.0};
		const double Position = FMath::Clamp(Progress, 0.0, 1.0) * (UE_ARRAY_COUNT(Keys) - 1);
		const int32 Segment = FMath::Min(FMath::FloorToInt(Position), static_cast<int32>(UE_ARRAY_COUNT(Keys)) - 2);
		return FMath::Lerp(Keys[Segment], Keys[Segment + 1], FMath::SmoothStep(0.0, 1.0, Position - Segment));
	}
}
