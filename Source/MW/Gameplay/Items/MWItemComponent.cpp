// 서버의 아이템 지급·사용 상태를 소유하고 로컬 UI와 외형 표시에는 확정된 값만 전달한다.

#include "Gameplay/Items/MWItemComponent.h"

#include "Data/MWItemDefinitionData.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "Gameplay/Items/MWCoursePickupSettings.h"
#include "Gameplay/Items/MWMountedItemPresentation.h"
#include "Gameplay/Vehicle/MWVehiclePawn.h"
#include "LogChannel.h"
#include "Net/UnrealNetwork.h"
#include "System/GameState/MWGameplayGameState.h"
#include "System/MWDriveTestGameMode.h"
#include "TimerManager.h"

UMWItemComponent::UMWItemComponent()
{
    SetIsReplicatedByDefault(true);
#if ENABLE_DRAW_DEBUG
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    PrimaryComponentTick.TickGroup = TG_PostPhysics;
#endif
}

// 실제 구독한 경기 GameState를 보관하고 현재 복제 외형을 초기 표시한다.
void UMWItemComponent::BeginPlay()
{
    Super::BeginPlay();
    BoosterDefinition = UMWItemDefinitionData::FindById(EMWItemId::Booster);
    HammerDefinition = UMWItemDefinitionData::FindById(EMWItemId::Hammer);
    MortarDefinition = UMWItemDefinitionData::FindById(EMWItemId::MortarLauncher);
    if (AMWGameplayGameState* State = GetWorld()->GetGameState<AMWGameplayGameState>())
    {
        // 종료 시 다른 월드를 조회하지 않고 실제로 구독했던 상태 객체에서 연결을 해제한다.
        ObservedGameState = State;
        State->OnGameplayStateChanged.AddUniqueDynamic(this, &ThisClass::HandleGameStateChanged);
    }
    OnRep_MountedPresentation();
}

// 구독했던 실제 GameState에서 이벤트를 해제하고 차량의 부스터 표시를 모두 정리한다.
void UMWItemComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (AMWGameplayGameState* State = ObservedGameState.Get())
    {
        State->OnGameplayStateChanged.RemoveDynamic(this, &ThisClass::HandleGameStateChanged);
    }
    ObservedGameState.Reset();
    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().ClearTimer(HammerImpactTimer);
        World->GetTimerManager().ClearTimer(GrowthTimer);
        World->GetTimerManager().ClearTimer(RandomItemRequestTimer);
        World->GetTimerManager().ClearTimer(MountUseTimer);
    }
    ClearMines();
    ClearProjectiles();
    RemoveMountedVisual();
    RemoveBoosterVisual();
    Super::EndPlay(EndPlayReason);
}

// 기존 복제 계약에 따라 소유자 전용 값과 다른 플레이어에게 보일 상태를 등록한다.
void UMWItemComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(UMWItemComponent, CurrentItemId, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(UMWItemComponent, GrantId, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(UMWItemComponent, BoosterEndsAt, COND_OwnerOnly);
    DOREPLIFETIME(UMWItemComponent, MountedPresentation);
}

// 기존 경기 단계 또는 명시된 주행 테스트 환경인지 확인한다. UI 상태로 사용을 승인하지 않는다.
bool UMWItemComponent::IsItemPlayAllowed() const
{
    const UWorld* World = GetWorld();
    if (!World)
    {
        return false;
    }
    if (const AMWGameplayGameState* State = World->GetGameState<AMWGameplayGameState>())
    {
        const auto* Vehicle = Cast<AMWVehiclePawn>(GetOwner());
        return State->GetRoomPhase() == EMWRoomPhase::Racing && Vehicle && Vehicle->CanDrive();
    }
    return World->GetAuthGameMode<AMWDriveTestGameMode>() != nullptr;
}

// 부스터 종료 판정을 화면별 시간 대신 GameState의 서버 시각에 맞춘다.
double UMWItemComponent::GetServerTime() const
{
    const UWorld* World = GetWorld();
    if (const AGameStateBase* State = World->GetGameState())
    {
        return State->GetServerWorldTimeSeconds();
    }
    return World->GetTimeSeconds();
}

// 현재 서버 시각 기준의 남은 시간으로 부스터 활성 여부를 판단한다.
bool UMWItemComponent::IsBoosterActive() const
{
    return GetBoosterTimeRemaining() > 0.f;
}

float UMWItemComponent::GetBoosterSpeedMultiplier() const
{
    return BoosterDefinition ? BoosterDefinition->SpeedBoost.SpeedMultiplier : 1.f;
}

float UMWItemComponent::GetBoosterAccelerationMultiplier() const
{
    return BoosterDefinition ? BoosterDefinition->SpeedBoost.AccelerationMultiplier : 1.f;
}

// 복제된 종료 시각에서 남은 초를 계산하고 이미 끝났으면 0을 반환한다.
float UMWItemComponent::GetBoosterTimeRemaining() const
{
    return BoosterEndsAt > 0.0 && GetWorld() ? static_cast<float>(FMath::Max(0.0, BoosterEndsAt - GetServerTime()))
                                             : 0.f;
}

// 서버 권한·소유 차량·허용 단계·빈 슬롯을 검사한 뒤 지급 ID와 보유 상태를 갱신한다.
bool UMWItemComponent::TryGrantItem(EMWItemId ItemId)
{
    const AMWVehiclePawn* Vehicle = Cast<AMWVehiclePawn>(GetOwner());
    if (!Vehicle || !Vehicle->HasAuthority() || !Vehicle->GetController() || !IsItemPlayAllowed() ||
        CurrentItemId != EMWItemId::None)
    {
        return false;
    }
    const UMWItemDefinitionData* Definition = ItemId == EMWItemId::Booster ? BoosterDefinition.Get() : GetMountedItemDefinition(ItemId);
    if (!Definition)
    {
        return false;
    }
    FTimerManager& Timers = GetWorld()->GetTimerManager();
    Timers.ClearTimer(RandomItemRequestTimer);
    ++GrantId;
    if (Timers.TimerExists(MountUseTimer))
    {
        // 상자와 소유자 슬롯은 즉시 확정한다. 다른 창에는 아직 이전 사용 외형이 보인다.
        SetCurrentItem(ItemId);
    }
    else
    {
        EquipItem(ItemId);
    }
    return true;
}

EMWItemId UMWItemComponent::TryGrantRandomItem(TConstArrayView<EMWItemId> Pool)
{
    // 목록에서 무작위로 후보를 뽑고 실제 지급 조건은 TryGrantItem에서 확인한다.
    TArray<EMWItemId, TInlineAllocator<8>> Candidates(Pool);
    while (!Candidates.IsEmpty())
    {
        const int32 Index = FMath::RandHelper(Candidates.Num());
        const EMWItemId Id = Candidates[Index];
        if (TryGrantItem(Id))
        {
            return Id;
        }
        Candidates.RemoveAtSwap(Index, 1, EAllowShrinking::No);
    }
    return EMWItemId::None;
}

bool UMWItemComponent::RequestRandomItem()
{
    const auto* Vehicle = Cast<AMWVehiclePawn>(GetOwner());
    if (!Vehicle || !Vehicle->HasAuthority() || !Vehicle->GetController() || !IsItemPlayAllowed()
        || CurrentItemId != EMWItemId::None)
    {
        return false;
    }

    FTimerManager& Timers = GetWorld()->GetTimerManager();
    if (Timers.TimerExists(RandomItemRequestTimer))
    {
        return false;
    }

    // 수동 무작위 요청은 기존 일반 장착물 분리 대기를 유지한다. 실물 상자는 즉시 지급한다.
    const double TimeUntilMountAvailable = MountedPresentation.ItemId == EMWItemId::Booster
        ? 0.0 : MountedPresentation.UseEndsAt - GetServerTime();
    if (TimeUntilMountAvailable > 0.0)
    {
        // 분리 중에는 후보를 줄이지 않고 같은 요청을 종료 시각에 다시 처리한다.
        const TWeakObjectPtr<AController> RequestingController(Vehicle->GetController());
        Timers.SetTimer(RandomItemRequestTimer, FTimerDelegate::CreateWeakLambda(this, [this, RequestingController]()
        {
            RandomItemRequestTimer.Invalidate();
            const auto* OwningVehicle = Cast<AMWVehiclePawn>(GetOwner());
            if (OwningVehicle && RequestingController.IsValid() && OwningVehicle->GetController() == RequestingController.Get())
            {
                RequestRandomItem();
            }
        }), static_cast<float>(TimeUntilMountAvailable), false);
        return true;
    }

    return TryGrantRandomItem(GetDefault<UMWCoursePickupSettings>()->ItemPool) != EMWItemId::None;
}

// 로컬 소유 차량의 실제 보유 아이템만 서버 사용 요청으로 전달한다.
void UMWItemComponent::RequestUseItem()
{
    const AMWVehiclePawn* Vehicle = Cast<AMWVehiclePawn>(GetOwner());
    if (Vehicle && Vehicle->IsLocallyControlled() && !Vehicle->IsItemControlLocked()
        && CurrentItemId != EMWItemId::None && MountedPresentation.ItemId == CurrentItemId && MountedPresentation.UsesRemaining > 0)
    {
        UE_LOG(LogMWServer, Verbose, TEXT("[MWItems] Request use vehicle=%s grant=%u"), *Vehicle->GetName(), GrantId);
        ServerUseItem(GrantId, MountedPresentation.UsesRemaining);
    }
}

// 서버가 지급 ID·보유 상태·단계를 재검사해 중복 사용을 막고 종료 시각을 확정한다.
void UMWItemComponent::ServerUseItem_Implementation(uint32 ExpectedGrantId, uint8 ExpectedUsesRemaining)
{
    AMWVehiclePawn* Vehicle = Cast<AMWVehiclePawn>(GetOwner());
    if (!Vehicle || !Vehicle->GetController() || !IsItemPlayAllowed() || Vehicle->IsItemControlLocked()
        || ExpectedGrantId != GrantId || MountedPresentation.ItemId != CurrentItemId
        || MountedPresentation.UsesRemaining == 0 || ExpectedUsesRemaining != MountedPresentation.UsesRemaining)
    {
        UE_LOG(LogMWServer, Verbose, TEXT("[MWItems] Rejected use vehicle=%s requested=%u current=%u"),
            *GetNameSafe(Vehicle), ExpectedGrantId, GrantId);
        return;
    }

    const double Now = GetServerTime();
    double MountUseEndsAt;
    bool bKeepHeldItem = false;
    if (CurrentItemId == EMWItemId::Booster)
    {
        if (!BoosterDefinition || IsBoosterActive())
        {
            return;
        }
        BoosterEndsAt = Now + BoosterDefinition->SpeedBoost.Duration;
        MountedPresentation.UseEndsAt = BoosterEndsAt;
        MountedPresentation.UsesRemaining = 0;
        // 실제 가속은 분사 종료에 끝나고 장착 공간은 기존 분리 애니메이션 뒤에 비운다.
        MountUseEndsAt = BoosterEndsAt + AMWMountedItemPresentation::GetDetachDuration(*BoosterDefinition);
    }
    else if (const UMWItemDefinitionData* Definition = GetMountedItemDefinition(CurrentItemId))
    {
        if (MountedPresentation.UseEndsAt > Now)
        {
            return;
        }
        const bool bFinalUse = MountedPresentation.UsesRemaining == 1;
        const double PresentationDuration = AMWMountedItemPresentation::GetUseDuration(*Definition, bFinalUse);
        if (PresentationDuration <= 0.0)
        {
            return;
        }
        // 공간 검사나 발사가 성공하면 슬롯을 소비하고 사용 연출을 시작한다.
        if ((CurrentItemId == EMWItemId::GrowPotion && !BeginGrowth(*Vehicle, Definition->Growth))
            || (CurrentItemId == EMWItemId::MineLayer && !QueueMinePlacement(*Vehicle, Definition->Mine))
            || (CurrentItemId == EMWItemId::MortarLauncher && !LaunchBallisticProjectile(*Vehicle, *Definition)))
        {
            return;
        }
        --MountedPresentation.UsesRemaining;
        bKeepHeldItem = !bFinalUse;
        if (CurrentItemId == EMWItemId::Hammer)
        {
            MountedPresentation.UseEndsAt = Now + FMath::Max(PresentationDuration, Definition->AreaHit.UseDuration);
            GetWorld()->GetTimerManager().SetTimer(HammerImpactTimer, this, &ThisClass::ResolveHammerHit,
                Definition->AreaHit.ImpactDelay, false);
        }
        else
        {
            MountedPresentation.UseEndsAt = Now + PresentationDuration;
        }
        MountUseEndsAt = MountedPresentation.UseEndsAt;
    }
    else
    {
        return;
    }
    if (!bKeepHeldItem)
    {
        // 마지막 사용의 공개 상태만 예약한다. 망치의 중간 타격은 기존 잔여 횟수를 유지한다.
        GetWorld()->GetTimerManager().SetTimer(MountUseTimer, this, &ThisClass::FinishMountUse,
            FMath::Max(static_cast<float>(MountUseEndsAt - Now), UE_KINDA_SMALL_NUMBER), false);
    }
    ClientPresentItemFeedback(CurrentItemId, false);
    SetCurrentItem(bKeepHeldItem ? CurrentItemId : EMWItemId::None);
}

// 복귀나 경기 단계 전환에서는 슬롯, 진행 중인 효과, 생성한 지뢰와 발사체를 함께 정리한다.
void UMWItemComponent::ResetItemState()
{
    const auto* Vehicle = Cast<AMWVehiclePawn>(GetOwner());
    if (!Vehicle || !Vehicle->HasAuthority())
    {
        return;
    }
    FTimerManager& Timers = GetWorld()->GetTimerManager();
    Timers.ClearTimer(HammerImpactTimer);
    Timers.ClearTimer(RandomItemRequestTimer);
    Timers.ClearTimer(MountUseTimer);
    // 장착 외형이 끝난 뒤에도 설치 지뢰·비행 중인 포탄·대형화는 별도 수명을 가진다.
    ClearMines();
    ClearProjectiles();
    if (Timers.TimerExists(GrowthTimer) || !FMath::IsNearlyEqual(Vehicle->GetBodySizeMultiplier(), 1.f))
    {
        EndGrowth();
    }
    if (CurrentItemId != EMWItemId::None || MountedPresentation.ItemId != EMWItemId::None || BoosterEndsAt > 0.0)
    {
        BoosterEndsAt = 0.0;
        EquipItem(EMWItemId::None);
    }
}

// 경기 상태 변경을 받아 아이템 사용 범위가 끝났는지 확인한다.
void UMWItemComponent::HandleGameStateChanged()
{
    if (!IsItemPlayAllowed())
    {
        ResetItemState();
    }
}

// 보유 값과 외형 상태를 함께 갱신하고 실제 변경만 소유자 UI에 알린다.
void UMWItemComponent::SetCurrentItem(EMWItemId ItemId)
{
    const bool bChanged = CurrentItemId != ItemId;
    CurrentItemId = ItemId;
    OnRep_MountedPresentation();
    GetOwner()->ForceNetUpdate();
    if (bChanged)
    {
        OnRep_CurrentItem();
    }
}

// 공개 장착물은 한 상태로 복제해 부스터와 다른 외형의 알림 순서가 엇갈리지 않게 한다.
void UMWItemComponent::EquipItem(EMWItemId ItemId)
{
    MountedPresentation = {};
    MountedPresentation.ItemId = ItemId;
    if (ItemId != EMWItemId::None)
    {
        MountedPresentation.UsesRemaining = ItemId == EMWItemId::Hammer ? HammerDefinition->AreaHit.UsesPerGrant : 1;
    }
    SetCurrentItem(ItemId);
}

void UMWItemComponent::FinishMountUse()
{
    BoosterEndsAt = 0.0;
    // 그동안 받은 보유 아이템이 없으면 마지막 공개 외형도 여기서 빈 상태로 돌아간다.
    EquipItem(CurrentItemId);
}

// 서버가 보낸 보유 상태를 슬롯 구독자에게 전달한다. UI가 지급 결과를 다시 정하지 않는다.
void UMWItemComponent::OnRep_CurrentItem()
{
#if ENABLE_DRAW_DEBUG
    // 박격포를 보유한 동안에만 디버그 궤적을 갱신한다.
    SetComponentTickEnabled(CurrentItemId == EMWItemId::MortarLauncher && GetNetMode() != NM_DedicatedServer);
#endif
    OnHeldItemChanged.Broadcast(CurrentItemId);
}
