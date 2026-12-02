#include "Gameplay/Items/MWItemComponent.h"

#include "Components/BoxComponent.h"
#include "Data/MWItemDefinitionData.h"
#include "Engine/World.h"
#include "Gameplay/Items/MWPlacedMine.h"
#include "Gameplay/Vehicle/MWVehiclePawn.h"
#include "Math/RotationMatrix.h"
#include "TimerManager.h"

namespace
{
TOptional<FTransform> FindMinePlacement(const AMWVehiclePawn& Vehicle, const FMWItemMineData& Mine)
{
    const auto* Hull = Cast<UBoxComponent>(Vehicle.GetRootComponent());
    if (!Hull) return {};

    const double RearDistance = Hull->GetScaledBoxExtent().X + Mine.TriggerRadius + Mine.PlacementClearance;
    const FVector Rear = Hull->GetComponentLocation() - Hull->GetForwardVector() * RearDistance;
    FHitResult Ground;
    // 차량 위의 교차 도로가 아닌 배출점 아래의 노면에 설치한다.
    if (!Vehicle.FindDrivingSurface(Rear, Mine.GroundSearchDistance, Ground, false)) return {};

    return FTransform(FRotationMatrix::MakeFromZX(Ground.ImpactNormal, Hull->GetForwardVector()).ToQuat(), Ground.ImpactPoint);
}
}

bool UMWItemComponent::BeginGrowth(AMWVehiclePawn& Vehicle, const FMWItemGrowthData& Growth)
{
    FTimerManager& Timers = GetWorld()->GetTimerManager();
    // 효과를 중첩하지 않는다. 목표 크기가 들어갈 공간이 없으면 아이템도 소비하지 않는다.
    if (Timers.IsTimerActive(GrowthTimer)
        || !Vehicle.SetBodyMultipliers(Growth.SizeMultiplier, Growth.MassMultiplier, Growth.TransitionDuration))
    {
        return false;
    }
    GrowthTransitionDuration = Growth.TransitionDuration;
    // 확대 진행이 장애물 때문에 멈춰도 축소 시작 시각은 사용 시점을 기준으로 한다.
    Timers.SetTimer(GrowthTimer, this, &ThisClass::FinishGrowth, Growth.Duration, false);
    return true;
}

void UMWItemComponent::FinishGrowth()
{
    if (auto* Vehicle = Cast<AMWVehiclePawn>(GetOwner()))
    {
        Vehicle->SetBodyMultipliers(1.f, 1.f, GrowthTransitionDuration);
    }
}

void UMWItemComponent::EndGrowth()
{
    GetWorld()->GetTimerManager().ClearTimer(GrowthTimer);
    if (auto* Vehicle = Cast<AMWVehiclePawn>(GetOwner()))
    {
        Vehicle->SetBodyMultipliers(1.f, 1.f);
    }
}

bool UMWItemComponent::QueueMinePlacement(const AMWVehiclePawn& Vehicle, const FMWItemMineData& Mine)
{
    const TOptional<FTransform> InitialPlacement = FindMinePlacement(Vehicle, Mine);
    if (!InitialPlacement || !GetDefault<AMWPlacedMine>()->MineVisualClass.LoadSynchronous())
    {
        return false;
    }

    GetWorld()->GetTimerManager().SetTimer(MinePlacementTimer,
        FTimerDelegate::CreateWeakLambda(this, [this, Mine, Initial = *InitialPlacement]
        {
            const auto* OwnerVehicle = Cast<AMWVehiclePawn>(GetOwner());
            if (!OwnerVehicle || !IsItemPlayAllowed())
            {
                return;
            }
            // 애니메이션이 지뢰를 놓는 시점의 차체와 노면을 사용한다. 그 사이 노면을 벗어나면 승인한 위치에 둔다.
            const FTransform Transform = FindMinePlacement(*OwnerVehicle, Mine).Get(Initial);
            if (auto* Placed = GetWorld()->SpawnActorDeferred<AMWPlacedMine>(AMWPlacedMine::StaticClass(), Transform,
                GetOwner(), nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
            {
                Placed->Initialize(Mine);
                Placed->FinishSpawning(Transform);
                PlacedMines.RemoveAllSwap([](const auto& Entry) { return !Entry.IsValid(); });
                PlacedMines.Add(Placed);
            }
        }), Mine.PlacementDelay, false);
    return true;
}

void UMWItemComponent::ClearMines()
{
    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().ClearTimer(MinePlacementTimer);
    }
    for (const TWeakObjectPtr<AMWPlacedMine>& Entry : PlacedMines)
    {
        if (AMWPlacedMine* Mine = Entry.Get())
        {
            Mine->Destroy();
        }
    }
    PlacedMines.Reset();
}
