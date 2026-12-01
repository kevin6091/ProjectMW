#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Engine/EngineTypes.h"
#include "Gameplay/Items/MWItemTypes.h"
#include "MWItemDefinitionData.generated.h"

class AActor;
class UCameraShakeBase;
class ULevelSequence;
class UNiagaraSystem;
class USoundBase;
class UStaticMesh;
class UTexture2D;

USTRUCT(BlueprintType)
struct FMWItemSpeedBoostData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0.01", Units = "s"))
	float Duration = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "1"))
	float SpeedMultiplier = 1.25f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "1"))
	float AccelerationMultiplier = 1.5f;
};

USTRUCT(BlueprintType)
struct FMWItemAreaHitData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "1"))
	uint8 UsesPerGrant = 3;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0.01", Units = "s"))
	float ImpactDelay = .10f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0.01", Units = "s"))
	float UseDuration = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "1", Units = "cm"))
	float Radius = 220.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "1", Units = "cm"))
	float HalfHeight = 70.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "1", Units = "cm/s"))
	float KnockbackSpeed = 1100.f;

	// 맞은 차량의 입력 제한 시간과 같은 시간 동안 누적할 회전량이다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0", UIMax = "3", Units = "s"))
	float ControlLockDuration = 0.9f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0", UIMax = "720", Units = "deg"))
	float SpinDegrees = 360.f;
};

USTRUCT(BlueprintType)
struct FMWItemGrowthData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "1", ClampMax = "10"))
	float SizeMultiplier = 3.f;

	// 차체 크기와 별개로 차량 충돌과 아이템 넉백 계산에 적용하는 질량 배율이다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "1"))
	float MassMultiplier = 3.f;

	// 확대와 축소 각각에 적용한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0", Units = "s"))
	float TransitionDuration = 0.65f;

	// 사용 시점부터 축소가 시작되기까지의 시간이다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0.01", Units = "s"))
	float Duration = 5.f;
};

USTRUCT(BlueprintType)
struct FMWItemMineData
{
	GENERATED_BODY()

	// 사용 위치를 확정한 뒤 지뢰 액터가 생성되기까지 기다리는 시간이다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0.01", Units = "s"))
	float PlacementDelay = 0.25f;

	// 생성된 지뢰가 차량을 감지하기 전까지의 유예 시간이다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0.01", Units = "s"))
	float ArmingDelay = 0.4f;

	// 감지 유예 시간을 포함해 생성 시점부터 센다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0.01", Units = "s"))
	float Lifetime = 30.f;

	// 현재 크기의 차량 충돌체 뒤쪽 끝에서 노면 탐색 기준점까지의 거리다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "1", Units = "cm"))
	float PlacementClearance = 65.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "1", Units = "cm"))
	float GroundSearchDistance = 250.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "1", Units = "cm"))
	float TriggerRadius = 75.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "1", Units = "cm/s"))
	float KnockbackSpeed = 1000.f;

	// 지뢰 중심에서 멀어지는 넉백에 월드 Z 방향 속도를 더한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0", Units = "cm/s"))
	float UpwardKnockbackSpeed = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0", ClampMax = "3", Units = "s"))
	float ControlLockDuration = 0.f;
};

USTRUCT(BlueprintType)
struct FMWItemBallisticData
{
	GENERATED_BODY()

	// 장착 애니메이션이 끝난 포구 중앙을 장착 외형의 로컬 좌표로 기록한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Launch", meta = (Units = "cm"))
	FVector MuzzleOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Launch", meta = (ClampMin = "0", Units = "cm/s"))
	float LaunchSpeed = 0.f;

	// 차량의 수평 전방을 기준으로 발사 각도를 설정한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Launch", meta = (ClampMin = "-90", ClampMax = "90", Units = "deg"))
	float LaunchPitch = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Flight", meta = (ClampMin = "0"))
	float GravityScale = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Flight", meta = (ClampMin = "0", Units = "cm"))
	float ProjectileRadius = 0.f;

	// 이 시간 안에 막히는 표면을 만나지 않으면 탄은 사라진다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Flight", meta = (ClampMin = "0", Units = "s"))
	float MaxFlightTime = 0.f;

	// 발사와 미리보기가 공유하는 초당 궤적 샘플 수다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Flight", meta = (ClampMin = "1", Units = "Hz"))
	uint8 SamplesPerSecond = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Flight")
	TEnumAsByte<ECollisionChannel> TraceChannel = ECC_Visibility;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Flight")
	TObjectPtr<UStaticMesh> ProjectileMesh;

	// 메시의 앞쪽 축을 발사체의 전방(+X)에 맞추는 로컬 회전이다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Flight")
	FRotator ProjectileMeshRotation = FRotator::ZeroRotator;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impact", meta = (ClampMin = "0", Units = "cm"))
	float ImpactRadius = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impact", meta = (ClampMin = "0", Units = "cm/s"))
	float KnockbackSpeed = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impact", meta = (ClampMin = "0", ClampMax = "3", Units = "s"))
	float ControlLockDuration = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Debug")
	FColor PreviewColor = FColor::White;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Debug", meta = (ClampMin = "0"))
	float PreviewThickness = 0.f;
};

USTRUCT(BlueprintType)
struct FMWItemCameraFeedback
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftClassPtr<UCameraShakeBase> Shake;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0"))
	float ShakeScale = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0", Units = "s"))
	float HoldTime = 0.f;
};

USTRUCT(BlueprintType)
struct FMWItemEffectPlacement
{
	GENERATED_BODY()

	// 장착 메시의 임포트 배율과 독립된 기준점 좌표계다. 이동값은 cm, Scale은 연출 배율이다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FTransform Relative = FTransform::Identity;

	FTransform Resolve(FTransform Anchor, float SizeScale) const
	{
		Anchor.SetScale3D(FVector::OneVector);
		FTransform Result = Relative * Anchor;
		Result.SetScale3D(Result.GetScale3D() * SizeScale);
		return Result;
	}
};

USTRUCT(BlueprintType)
struct FMWItemPresentationData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftClassPtr<AActor> VisualClass;

	// 차량 충돌체 상단을 기준으로 한 외형 오프셋, 회전, 스케일이다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FTransform MountOffset = FTransform::Identity;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<ULevelSequence> Attach;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<ULevelSequence> Use;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<ULevelSequence> Loop;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<ULevelSequence> WindDown;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<ULevelSequence> Detach;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<USoundBase> UseSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<USoundBase> ImpactSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<UStaticMesh> ExhaustMesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<UNiagaraSystem> UseEffect;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<UNiagaraSystem> FlightEffect;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<UNiagaraSystem> ImpactEffect;

	// 기준 폭은 제작된 Niagara가 단위 스케일에서 차지하는 실제 폭이다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0", Units = "cm"))
	float UseEffectReferenceWidth = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0", Units = "cm"))
	float FlightEffectReferenceWidth = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0", Units = "cm"))
	float ImpactEffectReferenceWidth = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FMWItemEffectPlacement UsePlacement;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FMWItemEffectPlacement FlightPlacement;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FMWItemEffectPlacement ImpactPlacement;

	// 부스터 장착 폭의 기준은 차량 충돌체 폭이다. 0이면 기존 장착 배율을 사용한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0"))
	float BoosterMountWidthRatio = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FMWItemCameraFeedback UseFeedback;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FMWItemCameraFeedback HitFeedback;

	static float GetEffectScale(float ReferenceWidth, double SourceWidth)
	{
		return ReferenceWidth > UE_SMALL_NUMBER && SourceWidth > UE_SMALL_NUMBER
			? static_cast<float>(SourceWidth / ReferenceWidth) : 1.f;
	}

	// 연출과 발사 위치 계산이 같은 차량 상단 기준을 사용한다.
	FTransform GetMountRelativeToHull(double HullHalfHeight) const
	{
		FTransform Mount = MountOffset;
		Mount.AddToTranslation(FVector::UpVector * HullHalfHeight);
		return Mount;
	}
};

// MWAssetData의 Asset.Item.<ItemId> 항목으로 등록하는 아이템 정적 정의다.
UCLASS(BlueprintType)
class MW_API UMWItemDefinitionData : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	EMWItemId ItemId = EMWItemId::None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HUD")
	TSoftObjectPtr<UTexture2D> Icon;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HUD")
	FVector2D IconContentCenter = FVector2D(.5, .5);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect",
		meta = (EditCondition = "ItemId == EMWItemId::Booster", EditConditionHides))
	FMWItemSpeedBoostData SpeedBoost;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect",
		meta = (EditCondition = "ItemId == EMWItemId::Hammer", EditConditionHides))
	FMWItemAreaHitData AreaHit;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect",
		meta = (EditCondition = "ItemId == EMWItemId::GrowPotion", EditConditionHides))
	FMWItemGrowthData Growth;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect",
		meta = (EditCondition = "ItemId == EMWItemId::MineLayer", EditConditionHides))
	FMWItemMineData Mine;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect",
		meta = (EditCondition = "ItemId == EMWItemId::MortarLauncher", EditConditionHides))
	FMWItemBallisticData Ballistic;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	FMWItemPresentationData Presentation;

	FTransform GetBallisticLaunchTransform(const FTransform& Hull, double HullHalfHeight) const
	{
		const FTransform Mount = Presentation.GetMountRelativeToHull(HullHalfHeight);
		const FVector Location = Hull.TransformPosition(Mount.TransformPosition(Ballistic.MuzzleOffset));
		const FRotator Rotation(Ballistic.LaunchPitch, Hull.GetUnitAxis(EAxis::X).Rotation().Yaw, 0.f);
		return FTransform(Rotation, Location);
	}

	// 엔진 에셋 관리자의 MWAssetData 인덱스를 조회한다. 주행 Tick에서는 보관한 정의를 사용한다.
	UFUNCTION(BlueprintPure, Category = "MW|Items")
	static UMWItemDefinitionData* FindById(EMWItemId Id);

	bool HasValidDefinition() const;
};
