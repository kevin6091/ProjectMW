#include "MWEnvironmentGameplay.h"

#include "Data/MWTrackDefinitionData.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Gameplay/Construction/MWPlayerConstructionComponent.h"
#include "Gameplay/Construction/MWTrackConstructionComponent.h"
#include "Gameplay/Construction/MWTrackSelectionBoard.h"
#include "Gameplay/Track/MWTrackRuntimeSubsystem.h"
#include "MWEnvironmentRestore.h"
#include "Player/MWGameplayPlayerController.h"
#include "System/GameState/MWGameplayGameState.h"
#include "System/MWPlayerState.h"

namespace
{
FBox AppendClearanceBounds(const UMWTrackRuntimeSubsystem& Runtime, const TSoftClassPtr<AActor>& TrackClass,
    const FTransform& Pose, const AActor* Actor, double Margin, TArray<FMWTrackClearanceShape>& OutBounds)
{
    FBox Total(ForceInit);
    if (const auto* Definition = Runtime.FindTrackDefinition(TrackClass))
    {
        for (const FMWTrackShapeData& Shape : Definition->Shapes)
        {
            // 체크포인트나 트랙 기믹의 감지 범위가 주변 장식까지 걷어내지 않도록 한다.
            if (Shape.Trigger != EMWTrackTrigger::None || Shape.MotionIndex != INDEX_NONE) continue;
            FBox LocalBounds(ForceInit);
            if (Shape.Shape == EMWTrackShape::Mesh)
            {
                if (Shape.Mesh) LocalBounds = Shape.Mesh->GetBounds().GetBox();
            }
            else
            {
                FVector Extent = Shape.Extent;
                if (Shape.Shape == EMWTrackShape::Sphere) Extent = FVector(Extent.X);
                if (Shape.Shape == EMWTrackShape::Capsule) Extent.Y = Extent.X;
                LocalBounds = FBox(-Extent, Extent);
            }
            if (!LocalBounds.IsValid) continue;
            const FTransform ShapePose = Shape.Local * Pose;
            const FBox Bounds = LocalBounds.TransformBy(ShapePose).ExpandBy(Margin);
            UStaticMesh* Mesh = Shape.Shape == EMWTrackShape::Mesh ? Shape.Mesh.Get() : nullptr;
            OutBounds.Add({Bounds, ShapePose, Mesh, Margin});
            Total += Bounds;
        }
    }
    if (!Total.IsValid && IsValid(Actor))
    {
        // 카탈로그에 없는 출발·종료 조각의 표시 범위는 복제된 액터에서 읽는다.
        const FBox Bounds = Actor->GetComponentsBoundingBox(true);
        if (Bounds.IsValid)
        {
            Total = Bounds.ExpandBy(Margin);
            OutBounds.Add({Total, FTransform::Identity, nullptr, Margin});
        }
    }
    return Total;
}
}

void UMWEnvironmentGameplay::RefreshTrackEnvironment()
{
    const auto* Construction = BoundConstruction.Get();
    const auto* Runtime = GetWorld()->GetSubsystem<UMWTrackRuntimeSubsystem>();
    if (!Construction || !Runtime) return;
    const auto& Course = Construction->GetPlacementSession();
    if (ClearanceSessionId == Course.SessionId && ClearanceCourseRevision == Course.CourseRevision) return;

    TArray<FMWTrackClearanceShape> Committed;
    bool bGeometryReady = true;
    const double Margin = FMath::Max(0.0, TrackEnvironmentClearanceMargin) * Course.LayoutScale;
    for (const FMWPlacedTrack& Piece : Course.PlacedTracks)
    {
        const FBox Bounds = AppendClearanceBounds(*Runtime, Piece.TrackClass, Piece.WorldTransform, Piece.Actor, Margin, Committed);
        bGeometryReady = bGeometryReady && Bounds.IsValid;
    }
    Generator->SetTrackCourseClearance(MoveTemp(Committed));
    // 복제 액터가 나중에 도착하는 예외 조각은 기존 상태 준비 루프에서 다시 읽는다.
    ClearanceSessionId = Course.SessionId;
    ClearanceCourseRevision = bGeometryReady ? Course.CourseRevision : INDEX_NONE;
}

void UMWEnvironmentGameplay::UpdateTrackEnvironmentPreview(UWorld* World, ELevelTick TickType, float)
{
    if (World != GetWorld() || World->bIsTearingDown || TickType == LEVELTICK_TimeOnly || !IsValid(Generator)) return;
    const auto* PC = Cast<AMWGameplayPlayerController>(Generator->ViewPlayerController.Get());
    const auto* Construction = BoundConstruction.Get();
    const auto* Runtime = World->GetSubsystem<UMWTrackRuntimeSubsystem>();
    TArray<FMWTrackClearanceShape> Near;
    TArray<FBox> SightTargets;
    FVector Eye = FVector::ZeroVector;
    if (PC && Construction && Runtime && State)
    {
        const auto& Course = Construction->GetPlacementSession();
        const EMWRoomPhase PresentationPhase = PC->GetConstructionPresentationPhase();
        const bool bShowGhosts = Course.bIsOpen && State->GetRoomPhase() == EMWRoomPhase::TrackPlacement
            && PresentationPhase == EMWRoomPhase::TrackPlacement;
        RefreshTrackEnvironment();
        if (PresentationPhase == EMWRoomPhase::PreparingConstruction)
        {
            if (const auto* Board = Cast<AMWTrackSelectionBoard>(PC->GetViewTarget()))
            {
                // 각 창의 카메라와 전시판 사이만 임시로 비우고, 선택 종료 시 기존 복원 경로에 맡긴다.
                SightTargets.Add(Board->GetSelectionStageBounds());
            }
        }
        const double Margin = FMath::Max(0.0, TrackEnvironmentClearanceMargin) * Course.LayoutScale;
        const auto* Own = PC->GetPlayerState<AMWPlayerState>();
        for (const APlayerState* Player : State->PlayerArray)
        {
            const auto* Member = Cast<AMWPlayerState>(Player);
            if (!Member || Member->IsInactive()) continue;
            const auto& Placement = Member->GetPlayerConstructionComponent()->GetPlacement();
            if (Course.SessionId <= 0 || Placement.SessionId != Course.SessionId || Placement.TrackClass.IsNull()) continue;

            // PC 응답과 참가자·코스 목록은 따로 도착할 수 있다. 확정 경계가 준비될 때까지 근접 가림을 이어준다.
            const TOptional<FTransform> Pending = Placement.bPlaced ? TOptional<FTransform>(Placement.PreviewTransform)
                : Member == Own ? PC->GetPendingTrackInstallPose(Course.SessionId) : TOptional<FTransform>();
            if (Pending && !Course.PlacedTracks.ContainsByPredicate([&](const FMWPlacedTrack& Piece)
            {
                return Piece.TrackClass == Placement.TrackClass && Piece.WorldTransform.Equals(Pending.GetValue());
            }))
            {
                AppendClearanceBounds(*Runtime, Placement.TrackClass, Pending.GetValue(), nullptr, Margin, Near);
            }

            const AActor* Ghost = bShowGhosts ? PC->GetTrackPlacementGhost(Course.SessionId, Member->GetLobbyMemberId()) : nullptr;
            if (!IsValid(Ghost) || Ghost->IsHidden()) continue;
            const FBox Target = AppendClearanceBounds(*Runtime, Ghost->GetClass(), Ghost->GetActorTransform(), Ghost, Margin, Near);
            if (Target.IsValid) SightTargets.Add(Target);
        }
        if (!SightTargets.IsEmpty())
        {
            FRotator Rotation;
            PC->GetPlayerViewPoint(Eye, Rotation);
        }
    }
    Generator->SetTrackPreviewClearance(MoveTemp(Near), MoveTemp(SightTargets), Eye);
}
