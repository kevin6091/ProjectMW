// 복구 트랙 데이터의 충돌·기믹·음향을 실행한다. 트랙 배치 최종 승인을 새로 만들지 않는다.

#include "Gameplay/Track/MWTrackRuntimeComponent.h"

#include "Algo/AnyOf.h"
#include "Components/BoxComponent.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/ChildActorComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "Gameplay/Track/MWTrackRuntimeSubsystem.h"
#include "Gameplay/Track/MWTrackRuntimeSettings.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "System/GameState/MWGameplayGameState.h"
#include "Gameplay/Vehicle/MWVehicleMovementComponent.h"
#include "Gameplay/Vehicle/MWVehiclePawn.h"
#include "Sound/SoundBase.h"
#include "Net/UnrealNetwork.h"

const FName UMWTrackRuntimeComponent::RoadTag(TEXT("MWTrackDriveCollision"));
const FName UMWTrackRuntimeComponent::TriggerTag(TEXT("MWTrackRaceTrigger"));
const FName UMWTrackRuntimeComponent::TrainTag(TEXT("MWTrackTrain"));
const FName UMWTrackRuntimeComponent::TrainHitTag(TEXT("MWTrackTrainHit"));
const FName UMWTrackRuntimeComponent::TrainBellTag(TEXT("MWTrackTrainBell"));
const FName UMWTrackRuntimeComponent::TrafficTag(TEXT("MWTrackTraffic"));
const FName UMWTrackRuntimeComponent::TrafficHitTag(TEXT("MWTrackTrafficHit"));

void UMWTrackRuntimeComponent::SetTriggerCollision(UPrimitiveComponent& Component)
{
    Component.SetCollisionObjectType(ECC_WorldDynamic);
    Component.SetCollisionResponseToAllChannels(ECR_Ignore);
    Component.SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
    Component.SetGenerateOverlapEvents(true);
}

UMWTrackRuntimeComponent::UMWTrackRuntimeComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

// 기존 월드 카탈로그의 복구 설정을 준비하고 현재 트랙 수명에 연결한다.
void UMWTrackRuntimeComponent::BeginPlay()
{
    Super::BeginPlay();
    // 클라이언트의 동적 컴포넌트는 액터 채널 복제로 생성될 수 있어 초기 설정을 여기서도 보완한다.
    if (!bConfigured)
    {
        if (UMWTrackRuntimeSubsystem* Runtime = GetWorld()->GetSubsystem<UMWTrackRuntimeSubsystem>())
        {
            Runtime->ConfigureRuntimeComponent(*this);
        }
    }
}

// 기존 복제 계약에 따라 소유자 전용 값과 다른 플레이어에게 보일 상태를 등록한다.
void UMWTrackRuntimeComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UMWTrackRuntimeComponent, LiftActiveAt);
    DOREPLIFETIME(UMWTrackRuntimeComponent, bLiftButtonPressed);
    DOREPLIFETIME(UMWTrackRuntimeComponent, SeeSawTurn);
}

// 탑승 관계·생성 컴포넌트·교통·음향을 정리해 이전 트랙 참조가 남지 않게 한다.
void UMWTrackRuntimeComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    bPreview = true;
    SetComponentTickEnabled(false);
    SetTrainBell(false);
    // 소유 액터에 추가한 충돌·시각 컴포넌트는 자동으로 함께 사라지지 않으므로 직접 해제한다.
    ClearRiders();
    for (const TWeakObjectPtr<UActorComponent>& Generated : GeneratedComponents)
    {
        if (UActorComponent* Component = Generated.Get())
        {
            if (UPrimitiveComponent* Primitive = Cast<UPrimitiveComponent>(Component))
            {
                Primitive->OnComponentBeginOverlap.RemoveAll(this);
                Primitive->OnComponentEndOverlap.RemoveAll(this);
            }
            Component->DestroyComponent();
        }
    }
    GeneratedComponents.Reset();
    Triggers.Reset();
    RiderTriggers.Reset();
    Super::EndPlay(EndPlayReason);
}

// 복구 데이터의 값과 에셋 참조를 소유한 뒤 충돌·움직임·교통을 구성한다.
void UMWTrackRuntimeComponent::Configure(const FMWTrackDefinition& InData)
{
    if (bConfigured || !IsValid(GetOwner()) || !GetOwner()->GetRootComponent())
    {
        return;
    }
    Piece = InData;
    bConfigured = true;
    const FMWTrackDefinition& Data = Piece;
    BindStartSignals();
    AActor& Actor = *GetOwner();
    TInlineComponentArray<UStaticMeshComponent*> Visuals(&Actor);
    Motions.Reserve(Data.Motions.Num());
    for (const FMWTrackMotionData& Motion : Data.Motions)
    {
        FMotion& Entry = Motions.AddDefaulted_GetRef();
        Entry.Data = Motion;
        const bool bTrafficGate = Motion.Type == EMWTrackMotion::TrafficGate
            && Data.TrafficLanes.IsValidIndex(Motion.TrafficLaneIndex);
        for (UStaticMeshComponent* Visual : Visuals)
        {
            if (Motion.Type == EMWTrackMotion::SeeSaw && Motion.CounterweightTags.ContainsByPredicate(
                    [Visual](FName Tag) { return Visual->ComponentHasTag(Tag); }))
            {
                Visual->SetMobility(EComponentMobility::Movable);
                Entry.Counterweights.Add({Visual, Visual->GetRelativeTransform()});
            }
            if (Motion.RendererTags.ContainsByPredicate(
                    [Visual](FName Tag)
                    {
                        return Visual->ComponentHasTag(Tag);
                    }))
            {
                Visual->SetMobility(EComponentMobility::Movable);
                const FTransform Rest = bTrafficGate
                    ? Visual->GetComponentTransform().GetRelativeTransform(Actor.GetRootComponent()->GetComponentTransform())
                    : Visual->GetRelativeTransform();
                Entry.Parts.Add({Visual, Rest});
                if (Motion.Type == EMWTrackMotion::TimedDoor && Visual->ComponentHasTag(Motion.LitRendererTag))
                {
                    Entry.LitDoor = Visual;
                }
            }
        }
        if (bTrafficGate && !Entry.Parts.IsEmpty())
        {
            const FMWTrackTrafficLaneData& Lane = Data.TrafficLanes[Motion.TrafficLaneIndex];
            Entry.TrafficAxis = Lane.Start.GetUnitAxis(EAxis::Y);
            const FVector Up = Lane.Start.GetUnitAxis(EAxis::Z);
            const FVector Side = FVector::CrossProduct(Up, Entry.TrafficAxis);
            // 바닥문 두 판의 원점은 같은 개구부의 반대쪽 힌지다. 단일 차단봉은 바깥쪽 위로 든다.
            const bool bHatch = Entry.Parts.Num() == 2 &&
                FVector::DotProduct(Entry.Parts[0].Rest.GetLocation() - Motion.Pivot.GetLocation(), Side) *
                FVector::DotProduct(Entry.Parts[1].Rest.GetLocation() - Motion.Pivot.GetLocation(), Side) < 0.0;
            for (FMovedPart& Part : Entry.Parts)
            {
                const auto* Mesh = CastChecked<UStaticMeshComponent>(Part.Component.Get());
                if (const UStaticMesh* Asset = Mesh->GetStaticMesh())
                {
                    const FBox Bounds = Asset->GetBoundingBox().TransformBy(Part.Rest);
                    const FVector Arm = Bounds.GetCenter() - Part.Rest.GetLocation();
                    const double PositiveRise = FVector::DotProduct(FVector::CrossProduct(Entry.TrafficAxis, Arm), Up);
                    Part.TrafficAngle = FMath::Sign(PositiveRise) * FMath::Abs(Motion.Amount) * (bHatch ? -1.0 : 1.0);
                    if (bHatch)
                    {
                        Entry.TrafficAperture += Bounds;
                    }
                }
            }
        }
    }

    for (const FMWTrackShapeData& Shape : Data.Shapes)
    {
        if (UPrimitiveComponent* Component = CreateShape(Shape))
        {
            if (Motions.IsValidIndex(Shape.MotionIndex))
            {
                FMotion& Motion = Motions[Shape.MotionIndex];
                if (Motion.Data.Type == EMWTrackMotion::TimedDoor && Shape.Trigger == EMWTrackTrigger::None)
                {
                    // 원본은 접지용 상자를 회전시키지 않고 개폐 클립의 이벤트 시각에 끄고 켠다.
                    Motion.DoorFloor = Component;
                }
                else if (Motion.Data.Type == EMWTrackMotion::LiftButton && Shape.Trigger == EMWTrackTrigger::None)
                {
                    // 이 접지면은 완전히 내려간 버튼의 높이에서만 켜고 버튼 이동을 따라가지 않는다.
                    LiftButtonSurface = Component;
                    RoadCollision.Remove(Component);
                }
                else
                {
                    Motion.Parts.Add({Component, Shape.Local});
                }
            }
            if (Shape.Trigger == EMWTrackTrigger::LiftRide)
            {
                LiftRide = Component;
            }
            else if (Shape.Trigger == EMWTrackTrigger::SeeSawRide)
            {
                SeeSawRide = Component;
            }
            else if (Shape.Trigger == EMWTrackTrigger::LiftButton)
            {
                LiftButton = Component;
            }
        }
    }

    if (!Data.Rails.IsEmpty() && !Data.TrainParts.IsEmpty() &&
        FMath::IsFinite(Data.TrainInterval) && Data.TrainInterval > 0.f &&
        FMath::IsFinite(Data.TrainTransitSeconds) && Data.TrainTransitSeconds > 0.f &&
        FMath::IsFinite(Data.TrainTravelHalfLength) && Data.TrainTravelHalfLength > 0.f)
    {
        FBox TrainBounds(EForceInit::ForceInit);
        for (const FMWTrackTrainPart& Part : Data.TrainParts)
        {
            UStaticMeshComponent* Visual = NewObject<UStaticMeshComponent>(&Actor, NAME_None, RF_Transient);
            Visual->SetupAttachment(Actor.GetRootComponent());
            Visual->SetMobility(EComponentMobility::Movable);
            Visual->SetStaticMesh(Part.Mesh);
            Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Visual->SetHiddenInGame(true);
            Visual->ComponentTags.Add(TrainTag);
            Actor.AddInstanceComponent(Visual);
            GeneratedComponents.Add(Visual);
            Visual->RegisterComponent();
            Train.Add(Visual);
            TrainBounds += Part.Mesh->GetBoundingBox().TransformBy(Part.Local);
        }
        UBoxComponent* Hit = NewObject<UBoxComponent>(&Actor, NAME_None, RF_Transient);
        Hit->InitBoxExtent(TrainBounds.GetExtent());
        TrainCenter = TrainBounds.GetCenter();
        Hit->SetupAttachment(Actor.GetRootComponent());
        Hit->SetMobility(EComponentMobility::Movable);
        Hit->ComponentTags.Add(TrainHitTag);
        Hit->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Actor.AddInstanceComponent(Hit);
        GeneratedComponents.Add(Hit);
        Hit->RegisterComponent();
        TrainHitbox = Hit;
        if (Data.TrainBell && GetNetMode() != NM_DedicatedServer)
        {
            UAudioComponent* Audio = NewObject<UAudioComponent>(&Actor, NAME_None, RF_Transient);
            Audio->SetupAttachment(Actor.GetRootComponent());
            FVector Center = FVector::ZeroVector;
            for (const FTransform& Rail : Data.Rails)
            {
                Center += Rail.GetLocation();
            }
            Audio->SetRelativeLocation(Center / Data.Rails.Num());
            Audio->bAutoActivate = false;
            Audio->bOverrideAttenuation = true;
            Audio->AttenuationOverrides.AttenuationShapeExtents = FVector(2200, 0, 0);
            Audio->AttenuationOverrides.FalloffDistance = 7500;
            Audio->SetSound(Data.TrainBell);
            Audio->ComponentTags.Add(TrainBellTag);
            Actor.AddInstanceComponent(Audio);
            GeneratedComponents.Add(Audio);
            Audio->RegisterComponent();
            Bell = Audio;
        }
    }
    ConfigureTraffic();
    SetPreview(bPreview);
}

bool UMWTrackRuntimeComponent::EnsureCourseFinishTrigger(const FTransform& PortFrame, const FVector& HalfExtent)
{
    return EnsureCourseRaceTrigger(EMWTrackTrigger::Finish, PortFrame, HalfExtent);
}

bool UMWTrackRuntimeComponent::EnsureCourseCheckpointTrigger(const FTransform& PortFrame, const FVector& HalfExtent)
{
    return EnsureCourseRaceTrigger(EMWTrackTrigger::Checkpoint, PortFrame, HalfExtent);
}

bool UMWTrackRuntimeComponent::HasCheckpointTrigger() const
{
    return (CourseFinishTrigger.IsValid() && CourseFinishShape.Trigger == EMWTrackTrigger::Checkpoint)
        || Piece.Shapes.ContainsByPredicate([](const FMWTrackShapeData& Shape) { return Shape.Trigger == EMWTrackTrigger::Checkpoint; });
}

bool UMWTrackRuntimeComponent::EnsureCourseRaceTrigger(EMWTrackTrigger Trigger, const FTransform& PortFrame, const FVector& HalfExtent)
{
    if (!bConfigured || bPreview || !GetOwner()->HasAuthority() || PortFrame.ContainsNaN()
        || !PortFrame.GetRotation().IsNormalized() || HalfExtent.ContainsNaN() || HalfExtent.GetMin() <= 0.0)
    {
        return false;
    }
    if (Piece.Shapes.ContainsByPredicate([Trigger](const FMWTrackShapeData& Shape)
        { return Shape.Trigger == Trigger; }))
    {
        return true;
    }
    CourseFinishShape.Shape = EMWTrackShape::Box;
    CourseFinishShape.Trigger = Trigger;
    CourseFinishShape.Extent = HalfExtent;
    // Port의 +X는 코스 밖이다. 영역의 바깥 면을 연결점에 맞추고 도로 위로 세운다.
    CourseFinishShape.Local = FTransform(PortFrame.GetRotation(),
        PortFrame.TransformPosition(FVector(-HalfExtent.X, 0.0, HalfExtent.Z)));
    CourseRespawnPoints.Reset();
    if (Trigger == EMWTrackTrigger::Checkpoint)
    {
        const FQuat Rotation = (PortFrame.GetRotation() * FQuat(FVector::UpVector, UE_HALF_PI)).GetNormalized();
        for (const double Offset : {-300.0, 300.0, -600.0, 600.0})
        {
            CourseRespawnPoints.Add(FTransform(Rotation, PortFrame.TransformPosition(FVector(400, Offset, 60))));
        }
    }
    if (!CourseFinishTrigger.IsValid()) CourseFinishTrigger = CreateShape(CourseFinishShape);
    SetPreview(false);
    return CourseFinishTrigger.IsValid();
}

// 복구한 로컬 변환과 형상 데이터로 실제 트랙의 충돌 또는 트리거를 만든다.
UPrimitiveComponent* UMWTrackRuntimeComponent::CreateShape(const FMWTrackShapeData& Shape)
{
    AActor& Actor = *GetOwner();
    UPrimitiveComponent* Component = nullptr;
    switch (Shape.Shape)
    {
    case EMWTrackShape::Mesh:
        if (Shape.Mesh)
        {
            UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(&Actor, NAME_None, RF_Transient);
            Mesh->SetStaticMesh(Shape.Mesh);
            Component = Mesh;
        }
        break;
    case EMWTrackShape::Box:
    {
        UBoxComponent* Box = NewObject<UBoxComponent>(&Actor, NAME_None, RF_Transient);
        Box->InitBoxExtent(Shape.Extent);
        Component = Box;
        break;
    }
    case EMWTrackShape::Capsule:
    {
        UCapsuleComponent* Capsule = NewObject<UCapsuleComponent>(&Actor, NAME_None, RF_Transient);
        Capsule->InitCapsuleSize(Shape.Extent.X, Shape.Extent.Z);
        Component = Capsule;
        break;
    }
    case EMWTrackShape::Sphere:
    {
        USphereComponent* Sphere = NewObject<USphereComponent>(&Actor, NAME_None, RF_Transient);
        Sphere->InitSphereRadius(Shape.Extent.X);
        Component = Sphere;
        break;
    }
    }
    if (!Component)
    {
        return nullptr;
    }
    Component->SetupAttachment(Actor.GetRootComponent());
    Component->SetRelativeTransform(Shape.Local);
    Component->SetMobility(EComponentMobility::Movable);
    Component->SetHiddenInGame(true);
    Component->SetCastShadow(false);
    Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    if (Shape.Trigger == EMWTrackTrigger::None)
    {
        Component->SetCollisionObjectType(ECC_WorldStatic);
        Component->SetCollisionResponseToAllChannels(ECR_Block);
        Component->SetGenerateOverlapEvents(false);
        Component->ComponentTags.Add(RoadTag);
        if (Shape.MotionIndex == INDEX_NONE)
        {
            Component->ComponentTags.Add(FixedRoadTag);
        }
        RoadCollision.Add(Component);
    }
    else
    {
        SetTriggerCollision(*Component);
        Component->ComponentTags.Add(TriggerTag);
        Triggers.Add(Component, &Shape);
        if (Shape.Trigger == EMWTrackTrigger::Roller || Shape.Trigger == EMWTrackTrigger::LiftRide ||
            Shape.Trigger == EMWTrackTrigger::SeeSawRide)
        {
            RiderTriggers.Add(Component).Shape = &Shape;
            Component->OnComponentEndOverlap.AddDynamic(this, &UMWTrackRuntimeComponent::OnRiderEndOverlap);
        }
        Component->OnComponentBeginOverlap.AddDynamic(this, &UMWTrackRuntimeComponent::OnTrigger);
    }
    Actor.AddInstanceComponent(Component);
    GeneratedComponents.Add(Component);
    Component->RegisterComponent();
    return Component;
}

// 미리보기 조각에서 실제 경기 트리거·충돌·음향이 동작하지 않도록 표시 상태를 구분한다.
void UMWTrackRuntimeComponent::SetPreview(bool bInPreview)
{
    bPreview = bInPreview;
    if (!bConfigured)
    {
        return;
    }
    // BP에 배치한 경기용 입자는 설치한 조각에서만 켠다. 전시 조각은 비활성 템플릿 그대로 둔다.
    static const FName CourseParticleTag(TEXT("MWTrackCourseParticles"));
    TInlineComponentArray<UNiagaraComponent*> Particles(GetOwner());
    for (UNiagaraComponent* Particle : Particles)
    {
        if (!Particle->ComponentHasTag(CourseParticleTag)) continue;
        const bool bPlay = !bPreview && GetNetMode() != NM_DedicatedServer;
        if (bPlay && !Particle->IsActive()) Particle->Activate();
        else if (!bPlay && Particle->IsActive()) Particle->DeactivateImmediate();
    }
    const ECollisionEnabled::Type Collision = bPreview ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryOnly;
    for (const TWeakObjectPtr<UPrimitiveComponent>& Road : RoadCollision)
    {
        if (Road.IsValid())
        {
            Road->SetCollisionEnabled(Collision);
        }
    }
    for (const auto& Trigger : Triggers)
    {
        if (UPrimitiveComponent* Component = Trigger.Key.Get())
        {
            Component->SetCollisionEnabled(Collision);
        }
    }
    if (bPreview)
    {
        LastDoorEvent = INDEX_NONE;
        if (UPrimitiveComponent* Surface = LiftButtonSurface.Get())
        {
            Surface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        }
        ClearRiders();
        SetTrainActive(false);
        SetTrainBell(false);
        for (FTrafficSlot& Slot : Traffic)
        {
            SetTrafficActive(Slot, false);
        }
    }
    UpdateStartSignals();
    const bool bHasMotion = !Motions.IsEmpty() || !Train.IsEmpty() || !Traffic.IsEmpty() || !StartSignals.IsEmpty();
    SetComponentTickEnabled(!bPreview && bHasMotion);
}

// 경기 연출이 호스트·원격에서 같은 시간축을 쓰도록 서버 시각을 조회한다.
double UMWTrackRuntimeComponent::GetRaceTime() const
{
    const UWorld* World = GetWorld();
    if (const AGameStateBase* GameState = World->GetGameState())
    {
        return GameState->GetServerWorldTimeSeconds();
    }
    return World->GetTimeSeconds();
}

// 유효한 차량과 현재 단계·권한을 검사해 원래 트랙 효과를 실행한다.
void UMWTrackRuntimeComponent::OnTrigger(UPrimitiveComponent* Overlapped, AActor* OtherActor,
                                         UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex, bool bFromSweep,
                                         const FHitResult& Sweep)
{
    AMWVehiclePawn* Vehicle = Cast<AMWVehiclePawn>(OtherActor);
    if (!bConfigured || bPreview || !IsValid(Vehicle))
    {
        return;
    }
    if (FRiderTrigger* RiderTrigger = RiderTriggers.Find(Overlapped))
    {
        RiderTrigger->Riders.Add(Vehicle);
        if (RiderTrigger->Shape->Trigger == EMWTrackTrigger::LiftRide)
        {
            CastChecked<UMWVehicleMovementComponent>(Vehicle->GetMovementComponent())->SetTrackLiftBase(GetOwner());
        }
        return;
    }
    if (!Vehicle->HasAuthority() && !Vehicle->IsLocallyControlled())
    {
        return;
    }
    const FMWTrackShapeData* const* Entry = Triggers.Find(Overlapped);
    if (!Entry)
    {
        return;
    }
    const FMWTrackShapeData& Shape = **Entry;
    switch (Shape.Trigger)
    {
    case EMWTrackTrigger::Boost:
        CastChecked<UMWVehicleMovementComponent>(Vehicle->GetMovementComponent())
            ->ApplyTrackBoost(Shape.Amount, Shape.Duration);
        break;
    case EMWTrackTrigger::LiftButton:
        if (GetOwner()->HasAuthority() && Vehicle->CanDrive() && LiftRide.IsValid() && !bLiftButtonPressed)
        {
            bLiftAwaitingRider = true;
            bLiftButtonPressed = true;
            GetOwner()->ForceNetUpdate();
        }
        break;
    case EMWTrackTrigger::Start:
    case EMWTrackTrigger::Checkpoint:
    case EMWTrackTrigger::Finish:
        GetWorld()->GetSubsystem<UMWTrackRuntimeSubsystem>()->ProcessRaceTrigger(*Vehicle, *GetOwner(), Shape.Trigger,
            &Shape == &CourseFinishShape ? CourseRespawnPoints : Piece.RespawnPoints);
        break;
    default:
        break;
    }
}

// 같은 차량의 다른 충돌 본체가 남았는지 확인한 뒤 발판 탑승 관계를 해제한다.
void UMWTrackRuntimeComponent::OnRiderEndOverlap(UPrimitiveComponent* Overlapped, AActor* OtherActor,
                                                 UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex)
{
    AMWVehiclePawn* Vehicle = Cast<AMWVehiclePawn>(OtherActor);
    FRiderTrigger* RiderTrigger = RiderTriggers.Find(Overlapped);
    // 같은 Pawn의 다른 충돌 본체가 아직 트리거 위에 있을 수 있어 완전히 벗어났는지 다시 확인한다.
    if (Vehicle && RiderTrigger && !Overlapped->IsOverlappingActor(Vehicle))
    {
        RiderTrigger->Riders.Remove(Vehicle);
        if (RiderTrigger->Shape->Trigger == EMWTrackTrigger::LiftRide)
        {
            CastChecked<UMWVehicleMovementComponent>(Vehicle->GetMovementComponent())->ClearTrackLiftBase(GetOwner());
        }
    }
}

// 모든 탑승 차량의 발판 참조와 선행 틱 관계를 해제한다.
void UMWTrackRuntimeComponent::ClearRiders()
{
    for (auto& Trigger : RiderTriggers)
    {
        for (const TWeakObjectPtr<AMWVehiclePawn>& Rider : Trigger.Value.Riders)
        {
            if (AMWVehiclePawn* Vehicle = Rider.Get())
            {
                CastChecked<UMWVehicleMovementComponent>(Vehicle->GetMovementComponent())
                    ->ClearTrackLiftBase(GetOwner());
            }
        }
        Trigger.Value.Riders.Reset();
    }
}

// 발판의 로컬 이동량을 차량 보간에서 사용하는 월드 좌표로 변환한다.
FVector UMWTrackRuntimeComponent::GetLiftWorldOffset() const
{
    const AActor* Owner = GetOwner();
    return IsValid(Owner) ? Owner->GetActorTransform().TransformVector(PlatformOffset) : FVector::ZeroVector;
}

// 복제된 시작 시각으로 발판 높이를 구하고 안전한 탑승자 사본에 이동량을 적용한다.
void UMWTrackRuntimeComponent::UpdateLift(double Time)
{
    UPrimitiveComponent* Ride = LiftRide.Get();
    FRiderTrigger* RiderTrigger = RiderTriggers.Find(Ride);
    const FMotion* Lift = Motions.FindByPredicate(
        [](const FMotion& Motion)
        {
            return Motion.Data.Type == EMWTrackMotion::Lift || Motion.Data.Type == EMWTrackMotion::Shuttle;
        });
    if (!Lift || !RiderTrigger || Lift->Data.Rate <= 0.f || Lift->Data.Amount <= 0.f)
    {
        return;
    }
    if (Lift->Data.Type == EMWTrackMotion::Shuttle)
    {
        // 양 끝에서 정차하고 서버 시간으로 왕복 위상을 계산해 늦게 합류해도 같은 위치를 표시한다.
        const double TravelSeconds = 2.0 * Lift->Data.Amount / Lift->Data.Rate;
        const double HoldSeconds = FMath::Max(0.f, Lift->Data.EndpointHoldSeconds);
        const double HalfCycle = TravelSeconds + HoldSeconds;
        const double Clock = FMath::Fmod(Time, 2.0 * HalfCycle);
        const double Completed = FMath::FloorToDouble(Time / (2.0 * HalfCycle)) * TravelSeconds;
        OutboundTravelSeconds = Completed + FMath::Clamp(Clock - HoldSeconds, 0.0, TravelSeconds);
        InboundTravelSeconds = Completed + FMath::Clamp(Clock - HalfCycle - HoldSeconds, 0.0, TravelSeconds);
        const double Alpha = FMath::Clamp((FMath::Fmod(Clock, HalfCycle) - HoldSeconds) / TravelSeconds, 0.0, 1.0);
        const double TravelFraction = Clock < HalfCycle ? Alpha : 1.0 - Alpha;
        const double Offset = Lift->Data.Amount * (2.0 * TravelFraction - 1.0);
        MovePlatformRiders(*RiderTrigger, Lift->Data.Axis.GetSafeNormal() * Offset);
        return;
    }
    const double RiseSeconds = Lift->Data.Amount / Lift->Data.Rate;
    const double ReturnAt = RiseSeconds + FMath::Max(0.f, Piece.LiftReturnDelay);
    if (GetOwner()->HasAuthority() && bLiftButtonPressed)
    {
        if (bLiftAwaitingRider)
        {
            const auto* Zone = Cast<UBoxComponent>(Ride);
            const bool bBoarded = Zone && Algo::AnyOf(RiderTrigger->Riders,
                [Zone](const TWeakObjectPtr<AMWVehiclePawn>& Entry)
                {
                    const AMWVehiclePawn* Vehicle = Entry.Get();
                    const auto* Hull = Vehicle ? Cast<UBoxComponent>(Vehicle->GetRootComponent()) : nullptr;
                    const auto* Movement = Vehicle ? Cast<UMWVehicleMovementComponent>(Vehicle->GetMovementComponent()) : nullptr;
                    if (!Hull || !Movement || !Movement->IsGrounded() || !Vehicle->CanDrive())
                    {
                        return false;
                    }

                    // 탑승 상자의 앞쪽에 차가 걸친 순간은 제외한다. 차체 전체가 발판 안에 있어야 출발한다.
                    const FVector Extent = Hull->GetUnscaledBoxExtent();
                    const FBox LocalHull = FBox(-Extent, Extent).TransformBy(
                        Hull->GetComponentTransform().GetRelativeTransform(Zone->GetComponentTransform()));
                    const FVector Max = Zone->GetUnscaledBoxExtent();
                    return LocalHull.Min.X >= -Max.X && LocalHull.Max.X <= Max.X
                        && LocalHull.Min.Y >= -Max.Y && LocalHull.Max.Y <= Max.Y;
                });
            if (bBoarded)
            {
                LiftActiveAt = Time + FMath::Max(0.f, Piece.LiftDelay);
                bLiftAwaitingRider = false;
                GetOwner()->ForceNetUpdate();
            }
        }
        else if (Time >= LiftActiveAt + ReturnAt + RiseSeconds &&
                 (!LiftButton.IsValid() || LiftButton->GetOverlapInfos().IsEmpty()))
        {
            bLiftButtonPressed = false;
            GetOwner()->ForceNetUpdate();
        }
    }
    if (LiftActiveAt < 0)
    {
        return;
    }
    const double Elapsed = Time - LiftActiveAt;
    // 서버 기준 시작 시각에서 높이를 다시 계산하면 늦은 복제나 프레임 정지 뒤에도 같은 높이를 복원한다.
    // 각 기기에서 프레임 간격을 따로 누적하면 승강기 위치가 서로 어긋난다.
    const double Height =
        Elapsed <= ReturnAt ? Elapsed * Lift->Data.Rate : Lift->Data.Amount - (Elapsed - ReturnAt) * Lift->Data.Rate;
    MovePlatformRiders(*RiderTrigger, FVector(0, 0, FMath::Clamp(Height, 0.0, static_cast<double>(Lift->Data.Amount))));
}

void UMWTrackRuntimeComponent::MovePlatformRiders(FRiderTrigger& Trigger, const FVector& NewOffset)
{
    const FVector LocalDelta = NewOffset - PlatformOffset;
    if (LocalDelta.IsNearlyZero())
    {
        return;
    }
    PlatformOffset = NewOffset;

    // Pawn 이동이 중첩 이벤트를 일으켜 갱신 중 탑승자 집합을 바꿀 수 있다.
    TArray<TWeakObjectPtr<AMWVehiclePawn>, TInlineAllocator<4>> Riders;
    for (auto It = Trigger.Riders.CreateIterator(); It; ++It)
    {
        if (It->IsValid())
            Riders.Add(*It);
        else
            It.RemoveCurrent();
    }
    const FVector Delta = GetOwner()->GetActorTransform().TransformVector(LocalDelta);
    for (const TWeakObjectPtr<AMWVehiclePawn>& Rider : Riders)
    {
        if (AMWVehiclePawn* Vehicle = Rider.Get())
        {
            // 발판과 함께 옮긴 뒤 차량의 표시 이력에도 같은 좌표 변화를 반영한다.
            Vehicle->ApplyTrackLiftDelta(Delta);
        }
    }
}

double UMWTrackRuntimeComponent::GetTrafficGateOpenAmount(const FMotion& Motion) const
{
    const FMWTrackMotionData& Gate = Motion.Data;
    if (!Piece.TrafficLanes.IsValidIndex(Gate.TrafficLaneIndex) || Gate.Rate <= 0.f)
    {
        return 0.0;
    }
    const FMWTrackTrafficLaneData& Lane = Piece.TrafficLanes[Gate.TrafficLaneIndex];
    if (Lane.Radius > 0.f || Lane.Speed <= 0.f)
    {
        return 0.0;
    }
    // 출입구마다 실제 피벗을 지나가는 시각이 다르다. 차종별 앞뒤 끝이 모두 통과할 때까지 연다.
    const double GateDistance = FVector::DotProduct(Gate.Pivot.GetLocation() - Lane.Start.GetLocation(), Lane.Start.GetUnitAxis(EAxis::Y));
    double OpenAmount = 0.0;
    for (const FTrafficSlot& Slot : Traffic)
    {
        if (Slot.LaneIndex != Gate.TrafficLaneIndex)
        {
            continue;
        }
        double HoldStart = Slot.Entry.LiftSeconds + (GateDistance - Slot.StartDistance - Slot.FrontDistance) / Lane.Speed;
        double HoldEnd = Slot.Entry.LiftSeconds + (GateDistance - Slot.StartDistance - Slot.RearDistance) / Lane.Speed;
        if (Motion.TrafficAperture.IsValid && Slot.Entry.LiftSeconds > 0.0)
        {
            // 입구는 상승하기 전에, 출구는 뒷부분이 아래로 완전히 사라질 때까지 비워 둔다.
            if (Gate.bAtLaneEnd)
            {
                HoldStart = Slot.Entry.LiftSeconds + Slot.RouteSeconds -
                    (Slot.Exit.HalfLength + FMath::Max(0.0, Slot.FrontDistance)) / Lane.Speed;
                HoldEnd = Slot.DriveSeconds;
            }
            else
            {
                HoldStart = 0.0;
                HoldEnd = Slot.Entry.LiftSeconds +
                    (Slot.Entry.HalfLength - FMath::Min(0.0, Slot.RearDistance)) / Lane.Speed;
            }
        }
        const double Period = Slot.PeriodSeconds;
        const double RelativePhase = FMath::Fmod(Slot.Phase - HoldStart, Period);
        const double SinceFrontCrosses = RelativePhase < 0.0 ? RelativePhase + Period : RelativePhase;
        const double CrossingDuration = HoldEnd - HoldStart;
        const double Distance = SinceFrontCrosses <= CrossingDuration ? 0.0
            : FMath::Min(SinceFrontCrosses - CrossingDuration, Period - SinceFrontCrosses);
        OpenAmount = FMath::Max(OpenAmount, 1.0 - Distance * Gate.Rate);
    }
    return FMath::SmoothStep(0.0, 1.0, OpenAmount);
}

// 원본 축·기준 자세·진행 시간으로 복구 트랙 부품을 움직인다.
void UMWTrackRuntimeComponent::ApplyMotions(double Time, float DeltaTime, double TrainPhase, double TrainTransitSeconds)
{
    bool bTrainWarning = TrainPhase < TrainTransitSeconds;
    for (const FMotion& Motion : Motions)
    {
        const FMWTrackMotionData& Data = Motion.Data;
        if (Data.Type == EMWTrackMotion::TrafficGate && !Motion.TrafficAxis.IsNearlyZero())
        {
            const double Open = GetTrafficGateOpenAmount(Motion);
            const FTransform& Root = GetOwner()->GetRootComponent()->GetComponentTransform();
            for (const FMovedPart& Part : Motion.Parts)
            {
                if (USceneComponent* Component = Part.Component.Get())
                {
                    FTransform Pose = Part.Rest;
                    Pose.SetRotation(FQuat(Motion.TrafficAxis, FMath::DegreesToRadians(Part.TrafficAngle * Open)) * Part.Rest.GetRotation());
                    Component->SetWorldTransform(Pose * Root);
                }
            }
            continue;
        }
        double Degrees = 0;
        if (Data.Type == EMWTrackMotion::TimedDoor)
        {
            continue;
        }
        if (Data.Type == EMWTrackMotion::SeeSaw)
        {
            if (GetOwner()->HasAuthority()) UpdateSeeSaw(Data, Time, DeltaTime);
            Degrees = SeeSawTurn.AngleAt(Time, Data);
            // 상판의 기울기를 하부 장식의 선회로 바꾼다. 고정 기둥 충돌은 이 목록에 포함하지 않는다.
            const FVector Base = Data.CounterweightPivot.GetTranslation();
            const FQuat BaseTurn(Data.CounterweightPivot.GetUnitAxis(EAxis::Z), FMath::DegreesToRadians(-Degrees));
            for (const FMovedPart& Part : Motion.Counterweights)
            {
                if (USceneComponent* Visual = Part.Component.Get())
                {
                    Visual->SetRelativeLocationAndRotation(Base + BaseTurn.RotateVector(Part.Rest.GetTranslation() - Base),
                                                           BaseTurn * Part.Rest.GetRotation());
                }
            }
        }
        else if (Data.Type == EMWTrackMotion::LiftButton)
        {
            LiftButtonDepth = FMath::FInterpConstantTo(LiftButtonDepth, bLiftButtonPressed ? Data.Amount : 0.f,
                                                       DeltaTime, Data.Rate);
            if (UPrimitiveComponent* Surface = LiftButtonSurface.Get())
            {
                const ECollisionEnabled::Type Collision = bLiftButtonPressed && LiftButtonDepth >= Data.Amount
                    ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision;
                if (Surface->GetCollisionEnabled() != Collision)
                    Surface->SetCollisionEnabled(Collision);
            }
        }
        else if (Data.Type == EMWTrackMotion::Barrier)
        {
            double GateOpen = 1.0;
            if (TrainTransitSeconds > 0.0)
            {
                // 통과 사이에 두 번의 회전, 열린 대기, 진입 전 닫힌 대기를 확보한다.
                const double StageBudget = (Piece.TrainInterval - TrainTransitSeconds) / 4.0;
                const double Transition = Data.Rate > 0.f ? FMath::Min(1.0 / Data.Rate, StageBudget) : 0.0;
                const double ClosedLead = Transition > 0.0 ? Transition : StageBudget;
                const double SinceTrainCleared = TrainPhase - TrainTransitSeconds;
                const double UntilClosed = Piece.TrainInterval - TrainPhase - ClosedLead;
                GateOpen = Transition > 0.0
                    ? FMath::SmoothStep(0.0, Transition, FMath::Min(SinceTrainCleared, UntilClosed))
                    : (SinceTrainCleared >= 0.0 && UntilClosed > 0.0 ? 1.0 : 0.0);
            }
            Degrees = Data.Amount * GateOpen;
            bTrainWarning |= GateOpen < 1.0;
        }
        else if (Data.Type == EMWTrackMotion::Roller)
        {
            double RotationTime = Time;
            if (Data.PlatformRotation == EMWPlatformRotation::Outbound) RotationTime = OutboundTravelSeconds;
            if (Data.PlatformRotation == EMWPlatformRotation::Inbound) RotationTime = InboundTravelSeconds;
            Degrees = FMath::Fmod(RotationTime * Data.Rate, 360.0);
        }
        else if (Data.Type == EMWTrackMotion::LoopingRotation)
        {
            const FRichCurve* Curve = Data.LoopAngle.GetRichCurveConst();
            float First, Last;
            Curve->GetTimeRange(First, Last);
            if (Last > First)
            {
                Degrees = Curve->Eval(First + FMath::Fmod(Time, static_cast<double>(Last - First)));
            }
        }
        const FQuat Rotation(Data.Axis, FMath::DegreesToRadians(Degrees));
        for (const FMovedPart& Part : Motion.Parts)
        {
            if (!Part.Component.IsValid())
            {
                continue;
            }
            FTransform Pose = Part.Rest;
            if (Data.Type == EMWTrackMotion::Lift || Data.Type == EMWTrackMotion::Shuttle)
            {
                Pose.AddToTranslation(PlatformOffset);
            }
            else if (Data.Type == EMWTrackMotion::LiftButton)
            {
                Pose.AddToTranslation(-Data.Axis * LiftButtonDepth);
            }
            else
            {
                Pose.SetLocation(Data.Pivot.GetLocation() +
                                 Rotation.RotateVector(Part.Rest.GetLocation() - Data.Pivot.GetLocation()));
                Pose.SetRotation(Rotation * Part.Rest.GetRotation());
                if (Data.bFollowsPlatform)
                {
                    Pose.AddToTranslation(PlatformOffset);
                }
            }
            Part.Component->SetRelativeTransform(Pose);
        }
    }
    if (!Train.IsEmpty())
    {
        SetTrainBell(bTrainWarning);
    }
}

namespace
{
float GetUnloadedSeeSawAngle(double Time, const FMWTrackMotionData& Data)
{
    return Data.RestAngle > 0.f ? Data.RestAngle * FMath::Sin(Time * Data.RestTurnRate / Data.RestAngle) : 0.f;
}
}

float FMWSeeSawTurn::AngleAt(double ServerTime, const FMWTrackMotionData& Data) const
{
    if (bFreeSwing) return GetUnloadedSeeSawAngle(ServerTime, Data);
    const float Travel = Rate * static_cast<float>(FMath::Max(0.0, ServerTime - StartedAt));
    return StartAngle + FMath::Clamp(TargetAngle - StartAngle, -Travel, Travel);
}

void UMWTrackRuntimeComponent::UpdateSeeSaw(const FMWTrackMotionData& Data, double Time, float DeltaTime)
{
    const FRiderTrigger* Trigger = RiderTriggers.Find(SeeSawRide);
    if (!Trigger || Trigger->Shape->Amount <= 0.f) return;

    const float Current = SeeSawTurn.AngleAt(Time, Data);
    const FTransform Track = GetOwner()->GetActorTransform();
    const FQuat Tilt(Data.Axis, FMath::DegreesToRadians(Current));
    const FVector LoweredSide = Tilt.RotateVector(FVector::CrossProduct(Data.Axis, FVector::UpVector));
    double Leverage = 0.0;
    for (const TWeakObjectPtr<AMWVehiclePawn>& Rider : Trigger->Riders)
    {
        const AMWVehiclePawn* Vehicle = Rider.Get();
        if (!Vehicle || !CastChecked<UMWVehicleMovementComponent>(Vehicle->GetMovementComponent())->IsGrounded()) continue;
        const FVector Local = Track.InverseTransformPosition(Vehicle->GetActorLocation());
        const double Distance = FVector::DotProduct(Local - Data.Pivot.GetLocation(), LoweredSide);
        Leverage += FMath::Clamp(Distance / Trigger->Shape->Amount, -1.0, 1.0);
    }

    // 양쪽에 선 차량은 축으로부터의 거리만큼 서로 상쇄한다. 공중에 뜬 차는 하중에서 제외한다.
    const bool bLoaded = !FMath::IsNearlyZero(Leverage);
    if (!bLoaded && SeeSawTurn.bFreeSwing) return;
    const float Target = bLoaded ? FMath::Sign(Leverage) * Data.Amount : GetUnloadedSeeSawAngle(Time, Data);
    const float DistanceOutsideRest = FMath::GetMappedRangeValueClamped(
        FVector2D(Data.RestAngle, Data.Amount), FVector2D(0.0, 1.0), FMath::Abs(Current));
    const float Rate = bLoaded ? FMath::Abs(Leverage) * Data.Rate :
                                FMath::Lerp(Data.RestTurnRate, Data.Rate, DistanceOutsideRest);
    const bool bFree = !bLoaded && FMath::Abs(Current - Target) <= Rate * DeltaTime;
    if (SeeSawTurn.bFreeSwing == bFree && SeeSawTurn.TargetAngle == Target && FMath::IsNearlyEqual(SeeSawTurn.Rate, Rate)) return;
    const bool bChangeDirection = SeeSawTurn.bFreeSwing != bFree || SeeSawTurn.TargetAngle * Target < 0.f;
    SeeSawTurn.StartAngle = Current;
    SeeSawTurn.StartedAt = Time;
    SeeSawTurn.TargetAngle = Target;
    SeeSawTurn.Rate = Rate;
    SeeSawTurn.bFreeSwing = bFree;
    if (bChangeDirection) GetOwner()->ForceNetUpdate();
}

void UMWTrackRuntimeComponent::UpdateTimedDoors(double Time)
{
    const FMWTrackDoorTiming& Timing = Piece.DoorTiming;
    if (Timing.WarningCount <= 0 || Timing.WarningInterval <= 0.f || Timing.SwingSeconds <= 0.f) return;

    // 대기 종료 뒤 한 박을 기다려 첫 경고를 내고 마지막 박에서 두 행의 역할을 바꾼다.
    const double FirstWarning = Timing.WaitSeconds + Timing.WarningInterval;
    const double HalfCycle = FirstWarning + Timing.WarningCount * Timing.WarningInterval;
    if (HalfCycle <= 0.0) return;
    const int64 Cycle = FMath::FloorToInt64(Time / HalfCycle);
    const double Phase = FMath::Fmod(Time, HalfCycle);
    const bool bWarning = Phase >= FirstWarning;
    const double WarningTime = Phase - FirstWarning;
    const bool bFlash = bWarning && FMath::Fmod(WarningTime, static_cast<double>(Timing.WarningInterval)) < Timing.WarningLightSeconds;
    const int32 Warning = bWarning ? FMath::Min(Timing.WarningCount, 1 + FMath::FloorToInt(WarningTime / Timing.WarningInterval)) : 0;
    const int64 Event = Cycle * (Timing.WarningCount + 1LL) + Warning;
    const bool bNewEvent = LastDoorEvent != INDEX_NONE && Event > LastDoorEvent && GetNetMode() != NM_DedicatedServer;
    LastDoorEvent = Event;
    const float Swing = FMath::SmoothStep(0.f, 1.f, static_cast<float>(Phase / Timing.SwingSeconds));
    FBox Hinges(ForceInit);

    for (const FMotion& Motion : Motions)
    {
        if (Motion.Data.Type != EMWTrackMotion::TimedDoor) continue;
        const bool bOpen = Motion.Data.bInitiallyOpen != ((Cycle & 1) != 0);
        const bool bLit = bFlash && !bOpen;
        const FQuat Rotation(Motion.Data.Axis, FMath::DegreesToRadians(Motion.Data.Amount * (bOpen ? Swing : 1.f - Swing)));
        for (const FMovedPart& Part : Motion.Parts)
        {
            if (USceneComponent* Hinge = Part.Component.Get())
            {
                Hinge->SetRelativeRotation(Rotation * Part.Rest.GetRotation());
                const bool bShow = (Hinge == Motion.LitDoor.Get()) == bLit;
                if (Hinge->IsVisible() != bShow || Hinge->bHiddenInGame == bShow)
                {
                    Hinge->SetVisibility(bShow);
                    Hinge->SetHiddenInGame(!bShow);
                }
            }
        }
        if (UPrimitiveComponent* Floor = Motion.DoorFloor.Get())
        {
            const ECollisionEnabled::Type Mode = bOpen && Phase >= Timing.ReleaseFloorSeconds
                ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryOnly;
            if (Floor->GetCollisionEnabled() != Mode) Floor->SetCollisionEnabled(Mode);
        }
        if (bNewEvent) Hinges += Motion.Data.Pivot.GetLocation();
    }
    if (bNewEvent && Hinges.IsValid)
    {
        const FVector Center = GetOwner()->GetActorTransform().TransformPosition(Hinges.GetCenter());
        if (Warning > 0)
        {
            UGameplayStatics::PlaySoundAtLocation(this, Timing.WarningSound, Center);
        }
        else
        {
            UGameplayStatics::PlaySoundAtLocation(this, Timing.SwitchSound, Center);
            UGameplayStatics::PlaySoundAtLocation(this, Timing.DoorSound, Center);
        }
    }
}

// 원본 레일과 시간 설정에 맞춰 기차 부품·충돌·경고음을 갱신한다.
void UMWTrackRuntimeComponent::UpdateTrain(double Time)
{
    const double Interval = Piece.TrainInterval;
    const int64 Cycle = FMath::FloorToInt64(Time / Interval);
    const double Phase = FMath::Fmod(Time, Interval);
    const double TransitSeconds = FMath::Min(Piece.TrainTransitSeconds, Piece.TrainInterval);
    if (Phase >= TransitSeconds)
    {
        SetTrainActive(false);
        return;
    }
    const FTransform& Rail = Piece.Rails[Cycle % Piece.Rails.Num()];
    const double HalfLength = Piece.TrainTravelHalfLength;
    const double Distance = FMath::Lerp(-HalfLength, HalfLength, Phase / TransitSeconds);
    FTransform Route = Rail;
    Route.AddToTranslation(Rail.GetUnitAxis(EAxis::Y) * Distance);
    for (int32 Index = 0; Index < Train.Num(); ++Index)
    {
        if (UStaticMeshComponent* Visual = Train[Index].Get())
        {
            Visual->SetRelativeTransform(Piece.TrainParts[Index].Local * Route);
        }
    }
    if (UBoxComponent* Hit = TrainHitbox.Get())
    {
        const FVector LocalVelocity = Rail.GetUnitAxis(EAxis::Y) * (2.0 * HalfLength / TransitSeconds);
        MoveHazardHitbox(*Hit, FTransform(TrainCenter) * Route, LocalVelocity,
            GetDefault<UMWTrackRuntimeSettings>()->TrainImpact, bTrainActive && Cycle == PreviousTrainCycle, TrainContacts);
    }
    PreviousTrainCycle = Cycle;
    SetTrainActive(true);
}

// 기차의 외형과 충돌 활성 여부를 같은 상태로 맞춘다.
void UMWTrackRuntimeComponent::SetTrainActive(bool bActive)
{
    if (bTrainActive == bActive)
    {
        return;
    }
    bTrainActive = bActive;
    for (const TWeakObjectPtr<UStaticMeshComponent>& Part : Train)
    {
        if (UStaticMeshComponent* Visual = Part.Get())
            Visual->SetHiddenInGame(!bActive);
    }
    if (!bActive)
    {
        TrainContacts.Vehicles.Reset();
    }
}

// 기존 경고음의 활성 상태를 전환하고 정지 시 재생 참조를 정리한다.
void UMWTrackRuntimeComponent::SetTrainBell(bool bActive)
{
    if (bBellActive == bActive || !Bell.IsValid())
    {
        return;
    }
    bBellActive = bActive;
    if (bActive)
    {
        Bell->Play();
    }
    else
    {
        Bell->Stop();
    }
}

// 차선·차종 가중치·슬롯 수로 복구 교통 외형과 충돌을 준비한다.
void UMWTrackRuntimeComponent::ConfigureTraffic()
{
    if (Piece.TrafficLanes.IsEmpty() || Piece.TrafficModels.IsEmpty())
    {
        return;
    }
    const UMWTrackRuntimeSettings& Settings = *GetDefault<UMWTrackRuntimeSettings>();
    TrafficCycleRate = FMath::Max(0.01, Settings.TrafficCycleRate);
    int32 Weight = 0;
    for (const FMWTrackTrafficModelData& Model : Piece.TrafficModels)
    {
        Weight += Model.VisualClass ? Model.Weight : 0;
    }
    if (Weight <= 0)
    {
        return;
    }

    AActor& Actor = *GetOwner();
    // 기존 교통 조합을 유지하도록 BP 참조에서 이전과 같은 짧은 클래스 이름을 읽는다.
    FRandomStream Random(FCrc::StrCrc32(*Piece.TrackClass.ToSoftObjectPath().GetAssetName()));
    for (int32 LaneIndex = 0; LaneIndex < Piece.TrafficLanes.Num(); ++LaneIndex)
    {
        const FMWTrackTrafficLaneData& Lane = Piece.TrafficLanes[LaneIndex];
        if (Lane.Length <= 0 || Lane.Speed <= 0)
        {
            continue;
        }
        double EntryDistance = 0.0;
        double ExitDistance = Lane.Length;
        const FMotion* EntryHatch = nullptr;
        const FMotion* ExitHatch = nullptr;
        const FVector Forward = Lane.Start.GetUnitAxis(EAxis::Y);
        const FVector Up = Lane.Start.GetUnitAxis(EAxis::Z);
        if (Lane.Radius <= 0.f)
        {
            for (const FMotion& Motion : Motions)
            {
                const FMWTrackMotionData& Gate = Motion.Data;
                if (Gate.Type != EMWTrackMotion::TrafficGate || Gate.TrafficLaneIndex != LaneIndex)
                {
                    continue;
                }
                const double GateDistance = FVector::DotProduct(
                    Gate.Pivot.GetLocation() - Lane.Start.GetLocation(), Forward);
                if (Gate.bAtLaneEnd)
                {
                    ExitDistance = FMath::Max(ExitDistance, GateDistance);
                    if (Motion.TrafficAperture.IsValid)
                    {
                        ExitHatch = &Motion;
                    }
                }
                else
                {
                    EntryDistance = FMath::Min(EntryDistance, GateDistance);
                    if (Motion.TrafficAperture.IsValid)
                    {
                        EntryHatch = &Motion;
                    }
                }
            }
        }
        for (int32 Index = 0; Index < Lane.Slots; ++Index)
        {
            int32 Draw = Random.RandRange(1, Weight);
            const FMWTrackTrafficModelData* Choice = Piece.TrafficModels.FindByPredicate(
                [&Draw](const FMWTrackTrafficModelData& Model)
                {
                    return Model.VisualClass && (Draw -= Model.Weight) <= 0;
                });
            if (!Choice)
            {
                continue;
            }

            UChildActorComponent* Visual = NewObject<UChildActorComponent>(&Actor, NAME_None, RF_Transient);
            Visual->SetupAttachment(Actor.GetRootComponent());
            Visual->SetMobility(EComponentMobility::Movable);
            Visual->SetChildActorClass(Choice->VisualClass);
            Visual->ComponentTags.Add(TrafficTag);
            Actor.AddInstanceComponent(Visual);
            GeneratedComponents.Add(Visual);
            Visual->RegisterComponent();
            AActor* Child = Visual->GetChildActor();
            if (!Child)
            {
                Visual->DestroyComponent();
                continue;
            }
            Child->SetActorEnableCollision(false);
            Child->SetActorHiddenInGame(true);
            FBox Bounds(ForceInit);
            if (Choice->bUseAuthoredPose)
            {
                // 외형 부품만 합쳐 차종 루트와 시퀀서의 빈 기준점이 피격 박스를 늘리지 않게 한다.
                TInlineComponentArray<UStaticMeshComponent*> Meshes(Child);
                for (const UStaticMeshComponent* Mesh : Meshes)
                {
                    if (const UStaticMesh* Asset = Mesh->GetStaticMesh())
                    {
                        Bounds += Asset->GetBoundingBox().TransformBy(
                            Mesh->GetComponentTransform().GetRelativeTransform(Child->GetActorTransform()));
                    }
                }
            }
            else
            {
                Bounds = Child->CalculateComponentsBoundingBoxInLocalSpace(true);
            }
            if (!Bounds.IsValid)
            {
                Visual->DestroyComponent();
                continue;
            }
            const FVector Extent = Bounds.GetExtent();
            // 조립 전 카탈로그를 열어도 기존 차종 배치를 읽을 수 있다.
            FTransform VisualToLane = Choice->bUseAuthoredPose
                ? Choice->VisualToLane : FTransform(FRotator(0, Extent.Y > Extent.X ? -90.0 : 0.0, 0));
            FBox AlignedBounds = Bounds.TransformBy(VisualToLane);
            FTrafficPortal EntryPortal;
            FTrafficPortal ExitPortal;
            double RoadScale = 1.0;
            if (EntryHatch && ExitHatch)
            {
                const FVector Side = FVector::CrossProduct(Up, Forward);
                const FVector HalfFootprint = AlignedBounds.Min.GetAbs().ComponentMax(AlignedBounds.Max.GetAbs());
                const auto FitOpening = [&Forward, &Side, &HalfFootprint](const FBox& Aperture)
                {
                    const FVector HalfOpening = Aperture.GetExtent();
                    const double LengthScale = FVector::DotProduct(HalfOpening, Forward.GetAbs()) /
                        FMath::Max(HalfFootprint.X, UE_DOUBLE_SMALL_NUMBER);
                    const double WidthScale = FVector::DotProduct(HalfOpening, Side.GetAbs()) /
                        FMath::Max(HalfFootprint.Y, UE_DOUBLE_SMALL_NUMBER);
                    return FMath::Min(LengthScale, WidthScale);
                };
                const FBox& EntryOpening = EntryHatch->TrafficAperture;
                const FBox& ExitOpening = ExitHatch->TrafficAperture;
                // 더 작은 개구부를 기준으로 차선 원점에서 균일하게 줄인다. 차종과 부품의 비율을 보존한다.
                const double Scale = FMath::Min3(1.0, FitOpening(EntryOpening), FitOpening(ExitOpening));
                if (FMath::IsFinite(Scale) && Scale > UE_DOUBLE_SMALL_NUMBER)
                {
                    const FBox FittedBounds(AlignedBounds.Min * Scale, AlignedBounds.Max * Scale);
                    const auto ReadPortal = [&Lane, &Forward, &Up, &Side, &FittedBounds](const FBox& Aperture)
                    {
                        FTrafficPortal Portal;
                        const FVector HalfOpening = Aperture.GetExtent();
                        const FVector ToCenter = Aperture.GetCenter() - Lane.Start.GetLocation();
                        Portal.HalfLength = FVector::DotProduct(HalfOpening, Forward.GetAbs());
                        Portal.Distance = FVector::DotProduct(ToCenter, Forward);
                        Portal.LateralOffset = Side * FVector::DotProduct(ToCenter, Side);
                        // 축소한 지붕까지 문 아래로 내려간 뒤 표시를 시작하거나 끝낸다.
                        Portal.Depth = FMath::Max(0.0, FittedBounds.Max.Z - FVector::DotProduct(ToCenter, Up) +
                            FVector::DotProduct(HalfOpening, Up.GetAbs()));
                        // 낮고 긴 차량도 차체 한 대가 문을 빠져나가는 동안 상승·하강이 보이도록 한다.
                        Portal.LiftSeconds = FMath::Max(Portal.Depth, FittedBounds.GetSize().X) / Lane.Speed;
                        return Portal;
                    };
                    const FTrafficPortal Entry = ReadPortal(EntryOpening);
                    const FTrafficPortal Exit = ReadPortal(ExitOpening);
                    if (Entry.Depth > 0.0 && Exit.Depth > 0.0 && Exit.Distance > Entry.Distance)
                    {
                        EntryPortal = Entry;
                        ExitPortal = Exit;
                        // 외형의 배율·바닥 오프셋과 피격 경계를 한 번에 같은 크기로 적용한다.
                        VisualToLane.MultiplyScale3D(FVector(Scale));
                        VisualToLane.ScaleTranslation(Scale);
                        AlignedBounds = FittedBounds;
                        if (const double* ConfiguredScale = Settings.TrafficRoadScaleByClass.Find(
                            TSoftClassPtr<AActor>(Choice->VisualClass.Get())))
                        {
                            RoadScale = FMath::Clamp(*ConfiguredScale, 1.0, 1.0 / Scale);
                        }
                    }
                }
            }

            UBoxComponent* Hit = NewObject<UBoxComponent>(&Actor, NAME_None, RF_Transient);
            Hit->InitBoxExtent(AlignedBounds.GetExtent());
            Hit->SetupAttachment(Actor.GetRootComponent());
            Hit->SetMobility(EComponentMobility::Movable);
            Hit->ComponentTags.Add(TrafficHitTag);
            Hit->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Actor.AddInstanceComponent(Hit);
            GeneratedComponents.Add(Hit);
            Hit->RegisterComponent();

            FTrafficSlot& Slot = Traffic.AddDefaulted_GetRef();
            Slot.Visual = Visual;
            Slot.Hitbox = Hit;
            Slot.BoundsCenter = AlignedBounds.GetCenter();
            Slot.FrontDistance = AlignedBounds.Max.X;
            Slot.RearDistance = AlignedBounds.Min.X;
            Slot.VisualToLane = VisualToLane;
            Slot.LaneIndex = LaneIndex;
            Slot.RoadScale = RoadScale;
            if (Lane.Radius > 0.f)
            {
                // 순환 차선은 한 바퀴의 호 길이를 사용해 차를 숨기거나 재배치하지 않는다.
                Slot.RouteSeconds = UE_DOUBLE_TWO_PI * Lane.Radius / Lane.Speed;
                Slot.OffsetSeconds = Slot.RouteSeconds * Index / Lane.Slots;
                Slot.PeriodSeconds = Slot.RouteSeconds;
            }
            else
            {
                // 직선 차선의 입출구에서 앞뒤 차체 전체가 통과한 후 표시를 바꾼다.
                Slot.StartDistance = EntryDistance - FMath::Max(0.0, Slot.FrontDistance);
                const double EndDistance = ExitDistance - FMath::Min(0.0, Slot.RearDistance);
                Slot.RouteSeconds = (EndDistance - Slot.StartDistance) / Lane.Speed;
                Slot.OffsetSeconds = LaneIndex * 0.75;
                if (EntryPortal.LiftSeconds > 0.0)
                {
                    Slot.Entry = EntryPortal;
                    Slot.Exit = ExitPortal;
                    Slot.StartDistance = EntryPortal.Distance;
                    Slot.RouteSeconds = (ExitPortal.Distance - EntryPortal.Distance) / Lane.Speed;
                }
                // 늘어난 출입 시간은 기존 숨김 대기에서 먼저 써서 같은 차선의 다음 출현 간격을 유지한다.
                Slot.PeriodSeconds = Slot.RouteSeconds + (Slot.Entry.Depth + Slot.Exit.Depth) / Lane.Speed
                    + FMath::Max(0.f, Lane.SpawnDelay);
            }
            Slot.DriveSeconds = Slot.Entry.LiftSeconds + Slot.RouteSeconds + Slot.Exit.LiftSeconds;
            Slot.PeriodSeconds = FMath::Max(Slot.PeriodSeconds, Slot.DriveSeconds);
        }
    }
}

// 현재 슬롯의 교통 외형과 충돌 표시를 함께 바꾼다.
void UMWTrackRuntimeComponent::SetTrafficActive(FTrafficSlot& Slot, bool bActive)
{
    if (bActive == Slot.bActive)
    {
        return;
    }
    Slot.bActive = bActive;
    if (AActor* Child = Slot.Visual.IsValid() ? Slot.Visual->GetChildActor() : nullptr)
    {
        Child->SetActorHiddenInGame(!bActive);
    }
    if (!bActive)
    {
        Slot.bOnRoad = false;
        Slot.Contacts.Vehicles.Reset();
    }
}

// 원본 차선 시간과 이동 상태를 사용해 교통 슬롯을 갱신한다.
void UMWTrackRuntimeComponent::UpdateTraffic(double Time)
{
    // 문과 차체는 같은 슬롯 위상을 읽는다. 설정 배율이 노면 주행뿐 아니라 출입·대기에도 적용된다.
    const double TrafficTime = Time * TrafficCycleRate;
    const FMWTrackHazardImpact& Impact = GetDefault<UMWTrackRuntimeSettings>()->TrafficImpact;
    for (FTrafficSlot& Slot : Traffic)
    {
        const FMWTrackTrafficLaneData& Lane = Piece.TrafficLanes[Slot.LaneIndex];
        const bool bCircular = Lane.Radius > 0.f;
        const double PreviousPhase = Slot.Phase;
        Slot.Phase = FMath::Fmod(TrafficTime + Slot.OffsetSeconds, Slot.PeriodSeconds);
        const double Phase = Slot.Phase;
        if (Phase >= Slot.DriveSeconds)
        {
            SetTrafficActive(Slot, false);
            continue;
        }

        FVector Position = Lane.Start.GetLocation();
        FVector Heading = Lane.Start.GetUnitAxis(EAxis::Y);
        const FVector Up = Lane.Start.GetUnitAxis(EAxis::Z);
        const double TravelTime = Phase - Slot.Entry.LiftSeconds;
        const bool bOnRoad = TravelTime >= 0.0 && TravelTime < Slot.RouteSeconds;
        double Scale = 1.0;
        if (Lane.Radius > 0)
        {
            const double Angle = Phase * Lane.Speed * Lane.Direction / Lane.Radius;
            double Sine, Cosine;
            FMath::SinCos(&Sine, &Cosine, Angle);
            Position += Lane.Start.TransformVectorNoScale(FVector(Cosine, Sine, 0) * Lane.Radius);
            Heading = Lane.Start.TransformVectorNoScale(FVector(-Sine, Cosine, 0) * Lane.Direction);
        }
        else
        {
            const double OnRoadTime = FMath::Clamp(TravelTime, 0.0, Slot.RouteSeconds);
            Position += Heading * (Slot.StartDistance + OnRoadTime * Lane.Speed) +
                FMath::Lerp(Slot.Entry.LateralOffset, Slot.Exit.LateralOffset, OnRoadTime / Slot.RouteSeconds);
            if (bOnRoad && Slot.RoadScale > 1.0)
            {
                // 최대 크기의 차체가 두 문과 겹치지 않는 구간에서 차체 길이만큼 서서히 전환한다.
                const double EntryClearance = OnRoadTime * Lane.Speed - Slot.Entry.HalfLength
                    - FMath::Max(0.0, -Slot.RearDistance * Slot.RoadScale);
                const double ExitClearance = (Slot.RouteSeconds - OnRoadTime) * Lane.Speed - Slot.Exit.HalfLength
                    - FMath::Max(0.0, Slot.FrontDistance * Slot.RoadScale);
                const double BodyLength = (Slot.FrontDistance - Slot.RearDistance) * Slot.RoadScale;
                const double Blend = FMath::SmoothStep(0.0, BodyLength, FMath::Min(EntryClearance, ExitClearance));
                Scale = FMath::Lerp(1.0, Slot.RoadScale, Blend);
            }
            if (TravelTime < 0.0)
            {
                Position -= Up * Slot.Entry.Depth * (1.0 - FMath::SmoothStep(0.0, Slot.Entry.LiftSeconds, Phase));
            }
            else if (TravelTime >= Slot.RouteSeconds && Slot.Exit.LiftSeconds > 0.0)
            {
                Position -= Up * Slot.Exit.Depth * FMath::SmoothStep(0.0, Slot.Exit.LiftSeconds, TravelTime - Slot.RouteSeconds);
            }
        }
        const FQuat Rotation = FRotationMatrix::MakeFromXZ(Heading, Up).ToQuat();
        const FTransform TravelPose(Rotation, Position, FVector(Scale));
        if (Slot.Visual.IsValid())
        {
            Slot.Visual->SetRelativeTransform(Slot.VisualToLane * TravelPose);
        }
        if (UBoxComponent* Hit = Slot.Hitbox.Get())
        {
            FTransform HitPose = TravelPose;
            HitPose.SetLocation(TravelPose.TransformPosition(Slot.BoundsCenter));
            if (bOnRoad)
            {
                MoveHazardHitbox(*Hit, HitPose, Heading * (Lane.Speed * TrafficCycleRate), Impact,
                    Slot.bOnRoad && (bCircular || Phase >= PreviousPhase), Slot.Contacts);
            }
            else
            {
                // 문 아래의 차량은 보이는 높이만 갱신한다. 같은 슬롯의 이전 도로 위치는 스윕하지 않는다.
                Hit->SetRelativeTransform(HitPose);
            }
        }
        Slot.bOnRoad = bOnRoad;
        SetTrafficActive(Slot, true);
    }
}

void UMWTrackRuntimeComponent::MoveHazardHitbox(UBoxComponent& Box, const FTransform& Pose,
                                                 const FVector& LocalVelocity, const FMWTrackHazardImpact& Impact,
                                                 bool bContinuous, FHazardContacts& Contacts)
{
    const FVector Previous = Box.GetComponentLocation();
    Box.SetRelativeTransform(Pose);
    if (!GetOwner()->HasAuthority())
    {
        return;
    }

    if (!bContinuous)
    {
        Contacts.Vehicles.Reset();
    }
    const FVector Current = Box.GetComponentLocation();
    const FVector WorldVelocity = GetOwner()->GetRootComponent()->GetComponentTransform().TransformVector(LocalVelocity);
    const FVector Heading = FVector::VectorPlaneProject(WorldVelocity, FVector::UpVector).GetSafeNormal();
    const FQuat Rotation = Box.GetComponentQuat();
    const FVector HalfExtent = Box.GetScaledBoxExtent();
    const FCollisionShape Shape = FCollisionShape::MakeBox(HalfExtent);
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(MWTrackHazard), false, GetOwner());
    const FCollisionObjectQueryParams PawnObjects(ECC_Pawn);
    TArray<FHitResult> Hits;
    const bool bSweep = bContinuous && !Current.Equals(Previous);
    if (bSweep)
    {
        GetWorld()->SweepMultiByObjectType(Hits, Previous, Current, Rotation, PawnObjects, Shape, Query);
    }
    else
    {
        // 생성 또는 경로 전환 시 이전 위치에서 현재 위치까지 한 번에 타격하지 않는다.
        TArray<FOverlapResult> Overlaps;
        GetWorld()->OverlapMultiByObjectType(Overlaps, Current, Rotation, PawnObjects, Shape, Query);
        for (const FOverlapResult& Overlap : Overlaps)
        {
            if (UPrimitiveComponent* Component = Overlap.GetComponent())
            {
                Hits.Emplace(Overlap.GetActor(), Component, Current, FVector::ZeroVector);
            }
        }
    }

    TSet<TWeakObjectPtr<AMWVehiclePawn>> CurrentContacts;
    for (const FHitResult& Hit : Hits)
    {
        AMWVehiclePawn* Vehicle = Cast<AMWVehiclePawn>(Hit.GetActor());
        if (!Vehicle || Hit.GetComponent() != Vehicle->GetRootComponent() || CurrentContacts.Contains(Vehicle))
        {
            continue;
        }
        CurrentContacts.Add(Vehicle);
        if (Contacts.Vehicles.Contains(Vehicle))
        {
            continue;
        }
        const FVector ContactCenter = bSweep ? FMath::Lerp(Previous, Current, Hit.Time) : Current;
        // 긴 차체를 스칠 때도 차체 중심에서 멀어지는 방향 대신 가까운 면에서 벗어나는 방향을 쓴다.
        const FVector Offset = Rotation.UnrotateVector(Vehicle->GetActorLocation() - ContactCenter);
        const double OutsideX = FMath::Abs(Offset.X) - HalfExtent.X;
        const double OutsideY = FMath::Abs(Offset.Y) - HalfExtent.Y;
        FVector LocalAway(FMath::Sign(Offset.X) * FMath::Max(0.0, OutsideX),
            FMath::Sign(Offset.Y) * FMath::Max(0.0, OutsideY), 0.0);
        if (LocalAway.IsNearlyZero())
        {
            // 프레임 시작부터 겹쳤거나 자신의 이동으로 들어간 차량은 가장 가까운 측면으로 분리한다.
            LocalAway = OutsideX >= OutsideY
                ? FVector(FMath::Sign(Offset.X), 0.0, 0.0)
                : FVector(0.0, FMath::Sign(Offset.Y), 0.0);
        }
        const FVector Away = FVector::VectorPlaneProject(Rotation.RotateVector(LocalAway), FVector::UpVector).GetSafeNormal();
        const FVector Direction = (Heading + Away).GetSafeNormal(UE_SMALL_NUMBER, Heading);
        const double ForwardSpeed = FMath::Clamp(FVector::DotProduct(WorldVelocity - Vehicle->GetVelocity(), Heading),
            0.0, FMath::Max(0.0, static_cast<double>(Impact.MaxForwardSpeed)));
        FVector Delta = Direction * ForwardSpeed + FVector::UpVector * FMath::Max(0.f, Impact.UpwardSpeed);
        // 넉백 상한이 이동 장애물 속도보다 작아도 접촉 방향으로 계속 파고들지 않게 상대 속도를 맞춘다.
        const FVector Separation = Away.IsNearlyZero() ? Heading : Away;
        const double ClosingSpeed = FVector::DotProduct(WorldVelocity - Vehicle->GetVelocity() - Delta, Separation);
        Delta += Separation * FMath::Max(0.0, ClosingSpeed);
        CastChecked<UMWVehicleMovementComponent>(Vehicle->GetMovementComponent())->ApplyTrackHazardImpact(Delta);
    }
    Contacts.Vehicles = MoveTemp(CurrentContacts);
}

// 설정된 실제 트랙에만 원본 시간 기반 움직임·기차·롤러·교통을 갱신한다.
void UMWTrackRuntimeComponent::TickComponent(float DeltaTime, ELevelTick TickType,
                                             FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    if (!bConfigured || bPreview || !IsValid(GetOwner()))
    {
        return;
    }
    const double Time = FMath::Max(0.0, GetRaceTime());
    double TrainPhase = 0.0;
    double TrainTransitSeconds = 0.0;
    if (!Train.IsEmpty())
    {
        UpdateTrain(Time);
        TrainPhase = FMath::Fmod(Time, static_cast<double>(Piece.TrainInterval));
        TrainTransitSeconds = FMath::Min(Piece.TrainTransitSeconds, Piece.TrainInterval);
    }
    if (!Traffic.IsEmpty())
    {
        UpdateTraffic(Time);
    }
    UpdateLift(Time);
    ApplyMotions(Time, DeltaTime, TrainPhase, TrainTransitSeconds);
    UpdateTimedDoors(Time);
    ApplyRollers();
    UpdateStartSignals();
}

void UMWTrackRuntimeComponent::BindStartSignals()
{
    const auto* Settings = GetDefault<UMWTrackRuntimeSettings>();
    if (GetNetMode() == NM_DedicatedServer || !Settings->StartTrackClass.Get() ||
        !GetOwner()->IsA(Settings->StartTrackClass.Get()) || Settings->GreenSignalRow.IsNone()) return;

    TArray<FName> Names = Settings->RedSignalRows;
    Names.Add(Settings->GreenSignalRow);
    TInlineComponentArray<UStaticMeshComponent*> Parts(GetOwner());
    for (FName Name : Names)
    {
        UStaticMeshComponent** Part = Parts.FindByPredicate([Name](const UStaticMeshComponent* Mesh)
        {
            return Mesh->GetFName() == Name;
        });
        UMaterialInterface* Material = Part ? (*Part)->GetMaterial(0) : nullptr;
        FLinearColor Color;
        float Intensity;
        if (!Material || !Material->GetVectorParameterValue(FHashedMaterialParameterInfo(Settings->SignalColorParameter), Color) ||
            !Material->GetScalarParameterValue(FHashedMaterialParameterInfo(Settings->SignalIntensityParameter), Intensity))
        {
            UE_LOG(LogTemp, Warning, TEXT("시작 트랙의 신호등 행 %s 또는 재질 파라미터를 연결하지 못했습니다."), *Name.ToString());
            continue;
        }
        if (auto* Instance = (*Part)->CreateDynamicMaterialInstance(0, Material))
        {
            StartSignals.Add({Instance, Color, Intensity});
        }
    }
    if (StartSignals.Num() != Names.Num())
    {
        // 행 하나라도 없으면 색상 순서를 임의로 재해석하지 않는다.
        StartSignals.Reset();
    }
}

void UMWTrackRuntimeComponent::UpdateStartSignals()
{
    if (StartSignals.IsEmpty()) return;
    const auto* Settings = GetDefault<UMWTrackRuntimeSettings>();
    const auto* State = GetWorld()->GetGameState<AMWGameplayGameState>();
    const EMWRoomPhase Phase = !bPreview && State ? State->GetRoomPhase() : EMWRoomPhase::PreparingRace;
    const int32 RedCount = StartSignals.Num() - 1;
    int32 LitRed = 0;
    if (Phase == EMWRoomPhase::Countdown && Settings->StartSignalStepSeconds > 0.f)
    {
        const double Remaining = State->GetPhaseSecondsRemaining();
        LitRed = RedCount - FMath::FloorToInt(FMath::Clamp(Remaining / Settings->StartSignalStepSeconds, 0.0,
            static_cast<double>(RedCount)));
    }
    bool bSignalLit = false;
    for (int32 Index = 0; Index < StartSignals.Num(); ++Index)
    {
        FStartSignalRow& Row = StartSignals[Index];
        const bool bLit = Index < RedCount ? Index < LitRed : Phase == EMWRoomPhase::Racing;
        if (Row.bLit == bLit) continue;
        Row.bLit = bLit;
        bSignalLit |= bLit;
        if (auto* Material = Row.Material.Get())
        {
            const float Scale = bLit ? 1.f : Settings->UnlitSignalColorScale;
            FLinearColor Color = Row.LitColor * Scale;
            Color.A = Row.LitColor.A;
            Material->SetVectorParameterValue(Settings->SignalColorParameter, Color);
            Material->SetScalarParameterValue(Settings->SignalIntensityParameter, bLit ? Row.LitIntensity : 0.f);
        }
    }
    // 현재 행에 맞춰 한 번 재생하고 경기 도중 뒤늦게 로드한 초록 행은 조용히 표시한다.
    if (bSignalLit && Phase == EMWRoomPhase::Countdown)
    {
        UGameplayStatics::PlaySound2D(this, Settings->CountdownSound.LoadSynchronous());
    }
    else if (bSignalLit && Phase == EMWRoomPhase::Racing && bWasShowingCountdown)
    {
        UGameplayStatics::PlaySound2D(this, Settings->GoSound.LoadSynchronous());
    }
    bWasShowingCountdown = Phase == EMWRoomPhase::Countdown;
}

// 실제 롤러에 닿은 차량에 기존 표면 속도 API로 이동 효과를 전달한다.
void UMWTrackRuntimeComponent::ApplyRollers()
{
    for (auto& Trigger : RiderTriggers)
    {
        FRiderTrigger& Entry = Trigger.Value;
        if (!Trigger.Key.IsValid() || Entry.Shape->Trigger != EMWTrackTrigger::Roller || Entry.Riders.IsEmpty())
            continue;
        const FVector Velocity = Trigger.Key->GetForwardVector() * Entry.Shape->Amount;
        for (auto It = Entry.Riders.CreateIterator(); It; ++It)
        {
            if (AMWVehiclePawn* Vehicle = It->Get())
            {
                if (Vehicle->HasAuthority() || Vehicle->IsLocallyControlled())
                {
                    CastChecked<UMWVehicleMovementComponent>(Vehicle->GetMovementComponent())
                        ->ApplyTrackSurfaceVelocity(Velocity, 0.10f);
                }
            }
            else
            {
                It.RemoveCurrent();
            }
        }
    }
}
