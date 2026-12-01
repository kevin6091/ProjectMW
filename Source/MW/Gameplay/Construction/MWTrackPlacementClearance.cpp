#include "Gameplay/Construction/MWTrackPlacementClearance.h"
#include "Gameplay/Construction/MWTrackCourseOverlap.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Gameplay/Track/MWTrackRuntimeSubsystem.h"

void MWTrackPlacementClearance::AddCorners(const FBox& Box, const FTransform& Local, TArray<FVector>& OutPoints)
{
	if (!Box.IsValid)
	{
		return;
	}
	for (const double X : {Box.Min.X, Box.Max.X})
	{
		for (const double Y : {Box.Min.Y, Box.Max.Y})
		{
			for (const double Z : {Box.Min.Z, Box.Max.Z})
			{
				OutPoints.Add(Local.TransformPosition(FVector(X, Y, Z)));
			}
		}
	}
}

TArray<FVector> MWTrackPlacementClearance::ReadLocalPoints(const AActor& Track, TConstArrayView<FTransform> Ports)
{
	TArray<FVector> Points;
	for (const FTransform& Port : Ports)
	{
		Points.Add(Port.GetLocation());
	}

	const auto* Runtime = Track.GetWorld()->GetSubsystem<UMWTrackRuntimeSubsystem>();
	const auto* Definition = Runtime ? Runtime->FindTrackDefinition(TSoftClassPtr<AActor>(Track.GetClass())) : nullptr;
	if (Definition)
	{
		// 피벗과 장식 바운드는 실제 도로 높이를 나타내지 않으므로 카탈로그의 블로킹 형상을 읽는다.
		for (const FMWTrackShapeData& Shape : Definition->Shapes)
		{
			if (Shape.Trigger != EMWTrackTrigger::None)
			{
				continue;
			}
			if (Shape.Shape == EMWTrackShape::Mesh)
			{
				if (Shape.Mesh)
				{
					AddCorners(Shape.Mesh->GetBounds().GetBox(), Shape.Local, Points);
				}
			}
			else
			{
				FVector Extent = Shape.Extent;
				if (Shape.Shape == EMWTrackShape::Sphere)
				{
					Extent = FVector(Extent.X);
				}
				else if (Shape.Shape == EMWTrackShape::Capsule)
				{
					Extent.Y = Extent.X;
				}
				AddCorners(FBox(-Extent, Extent), Shape.Local, Points);
			}
		}
	}
	else
	{
		// 구형 BP와 종료 캡은 카탈로그가 없을 수 있다. 트리거·장식은 제외하고 등록 전에 원래 충돌을 읽는다.
		for (const UPrimitiveComponent* Part : TInlineComponentArray<UPrimitiveComponent*>(&Track))
		{
			if (Part->IsQueryCollisionEnabled() && Part->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block)
			{
				const FTransform Local = Part->GetComponentTransform().GetRelativeTransform(Track.GetActorTransform());
				AddCorners(Part->CalcBounds(FTransform::Identity).GetBox(), Local, Points);
			}
		}
	}
	return Points;
}

bool MWTrackPlacementClearance::FitsFloor(TConstArrayView<FVector> LocalPoints, const FTransform& Transform, double FloorZ)
{
	if (!FMath::IsFinite(FloorZ) || Transform.ContainsNaN())
	{
		return false;
	}
	for (const FVector& Point : LocalPoints)
	{
		// 정확히 닿는 접합부에서 좌표 계산 오차만 허용한다.
		const double Z = Transform.TransformPosition(Point).Z;
		if (!FMath::IsFinite(Z) || (Z < FloorZ && !FMath::IsNearlyEqual(Z, FloorZ)))
		{
			return false;
		}
	}
	return !LocalPoints.IsEmpty();
}

bool MWTrackPlacementClearance::FitsWithFinish(TConstArrayView<FVector> LocalPoints, const FMWTrackPlacementGround& Ground,
	const FTransform& Transform, const FTransform& FreePort)
{
	// 다음 참가자가 이탈해도 이 끝에 결승 조각을 안전하게 연결할 수 있어야 한다.
	return FitsFloor(LocalPoints, Transform, Ground.FloorZ)
		&& FitsFloor(Ground.FinishLocalPoints, MWTrackSnap::AlignPorts(Ground.FinishPort, FreePort * Transform), Ground.FloorZ);
}

bool MWTrackPlacementClearance::FitsEitherPort(TConstArrayView<FVector> LocalPoints, const FMWTrackPlacementGround& Ground,
	const FMWTrackPortFrames& Ports, const FTransform& OpenEnd)
{
	return FitsWithFinish(LocalPoints, Ground, MWTrackSnap::AlignPorts(Ports[0], OpenEnd), Ports[1])
		|| FitsWithFinish(LocalPoints, Ground, MWTrackSnap::AlignPorts(Ports[1], OpenEnd), Ports[0]);
}

EMWTrackPlacementResult MWTrackPlacementClearance::CheckFinish(const UWorld& World, const FMWTrackPlacementGround& Ground,
	const FMWOpenTrackEnd& Tail, TConstArrayView<FMWPlacedTrack> Course, FTransform& OutPose,
	const FMWPlacedTrack* PendingTail)
{
	OutPose = MWTrackSnap::AlignPorts(Ground.FinishPort, Tail.WorldFrame);
	if (!FitsFloor(Ground.FinishLocalPoints, OutPose, Ground.FloorZ))
	{
		return EMWTrackPlacementResult::BelowPlacementFloor;
	}
	return MWTrackCourseOverlap::Intersects(World, Ground.FinishTrackClass, OutPose, Course, Tail, PendingTail)
		? EMWTrackPlacementResult::CourseOverlap : EMWTrackPlacementResult::Accepted;
}

EMWTrackPlacementResult MWTrackPlacementClearance::CheckPort(const AActor& Track, TConstArrayView<FVector> LocalPoints,
	const FMWTrackPortFrames& Ports, const FMWTrackPlacementSession& Session, int32 SourcePort,
	FMWTrackPlacementFitCache* PreviewCache)
{
	if ((SourcePort != 0 && SourcePort != 1) || Session.OpenEnds.Num() != 1)
	{
		return EMWTrackPlacementResult::NotSnapped;
	}
	if (!PreviewCache)
	{
		return CheckPose(Track, LocalPoints, Ports, Session, Session.OpenEnds[0], Session.PlacedTracks, SourcePort);
	}
	if (PreviewCache->CourseRevision != Session.CourseRevision)
	{
		*PreviewCache = {};
		PreviewCache->CourseRevision = Session.CourseRevision;
	}
	auto& Result = PreviewCache->ByPort[SourcePort];
	if (!Result.IsSet())
	{
		// 한 코스 리비전에서 같은 포트의 정렬 좌표는 포인터를 움직여도 일정하다.
		Result = CheckPose(Track, LocalPoints, Ports, Session, Session.OpenEnds[0], Session.PlacedTracks, SourcePort);
	}
	return Result.GetValue();
}

bool MWTrackPlacementClearance::FitsEitherCoursePort(const AActor& Track, TConstArrayView<FVector> LocalPoints,
	const FMWTrackPortFrames& Ports, const FMWTrackPlacementSession& Session, const FMWOpenTrackEnd& End,
	TConstArrayView<FMWPlacedTrack> Course)
{
	return CheckPose(Track, LocalPoints, Ports, Session, End, Course, 0) == EMWTrackPlacementResult::Accepted
		|| CheckPose(Track, LocalPoints, Ports, Session, End, Course, 1) == EMWTrackPlacementResult::Accepted;
}

EMWTrackPlacementResult MWTrackPlacementClearance::CheckPose(const AActor& Track, TConstArrayView<FVector> LocalPoints,
	const FMWTrackPortFrames& Ports, const FMWTrackPlacementSession& Session, const FMWOpenTrackEnd& End,
	TConstArrayView<FMWPlacedTrack> Course, int32 SourcePort)
{
	const FTransform Pose = MWTrackSnap::AlignPorts(Ports[SourcePort], End.WorldFrame);
	if (!FitsFloor(LocalPoints, Pose, Session.Ground.FloorZ))
	{
		return EMWTrackPlacementResult::BelowPlacementFloor;
	}
	const TSoftClassPtr<AActor> TrackClass(Track.GetClass());
	if (MWTrackCourseOverlap::Intersects(*Track.GetWorld(), TrackClass, Pose, Course, End))
	{
		return EMWTrackPlacementResult::CourseOverlap;
	}
	// 아직 공개되지 않은 조각도 결승선과 검사하되, 바로 이어지는 접합부만 허용한다.
	const FMWPlacedTrack PendingTail{.PieceId = Course.Num() + 1, .WorldTransform = Pose, .TrackClass = TrackClass};
	const int32 FreePort = 1 - SourcePort;
	const FMWOpenTrackEnd Tail{{PendingTail.PieceId, FreePort}, Ports[FreePort] * Pose};
	FTransform FinishPose;
	return CheckFinish(*Track.GetWorld(), Session.Ground, Tail, Course, FinishPose, &PendingTail);
}
