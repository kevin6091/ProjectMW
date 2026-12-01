#pragma once

#include "Gameplay/Construction/MWTrackPlacementTypes.h"

class UWorld;

namespace MWTrackCourseOverlap
{
	bool Intersects(const UWorld& World, const TSoftClassPtr<AActor>& TrackClass, const FTransform& Pose,
		TConstArrayView<FMWPlacedTrack> PlacedTracks, const FMWOpenTrackEnd& End,
		const FMWPlacedTrack* PendingTail = nullptr);
}
