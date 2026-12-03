// 기존 아이템 지급·사용·거절 계약을 검사하는 자동화 테스트다. 실제 입력 PIE를 대신하지 않는다.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Camera/CameraShakeBase.h"
#include "NiagaraSystem.h"

#include "Components/BoxComponent.h"
#include "Components/LineBatchComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Data/MWItemDefinitionData.h"
#include "Data/MWVehicleDriveData.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/EngineBaseTypes.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Gameplay/Items/MWCoursePickupComponent.h"
#include "Gameplay/Items/MWCoursePickupSettings.h"
#include "Gameplay/Items/MWItemBallisticProjectile.h"
#include "Gameplay/Items/MWItemComponent.h"
#include "Gameplay/Items/MWMountedItemPresentation.h"
#include "Gameplay/Items/MWPickupBox.h"
#include "Gameplay/Items/MWPlacedMine.h"
#include "Gameplay/Track/MWTrackRuntimeComponent.h"
#include "Gameplay/Vehicle/MWVehiclePawn.h"
#include "Gameplay/Vehicle/MWVehicleMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "LevelSequence.h"
#include "System/GameState/MWGameplayGameState.h"
#include "System/MWPlayerState.h"
#include "TimerManager.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMWMountedItemCatalog, "MW.Items.MountedPresentationCatalog",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMWCoursePickupSupportedFloor, "MW.Items.CoursePickupSupportedFloor",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMWCoursePickupSupportedFloor::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());
    const auto AddDeck = [World](double Top)
    {
        AActor* Track = World->SpawnActor<AActor>();
        auto* Surface = NewObject<UBoxComponent>(Track);
        Track->SetRootComponent(Surface);
        Surface->SetBoxExtent(FVector(300, 300, 5));
        Surface->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Surface->SetCollisionResponseToAllChannels(ECR_Ignore);
        Surface->SetCollisionResponseToChannel(UMWVehicleMovementComponent::VehicleGroundChannel, ECR_Block);
        Surface->ComponentTags.Add(UMWTrackRuntimeComponent::FixedRoadTag);
        Surface->SetWorldLocation(FVector(0, 0, Top - 5));
        Surface->RegisterComponent();
        auto* Runtime = NewObject<UMWTrackRuntimeComponent>(Track);
        Track->AddInstanceComponent(Runtime);
        Runtime->RegisterComponent();
        return Track;
    };
    AActor* Lower = AddDeck(0.0);
    AActor* Upper = AddDeck(250.0);
    const auto* Settings = GetDefault<UMWCoursePickupSettings>();
    const FVector Extent(55, 55, 70);
    FVector Result = FVector::ZeroVector;
    TestTrue(TEXT("Clear upper deck permits a pickup on the requested lower road"),
        UMWCoursePickupComponent::FindSupportedBoxPosition(*Lower, FVector::ZeroVector, FQuat::Identity, Extent, *Settings, Result));
    TestTrue(TEXT("Lower pickup uses its own surface"), FMath::IsNearlyEqual(Result.Z, Settings->BoxOriginHeight));
    TestTrue(TEXT("Upper pickup stays on its own deck"),
        UMWCoursePickupComponent::FindSupportedBoxPosition(*Upper, FVector(0, 0, 250), FQuat::Identity, Extent, *Settings, Result)
        && FMath::IsNearlyEqual(Result.Z, 250.0 + Settings->BoxOriginHeight));
    Upper->SetActorLocation(FVector(0, 0, Settings->BoxOriginHeight + Extent.Z * 0.5));
    TestFalse(TEXT("Upper deck intersecting the pickup volume blocks the lower lane"),
        UMWCoursePickupComponent::FindSupportedBoxPosition(*Lower, FVector::ZeroVector, FQuat::Identity, Extent, *Settings, Result));
    Upper->SetActorLocation(FVector(0, 0, 245));
    TestFalse(TEXT("Lane hanging over the road edge is rejected"),
        UMWCoursePickupComponent::FindSupportedBoxPosition(*Lower, FVector(295, 0, 0), FQuat::Identity, Extent, *Settings, Result));
    World->DestroyWorld(false);
    GEngine->DestroyWorldContext(World);
    return true;
}

bool FMWMountedItemCatalog::RunTest(const FString& Parameters)
{
    // 복구된 정의에서 누락된 효과가 있어도 사운드만 재생되는 회귀를 잡는다.
    for (EMWItemId Id : {EMWItemId::Booster, EMWItemId::GrowPotion, EMWItemId::Hammer,
                        EMWItemId::MineLayer, EMWItemId::MortarLauncher})
    {
        const UMWItemDefinitionData* Item = UMWItemDefinitionData::FindById(Id);
        if (!TestNotNull(TEXT("Effect-bearing item is registered"), Item)) continue;
        const FMWItemPresentationData& Art = Item->Presentation;
        const auto CheckFeedback = [this, Item](const FMWItemCameraFeedback& Feedback)
        {
            TestNotNull(Item->GetName() + TEXT(" resolves its camera shake"), Feedback.Shake.LoadSynchronous());
            TestTrue(Item->GetName() + TEXT(" has active camera feedback"), Feedback.ShakeScale > 0.f && Feedback.HoldTime > 0.f);
        };
        CheckFeedback(Art.UseFeedback);
        if (Id == EMWItemId::Hammer || Id == EMWItemId::MineLayer || Id == EMWItemId::MortarLauncher)
            CheckFeedback(Art.HitFeedback);
        if (Id != EMWItemId::Hammer && Id != EMWItemId::MineLayer)
            TestNotNull(Item->GetName() + TEXT(" resolves its use effect"), Art.UseEffect.LoadSynchronous());
        if (Id == EMWItemId::Hammer || Id == EMWItemId::MortarLauncher)
            TestNotNull(Item->GetName() + TEXT(" resolves its impact effect"), Art.ImpactEffect.LoadSynchronous());
        if (Id == EMWItemId::MortarLauncher)
            TestNotNull(TEXT("Mortar resolves its flight effect"), Art.FlightEffect.LoadSynchronous());
    }
    TestNotNull(TEXT("Mine resolves its impact effect"), GetDefault<AMWPlacedMine>()->ExplosionEffect.LoadSynchronous());
    TestNotNull(TEXT("Pickup resolves its collect effect"), GetDefault<UMWCoursePickupSettings>()->CollectEffect.LoadSynchronous());
    const UEnum* ItemEnum = StaticEnum<EMWItemId>();
    for (int32 Index = 0; Index < ItemEnum->NumEnums() - 1; ++Index)
    {
        const int64 Value = ItemEnum->GetValueByIndex(Index);
        TestEqual(TEXT("Replicated item IDs are consecutive"), Value, static_cast<int64>(Index));
        const EMWItemId Id = static_cast<EMWItemId>(Value);
        if (Id == EMWItemId::None || Id == EMWItemId::Booster)
        {
            continue;
        }
        const FString Name = ItemEnum->GetNameStringByIndex(Index);
        const UMWItemDefinitionData* Item = UMWItemDefinitionData::FindById(Id);
        if (TestNotNull(Name + TEXT(" resolves through MWAssetData"), Item))
        {
            TestTrue(Name + TEXT(" has a complete mount, use and detach kit"),
                Item->Presentation.VisualClass.LoadSynchronous() && Item->Presentation.Attach.LoadSynchronous()
                && AMWMountedItemPresentation::GetUseDuration(*Item, true) > 0.0);
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMWItemPickupFlow, "MW.Items.PickupAndUse",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 서버 지급·사용과 중복·오래된 지급 ID 거절을 같은 테스트 월드에서 확인한다.
bool FMWItemPickupFlow::RunTest(const FString& Parameters)
{
    const auto* Booster = UMWItemDefinitionData::FindById(EMWItemId::Booster);
    const auto* Hammer = UMWItemDefinitionData::FindById(EMWItemId::Hammer);
    const auto* Mortar = UMWItemDefinitionData::FindById(EMWItemId::MortarLauncher);
    const auto* Growth = UMWItemDefinitionData::FindById(EMWItemId::GrowPotion);
    const auto* Mine = UMWItemDefinitionData::FindById(EMWItemId::MineLayer);
    if (!TestNotNull(TEXT("Booster definition is available through the catalog"), Booster)
        || !TestNotNull(TEXT("Hammer definition is available through the catalog"), Hammer)
        || !TestNotNull(TEXT("Mortar definition is available through the catalog"), Mortar)
        || !TestNotNull(TEXT("Growth definition is available through the catalog"), Growth)
        || !TestNotNull(TEXT("Mine definition is available through the catalog"), Mine))
    {
        return false;
    }

    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());

    auto* State = World->SpawnActor<AMWGameplayGameState>();
    World->SetGameState(State);
    auto* Vehicle = World->SpawnActor<AMWVehiclePawn>(FVector(1000, 0, 200), FRotator::ZeroRotator);
    auto* Movement = CastChecked<UMWVehicleMovementComponent>(Vehicle->GetMovementComponent());
    auto* DriveDataProperty = FindFProperty<FObjectPropertyBase>(Movement->GetClass(), TEXT("DriveData"));
    check(DriveDataProperty);
    DriveDataProperty->SetObjectPropertyValue_InContainer(Movement, NewObject<UMWVehicleDriveData>(Vehicle));
    auto* Controller = World->SpawnActor<APlayerController>();
    Controller->SetAsLocalPlayerController();
    auto* Player = World->SpawnActor<AMWPlayerState>();
    Player->SetOwner(Controller);
    Controller->PlayerState = Player;
    Controller->Possess(Vehicle);
    Vehicle->SetPlayerState(Player);
    Vehicle->DispatchBeginPlay();
    UMWItemComponent* Items = Vehicle->GetItemComponent();
    TestTrue(TEXT("Vehicle is possessed"), Vehicle->GetController() == Controller);
    TestTrue(TEXT("Vehicle generates overlaps"),
             CastChecked<UPrimitiveComponent>(Vehicle->GetRootComponent())->GetGenerateOverlapEvents());

    auto* Left = World->SpawnActor<AMWPickupBox>(FVector(0, -300, 200), FRotator::ZeroRotator);
    auto* Middle = World->SpawnActor<AMWPickupBox>(FVector(0, 0, 200), FRotator::ZeroRotator);
    auto* Right = World->SpawnActor<AMWPickupBox>(FVector(0, 300, 200), FRotator::ZeroRotator);
    Left->DispatchBeginPlay();
    Middle->DispatchBeginPlay();
    Right->DispatchBeginPlay();
    World->SetBegunPlay(true);
    TestTrue(TEXT("World allows overlap notifications"), World->HasBegunPlay());

    auto IsAvailable = [](const AMWPickupBox* Box)
    {
        return Box->FindComponentByClass<UBoxComponent>()->IsCollisionEnabled();
    };
    auto MoveTo = [Vehicle](const FVector& Location)
    {
        Vehicle->SetActorLocation(Location);
    };

    MoveTo(Middle->GetActorLocation());
    TestTrue(TEXT("No pickup before Racing"), Items->GetCurrentItemId() == EMWItemId::None && IsAvailable(Middle));
    MoveTo(FVector(1000, 0, 200));
    {
        FMWGameplayProgress Progress = State->GetProgress();
        Progress.Phase = EMWRoomPhase::Racing;
        Progress.RoundEpoch = 1;
        State->ApplyProgressFromServer(Progress);
        FMWPlayerRoundState Round;
        Round.RoundEpoch = 1;
        Round.RaceStatus = EMWRaceStatus::Active;
        Player->ApplyRoundStateFromServer(Round);
    }
    MoveTo(Middle->GetActorLocation());
    TestTrue(TEXT("Middle grants booster"), Items->GetCurrentItemId() == EMWItemId::Booster);
    TestFalse(TEXT("Middle is consumed"), IsAvailable(Middle));
    TestTrue(TEXT("Left and right are independent"), IsAvailable(Left) && IsAvailable(Right));
    MoveTo(Left->GetActorLocation());
    TestTrue(TEXT("Full slot leaves other box available"), IsAvailable(Left));
    const float NormalMaxSpeed = Movement->GetMaxSpeed();
    Items->RequestUseItem();
    TestTrue(TEXT("Using booster empties slot and activates boost"),
             Items->GetCurrentItemId() == EMWItemId::None && Items->IsBoosterActive());
    TestTrue(TEXT("Booster raises the forward speed limit"),
             NormalMaxSpeed > 0.f && Movement->GetMaxSpeed() > NormalMaxSpeed);
    Items->RequestUseItem();
    TestTrue(TEXT("Repeated use leaves the empty slot empty"), Items->GetCurrentItemId() == EMWItemId::None);
    MoveTo(Right->GetActorLocation());
    TestTrue(TEXT("A new booster can be held while the previous one is active"),
             Items->GetCurrentItemId() == EMWItemId::Booster);
    Items->RequestUseItem();
    TestTrue(TEXT("Active booster cannot be stacked or consume the next one"),
             Items->GetCurrentItemId() == EMWItemId::Booster);
    {
        FMWGameplayProgress Progress = State->GetProgress();
        Progress.Phase = EMWRoomPhase::PreparingRace;
        State->ApplyProgressFromServer(Progress);
    }
    TestTrue(TEXT("Leaving Racing clears item and effect"),
             Items->GetCurrentItemId() == EMWItemId::None && !Items->IsBoosterActive());
    TestEqual(TEXT("Normal speed limit is restored"), Movement->GetMaxSpeed(), NormalMaxSpeed);

    MoveTo(FVector(1000, 0, 200));
    FMWGameplayProgress Progress = State->GetProgress();
    Progress.Phase = EMWRoomPhase::Racing;
    State->ApplyProgressFromServer(Progress);
    TestTrue(TEXT("Mortar uses the shared slot"), Items->TryGrantItem(EMWItemId::MortarLauncher));
#if ENABLE_DRAW_DEBUG
    TestTrue(TEXT("Holding the mortar enables the trajectory preview tick"), Items->IsComponentTickEnabled());
    const ULineBatchComponent* Lines = World->GetLineBatcher(UWorld::ELineBatcherType::Foreground);
    if (TestNotNull(TEXT("The world can draw foreground debug lines"), Lines))
    {
        const int32 BeforePreview = Lines->BatchedLines.Num();
        static_cast<UActorComponent*>(Items)->TickComponent(0.f, LEVELTICK_All, &Items->PrimaryComponentTick);
        TestTrue(TEXT("The equipped mortar submits debug line segments"), Lines->BatchedLines.Num() > BeforePreview);
    }
#endif
    TestFalse(TEXT("A random grant does not replace a held item"), Items->RequestRandomItem());
    const FVector VelocityBeforeLaunch = Vehicle->GetVelocity();
    Items->RequestUseItem();
    TestTrue(TEXT("Launching consumes the slot and leaves the launcher's driving state intact"),
             Items->GetCurrentItemId() == EMWItemId::None && !Items->IsBoosterActive()
             && !Vehicle->IsItemControlLocked() && Vehicle->GetVelocity().Equals(VelocityBeforeLaunch));
#if ENABLE_DRAW_DEBUG
    TestFalse(TEXT("Using the mortar stops the trajectory preview tick"), Items->IsComponentTickEnabled());
#endif

    auto AdvanceItemTime = [World](double Duration)
    {
        constexpr float Step = .05f;
        const int32 Steps = FMath::CeilToInt(Duration / Step) + 2;
        // 이동은 진행하지 않고 서버 시각과 예약 지급 타이머만 진행한다.
        for (int32 Tick = 0; Tick < Steps; ++Tick)
        {
            ++GFrameCounter;
            World->Tick(LEVELTICK_TimeOnly, Step);
            World->GetTimerManager().Tick(Step);
        }
    };
    auto AdvanceThroughDetach = [&AdvanceItemTime, Mortar]()
    {
        AdvanceItemTime(AMWMountedItemPresentation::GetUseDuration(*Mortar, true));
    };
    TestTrue(TEXT("A random draw queues while a used item is detaching"), Items->RequestRandomItem());
    TestFalse(TEXT("Pressing again does not queue a second draw"), Items->RequestRandomItem());
    TestEqual(TEXT("An early draw does not give a guaranteed booster"), Items->GetCurrentItemId(), EMWItemId::None);
    AdvanceThroughDetach();
    const auto& CoursePool = GetDefault<UMWCoursePickupSettings>()->ItemPool;
    TestTrue(TEXT("The shared random pool contains the mortar"), CoursePool.Contains(EMWItemId::MortarLauncher));
    TestTrue(TEXT("The queued draw grants an item from the shared pool after detach"),
             CoursePool.Contains(Items->GetCurrentItemId()));
    Items->ResetItemState();

    TestTrue(TEXT("The mortar can be granted again after a reset"), Items->TryGrantItem(EMWItemId::MortarLauncher));
    Items->RequestUseItem();
    TestTrue(TEXT("A second draw can be queued before a reset"), Items->RequestRandomItem());
    Items->ResetItemState();
    AdvanceThroughDetach();
    TestEqual(TEXT("Resetting cancels any queued draw"), Items->GetCurrentItemId(), EMWItemId::None);
    TestFalse(TEXT("Resetting clears projectiles still in flight"), static_cast<bool>(TActorIterator<AMWItemBallisticProjectile>(World)));

    TestTrue(TEXT("Mortar is granted for physical pickup handoff"), Items->TryGrantItem(EMWItemId::MortarLauncher));
    Items->RequestUseItem();
    auto* HandoffBox = World->SpawnActor<AMWPickupBox>(FVector(0, 1800, 200), FRotator::ZeroRotator);
    HandoffBox->SetItemPool({EMWItemId::Booster});
    UClass* BoosterVisualClass = Booster->Presentation.VisualClass.LoadSynchronous();
    auto VisibleBooster = [World, BoosterVisualClass]() { return UGameplayStatics::GetActorOfClass(World, BoosterVisualClass); };
    MoveTo(HandoffBox->GetActorLocation());
    TestTrue(TEXT("A pickup reserves the next booster and consumes its box during mortar use"),
        Items->GetCurrentItemId() == EMWItemId::Booster && !IsAvailable(HandoffBox));
    Items->RequestUseItem();
    TestFalse(TEXT("A queued booster cannot interrupt the launcher"), Items->IsBoosterActive());
    TestTrue(TEXT("Only the outgoing launcher is visible during the reserved pickup"),
        static_cast<bool>(TActorIterator<AMWMountedItemPresentation>(World)) && !VisibleBooster());
    AdvanceThroughDetach();
    Items->RequestUseItem();
    TestTrue(TEXT("The reserved booster can fire once the launcher is released"), Items->IsBoosterActive());
    TestTrue(TEXT("The fired booster no longer shares the mount with the previous launcher"),
        VisibleBooster() && !static_cast<bool>(TActorIterator<AMWMountedItemPresentation>(World)));
    TestTrue(TEXT("A mounted item can be reserved during booster fire"), Items->TryGrantItem(EMWItemId::MortarLauncher));
    Items->RequestUseItem();
    TestEqual(TEXT("The reserved mortar cannot fire during boost"), Items->GetCurrentItemId(), EMWItemId::MortarLauncher);
    AdvanceItemTime(Booster->SpeedBoost.Duration + AMWMountedItemPresentation::GetDetachDuration(*Booster));
    TestTrue(TEXT("The next launcher replaces the detached booster in the world"),
        static_cast<bool>(TActorIterator<AMWMountedItemPresentation>(World)) && !VisibleBooster());
    Items->RequestUseItem();
    TestEqual(TEXT("Mortar fires after the booster releases its mount"), Items->GetCurrentItemId(), EMWItemId::None);
    TestTrue(TEXT("Another mortar can be reserved during use of the same item kind"), Items->TryGrantItem(EMWItemId::MortarLauncher));
    Items->RequestUseItem();
    TestEqual(TEXT("Same-kind pickup waits for the last round to detach"), Items->GetCurrentItemId(), EMWItemId::MortarLauncher);
    Items->ResetItemState();
    AdvanceThroughDetach();
    TestEqual(TEXT("Reset cancels the new mount even after its deadline"), Items->GetCurrentItemId(), EMWItemId::None);
    MoveTo(FVector(1000, 0, 200));

    Left->SetItemPool({EMWItemId::None});
    MoveTo(Left->GetActorLocation());
    TestTrue(TEXT("A box with no grantable item stays available"),
             Items->GetCurrentItemId() == EMWItemId::None && IsAvailable(Left));
    MoveTo(FVector(1000, 0, 200));

    Left->SetItemPool({EMWItemId::None, EMWItemId::MortarLauncher});
    MoveTo(Left->GetActorLocation());
    TestEqual(TEXT("A random box can grant the mortar"), Items->GetCurrentItemId(), EMWItemId::MortarLauncher);
    TestFalse(TEXT("Granting the mortar consumes the pickup"), IsAvailable(Left));
    Items->ResetItemState();
    TestTrue(TEXT("The hammer can be granted after the mortar slot is cleared"), Items->TryGrantItem(EMWItemId::Hammer));

    const FVector AttackOrigin(0, 1000, 200);
    MoveTo(AttackOrigin);
    auto SpawnTarget = [&](const FVector& Offset)
    {
        const FTransform Transform(FRotator::ZeroRotator, AttackOrigin + Offset);
        auto* Target = World->SpawnActorDeferred<AMWVehiclePawn>(AMWVehiclePawn::StaticClass(), Transform, nullptr, nullptr,
            ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        auto* TargetMovement = CastChecked<UMWVehicleMovementComponent>(Target->GetMovementComponent());
        DriveDataProperty->SetObjectPropertyValue_InContainer(TargetMovement, NewObject<UMWVehicleDriveData>(Target));
        Target->FinishSpawning(Transform);
        auto* TargetController = World->SpawnActor<APlayerController>();
        TargetController->SetAsLocalPlayerController();
        auto* TargetPlayer = World->SpawnActor<AMWPlayerState>();
        TargetPlayer->SetOwner(TargetController);
        TargetController->PlayerState = TargetPlayer;
        TargetController->Possess(Target);
        Target->SetPlayerState(TargetPlayer);
        FMWPlayerRoundState Round;
        Round.RoundEpoch = Progress.RoundEpoch;
        Round.RaceStatus = EMWRaceStatus::Active;
        TargetPlayer->ApplyRoundStateFromServer(Round);
        return Target;
    };
    const double Radius = Hammer->AreaHit.Radius;
    const FVector HullExtent = CastChecked<UBoxComponent>(Vehicle->GetRootComponent())->GetScaledBoxExtent();
    const double CenterX = HullExtent.X + Hammer->AreaHit.GetCenterOffsetFromFront();
    AMWVehiclePawn* Edge = SpawnTarget(FVector(CenterX, HullExtent.Y + Radius - 1.0, 0));
    AMWVehiclePawn* OutsideCircle = SpawnTarget(FVector(CenterX + HullExtent.X + Radius * .8, -HullExtent.Y - Radius * .8, 0));
    AMWVehiclePawn* Above = SpawnTarget(FVector(CenterX, 0, Hammer->AreaHit.HalfHeight + HullExtent.Z + 100));
    TestTrue(TEXT("The nearby target can drive before the strike"), Edge->CanDrive());
    UMWItemComponent* TargetItems = Edge->GetItemComponent();
    TestTrue(TEXT("The target holds a usable booster before the strike"), TargetItems->TryGrantItem(EMWItemId::Booster));
    World->GetTimerManager().Tick(0.f);
    Items->RequestUseItem();
    Items->RequestUseItem();
    TestEqual(TEXT("The first swing keeps the hammer in the slot"), Items->GetCurrentItemId(), EMWItemId::Hammer);
    TestTrue(TEXT("The target is untouched before the impact"), Edge->GetVelocity().IsNearlyZero() && !Edge->IsItemControlLocked());
    ++GFrameCounter;
    World->GetTimerManager().Tick(Hammer->AreaHit.ImpactDelay + .01f);
    TestTrue(TEXT("A vehicle 175 cm off the centerline at its nearest edge receives one knockback"),
             FMath::IsNearlyEqual(Edge->GetVelocity().Size2D(), static_cast<double>(Hammer->AreaHit.KnockbackSpeed), 1.0));
    TestTrue(TEXT("The struck vehicle keeps simulating movement with driver input locked"),
             Edge->CanDrive() && Edge->IsItemControlLocked());
    TargetItems->RequestUseItem();
    TestTrue(TEXT("Using the held item while stunned has no effect"),
             TargetItems->GetCurrentItemId() == EMWItemId::Booster && !TargetItems->IsBoosterActive());
    TestTrue(TEXT("A target in the broad-phase corner outside the circle is untouched"),
             OutsideCircle->GetVelocity().SizeSquared2D() < 1.0 && !OutsideCircle->IsItemControlLocked());
    TestTrue(TEXT("A target above the cylinder is untouched"),
             Above->GetVelocity().SizeSquared2D() < 1.0 && !Above->IsItemControlLocked());

    for (const EMWItemId ExpectedItem : {EMWItemId::Hammer, EMWItemId::None})
    {
        // 시간만 흘려 차체를 같은 타격 위치에 두고 다음 사용의 서버 제한을 해제한다.
        constexpr float ClockStep = 0.05f;
        const int32 ClockTicks = FMath::CeilToInt(Hammer->AreaHit.UseDuration / ClockStep) + 1;
        for (int32 Tick = 0; Tick < ClockTicks; ++Tick)
        {
            World->Tick(LEVELTICK_TimeOnly, ClockStep);
        }
        const FVector VelocityBeforeSwing = Edge->GetVelocity();
        Items->RequestUseItem();
        Items->RequestUseItem();
        TestEqual(TEXT("Only the final swing empties the slot"), Items->GetCurrentItemId(), ExpectedItem);
        ++GFrameCounter;
        World->GetTimerManager().Tick(Hammer->AreaHit.ImpactDelay + .01f);
        const double SpeedChange = (Edge->GetVelocity() - VelocityBeforeSwing).Size2D();
        TestTrue(TEXT("Every remaining swing delivers one hit"),
            FMath::IsNearlyEqual(SpeedChange, static_cast<double>(Hammer->AreaHit.KnockbackSpeed), 1.0));
    }
    const FVector VelocityAfterFinalSwing = Edge->GetVelocity();
    Items->RequestUseItem();
    ++GFrameCounter;
    World->GetTimerManager().Tick(Hammer->AreaHit.ImpactDelay + .01f);
    TestTrue(TEXT("An exhausted hammer cannot hit again"), Edge->GetVelocity().Equals(VelocityAfterFinalSwing));

    const auto AdvanceTimers = [World](float Step)
    {
        ++GFrameCounter;
        World->Tick(LEVELTICK_TimeOnly, Step);
        World->GetTimerManager().Tick(Step);
    };

    const FVector EffectsOrigin = AttackOrigin + FVector(0, 2000, 0);
    MoveTo(EffectsOrigin);
    Items->ResetItemState();
    const FVector BaseExtent = CastChecked<UBoxComponent>(Vehicle->GetRootComponent())->GetScaledBoxExtent();
    TestTrue(TEXT("Growth can be held"), Items->TryGrantItem(EMWItemId::GrowPotion));
    Items->RequestUseItem();
    TestEqual(TEXT("Using growth empties the slot"), Items->GetCurrentItemId(), EMWItemId::None);
    const auto HullExtentNow = [Vehicle]()
    {
        return CastChecked<UBoxComponent>(Vehicle->GetRootComponent())->GetScaledBoxExtent();
    };
    if (Growth->Growth.TransitionDuration > 0.f)
    {
        TestTrue(TEXT("The hull starts at its original size"), HullExtentNow().Equals(BaseExtent));
        Movement->TickComponent(Growth->Growth.TransitionDuration * .5f, LEVELTICK_All, nullptr);
        TestTrue(TEXT("Midway through growth the hull has reached an intermediate size"),
            HullExtentNow().Equals(BaseExtent * FMath::Lerp(1.f, Growth->Growth.SizeMultiplier, .5f), .01));
        Movement->TickComponent(Growth->Growth.TransitionDuration * .5f, LEVELTICK_All, nullptr);
    }
    TestTrue(TEXT("Growth scales the collision hull"), CastChecked<UBoxComponent>(Vehicle->GetRootComponent())
        ->GetScaledBoxExtent().Equals(BaseExtent * Growth->Growth.SizeMultiplier));
    const FVector BeforeHit = Vehicle->GetVelocity();
    constexpr float TestKnockback = 900.f;
    Vehicle->ApplyItemHit(FVector::ForwardVector * TestKnockback, 0.f);
    TestTrue(TEXT("The same hit pushes the heavier vehicle less"),
        (Vehicle->GetVelocity() - BeforeHit).Equals(FVector(TestKnockback / Growth->Growth.MassMultiplier, 0, 0), 1.0));
    AdvanceTimers(Growth->Growth.Duration + .01f);
    if (Growth->Growth.TransitionDuration > 0.f)
    {
        TestTrue(TEXT("Ending growth starts shrinking from the current size"),
            HullExtentNow().Equals(BaseExtent * Growth->Growth.SizeMultiplier));
        Movement->TickComponent(Growth->Growth.TransitionDuration, LEVELTICK_All, nullptr);
    }
    TestTrue(TEXT("The hull goes back to its original size after growth expires"),
        CastChecked<UBoxComponent>(Vehicle->GetRootComponent())->GetScaledBoxExtent().Equals(BaseExtent));

    Items->ResetItemState();
    MoveTo(EffectsOrigin);
    TestTrue(TEXT("A mine can be held"), Items->TryGrantItem(EMWItemId::MineLayer));
    Items->RequestUseItem();
    TestEqual(TEXT("A mine stays in the slot if there is no surface"), Items->GetCurrentItemId(), EMWItemId::MineLayer);

    AActor* FloorActor = World->SpawnActor<AActor>();
    UBoxComponent* Floor = NewObject<UBoxComponent>(FloorActor);
    FloorActor->SetRootComponent(Floor);
    Floor->InitBoxExtent(FVector(1000.0, 1000.0, 10.0));
    Floor->SetCollisionObjectType(ECC_WorldStatic);
    Floor->SetCollisionResponseToAllChannels(ECR_Block);
    Floor->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Floor->RegisterComponent();
    FloorActor->SetActorLocation(EffectsOrigin - FVector(0.0, 0.0, 70.0));
    AActor* UpperRoadActor = World->SpawnActor<AActor>();
    UBoxComponent* UpperRoad = NewObject<UBoxComponent>(UpperRoadActor);
    UpperRoadActor->SetRootComponent(UpperRoad);
    UpperRoad->InitBoxExtent(FVector(1000.0, 1000.0, 10.0));
    UpperRoad->SetCollisionObjectType(ECC_WorldStatic);
    UpperRoad->SetCollisionResponseToAllChannels(ECR_Block);
    UpperRoad->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    UpperRoad->RegisterComponent();
    UpperRoadActor->SetActorLocation(EffectsOrigin + FVector(0.0, 0.0, Mine->Mine.GroundSearchDistance * .5));
    auto* Opponent = SpawnTarget(FVector(0.0, 2600.0, 0.0));
    const FVector OpponentStart = Opponent->GetActorLocation();
    for (AMWVehiclePawn* Target : {Opponent, Vehicle})
    {
        MoveTo(EffectsOrigin);
        if (Target == Vehicle)
        {
            Items->ResetItemState();
            TestTrue(TEXT("A second mine can be held"), Items->TryGrantItem(EMWItemId::MineLayer));
        }
        Items->RequestUseItem();
        TestEqual(TEXT("Valid placement consumes the mine"), Items->GetCurrentItemId(), EMWItemId::None);
        MoveTo(EffectsOrigin + FVector(400.0, 0.0, 0.0));
        const auto* Hull = CastChecked<UBoxComponent>(Vehicle->GetRootComponent());
        const FVector Rear = Hull->GetComponentLocation() - Hull->GetForwardVector()
            * (Hull->GetScaledBoxExtent().X + Mine->Mine.TriggerRadius + Mine->Mine.PlacementClearance);
        AdvanceTimers(Mine->Mine.PlacementDelay + .01f);
        TActorIterator<AMWPlacedMine> PlacedMine(World);
        if (!TestTrue(TEXT("A mine is placed on the road"), static_cast<bool>(PlacedMine)))
        {
            break;
        }
        const TWeakObjectPtr<AMWPlacedMine> Placed(*PlacedMine);
        const FVector MineLocation = Placed->GetActorLocation();
        TestTrue(TEXT("The mine uses the vehicle pose at the release frame"), MineLocation.Equals(
            FVector(Rear.X, Rear.Y, FloorActor->GetActorLocation().Z + Floor->GetScaledBoxExtent().Z), 1.0));

        // 가만히 있는 설치 차량은 폭발시키지 않는다. 이후 다시 밟으면 기존대로 피격된다.
        AdvanceTimers(Mine->Mine.ArmingDelay + .01f);
        TestTrue(TEXT("Arming does not hit the parked placer"), Placed.IsValid());
        const double BeforeHitZ = Target->GetVelocity().Z;
        Target->SetActorLocation(MineLocation + FVector(0.0, 0.0, BaseExtent.Z + 5.0));
        TestFalse(Target == Vehicle ? TEXT("The placer can detonate its own mine") : TEXT("An opponent can detonate the mine"),
            Placed.IsValid());
        TestTrue(TEXT("The mine adds upward velocity to the radial knockback"), FMath::IsNearlyEqual(
            Target->GetVelocity().Z - BeforeHitZ, static_cast<double>(Mine->Mine.KnockbackSpeed + Mine->Mine.UpwardKnockbackSpeed), 1.0));
        TestTrue(TEXT("The mine locks the triggering vehicle's controls"), Target->IsItemControlLocked());
        Target->GetMovementComponent()->StopMovementImmediately();
        Opponent->SetActorLocation(OpponentStart);
    }
    UpperRoadActor->Destroy();

    // 발사 후 차량이 착탄 범위에 진입해도 실제 착탄 시점에 맞아야 한다.
    Items->ResetItemState();
    MoveTo(EffectsOrigin);
    const auto& Ballistics = Mortar->Ballistic;
    // 전진과 횡이동은 포탄에 전달하고 차량의 상하 움직임은 발사 고도에 더하지 않는다.
    const FVector Forward = Vehicle->GetActorForwardVector().GetSafeNormal2D();
    const FVector Rightward = FVector::CrossProduct(FVector::UpVector, Forward);
    const FVector DriveVelocity = Forward * NormalMaxSpeed + Rightward * (NormalMaxSpeed * .2f);
    Movement->Velocity = DriveVelocity + FVector::UpVector * (NormalMaxSpeed * .1f);
    const float Pitch = FMath::DegreesToRadians(Ballistics.LaunchPitch);
    const FVector ExpectedVelocity = DriveVelocity
        + (Forward * FMath::Cos(Pitch) + FVector::UpVector * FMath::Sin(Pitch)) * Ballistics.LaunchSpeed;
    const double GroundHalfWidth = ExpectedVelocity.Size2D() * Ballistics.MaxFlightTime + Ballistics.MuzzleOffset.Size();
    Floor->SetBoxExtent(FVector(GroundHalfWidth, GroundHalfWidth, Floor->GetUnscaledBoxExtent().Z));
    TestTrue(TEXT("Mortar can be held before a ground shot"), Items->TryGrantItem(EMWItemId::MortarLauncher));
    Items->RequestUseItem();
    TActorIterator<AMWItemBallisticProjectile> Shot(World);
    if (TestTrue(TEXT("Using the mortar spawns a projectile"), static_cast<bool>(Shot)))
    {
        FPredictProjectilePathResult ExpectedPath;
        FPredictProjectilePathParams Params(Ballistics.ProjectileRadius, Shot->GetActorLocation(),
            ExpectedVelocity, Ballistics.MaxFlightTime, Ballistics.TraceChannel.GetValue(), Vehicle);
        Params.SimFrequency = Ballistics.SamplesPerSecond;
        Params.OverrideGravityZ = World->GetGravityZ() * Ballistics.GravityScale;
        if (TestTrue(TEXT("The shot has a ground impact"), UGameplayStatics::PredictProjectilePath(World, Params, ExpectedPath)))
        {
            const float ImpactTime = ExpectedPath.PathData.Last().Time;
            const auto& FirstSample = ExpectedPath.PathData[1];
            Shot->Tick(FirstSample.Time);
            TestTrue(TEXT("The fired shell inherits the vehicle's horizontal velocity"),
                Shot->GetActorLocation().Equals(FirstSample.Location, .1));
            const auto* Shell = Shot->FindComponentByClass<UStaticMeshComponent>();
            if (TestNotNull(TEXT("The projectile has a shell mesh"), Shell))
            {
                const FVector MeshForward = Ballistics.ProjectileMeshRotation.UnrotateVector(FVector::ForwardVector);
                TestTrue(TEXT("The corrected mesh nose follows the flight direction"),
                    Shell->GetComponentQuat().RotateVector(MeshForward).Equals(Shot->GetActorForwardVector(), .001));
            }
            const FVector ImpactPoint = ExpectedPath.HitResult.ImpactPoint;
            Opponent->SetActorLocation(ImpactPoint + FVector::UpVector * BaseExtent.Z);
            const double BeforeImpactZ = Opponent->GetVelocity().Z;
            const TWeakObjectPtr<AMWItemBallisticProjectile> Projectile(*Shot);
            Shot->Tick(ImpactTime);
            TestFalse(TEXT("The projectile is removed at impact"), Projectile.IsValid());
            TestTrue(TEXT("The blast pushes a vehicle that moved into range after launch"), Opponent->GetVelocity().Z > BeforeImpactZ);
            TestTrue(TEXT("The mortar hit locks the opponent's controls"), Opponent->IsItemControlLocked());
        }
    }

    // 파괴 뒤 구독이 남는 회귀를 검사한다. 실제 화면 클릭이나 효과음 재생까지 보증하는 검사는 아니다.
    const FName StateChangedFunction(TEXT("HandleGameStateChanged"));
    TestTrue(TEXT("Item component subscribes while playing"),
             State->OnGameplayStateChanged.Contains(Items, StateChangedFunction));
    Items->DestroyComponent();
    TestFalse(TEXT("Item component releases its GameState subscription on destruction"),
              State->OnGameplayStateChanged.Contains(Items, StateChangedFunction));
    World->EndPlay(EEndPlayReason::Quit);
    World->DestroyWorld(false);
    GEngine->DestroyWorldContext(World);
    return true;
}

#endif
