#include "Gameplay/Items/MWCoursePickupComponent.h"

#include "CollisionShape.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/PlayerStart.h"
#include "Gameplay/Construction/MWTrackSnap.h"
#include "Gameplay/Items/MWCoursePickupSettings.h"
#include "Gameplay/Items/MWPickupBox.h"
#include "Gameplay/Track/MWTrackRuntimeComponent.h"
#include "Gameplay/Track/MWTrackRuntimeSubsystem.h"
#include "Gameplay/Vehicle/MWVehicleMovementComponent.h"
#include "LogChannel.h"

bool UMWCoursePickupComponent::HasStationaryRoad(const FMWPlacedTrack& Track, const UMWTrackRuntimeSubsystem& Runtime,
    const UMWCoursePickupSettings& Settings)
{
    if (!IsValid(Track.Actor) || !Track.bRequiresCollision || Settings.ExcludedTracks.Contains(Track.TrackClass))
    {
        return false;
    }

    const FMWTrackDefinition* Data = Runtime.FindTrackDefinition(Track.TrackClass);
    return Data && Data->TrafficLanes.IsEmpty() && Data->TrainParts.IsEmpty() &&
        !Data->Motions.ContainsByPredicate([](const FMWTrackMotionData& Motion)
        {
            // 불고리처럼 도로와 충돌이 없는 장식 회전은 아이템을 놓을 수 있는 노면을 바꾸지 않는다.
            return Motion.Type != EMWTrackMotion::LoopingRotation;
        });
}

bool UMWCoursePickupComponent::FindSupportedBoxPosition(const AActor& Track, const FVector& Candidate, const FQuat& Facing,
    const FVector& Extent, const UMWCoursePickupSettings& Settings, FVector& OutPosition)
{
    const UWorld& World = *Track.GetWorld();
    const FVector Probe = FVector::UpVector * Settings.SurfaceSearchHeight;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(MWPickupRoad), false);
    const auto SampleRoad = [&](const FVector& Point, FCollisionQueryParams RoadQuery, FHitResult& Hit)
    {
        while (World.LineTraceSingleByChannel(Hit, Point + Probe, Point - Probe,
            UMWVehicleMovementComponent::VehicleGroundChannel, RoadQuery) && Hit.IsValidBlockingHit())
        {
            const AActor* BlockingActor = Hit.GetActor();
            if (BlockingActor == &Track)
            {
                return Hit.GetComponent() && Hit.GetComponent()->ComponentHasTag(UMWTrackRuntimeComponent::FixedRoadTag)
                    && Hit.ImpactNormal.Z >= Settings.MinSurfaceUpDot;
            }
            // 탐색 기둥에 걸린 위층 도로와 상자 부피의 실제 겹침은 별도로 검사한다.
            // 아래층을 찾을 때도 지형·움직이는 차량을 통과하거나 다른 조각을 지지면으로 채택하지 않는다.
            if (!BlockingActor || Hit.ImpactPoint.Z <= Point.Z
                || !BlockingActor->FindComponentByClass<UMWTrackRuntimeComponent>())
            {
                return false;
            }
            RoadQuery.AddIgnoredActor(BlockingActor);
        }
        return false;
    };

    FHitResult CenterHit;
    if (!SampleRoad(Candidate, Query, CenterHit)) return false;
    const FVector Center = CenterHit.ImpactPoint;
    if (Center.Z > Candidate.Z)
    {
        // 고정 태그는 아치와 난간에도 붙는다. 위 구조물 아래에 예상 높이와 더 가까운 노면이 있으면 이 차선을 비운다.
        FCollisionQueryParams BelowQuery = Query;
        BelowQuery.AddIgnoredComponent(CenterHit.GetComponent());
        FHitResult Lower;
        if (SampleRoad(Candidate, BelowQuery, Lower)
            && FMath::Abs(Lower.ImpactPoint.Z - Candidate.Z) < Center.Z - Candidate.Z)
        {
            return false;
        }
    }
    double HighestSupport = Center.Z;

    // 중앙이 걸쳐 있는 난간·구멍 가장자리도 거르도록 획득 영역의 네 모서리와 네 변 중앙을 검사한다.
    const double MinUp = Settings.MinSurfaceUpDot;
    for (const int32 X : {-1, 0, 1})
    {
        for (const int32 Y : {-1, 0, 1})
        {
            if (X == 0 && Y == 0) continue;
            const FVector Offset = Facing.RotateVector(FVector(X * Extent.X, Y * Extent.Y, 0.0));
            FHitResult Edge;
            if (!SampleRoad(Center + Offset, Query, Edge)) return false;
            HighestSupport = FMath::Max(HighestSupport, Edge.ImpactPoint.Z);
            // 높이 차가 허용 노면 경사보다 가파르면 서로 다른 단이나 아래쪽 도로에 걸친 위치다.
            const double Rise = Edge.ImpactPoint.Z - Center.Z;
            if (FMath::Square(Rise * MinUp) > Offset.SizeSquared2D() * (1.0 - MinUp * MinUp) + UE_KINDA_SMALL_NUMBER)
            {
                return false;
            }
        }
    }
    OutPosition = Center + FVector::UpVector * Settings.BoxOriginHeight;
    // 경사 노면을 뺀 상자 윗공간에 다른 구조물의 충돌이 끼어 있는지 부피로 확인한다.
    const double Top = OutPosition.Z + Extent.Z;
    const double Bottom = FMath::Max(OutPosition.Z, HighestSupport + UE_KINDA_SMALL_NUMBER);
    if (Top <= Bottom) return false;
    const FVector ClearanceHalfSize(Extent.X, Extent.Y, (Top - Bottom) * 0.5);
    const FVector ClearanceCenter(Center.X, Center.Y, Bottom + ClearanceHalfSize.Z);
    if (World.OverlapBlockingTestByChannel(ClearanceCenter, Facing, UMWVehicleMovementComponent::VehicleGroundChannel,
            FCollisionShape::MakeBox(ClearanceHalfSize), Query))
    {
        return false;
    }
    TArray<FOverlapResult> Overlaps;
    World.OverlapMultiByObjectType(Overlaps, OutPosition, Facing, FCollisionObjectQueryParams(ECC_WorldDynamic),
        FCollisionShape::MakeBox(Extent), Query);
    return !Overlaps.ContainsByPredicate([](const FOverlapResult& Hit)
    {
        return Cast<AMWPickupBox>(Hit.GetActor()) != nullptr;
    });
}

void UMWCoursePickupComponent::Prepare(const FMWTrackPlacementSession& Course,
                                       TConstArrayView<APlayerStart*> PlayerStarts)
{
    Clear();
    UWorld* World = GetWorld();
    const auto& Settings = *GetDefault<UMWCoursePickupSettings>();
    if (!World || !GetOwner()->HasAuthority() || !Settings.bEnabled || Course.bIsOpen || Course.PlacedTracks.Num() < 2
        || !FMath::IsFinite(Settings.SurfaceSearchHeight) || Settings.SurfaceSearchHeight <= 0
        || !FMath::IsFinite(Settings.MinSurfaceUpDot) || Settings.MinSurfaceUpDot < 0.0 || Settings.MinSurfaceUpDot > 1.0
        || Settings.LaneOffsets.IsEmpty() || Settings.ItemPool.IsEmpty())
    {
        return;
    }

    auto& Runtime = *World->GetSubsystem<UMWTrackRuntimeSubsystem>();
    FActorSpawnParameters Params;
    Params.Owner = GetOwner();
    Params.ObjectFlags |= RF_Transient;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Params.bDeferConstruction = true;

    const FVector BoxExtent = GetDefault<AMWPickupBox>()->GetCourseTriggerExtent(Settings);
    TArray<FVector> RowCenters;
    const auto SpawnRow = [&](AActor& Track, const FVector& Center, const FVector& Forward)
    {
        const FVector Direction = Forward.GetSafeNormal2D();
        if (Direction.IsNearlyZero()
            || RowCenters.ContainsByPredicate([&](const FVector& Existing)
               { return FVector::DistSquared(Existing, Center) < FMath::Square(Settings.RowSpacing); }))
        {
            return;
        }

        const FRotator Facing = Direction.Rotation();
        const FQuat Rotation = Facing.Quaternion();
        const FVector Right = FVector::CrossProduct(FVector::UpVector, Direction);
        const int32 Before = Boxes.Num();
        for (double Offset : Settings.LaneOffsets)
        {
            FVector BoxPosition;
            if (!FMath::IsFinite(Offset)
                || !FindSupportedBoxPosition(Track, Center + Right * Offset, Rotation, BoxExtent, Settings, BoxPosition))
            {
                continue;
            }
            if (AMWPickupBox* Box = World->SpawnActor<AMWPickupBox>(BoxPosition, Facing, Params))
            {
                Box->ConfigureForCourse(Settings);
                Box->FinishSpawning(FTransform(Rotation, BoxPosition));
                Boxes.Add(Box);
                UE_LOG(LogMWServer, Log, TEXT("[MWCoursePickup] session=%d box=%s track=%s lane=%.1f location=%s"),
                    Course.SessionId, *Box->GetName(), *Track.GetName(), Offset, *BoxPosition.ToCompactString());
            }
        }
        if (Boxes.Num() > Before)
        {
            RowCenters.Add(Center);
        }
    };

    // 첫 줄은 출발 차체가 닿지 않는 거리를 남기고 실제 시작 트랙 위에서 검사한다.
    const FMWPlacedTrack& Starter = Course.PlacedTracks[0];
    FTransform Exit;
    if (!PlayerStarts.IsEmpty() && IsValid(Starter.Actor) && MWTrackSnap::ReadFirstPort(*Starter.Actor, Exit))
    {
        Exit *= Starter.Actor->GetActorTransform();
        const FVector Forward = Exit.GetRotation().GetForwardVector().GetSafeNormal2D();
        double GridDistance = TNumericLimits<double>::Max();
        double GridZ = Exit.GetLocation().Z;
        for (const APlayerStart* Start : PlayerStarts)
        {
            const double Distance = FVector::DotProduct(Exit.GetLocation() - Start->GetActorLocation(), Forward);
            if (Distance < GridDistance)
            {
                GridDistance = Distance;
                GridZ = Start->GetActorLocation().Z;
            }
        }

        const double DistanceFromGrid = GridDistance * Settings.FirstRowFraction;
        if (DistanceFromGrid >= Settings.FirstRowMinClearance && GridDistance > DistanceFromGrid)
        {
            FVector Center = Exit.GetLocation() - Forward * (GridDistance - DistanceFromGrid);
            Center.Z = FMath::Lerp(GridZ, Exit.GetLocation().Z, Settings.FirstRowFraction);
            SpawnRow(*Starter.Actor, Center, Forward);
        }
    }

    // 포트 접선으로 곡선의 진행 방향을 추정한다. 각 차선의 최종 높이는 도로 충돌에서 읽는다.
    if (FMath::IsFinite(Settings.RowSpacing) && Settings.RowSpacing > 0)
    {
        for (int32 Index = 1; Index < Course.PlacedTracks.Num() - 1; ++Index)
        {
            const FMWPlacedTrack& Placed = Course.PlacedTracks[Index];
            FMWTrackPortFrames Ports;
            if (!HasStationaryRoad(Placed, Runtime, Settings)
                || (Placed.ConnectedPortIndex != 0 && Placed.ConnectedPortIndex != 1)
                || !MWTrackSnap::ReadPorts(*Placed.Actor, Ports))
            {
                continue;
            }

            const FTransform Entry = Ports[Placed.ConnectedPortIndex] * Placed.Actor->GetActorTransform();
            const FTransform End = Ports[1 - Placed.ConnectedPortIndex] * Placed.Actor->GetActorTransform();
            const FVector A = Entry.GetLocation();
            const FVector B = End.GetLocation();
            const double Length = FVector::Distance(A, B);
            if (Length <= 2 * Settings.SeamClearance)
            {
                continue;
            }

            const FVector EntryTangent = -Entry.GetRotation().GetForwardVector() * Length;
            const FVector EndTangent = End.GetRotation().GetForwardVector() * Length;
            const double Margin = Settings.SeamClearance / Length;
            const int32 Count = FMath::Max(1, FMath::CeilToInt(FMath::Min(
                (Length - 2 * Settings.SeamClearance) / Settings.RowSpacing, double(Settings.MaxRowsPerPiece))));
            for (int32 I = 0; I < Count; ++I)
            {
                const double Alpha = FMath::Lerp(Margin, 1.0 - Margin, (I + 0.5) / Count);
                SpawnRow(*Placed.Actor, FMath::CubicInterp(A, EntryTangent, B, EndTangent, Alpha),
                    FMath::CubicInterpDerivative(A, EntryTangent, B, EndTangent, Alpha));
            }
        }
    }
    UE_LOG(LogMWServer, Log, TEXT("[MWCoursePickup] prepared session=%d revision=%d rows=%d boxes=%d"),
        Course.SessionId, Course.CourseRevision, RowCenters.Num(), Boxes.Num());
}

void UMWCoursePickupComponent::Clear()
{
    for (const auto& Box : Boxes)
    {
        if (Box.IsValid())
        {
            Box->Destroy();
        }
    }
    Boxes.Reset();
}
