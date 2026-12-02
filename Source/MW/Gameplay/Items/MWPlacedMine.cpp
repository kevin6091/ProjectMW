#include "Gameplay/Items/MWPlacedMine.h"

#include "Components/ChildActorComponent.h"
#include "Components/SphereComponent.h"
#include "Data/MWItemDefinitionData.h"
#include "Engine/World.h"
#include "Gameplay/Vehicle/MWVehiclePawn.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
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
    UpwardKnockbackSpeed = Data.UpwardKnockbackSpeed;
    ControlLockDuration = Data.ControlLockDuration;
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
                Visual->SetRelativeScale3D(FVector(PlacedVisualScale));
                if (Bounds.IsValid)
                {
                    const FVector Center = Bounds.GetCenter();
                    Visual->SetRelativeLocation(-FVector(Center.X, Center.Y, Bounds.Min.Z) * PlacedVisualScale);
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
    // 활성화 즉시 이미 위에 선 차량이 밟을 수 있어 무장 신호를 먼저 보낸다.
    MulticastPlayArmedSound();
    Trigger->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
}

void AMWPlacedMine::MulticastPlayArmedSound_Implementation()
{
    if (GetNetMode() != NM_DedicatedServer)
    {
        UGameplayStatics::PlaySoundAtLocation(this, ArmedSound.LoadSynchronous(), GetActorLocation());
    }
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
    // 바깥쪽 넉백의 수평 성분을 두고 월드 Z로만 추가 속도를 준다.
    const FVector Knockback = (Direction.IsNearlyZero() ? GetActorUpVector() : Direction) * KnockbackSpeed;
    Vehicle->ApplyItemHit(Knockback + FVector::UpVector * UpwardKnockbackSpeed, ControlLockDuration, 0.f, EMWItemId::MineLayer);
    MulticastExplode();
    Destroy();
}

void AMWPlacedMine::MulticastExplode_Implementation()
{
    if (GetNetMode() != NM_DedicatedServer)
    {
        UGameplayStatics::PlaySoundAtLocation(this, ExplosionSound.LoadSynchronous(), GetActorLocation());
        if (UNiagaraSystem* Effect = ExplosionEffect.LoadSynchronous())
        {
            const UMWItemDefinitionData* Definition = UMWItemDefinitionData::FindById(EMWItemId::MineLayer);
            const float Scale = Definition ? FMWItemPresentationData::GetEffectScale(
                Definition->Presentation.ImpactEffectReferenceWidth, 2.0 * Definition->Mine.TriggerRadius) : 1.f;
            const FTransform Spawn = Definition ? Definition->Presentation.ImpactPlacement.Resolve(GetActorTransform(), Scale)
                : FTransform(GetActorQuat(), GetActorLocation());
            UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Effect, Spawn.GetLocation(), Spawn.Rotator(), Spawn.GetScale3D());
        }
    }
}
