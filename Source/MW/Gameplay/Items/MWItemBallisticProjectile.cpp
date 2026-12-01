#include "Gameplay/Items/MWItemBallisticProjectile.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Data/MWItemDefinitionData.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Gameplay/Vehicle/MWVehiclePawn.h"
#include "Net/UnrealNetwork.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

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

void AMWItemBallisticProjectile::Initialize(const UMWItemDefinitionData& InDefinition, FPredictProjectilePathResult&& InFlightPath)
{
    Definition = &InDefinition;
    const FMWItemBallisticData& Data = Definition->Ballistic;
    FlightPath = MoveTemp(InFlightPath);
    Mesh->SetStaticMesh(Data.ProjectileMesh);
    Mesh->SetRelativeRotation(Data.ProjectileMeshRotation);
}

void AMWItemBallisticProjectile::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(AMWItemBallisticProjectile, Definition, COND_InitialOnly);
}

void AMWItemBallisticProjectile::BeginPlay()
{
    Super::BeginPlay();
    // 원격 창에는 메시와 이동 상태를 복제한다. 경로 재생과 피격은 서버에서만 수행한다.
    SetActorTickEnabled(HasAuthority() && FlightPath.PathData.Num() > 1);
    if (GetNetMode() != NM_DedicatedServer && Definition)
    {
        if (UNiagaraSystem* Effect = Definition->Presentation.FlightEffect.LoadSynchronous())
        {
            const UStaticMesh* ProjectileMesh = Definition->Ballistic.ProjectileMesh;
            const FTransform MeshPose(Definition->Ballistic.ProjectileMeshRotation);
            const double Width = ProjectileMesh ? ProjectileMesh->GetBoundingBox().TransformBy(MeshPose).GetSize().Y : 0.0;
            const float Scale = FMWItemPresentationData::GetEffectScale(Definition->Presentation.FlightEffectReferenceWidth, Width);
            UNiagaraFunctionLibrary::SpawnSystemAttached(Effect, GetRootComponent(), NAME_None, FVector::ZeroVector,
                FRotator::ZeroRotator, FVector(Scale), EAttachLocation::KeepRelativeOffset, true, ENCPoolMethod::None);
        }
    }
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
    const FMWItemBallisticData& Data = Definition->Ballistic;
    // 발사 때는 노면 착탄점만 정한다. 차량이 범위 안에 있는지는 실제 착탄 순간에 확인한다.
    TArray<FOverlapResult> Candidates;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(MWBallisticImpact), false, GetOwner());
    GetWorld()->OverlapMultiByObjectType(Candidates, ImpactPoint, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
        FCollisionShape::MakeSphere(Data.ImpactRadius), Query);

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
        const FVector Knockback = (Away.IsNearlyZero() ? FVector::UpVector : Away) * Data.KnockbackSpeed;
        Vehicle->ApplyItemHit(Knockback, Data.ControlLockDuration, 0.f, Definition->ItemId);
    }
    if (!Definition->Presentation.ImpactEffect.IsNull())
    {
        MulticastPresentImpact(ImpactPoint);
    }
}

void AMWItemBallisticProjectile::MulticastPresentImpact_Implementation(FVector_NetQuantize ImpactPoint)
{
    if (GetNetMode() != NM_DedicatedServer && Definition)
    {
        if (UNiagaraSystem* Effect = Definition->Presentation.ImpactEffect.LoadSynchronous())
        {
            const float Scale = FMWItemPresentationData::GetEffectScale(Definition->Presentation.ImpactEffectReferenceWidth,
                2.0 * Definition->Ballistic.ImpactRadius);
            UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Effect, ImpactPoint, FRotator::ZeroRotator, FVector(Scale));
        }
    }
}
