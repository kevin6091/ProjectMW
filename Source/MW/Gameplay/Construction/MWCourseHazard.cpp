#include "Gameplay/Construction/MWCourseHazard.h"

#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/ChildActorComponent.h"
#include "EngineUtils.h"
#include "Gameplay/MWVisualSequence.h"
#include "Gameplay/Construction/MWTrackSnap.h"
#include "Gameplay/Track/MWTrackRuntimeSubsystem.h"
#include "Gameplay/Track/MWTrackRuntimeSettings.h"
#include "Gameplay/Vehicle/MWVehiclePawn.h"
#include "Kismet/GameplayStatics.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundBase.h"
#include "System/GameState/MWGameplayGameState.h"

const FMWCourseHazardDefinition* UMWCourseHazardSettings::FindHazard(FName Id) const
{
    return Hazards.FindByPredicate([Id](const auto& Hazard) { return Hazard.Id == Id && !Id.IsNone(); });
}

const FMWCourseHazardRoad* UMWCourseHazardSettings::FindRoad(const TSoftClassPtr<AActor>& Road) const
{
    return Roads.FindByPredicate([&Road](const auto& Entry) { return Entry.Road == Road; });
}

bool UMWCourseHazardSettings::Allows(const TSoftClassPtr<AActor>& Road, FName Id, int32 Slot) const
{
    const auto* Entry = FindRoad(Road);
    const auto* Hazard = FindHazard(Id);
    return Entry && Entry->Slots.IsValidIndex(Slot) && Hazard && !Hazard->Visual.IsNull()
        && (Entry->Slots[Slot].Mask & Hazard->FeatureMask) != 0;
}

AMWCourseHazard::AMWCourseHazard()
{
    bReplicates = true;
    bAlwaysRelevant = true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
    Visual = CreateDefaultSubobject<UChildActorComponent>(TEXT("Visual"));
    Visual->SetupAttachment(GetRootComponent());
    Barrier = CreateDefaultSubobject<UBoxComponent>(TEXT("Barrier"));
    Bumper = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Bumper"));
    for (UPrimitiveComponent* Shape : {static_cast<UPrimitiveComponent*>(Barrier.Get()), static_cast<UPrimitiveComponent*>(Bumper.Get())})
    {
        Shape->SetupAttachment(GetRootComponent());
        Shape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Shape->SetCollisionResponseToAllChannels(ECR_Ignore);
        Shape->SetCanEverAffectNavigation(false);
    }
    Barrier->SetCollisionObjectType(ECC_WorldStatic);
    Barrier->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
    Bumper->SetCollisionObjectType(ECC_WorldDynamic);
    Bumper->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
    Bumper->SetGenerateOverlapEvents(true);
}

bool AMWCourseHazard::Place(AActor& Road, FName Id, int32 Index)
{
    if (!Road.HasAuthority() || Road.IsActorBeingDestroyed()) return false;
    const auto& Settings = *GetDefault<UMWCourseHazardSettings>();
    const TSoftClassPtr<AActor> Class(Road.GetClass());
    if (!Settings.Allows(Class, Id, Index)) return false;
    const auto& Def = *Settings.FindHazard(Id);
    const auto& Slot = Settings.FindRoad(Class)->Slots[Index];
    FMWTrackPortFrames Ports;
    if (!MWTrackSnap::ReadPorts(Road, Ports) || !Def.Visual.LoadSynchronous()) return false;
    const FTransform Local(Slot.Rotation, Slot.Position);
    const FTransform World = Local * Road.GetActorTransform();
    const auto* Track = Road.GetWorld()->GetSubsystem<UMWTrackRuntimeSubsystem>()->FindTrackDefinition(Class);
    // 원본 허용 슬롯도 다음 라운드의 접합부·체크포인트나 등록된 차량 복귀 위치와 겹치면 비워 둔다.
    const FBox LocalShape = FBox(-Def.HalfExtent, Def.HalfExtent).ShiftBy(Def.Center);
    const auto& Seam = *GetDefault<UMWTrackRuntimeSettings>();
    const auto* VehicleBox = Cast<UBoxComponent>(GetDefault<AMWVehiclePawn>()->GetRootComponent());
    if (!Track || !VehicleBox) return false;
    const FVector VehicleSize = VehicleBox->GetUnscaledBoxExtent();
    const FVector SeamExtent(Seam.TrackOverlapSeamDepth + VehicleSize.X, Seam.TrackOverlapSeamHalfWidth, VehicleSize.Z);
    for (const FTransform& Port : Ports)
        if (LocalShape.TransformBy(Local.GetRelativeTransform(Port)).Intersect(FBox(-SeamExtent, SeamExtent))) return false;
    for (const FTransform& Respawn : Track->RespawnPoints)
        if (LocalShape.TransformBy(Local.GetRelativeTransform(Respawn)).Intersect(FBox(-VehicleSize, VehicleSize))) return false;
    for (const auto& Shape : Track->Shapes)
        if ((Shape.Trigger == EMWTrackTrigger::Checkpoint || Shape.Trigger == EMWTrackTrigger::Finish || Shape.Trigger == EMWTrackTrigger::Start)
            && LocalShape.TransformBy(Local.GetRelativeTransform(Shape.Local)).Intersect(FBox(-Shape.Extent, Shape.Extent))) return false;
    const FBox Footprint = LocalShape.TransformBy(World);
    for (TActorIterator<AMWCourseHazard> It(Road.GetWorld()); It; ++It)
    {
        const auto* Other = Settings.FindHazard(It->DefinitionId);
        if (Other && Footprint.Intersect(FBox(-Other->HalfExtent, Other->HalfExtent).ShiftBy(Other->Center).TransformBy(It->GetActorTransform()))) return false;
    }

    auto* Actor = Road.GetWorld()->SpawnActorDeferred<AMWCourseHazard>(
        StaticClass(), World, &Road, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (!Actor) return false;
    Actor->DefinitionId = Id;
    Actor->FinishSpawning(World);
    // 코스 정리 시 아직 BeginPlay를 받지 않은 도로도 Destroy될 수 있다.
    Road.OnDestroyed.AddUniqueDynamic(Actor, &ThisClass::RoadDestroyed);
    return true;
}

void AMWCourseHazard::RoadDestroyed(AActor*)
{
    if (HasAuthority() && !IsActorBeingDestroyed()) Destroy();
}

void AMWCourseHazard::BeginPlay()
{
    Super::BeginPlay();
    if (HasAuthority()) Bumper->OnComponentBeginOverlap.AddUniqueDynamic(this, &ThisClass::Contact);
    Refresh();
}

void AMWCourseHazard::Refresh()
{
    const auto* Def = GetDefault<UMWCourseHazardSettings>()->FindHazard(DefinitionId);
    if (!Def) return;
    if (GetNetMode() != NM_DedicatedServer)
    {
        Visual->SetChildActorClass(Def->Visual.LoadSynchronous());
        if (AActor* Model = Visual->GetChildActor()) Model->SetActorEnableCollision(false);
    }
    if (Def->Kind == EMWCourseHazardKind::Barrier)
    {
        Barrier->SetRelativeLocation(Def->Center);
        Barrier->SetBoxExtent(Def->HalfExtent);
        Barrier->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    }
    else if (HasAuthority())
    {
        Bumper->SetRelativeLocation(Def->Center);
        Bumper->SetCapsuleSize(Def->HalfExtent.X, Def->HalfExtent.Z);
        Bumper->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    }
}

void AMWCourseHazard::Contact(UPrimitiveComponent*, AActor* Other, UPrimitiveComponent* Part, int32, bool, const FHitResult&)
{
    const auto* GS = GetWorld()->GetGameState<AMWGameplayGameState>();
    auto* Vehicle = Cast<AMWVehiclePawn>(Other);
    if (!HasAuthority() || !Vehicle || Part != Vehicle->GetRootComponent() || !Vehicle->CanDrive()
        || !GS || GS->GetRoomPhase() != EMWRoomPhase::Racing) return;
    const auto* Def = GetDefault<UMWCourseHazardSettings>()->FindHazard(DefinitionId);
    if (!Def) return;
    const FVector Out = FVector::VectorPlaneProject(Vehicle->GetActorLocation() - GetActorLocation(), GetActorUpVector());
    const FVector Direction = Out.GetSafeNormal(UE_SMALL_NUMBER, -Vehicle->GetActorForwardVector());
    Vehicle->ApplyItemHit(Direction * Def->PushSpeed, 0.f);
    PlayContactFeedback(Def->HitSounds.IsEmpty() ? INDEX_NONE : FMath::RandHelper(Def->HitSounds.Num()));
}

void AMWCourseHazard::PlayContactFeedback_Implementation(int32 SoundIndex)
{
    if (GetNetMode() == NM_DedicatedServer) return;
    const auto* Def = GetDefault<UMWCourseHazardSettings>()->FindHazard(DefinitionId);
    if (!Def) return;
    if (Def->HitSounds.IsValidIndex(SoundIndex))
        UGameplayStatics::PlaySoundAtLocation(this, Def->HitSounds[SoundIndex].LoadSynchronous(), GetActorLocation());
    if (!IsValid(ReactionPlayer))
    {
        auto* Animation = Def->HitReaction.LoadSynchronous();
        AActor* Model = Visual->GetChildActor();
        if (!Animation || !IsValid(Model)) return;
        FMovieSceneSequencePlaybackSettings Settings;
        Settings.FinishCompletionStateOverride = EMovieSceneCompletionModeOverride::ForceRestoreState;
        ALevelSequenceActor* PlayerActor = nullptr;
        auto* Player = ULevelSequencePlayer::CreateLevelSequencePlayer(this, Animation, Settings, PlayerActor);
        if (!PlayerActor) return;
        if (!Player || !MWVisualSequence::BindActorParts(*Animation, *PlayerActor, *Model))
        {
            PlayerActor->Destroy();
            return;
        }
        ReactionPlayer = PlayerActor;
    }
    if (auto* Player = ReactionPlayer->GetSequencePlayer())
    {
        // 도로 충돌체는 고정하고 눌리는 메시만 처음부터 다시 재생한다.
        Player->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(Player->GetStartTime().Time, EUpdatePositionMethod::Jump));
        Player->Play();
        UE_LOG(LogTemp, Verbose, TEXT("[MWCourseHazard] %s contact reaction"), *DefinitionId.ToString());
    }
}

void AMWCourseHazard::EndPlay(EEndPlayReason::Type Reason)
{
    if (IsValid(ReactionPlayer))
    {
        if (auto* Player = ReactionPlayer->GetSequencePlayer()) Player->Stop();
        ReactionPlayer->Destroy();
    }
    Super::EndPlay(Reason);
}

void AMWCourseHazard::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(AMWCourseHazard, DefinitionId, COND_InitialOnly);
}
