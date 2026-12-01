#include "MWEnvironmentRestore.h"

#include "Algo/AnyOf.h"
#include "Chaos/TriangleMeshImplicitObject.h"
#include "Collision.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "PhysicsEngine/BodySetup.h"
#include "TimerManager.h"

namespace
{
bool IntersectsTrackShape(const FMWTrackClearanceShape& Road, const FBox& WorldBounds,
    const FBox& LocalDecoration, const FTransform& DecorationPose)
{
    if (!Road.Bounds.Intersect(WorldBounds)) return false;
    UStaticMesh* Mesh = Road.Mesh.Get();
    UBodySetup* Body = Mesh ? Mesh->GetBodySetup() : nullptr;
    if (Body) Body->CreatePhysicsMeshes();
    if (!Body || Body->TriMeshGeometries.IsEmpty())
    {
        return LocalDecoration.Intersect(Road.Bounds.InverseTransformBy(DecorationPose));
    }

    // 곡선 안쪽의 빈 영역은 바운딩 박스에 들어 있어도 실제 도로에 닿지 않는다.
    const FBox Query = WorldBounds.ExpandBy(Road.Margin).InverseTransformBy(Road.MeshPose);
    const FVector Center = LocalDecoration.GetCenter();
    const FVector Scale = DecorationPose.GetScale3D().GetAbs();
    if (Scale.GetMin() <= UE_SMALL_NUMBER) return false;
    const FVector Extent = LocalDecoration.GetExtent() + FVector(Road.Margin) / Scale;
    TArray<FVector> Vertices;
    Vertices.SetNumUninitialized(3);
    bool bHit = false;
    for (const auto& Geometry : Body->TriMeshGeometries)
    {
        if (!Geometry || bHit) continue;
        Geometry->VisitTriangles(Chaos::FAABB3(Query.Min, Query.Max), Road.MeshPose,
            [&](const Chaos::FTriangle& Triangle, int32, int32, int32, int32)
            {
                if (bHit) return;
                for (int32 Index = 0; Index < Vertices.Num(); ++Index)
                {
                    Vertices[Index] = DecorationPose.InverseTransformPosition(Triangle.GetVertex(Index)) - Center;
                }
                bHit = FSeparatingAxisPointCheck(Vertices, FVector::ZeroVector, Extent, false).bHit;
            });
    }
    return bHit;
}
}

AMWEnvironmentGenerator::FTrackSight AMWEnvironmentGenerator::MakeTrackSight(const FVector& Eye, const FBox& Target)
{
    FTrackSight Sight;
    Sight.Bounds = Target;
    Sight.Bounds += Eye;

    // 눈과 후보 경계를 감싸는 볼륨이다. 후보 뒤쪽까지 계속되는 무한 시야선은 사용하지 않는다.
    FVector Corners[8];
    Target.GetVertices(Corners);
    for (int32 Axis = 0; Axis < 3; ++Axis)
    {
        FVector Direction = FVector::ZeroVector;
        Direction[Axis] = 1.0;
        if (Eye[Axis] <= Target.Max[Axis]) Sight.Planes.Emplace(Target.Max, Direction);
        if (Eye[Axis] >= Target.Min[Axis]) Sight.Planes.Emplace(Target.Min, -Direction);

        for (const FVector& A : Corners)
        {
            if (A[Axis] != Target.Min[Axis]) continue;
            FVector B = A;
            B[Axis] = Target.Max[Axis];
            const FPlane Face(Eye, A, B);
            if (FVector(Face.X, Face.Y, Face.Z).IsNearlyZero()) continue;
            const bool bPositive = Algo::AnyOf(Corners, [&Face](const FVector& Point)
            {
                return Face.PlaneDot(Point) > KINDA_SMALL_NUMBER;
            });
            const bool bNegative = Algo::AnyOf(Corners, [&Face](const FVector& Point)
            {
                return Face.PlaneDot(Point) < -KINDA_SMALL_NUMBER;
            });
            if (bPositive != bNegative) Sight.Planes.Add(bPositive ? Face.Flip() : Face);
        }
    }
    return Sight;
}

void AMWEnvironmentGenerator::SetTrackCourseClearance(TArray<FMWTrackClearanceShape> Bounds)
{
    if (TrackCourseBounds == Bounds) return;
    TrackCourseBounds = MoveTemp(Bounds);
    RefreshTrackClearance(TrackCourseMask);
}

void AMWEnvironmentGenerator::SetTrackPreviewClearance(TArray<FMWTrackClearanceShape> Near, TArray<FBox> SightTargets, const FVector& Eye)
{
    if (TrackPreviewBounds == Near && TrackSightTargets == SightTargets && (SightTargets.IsEmpty() || TrackPreviewEye == Eye)) return;
    TrackPreviewBounds = MoveTemp(Near);
    TrackSightTargets = MoveTemp(SightTargets);
    TrackPreviewEye = Eye;
    TrackSightVolumes.Reset(TrackSightTargets.Num());
    for (const FBox& Target : TrackSightTargets)
    {
        TrackSightVolumes.Add(MakeTrackSight(Eye, Target));
    }
    RefreshTrackClearance(TrackPreviewMask);
}

void AMWEnvironmentGenerator::RefreshTrackClearance(uint8 Mask)
{
    for (auto& Pair : Tiles)
    {
        // 저장된 타일의 가림도 갱신해 캐시에서 다시 켤 때 옛 미리보기가 남지 않게 한다.
        if (!Pair.Value.Renderers.IsEmpty()) ApplyTrackClearance(Pair.Value, Mask);
    }
}

void AMWEnvironmentGenerator::ApplyTrackClearance(FTile& Tile, uint8 Mask)
{
    const bool bPreview = Mask == TrackPreviewMask;
    const auto& Bounds = bPreview ? TrackPreviewBounds : TrackCourseBounds;
    const auto IntersectsRegion = [&](const FBox& Region)
    {
        return Algo::AnyOf(Bounds, [&](const FMWTrackClearanceShape& Road) { return Road.Bounds.Intersect(Region); })
            || (bPreview && Algo::AnyOf(TrackSightVolumes, [&](const FTrackSight& Sight) { return Sight.Bounds.Intersect(Region); }));
    };
    const bool bInRegion = Tile.DecorationBounds.IsValid && IntersectsRegion(Tile.DecorationBounds);
    if (!bInRegion && !(Tile.TrackClearanceMask & Mask)) return;

    const bool bBlend = Tile.Active && TrackClearanceBlendSeconds > UE_SMALL_NUMBER;
    bool bTileHidden = false;
    TSet<UInstancedStaticMeshComponent*> DirtyRenderers;
    const auto Obstructs = [&](const FTrackDecorationPart& Part)
    {
        const FTransform& Pose = Part.Original;
        const FBox& Local = Part.LocalBounds;
        if (!Local.IsValid) return false;
        const FBox WorldBounds = Local.TransformBy(Pose);
        if (Algo::AnyOf(Bounds, [&](const FMWTrackClearanceShape& Road)
        {
            return IntersectsTrackShape(Road, WorldBounds, Local, Pose);
        })) return true;
        if (!bPreview) return false;

        const FVector Center = Pose.TransformPosition(Local.GetCenter());
        const FVector Extent = Local.GetExtent();
        const FVector X = Pose.TransformVector({Extent.X, 0, 0});
        const FVector Y = Pose.TransformVector({0, Extent.Y, 0});
        const FVector Z = Pose.TransformVector({0, 0, Extent.Z});
        return Algo::AnyOf(TrackSightVolumes, [&](const FTrackSight& Sight)
        {
            return Sight.Bounds.Intersect(WorldBounds) && !Algo::AnyOf(Sight.Planes, [&](const FPlane& Plane)
            {
                const FVector Normal(Plane.X, Plane.Y, Plane.Z);
                const double Radius = FMath::Abs(Normal | X) + FMath::Abs(Normal | Y) + FMath::Abs(Normal | Z);
                return Plane.PlaneDot(Center) > Radius;
            });
        });
    };

    Tile.bBlendingClearance = false;
    for (auto& Decoration : Tile.Decorations)
    {
        // 장식 하나의 조각들은 같은 피벗과 진행률을 쓴다. 옆 장식은 별도로 판정한다.
        const bool bHide = bInRegion && IntersectsRegion(Decoration.Bounds) && Algo::AnyOf(Decoration.Parts, Obstructs);
        bTileHidden |= bHide;
        if (bHide) Decoration.Mask |= Mask;
        else Decoration.Mask &= ~Mask;
        const double Goal = Decoration.Mask ? 0.0 : 1.0;
        if (Decoration.Alpha == Goal) continue;
        if (bBlend) Tile.bBlendingClearance = true;
        else
        {
            Decoration.Alpha = Goal;
            WriteTrackDecoration(Decoration, DirtyRenderers);
        }
    }
    for (auto* Renderer : DirtyRenderers) Renderer->MarkRenderStateDirty();
    if (bTileHidden) Tile.TrackClearanceMask |= Mask;
    else Tile.TrackClearanceMask &= ~Mask;
    if (Tile.bBlendingClearance && !GetWorldTimerManager().IsTimerActive(TrackClearanceTimer))
    {
        LastClearanceTick = GetWorld()->GetTimeSeconds();
        GetWorldTimerManager().SetTimer(TrackClearanceTimer, this, &ThisClass::TickTrackClearance, 1.0f / 60.0f, true);
    }
}

void AMWEnvironmentGenerator::TickTrackClearance()
{
    const double Now = GetWorld()->GetTimeSeconds();
    const double Step = TrackClearanceBlendSeconds > UE_SMALL_NUMBER ? (Now - LastClearanceTick) / TrackClearanceBlendSeconds : 1.0;
    LastClearanceTick = Now;
    TSet<UInstancedStaticMeshComponent*> DirtyRenderers;
    bool bActive = false;
    for (auto& [Key, Tile] : Tiles)
    {
        if (!Tile.bBlendingClearance) continue;
        Tile.bBlendingClearance = false;
        for (auto& Decoration : Tile.Decorations)
        {
            const double Goal = Decoration.Mask ? 0.0 : 1.0;
            if (Decoration.Alpha == Goal) continue;
            Decoration.Alpha += FMath::Clamp(Goal - Decoration.Alpha, -Step, Step);
            Tile.bBlendingClearance |= Decoration.Alpha != Goal;
            WriteTrackDecoration(Decoration, DirtyRenderers);
        }
        bActive |= Tile.bBlendingClearance;
    }
    for (auto* Renderer : DirtyRenderers) Renderer->MarkRenderStateDirty();
    if (!bActive) GetWorldTimerManager().ClearTimer(TrackClearanceTimer);
}

void AMWEnvironmentGenerator::WriteTrackDecoration(const FTrackDecoration& Decoration,
    TSet<UInstancedStaticMeshComponent*>& DirtyRenderers)
{
    const double Scale = FMath::SmoothStep(0.0, 1.0, Decoration.Alpha);
    for (const auto& Part : Decoration.Parts)
    {
        auto* Renderer = Part.Renderer.Get();
        if (!Renderer) continue;
        FTransform Display = Part.Original;
        if (Scale < 1.0)
        {
            Display.SetLocation(FMath::Lerp(Decoration.Pivot, Part.Original.GetLocation(), Scale));
            Display.SetScale3D(Part.Original.GetScale3D() * Scale);
            TrackInstancePoses.FindOrAdd(Part.Renderer).Add(Part.Index, {Part.Original, Display});
        }
        else if (auto* Poses = TrackInstancePoses.Find(Part.Renderer))
        {
            Poses->Remove(Part.Index);
            if (Poses->IsEmpty()) TrackInstancePoses.Remove(Part.Renderer);
        }
        const auto* Foreground = HiddenForegroundInstances.Find(Part.Renderer);
        if ((!Foreground || !Foreground->Contains(Part.Index))
            && Renderer->UpdateInstanceTransform(Part.Index, Display, true, false, true))
        {
            DirtyRenderers.Add(Renderer);
        }
    }
}
