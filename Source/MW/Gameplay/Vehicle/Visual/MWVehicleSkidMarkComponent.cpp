// 로컬 바퀴 접지점으로 제한된 개수의 자국 인스턴스를 표시한다. 차량 이동 물리와 분리한다.

#include "Gameplay/Vehicle/Visual/MWVehicleSkidMarkComponent.h"

#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

UMWVehicleSkidMarkComponent::UMWVehicleSkidMarkComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    PrimaryComponentTick.bAllowTickOnDedicatedServer = false;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Rubber(
        TEXT("/Game/Gameplay/Vehicles/Art/Materials/M_MW_TireSkid.M_MW_TireSkid"));
    if (Plane.Succeeded() && Rubber.Succeeded())
    {
        SetStaticMesh(Plane.Object);
        SetMaterial(0, Rubber.Object);
    }

    SetMobility(EComponentMobility::Movable);
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetGenerateOverlapEvents(false);
    SetCanEverAffectNavigation(false);
    SetCastShadow(false);
    SetReceivesDecals(false);
    SetNumCustomDataFloats(1);
}

void UMWVehicleSkidMarkComponent::Configure(float InWidthPerRadius, float InLifetime, float InOpacity)
{
    WidthPerRadius = FMath::Clamp(InWidthPerRadius, 0.f, 1.f);
    Lifetime = FMath::Max(InLifetime, 0.f);
    PeakOpacity = FMath::Clamp(InOpacity, 0.f, 1.f);
}

void UMWVehicleSkidMarkComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    const double Now = GetWorld()->GetTimeSeconds();
    for (auto Mark = VisibleMarks.CreateIterator(); Mark; ++Mark)
    {
        const float Progress = FMath::Clamp(static_cast<float>((Now - Mark.Value().StartedAt) / Lifetime), 0.f, 1.f);
        const float Opacity = PeakOpacity * (1.f - FMath::SmoothStep(0.f, 1.f, Progress));
        if (Opacity != Mark.Value().Opacity)
        {
            // 기존 재질의 인스턴스 알파만 갱신한다. 전체 렌더 프록시를 다시 만들지 않는다.
            SetCustomDataValue(Mark.Key(), OpacityDataIndex, Opacity);
            Mark.Value().Opacity = Opacity;
        }
        if (Progress >= 1.f)
        {
            Mark.RemoveCurrent();
        }
    }
    // 입력을 놓아도 이미 나온 자국만 끝까지 사라지고 이후에는 틱을 끈다.
    if (VisibleMarks.IsEmpty())
    {
        SetComponentTickEnabled(false);
    }
}

// 바퀴별 바닥 접촉을 확인하고 간격·면 방향이 이어질 때만 자국을 추가한다.
void UMWVehicleSkidMarkComponent::SampleWheel(int32 WheelIndex, const FVector& WheelCenter, double RadiusCm,
                                              const UPrimitiveComponent& DriveCollision)
{
    UWorld* World = GetWorld();
    if (!World || !GetStaticMesh() || WidthPerRadius <= 0.f || Lifetime <= 0.f || PeakOpacity <= 0.f)
    {
        return;
    }

    // 차체가 접지 중이어도 바퀴는 가장자리 밖에 있을 수 있어 바퀴별로 바닥을 확인한다.
    const FVector Probe = FVector::UpVector * RadiusCm;
    FHitResult Hit;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(MWTireSkid), true, GetOwner());
    const FCollisionResponseParams Responses(DriveCollision.GetCollisionResponseToChannels());
    if (!World->LineTraceSingleByChannel(Hit, WheelCenter + Probe * 0.25, WheelCenter - Probe * 1.6,
                                         DriveCollision.GetCollisionObjectType(), Query, Responses) ||
        !Hit.IsValidBlockingHit() || Hit.ImpactNormal.Z < 0.5 || Cast<APawn>(Hit.GetActor()))
    {
        PreviousContacts.Remove(WheelIndex);
        return;
    }

    const FWheelContact Current{Hit.ImpactPoint, Hit.ImpactNormal};
    if (const FWheelContact* Previous = PreviousContacts.Find(WheelIndex))
    {
        const FVector Delta = Current.Position - Previous->Position;
        const double Distance = Delta.Length();
        if (Distance < RadiusCm * 0.5)
        {
            return;
        }

        if (Distance <= MaxGapCm && FVector::DotProduct(Previous->Normal, Current.Normal) >= 0.9)
        {
            const FVector Normal = (Previous->Normal + Current.Normal).GetSafeNormal();
            const FVector Center = (Previous->Position + Current.Position) * 0.5 + Normal * SurfaceLiftCm;
            const double WidthCm = RadiusCm * WidthPerRadius;
            const FQuat Rotation = FRotationMatrix::MakeFromXZ(Delta, Normal).ToQuat();
            const FVector Scale((Distance + WidthCm * 0.2) / PlaneSizeCm, WidthCm / PlaneSizeCm, 1.0);
            AddMark(FTransform(Rotation, Center, Scale));
        }
    }

    PreviousContacts.Add(WheelIndex, Current);
}

// 오래된 인스턴스를 재사용해 차량당 자국 수를 제한한다.
void UMWVehicleSkidMarkComponent::AddMark(const FTransform& Transform)
{
    // 긴 경기에서도 표시 비용이 계속 늘지 않도록 오래된 월드 자국부터 재사용한다.
    int32 Index;
    if (GetInstanceCount() < MaxMarksPerVehicle)
    {
        Index = AddInstance(Transform, /*월드 좌표=*/true);
    }
    else
    {
        Index = NextMarkToReplace;
        UpdateInstanceTransform(Index, Transform, /*월드 좌표=*/true);
        NextMarkToReplace = (NextMarkToReplace + 1) % MaxMarksPerVehicle;
    }
    if (Index != INDEX_NONE)
    {
        VisibleMarks.Add(Index, FVisibleMark{GetWorld()->GetTimeSeconds(), PeakOpacity});
        SetCustomDataValue(Index, OpacityDataIndex, PeakOpacity);
        SetComponentTickEnabled(true);
    }
}
