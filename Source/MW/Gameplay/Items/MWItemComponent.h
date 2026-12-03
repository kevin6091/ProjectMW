#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/TimerHandle.h"
#include "Gameplay/Items/MWItemTypes.h"
#include "Engine/NetSerialization.h"
#include "UObject/SoftObjectPtr.h"
#include "MWItemComponent.generated.h"

class ALevelSequenceActor;
class AMWGameplayGameState;
class AMWItemBallisticProjectile;
class AMWMountedItemPresentation;
class AMWPlacedMine;
class AMWVehiclePawn;
class UMWItemDefinitionData;
struct FMWItemMineData;
struct FMWItemGrowthData;
class ULevelSequence;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;
class USoundBase;
class UAudioComponent;

// 차량별 부스터 장착 기본값이다. 좌표는 Pawn 로컬 cm이며 BP override가 우선한다.
USTRUCT()
struct FMWBoosterMountPreset
{
    GENERATED_BODY()

    // 메시 이름 대신 실제 차량 클래스로 연결한다. 조회 때문에 클래스를 동기 로드하지 않는다.
    UPROPERTY(EditAnywhere)
    TSoftClassPtr<AActor> VehicleClass;

    UPROPERTY(EditAnywhere)
    FTransform Transform = FTransform::Identity;

    UPROPERTY(EditAnywhere, meta = (ClampMin = "0.01"))
    float ExhaustLengthScale = 6.2f;
};

// 다른 플레이어가 볼 외형 상태다. 보유 아이템과 사용 요청 검증 값은 소유자용 경로와 구분한다.
USTRUCT()
struct FMWMountedItemPresentationState
{
    GENERATED_BODY()

    UPROPERTY()
    EMWItemId ItemId = EMWItemId::None;

    UPROPERTY()
    double UseEndsAt = -1.0;

    UPROPERTY()
    uint8 UsesRemaining = 0;

    // 발사 확정 순간의 포구 좌표를 사용 연출과 함께 복제해 원격 차량 보간의 영향을 피한다.
    UPROPERTY()
    FVector_NetQuantize10 LaunchLocation = FVector::ZeroVector;

    UPROPERTY()
    FRotator LaunchRotation = FRotator::ZeroRotator;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMWHeldItemChanged, EMWItemId, ItemId);

// 차량과 수명을 같이하는 서버 아이템 상태와 표시 연결이다.
UCLASS(Config = Game)
class MW_API UMWItemComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UMWItemComponent();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    UFUNCTION(BlueprintPure, Category = "MW|Items")
    EMWItemId GetCurrentItemId() const
    {
        return CurrentItemId;
    }

    UPROPERTY(BlueprintAssignable, Category = "MW|Items")
    FMWHeldItemChanged OnHeldItemChanged;

    // 서버 권한·소유 차량·허용 단계·빈 슬롯을 검사한 뒤 지급 ID와 보유 상태를 갱신한다.
    bool TryGrantItem(EMWItemId ItemId);
    EMWItemId TryGrantRandomItem(TConstArrayView<EMWItemId> Pool);

    // 사용 연출이 남아 있으면 종료 후 한 번만 무작위 지급을 처리한다.
    bool RequestRandomItem();

    // 로컬 소유 차량의 실제 보유 아이템만 서버 사용 요청으로 전달한다.
    void RequestUseItem();

    UFUNCTION(Client, Unreliable)
    void ClientPresentItemFeedback(EMWItemId ItemId, bool bHit);

    // 허용 단계를 벗어나면 서버가 보유·부스터 시간을 초기화한다.
    void ResetItemState();

    // 현재 서버 시각 기준의 남은 시간으로 부스터 활성 여부를 판단한다.
    bool IsBoosterActive() const;

    // 모든 창에 복제되는 표시 상태로 이 창에 실제 생성된 분사구를 조회한다.
    bool IsBoosterJetActive() const;

    // 활성 효과에 적용할 설정 배율이다. 아이템 사용 승인·종료 시각·Snapshot은 변경하지 않는다.
    float GetBoosterSpeedMultiplier() const;

    float GetBoosterAccelerationMultiplier() const;

    // 복제된 종료 시각에서 남은 초를 계산하고 이미 끝났으면 0을 반환한다.
    float GetBoosterTimeRemaining() const;

protected:
    // 실제 구독한 경기 GameState를 보관하고 현재 복제 외형을 초기 표시한다.
    virtual void BeginPlay() override;

    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

    // 기존 BP 장착값을 최우선으로 사용한다. 차량 에셋에 저장된 override는 그대로 유지한다.
    UPROPERTY(EditDefaultsOnly, Category = "MW|Items|Booster Visual")
    bool bOverrideBoosterMount = false;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Items|Booster Visual", meta = (EditCondition = "bOverrideBoosterMount"))
    FTransform BoosterMountTransform = FTransform::Identity;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Items|Booster Visual",
              meta = (EditCondition = "bOverrideBoosterMount", ClampMin = "0.01"))
    float BoosterExhaustLengthScale = 6.2f;

private:
    static const FName BoosterBaseTag;
    static const FName BoosterBodyTag;
    static const FName BoosterNozzleTag;

    USceneComponent* FindVisualNode(const AActor& Visual, FName NodeTag);
    friend class AMWMountedItemPresentation;
    static FBox GetLocalMeshBounds(const AActor& Actor, const FTransform* Reference = nullptr,
        const USceneComponent* Subtree = nullptr);

    struct FBoosterMount
    {
        FTransform Transform;
        double ExhaustLengthScale = 6.2;
    };

    FBoosterMount GetBoosterMount(const AActor& Vehicle, const AActor& Booster);

    UPROPERTY(Transient)
    TObjectPtr<UMWItemDefinitionData> BoosterDefinition;

    UPROPERTY(Transient)
    TObjectPtr<UMWItemDefinitionData> HammerDefinition;

    UPROPERTY(Transient)
    TObjectPtr<UMWItemDefinitionData> MortarDefinition;

    // Config의 차량별 기본값이다. BP override가 없을 때만 사용한다.
    UPROPERTY(Config)
    TArray<FMWBoosterMountPreset> BoosterMountPresets;

    // 가장 구체적인 차량 클래스부터 기본값을 찾고 없으면 기존 외형 경계 계산을 사용한다.
    bool FindBoosterMountPreset(FTransform& OutTransform, float& OutExhaustLengthScale) const;

    // 기존 경기 단계 또는 명시된 주행 테스트 환경인지 확인한다. UI 상태로 사용을 승인하지 않는다.
    bool IsItemPlayAllowed() const;

    // 부스터 종료 판정을 화면별 시간 대신 GameState의 서버 시각에 맞춘다.
    double GetServerTime() const;

    // 보유 값과 외형 상태를 함께 갱신하고 실제 변경만 소유자 UI에 알린다.
    void SetCurrentItem(EMWItemId ItemId);
    void EquipItem(EMWItemId ItemId);
    void FinishMountUse();
    void ResolveHammerHit();
    bool BeginGrowth(AMWVehiclePawn& Vehicle, const FMWItemGrowthData& Growth);
    void FinishGrowth();
    void EndGrowth();
    bool QueueMinePlacement(const AMWVehiclePawn& Vehicle, const FMWItemMineData& Mine);
    void ClearMines();
    bool LaunchBallisticProjectile(AMWVehiclePawn& Vehicle, const UMWItemDefinitionData& Definition);
    void ClearProjectiles();

    const UMWItemDefinitionData* GetMountedItemDefinition(EMWItemId ItemId) const;
    void RemoveMountedVisual();

    UFUNCTION()
    void OnRep_MountedPresentation();

    UPROPERTY(ReplicatedUsing = OnRep_MountedPresentation)
    FMWMountedItemPresentationState MountedPresentation;

    TWeakObjectPtr<AMWMountedItemPresentation> MountedVisual;
    EMWItemId PresentedMountedItem = EMWItemId::None;
    double LastPresentedUseEnd = -1.0;
    FTimerHandle HammerImpactTimer;
    FTimerHandle GrowthTimer;
    float GrowthTransitionDuration = 0.f;
    FTimerHandle MinePlacementTimer;
    TArray<TWeakObjectPtr<AMWPlacedMine>> PlacedMines;
    TArray<TWeakObjectPtr<AMWItemBallisticProjectile>> ActiveProjectiles;
    FTimerHandle RandomItemRequestTimer;
    // 빈 슬롯으로 받은 다음 아이템은 이전 원샷과 분리 시퀀스가 끝날 때 공개한다.
    FTimerHandle MountUseTimer;

    // 기본 외형과 음원을 준비하되 원본 시퀀스는 CDO 시점에 강제로 로드하지 않는다.
    void LoadBoosterVisualAssets();

    // BP override·설정 기본값·외형 경계 순서로 로컬 부스터 외형을 붙인다.
    bool SpawnBoosterVisual();

    // 복구 시퀀스의 루트와 부품 바인딩을 현재 장착 외형으로 연결한다.
    void PlayBoosterAnimation(const TSoftObjectPtr<ULevelSequence>& SequenceAsset, bool bLoop = false);

    // 현재 시퀀스 재생과 바인딩 참조를 정리한다.
    void StopBoosterAnimation();

    // 노즐 기준으로 배기 외형과 사용 음향을 시작한다. 서버 속도를 직접 변경하지 않는다.
    void StartBoosterJet();

    UAudioComponent* PlayBoosterSound(USoundBase& Sound, USceneComponent& Nozzle) const;

    // 배기 표시와 재생 음향을 함께 정리한다.
    void StopBoosterJet();

    // 발사 시퀀스 뒤 같은 거리 감쇠를 적용한 부스터 루프를 재생한다.
    void PlayBoosterFireLoop();

    // 시퀀스가 바꾼 외형 자세를 보관한 기준으로 되돌린다.
    void RestoreBoosterPose();

    // 표시 타이머·시퀀스·배기·음향·생성 액터를 해제해 이전 차량 참조가 남지 않게 한다.
    void RemoveBoosterVisual();

    // 서버 종료 시각과 외형 상태로 장착·사용·분리 연출을 맞춘다.
    void RefreshBoosterVisual();

    UPROPERTY()
    TSubclassOf<AActor> BoosterVisualClass;

    UPROPERTY()
    TSoftObjectPtr<ULevelSequence> BoosterAttach;

    UPROPERTY()
    TSoftObjectPtr<ULevelSequence> BoosterFireStart;

    UPROPERTY()
    TSoftObjectPtr<ULevelSequence> BoosterFireLoop;

    UPROPERTY()
    TSoftObjectPtr<ULevelSequence> BoosterDetach;

    UPROPERTY()
    TObjectPtr<UStaticMesh> BoosterJetMesh;

    UPROPERTY()
    TObjectPtr<USoundBase> BoosterFireSound;

    UPROPERTY(Config, meta = (ClampMin = "0", Units = "cm"))
    float BoosterAudioInnerRadius = 900.f;

    UPROPERTY(Config, meta = (ClampMin = "1", Units = "cm"))
    float BoosterAudioFalloffDistance = 1500.f;

    UPROPERTY(Transient)
    TObjectPtr<UAudioComponent> BoosterLoopAudio;

    UPROPERTY(Transient)
    TObjectPtr<AActor> BoosterVisual;

    UPROPERTY(Transient)
    TObjectPtr<ALevelSequenceActor> BoosterSequenceActor;

    UPROPERTY(Transient)
    TObjectPtr<USceneComponent> BoosterJet;

    FTimerHandle BoosterExpiryTimer;

    FTimerHandle BoosterAnimationTimer;

    double DisplayedFiringEnd = 0.0;

    bool bBoosterDetaching = false;
    // 구독 대상의 수명은 소유하지 않는다. 맵 이동으로 먼저 파괴되면 참조도 무효화된다.
    TWeakObjectPtr<AMWGameplayGameState> ObservedGameState;

    // 경기 상태 변경을 받아 아이템 사용 범위가 끝났는지 확인한다.
    UFUNCTION()
    void HandleGameStateChanged();

    // 서버가 보낸 보유 상태를 슬롯 구독자에게 전달한다. UI가 지급 결과를 다시 정하지 않는다.
    UFUNCTION()
    void OnRep_CurrentItem();

    UFUNCTION(Server, Reliable)
    void ServerUseItem(uint32 ExpectedGrantId, uint8 ExpectedUsesRemaining);

    UPROPERTY(ReplicatedUsing = OnRep_CurrentItem)
    EMWItemId CurrentItemId = EMWItemId::None;

    UPROPERTY(Replicated)
    uint32 GrantId = 0;

    UPROPERTY(Replicated)
    double BoosterEndsAt = 0.0;
};
