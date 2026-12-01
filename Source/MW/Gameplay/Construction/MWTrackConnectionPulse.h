#pragma once

#include "Containers/ArrayView.h"
#include "Math/UnrealMathUtility.h"

namespace MWTrackConnectionPulse
{
	// 접합 후 첫 확대, 절반 크기의 되튐, 세 번째 반동 순으로 잦아든다.
	inline double Evaluate(double Progress, TConstArrayView<double> Keys)
	{
		if (Keys.Num() < 2) return 0.0;
		const double Position = FMath::Clamp(Progress, 0.0, 1.0) * (Keys.Num() - 1);
		const int32 Segment = FMath::Min(FMath::FloorToInt(Position), Keys.Num() - 2);
		return FMath::Lerp(Keys[Segment], Keys[Segment + 1], FMath::SmoothStep(0.0, 1.0, Position - Segment));
	}
}
