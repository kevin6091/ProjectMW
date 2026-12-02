#include "Gameplay/Items/MWItemBallisticProjectile.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Data/MWItemDefinitionData.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Gameplay/Vehicle/MWVehiclePawn.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

AMWItemBallisticProjectile::AMWItemBallisticProjectile()
{
    bReplicates = true;
    SetReplicateMovement(true);
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;

    // 루트는 궤적의 접선을 향하고, 자식 메시에는 에셋의 축 보정 회전을 적용한다.
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("FlightRoot")));
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ProjectileMesh"));
    Mesh->SetupAttachment(GetRootComponent());
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetGenerateOverlapEvents(false);
    Mesh->SetIsReplicated(true);
}

void AMWItemBallisticProjectile::Initialize(const UMWItemDefinitionData& Item, FPredictProjectilePathResult&& InFlightPath)
{
    const FMWItemBallisticData& Data = Item.Ballistic;
    FlightPath = MoveTemp(InFlightPath);
    if (!Item.Presentation.ImpactSound.IsNull())
    {
        ImpactSoundItem = Item.ItemId;
    }
    ImpactRadius = Data.ImpactRadius;
    KnockbackSpeed = Data.KnockbackSpeed;
    ControlLockDuration = Data.ControlLockDuration;
    Mesh->SetStaticMesh(Data.ProjectileMesh);
    Mesh->SetRelativeRotation(Data.ProjectileMeshRotation);
}

void AMWItemBallisticProjectile::BeginPlay()
{
    Super::BeginPlay();
    // 원격 창에는 메시와 이동 상태를 복제한다. 경로 재생과 피격은 서버에서만 수행한다.
    SetActorTickEnabled(HasAuthority() && FlightPath.PathData.Num() > 1);
}

void AMWItemBallisticProjectile::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const auto& Points = FlightPath.PathData;
    FlightTime = FMath::Min(FlightTime + DeltaSeconds, Points.Last().Time);
    while (NextPointIndex < Points.Num() - 1 && Points[NextPointIndex].Time < FlightTime)
    {
        ++NextPointIndex;
    }

    // 미리보기와 같은 구간을 보간해 서버 프레임에 관계없이 같은 지점에 도착한다.
    const auto& Previous = Points[NextPointIndex - 1];
    const auto& Next = Points[NextPointIndex];
    const float Alpha = FMath::GetRangePct(Previous.Time, Next.Time, FlightTime);
    SetActorLocationAndRotation(FMath::Lerp(Previous.Location, Next.Location, Alpha),
        FMath::Lerp(Previous.Velocity, Next.Velocity, Alpha).Rotation());

    if (FlightTime >= Points.Last().Time)
    {
        if (FlightPath.HitResult.IsValidBlockingHit())
        {
            ResolveImpact(FlightPath.HitResult.ImpactPoint);
        }
        Destroy();
    }
}

void AMWItemBallisticProjectile::ResolveImpact(const FVector& ImpactPoint)
{
    // 발사 때는 노면 착탄점만 정한다. 차량이 범위 안에 있는지는 실제 착탄 순간에 확인한다.
    TArray<FOverlapResult> Candidates;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(MWBallisticImpact), false, GetOwner());
    GetWorld()->OverlapMultiByObjectType(Candidates, ImpactPoint, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
        FCollisionShape::MakeSphere(ImpactRadius), Query);

    TSet<AMWVehiclePawn*> HitVehicles;
    for (const FOverlapResult& Candidate : Candidates)
    {
        auto* Vehicle = Cast<AMWVehiclePawn>(Candidate.GetActor());
        if (!Vehicle || !Vehicle->CanDrive() || HitVehicles.Contains(Vehicle))
        {
            continue;
        }

        HitVehicles.Add(Vehicle);
        const FVector Away = (Vehicle->GetActorLocation() - ImpactPoint).GetSafeNormal();
        const FVector Knockback = (Away.IsNearlyZero() ? FVector::UpVector : Away) * KnockbackSpeed;
        Vehicle->ApplyItemHit(Knockback, ControlLockDuration);
    }

    if (ImpactSoundItem != EMWItemId::None)
    {
        // 차량이 없는 착탄도 실제 착탄 위치에서 각 참가자에게 한 번 들린다.
        MulticastPlayImpactSound(ImpactPoint, ImpactSoundItem);
    }
}

void AMWItemBallisticProjectile::MulticastPlayImpactSound_Implementation(FVector_NetQuantize10 ImpactPoint,
                                                                         EMWItemId ItemId)
{
    if (GetNetMode() == NM_DedicatedServer)
    {
        return;
    }
    if (const UMWItemDefinitionData* Item = UMWItemDefinitionData::FindById(ItemId))
    {
        if (USoundBase* Sound = Item->Presentation.ImpactSound.LoadSynchronous())
        {
            UGameplayStatics::PlaySoundAtLocation(this, Sound, ImpactPoint);
        }
    }
}
