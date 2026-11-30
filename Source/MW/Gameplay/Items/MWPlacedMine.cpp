#include "Gameplay/Items/MWPlacedMine.h"

#include "Components/ChildActorComponent.h"
#include "Components/SphereComponent.h"
#include "Data/MWItemDefinitionData.h"
#include "Engine/World.h"
#include "Gameplay/Vehicle/MWVehiclePawn.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "TimerManager.h"

AMWPlacedMine::AMWPlacedMine()
{
    bReplicates = true;
    Trigger = CreateDefaultSubobject<USphereComponent>(TEXT("MineTrigger"));
    SetRootComponent(Trigger);
    Trigger->SetCollisionObjectType(ECC_WorldDynamic);
    Trigger->SetCollisionResponseToAllChannels(ECR_Ignore);
    Trigger->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
    Trigger->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Trigger->SetGenerateOverlapEvents(true);

    Visual = CreateDefaultSubobject<UChildActorComponent>(TEXT("MineVisual"));
    Visual->SetupAttachment(Trigger);
}

void AMWPlacedMine::Initialize(const FMWItemMineData& Data)
{
    Trigger->SetSphereRadius(Data.TriggerRadius, false);
    ArmingDelay = Data.ArmingDelay;
    Lifetime = Data.Lifetime;
    KnockbackSpeed = Data.KnockbackSpeed;
}

void AMWPlacedMine::BeginPlay()
{
    Super::BeginPlay();
    if (GetNetMode() != NM_DedicatedServer)
    {
        if (UClass* VisualClass = MineVisualClass.LoadSynchronous())
        {
            Visual->SetChildActorClass(VisualClass);
            if (AActor* MineVisual = Visual->GetChildActor())
            {
                MineVisual->SetActorEnableCollision(false);
                // 원본 BP의 피벗이 메시에서 떨어져 있어 표시의 바닥 중앙을 접촉 지점에 맞춘다.
                const FBox Bounds = MineVisual->CalculateComponentsBoundingBoxInLocalSpace(true);
                if (Bounds.IsValid)
                {
                    const FVector Center = Bounds.GetCenter();
                    Visual->SetRelativeLocation(-FVector(Center.X, Center.Y, Bounds.Min.Z));
                }
            }
        }
    }
    if (HasAuthority())
    {
        // 서버에서만 감지 범위를 활성화하고 기폭을 판정한다. 수명은 생성 시점부터 센다.
        Trigger->OnComponentBeginOverlap.AddUniqueDynamic(this, &ThisClass::HandleOverlap);
        FTimerHandle ArmTimer;
        GetWorldTimerManager().SetTimer(ArmTimer, this, &ThisClass::Arm, ArmingDelay, false);
        SetLifeSpan(Lifetime);
    }
}

void AMWPlacedMine::Arm()
{
    bArmed = true;
    Trigger->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
}

void AMWPlacedMine::HandleOverlap(UPrimitiveComponent*, AActor* OtherActor, UPrimitiveComponent*, int32, bool, const FHitResult&)
{
    auto* Vehicle = Cast<AMWVehiclePawn>(OtherActor);
    if (!HasAuthority() || !bArmed || !Vehicle || !Vehicle->CanDrive())
    {
        return;
    }

    // 설치 차량도 밟을 수 있다. 첫 차량에만 적용되도록 넉백 전에 감지를 끈다.
    bArmed = false;
    Trigger->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    const FVector Direction = (Vehicle->GetActorLocation() - GetActorLocation()).GetSafeNormal();
    // 지뢰의 피격 효과는 중심에서 바깥으로 향하는 넉백이다.
    Vehicle->ApplyItemHit(Direction.IsNearlyZero() ? GetActorUpVector() : Direction, KnockbackSpeed, 0.f, 0.f);
    MulticastExplode();
    Destroy();
}

void AMWPlacedMine::MulticastExplode_Implementation()
{
    if (GetNetMode() != NM_DedicatedServer)
    {
        if (UNiagaraSystem* Effect = ExplosionEffect.LoadSynchronous())
        {
            UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Effect, GetActorLocation(), GetActorRotation());
        }
    }
}
