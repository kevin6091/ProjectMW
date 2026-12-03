#include "Gameplay/Items/MWItemComponent.h"

#include "Components/BoxComponent.h"
#include "Data/MWItemDefinitionData.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "Gameplay/Items/MWItemBallisticProjectile.h"
#include "Gameplay/Vehicle/MWVehiclePawn.h"
#include "Kismet/GameplayStatics.h"

// 소유자 미리보기와 서버가 같은 발사 기준, 탄 크기, 중력, 충돌 채널로 궤적을 구한다.
static bool PredictItemProjectilePath(AMWVehiclePawn& Vehicle, const UMWItemDefinitionData& Definition,
    FPredictProjectilePathResult& OutPath)
{
    const auto* Hull = Cast<UBoxComponent>(Vehicle.GetRootComponent());
    const FVector Forward = Vehicle.GetActorForwardVector().GetSafeNormal2D();
    if (!Hull || Forward.IsNearlyZero())
    {
        return false;
    }

    const auto& Data = Definition.Ballistic;
    const FTransform Mount = Definition.Presentation.GetMountRelativeToHull(Hull->GetUnscaledBoxExtent().Z);
    const FVector Start = Hull->GetComponentTransform().TransformPosition(Mount.TransformPosition(Data.MuzzleOffset));
    float SinPitch, CosPitch;
    FMath::SinCos(&SinPitch, &CosPitch, FMath::DegreesToRadians(Data.LaunchPitch));
    // 차량의 수평 이동 속도를 이어받아 주행 중에도 포탄이 차량 앞으로 나가게 한다.
    const FVector VehiclePlanarVelocity = FVector::VectorPlaneProject(Vehicle.GetVelocity(), FVector::UpVector);
    const FVector LaunchVelocity = (Forward * CosPitch + FVector::UpVector * SinPitch) * Data.LaunchSpeed + VehiclePlanarVelocity;
    FPredictProjectilePathParams Params(Data.ProjectileRadius, Start, LaunchVelocity, Data.MaxFlightTime, Data.TraceChannel.GetValue(), &Vehicle);
    Params.SimFrequency = Data.SamplesPerSecond;
    Params.OverrideGravityZ = Vehicle.GetWorld()->GetGravityZ() * Data.GravityScale;
    UGameplayStatics::PredictProjectilePath(&Vehicle, Params, OutPath);

    // 발사점이 표면 안에 있으면 슬롯을 소비하기 전에 사용을 거절한다.
    return OutPath.PathData.Num() > 1 && !OutPath.HitResult.bStartPenetrating && OutPath.PathData.Last().Time > 0.f;
}

void UMWItemComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
#if ENABLE_DRAW_DEBUG
    auto* Vehicle = Cast<AMWVehiclePawn>(GetOwner());
    if (!Vehicle || !Vehicle->IsLocallyControlled() || CurrentItemId != EMWItemId::MortarLauncher
        || MountedPresentation.ItemId != CurrentItemId || MountedPresentation.UsesRemaining == 0 || !MortarDefinition)
    {
        return;
    }

    FPredictProjectilePathResult Path;
    if (PredictItemProjectilePath(*Vehicle, *MortarDefinition, Path))
    {
        // 한 프레임씩 그려 사용·분리 또는 슬롯 초기화 시 이전 선이 남지 않게 한다.
        const auto& Data = MortarDefinition->Ballistic;
        for (int32 Index = 1; Index < Path.PathData.Num(); ++Index)
        {
            DrawDebugLine(GetWorld(), Path.PathData[Index - 1].Location, Path.PathData[Index].Location,
                Data.PreviewColor, false, 0.f, SDPG_Foreground, Data.PreviewThickness);
        }
    }
#endif
}

bool UMWItemComponent::LaunchBallisticProjectile(AMWVehiclePawn& Vehicle, const UMWItemDefinitionData& Definition)
{
    FPredictProjectilePathResult Path;
    if (!PredictItemProjectilePath(Vehicle, Definition, Path))
    {
        return false;
    }

    const auto& Start = Path.PathData[0];
    const FTransform LaunchTransform(Start.Velocity.Rotation(), Start.Location);
    auto* Projectile = GetWorld()->SpawnActorDeferred<AMWItemBallisticProjectile>(AMWItemBallisticProjectile::StaticClass(),
        LaunchTransform, &Vehicle, &Vehicle, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (!Projectile)
    {
        return false;
    }

    Projectile->Initialize(Definition, MoveTemp(Path));
    Projectile->FinishSpawning(LaunchTransform);
    MountedPresentation.LaunchLocation = LaunchTransform.GetLocation();
    MountedPresentation.LaunchRotation = LaunchTransform.Rotator();
    ActiveProjectiles.RemoveAllSwap([](const auto& Entry) { return !Entry.IsValid(); });
    ActiveProjectiles.Add(Projectile);
    return true;
}

void UMWItemComponent::ClearProjectiles()
{
    for (const auto& Entry : ActiveProjectiles)
    {
        if (AMWItemBallisticProjectile* Projectile = Entry.Get())
        {
            Projectile->Destroy();
        }
    }
    ActiveProjectiles.Reset();
}
