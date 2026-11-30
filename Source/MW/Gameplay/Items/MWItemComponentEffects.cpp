#include "Gameplay/Items/MWItemComponent.h"

#include "Components/BoxComponent.h"
#include "Data/MWItemDefinitionData.h"
#include "Engine/World.h"
#include "Gameplay/Items/MWPlacedMine.h"
#include "Gameplay/Vehicle/MWVehiclePawn.h"
#include "Math/RotationMatrix.h"
#include "TimerManager.h"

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
    const auto* Hull = Cast<UBoxComponent>(Vehicle.GetRootComponent());
    if (!Hull || !GetDefault<AMWPlacedMine>()->MineVisualClass.LoadSynchronous())
    {
        return false;
    }

    const FVector Placement = Hull->GetComponentLocation()
        - Hull->GetForwardVector() * (Hull->GetScaledBoxExtent().X + Mine.PlacementClearance);
    FHitResult Ground;
    if (!Vehicle.FindDrivingSurface(Placement, Mine.GroundSearchDistance, Ground))
    {
        return false;
    }

    // 사용 순간의 노면 위치와 경사를 보관한다. 연출 도중 차량이 움직여도 설치 위치는 그 자리에 남는다.
    const FTransform Transform(FRotationMatrix::MakeFromZX(Ground.ImpactNormal, Hull->GetForwardVector()).ToQuat(), Ground.ImpactPoint);
    GetWorld()->GetTimerManager().SetTimer(MinePlacementTimer,
        FTimerDelegate::CreateWeakLambda(this, [this, Mine, Transform]
        {
            if (!IsItemPlayAllowed())
            {
                return;
            }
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
