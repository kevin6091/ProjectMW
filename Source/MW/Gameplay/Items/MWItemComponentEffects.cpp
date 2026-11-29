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
    if (Timers.IsTimerActive(GrowthTimer)
        || !Vehicle.SetBodyMultipliers(Growth.SizeMultiplier, Growth.MassMultiplier, Growth.TransitionDuration))
    {
        return false;
    }
    GrowthTransitionDuration = Growth.TransitionDuration;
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
