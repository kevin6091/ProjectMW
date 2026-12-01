#pragma once

#include "Gameplay/Construction/MWTrackSnap.h"

struct FMWTrackPlacementFitCache
{
	int32 CourseRevision = INDEX_NONE;
	TOptional<EMWTrackPlacementResult> ByPort[2];
};

class MWTrackPlacementClearance
{
public:
	static TArray<FVector> ReadLocalPoints(const AActor& Track, TConstArrayView<FTransform> Ports);
	static bool FitsFloor(TConstArrayView<FVector> LocalPoints, const FTransform& Transform, double FloorZ);
	static bool FitsWithFinish(TConstArrayView<FVector> LocalPoints, const FMWTrackPlacementGround& Ground,
		const FTransform& Transform, const FTransform& FreePort);
	static bool FitsEitherPort(TConstArrayView<FVector> LocalPoints, const FMWTrackPlacementGround& Ground,
		const FMWTrackPortFrames& Ports, const FTransform& OpenEnd);
	static EMWTrackPlacementResult CheckFinish(const UWorld& World, const FMWTrackPlacementGround& Ground,
		const FMWOpenTrackEnd& Tail, TConstArrayView<FMWPlacedTrack> Course, FTransform& OutPose,
		const FMWPlacedTrack* PendingTail = nullptr);
	static EMWTrackPlacementResult CheckPort(const AActor& Track, TConstArrayView<FVector> LocalPoints,
		const FMWTrackPortFrames& Ports, const FMWTrackPlacementSession& Session, int32 SourcePort,
		FMWTrackPlacementFitCache* PreviewCache = nullptr);
	static bool FitsEitherCoursePort(const AActor& Track, TConstArrayView<FVector> LocalPoints,
		const FMWTrackPortFrames& Ports, const FMWTrackPlacementSession& Session, const FMWOpenTrackEnd& End,
		TConstArrayView<FMWPlacedTrack> Course);

private:
	static EMWTrackPlacementResult CheckPose(const AActor& Track, TConstArrayView<FVector> LocalPoints,
		const FMWTrackPortFrames& Ports, const FMWTrackPlacementSession& Session, const FMWOpenTrackEnd& End,
		TConstArrayView<FMWPlacedTrack> Course, int32 SourcePort);
	static void AddCorners(const FBox& Box, const FTransform& Local, TArray<FVector>& OutPoints);
};
