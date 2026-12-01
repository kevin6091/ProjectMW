#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "UObject/SoftObjectPtr.h"
#include "MWTrackPresentationSettings.generated.h"

class UMaterialInterface;
class UStaticMesh;

USTRUCT()
struct FMWSelectionFabricMotion
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, meta=(ClampMin="0", ClampMax="1"))
	double EdgePosition = 0.5;

	UPROPERTY(EditAnywhere, meta=(ClampMin="0.1"))
	double WidthScale = 1.0;

	UPROPERTY(EditAnywhere, meta=(ClampMin="0.1"))
	double LengthScale = 1.0;

	UPROPERTY(EditAnywhere)
	double Phase = 0.0;

	UPROPERTY(EditAnywhere, meta=(Units="deg"))
	double PitchDegrees = 4.0;

	UPROPERTY(EditAnywhere, meta=(Units="cm"))
	double Lift = 3.0;
};

// 선택판과 배치 고스트에서만 읽는 표시 설정이다. 서버 스냅·지면 검사는 같은 값을 계속 사용한다.
UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="MW Track Presentation"))
class MW_API UMWTrackPresentationSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UPROPERTY(Config, EditAnywhere, Category="Selection", meta=(ClampMin="0"))
	double CandidateDegreesPerSecond = 0.0;

	// 투명도는 이 재질의 SurfaceOpacity에서 편집한다. 원본 트랙 재질에는 적용하지 않는다.
	UPROPERTY(Config, EditAnywhere, Category="Selection")
	TSoftObjectPtr<UMaterialInterface> CandidateSurfaceMaterial;

	UPROPERTY(Config, EditAnywhere, Category="Selection")
	FLinearColor CandidateTint = FLinearColor::White;

	UPROPERTY(Config, EditAnywhere, Category="Selection")
	FLinearColor HoveredCandidateTint = FLinearColor::White;

	UPROPERTY(Config, EditAnywhere, Category="Selection", meta=(ClampMin="0", Units="s"))
	double CandidateHoverSeconds = 0.0;

	UPROPERTY(Config, EditAnywhere, Category="Selection", meta=(ClampMin="1"))
	double CandidateHoverPeakScale = 1.0;

	UPROPERTY(Config, EditAnywhere, Category="Selection|Fabric")
	TSoftObjectPtr<UStaticMesh> SelectionPlinth;

	UPROPERTY(Config, EditAnywhere, Category="Selection|Fabric")
	TSoftObjectPtr<UStaticMesh> SelectionFabric;

	UPROPERTY(Config, EditAnywhere, Category="Selection|Fabric", meta=(ClampMin="0", Units="s"))
	double SelectionFabricPeriod = 11.37;

	UPROPERTY(Config, EditAnywhere, Category="Selection|Fabric", meta=(ClampMin="0", ClampMax="1"))
	double SelectionFabricSecondHarmonic = 0.0;

	UPROPERTY(Config, EditAnywhere, Category="Selection|Fabric")
	TArray<FMWSelectionFabricMotion> SelectionFabricMotion;

	UPROPERTY(Config, EditAnywhere, Category="Placement", meta=(ClampMin="0", Units="s"))
	double BlendSeconds = 0.0;

	UPROPERTY(Config, EditAnywhere, Category="Placement", meta=(ClampMin="0", Units="s"))
	double SnapSettleSeconds = 0.0;

	UPROPERTY(Config, EditAnywhere, Category="Placement", meta=(ClampMin="0", Units="cm"))
	double SnapOvershoot = 0.0;

	UPROPERTY(Config, EditAnywhere, Category="Placement", meta=(ClampMin="1"))
	double SnapPeakScale = 1.0;

	UPROPERTY(Config, EditAnywhere, Category="Placement", meta=(ClampMin="0", Units="deg"))
	float HeldSwayMaxDegrees = 0.f;

	UPROPERTY(Config, EditAnywhere, Category="Placement", meta=(ClampMin="0"))
	double HeldSwayFullSpeed = 1800.0;

	UPROPERTY(Config, EditAnywhere, Category="Placement", meta=(ClampMin="0", Units="s"))
	double SnapPulseSeconds = 0.17;

	// 같은 반동 곡선을 미리보기와 확정 직후 연출에서 사용한다.
	UPROPERTY(Config, EditAnywhere, Category="Placement")
	TArray<double> ConnectionPulseKeys;

	UPROPERTY(Config, EditAnywhere, Category="Placement|Camera", meta=(ClampMin="1", Units="cm"))
	double PlacementCameraPadding = 550.0;

	UPROPERTY(Config, EditAnywhere, Category="Placement|Camera", meta=(ClampMin="0"))
	double PlacementCameraVerticalPaddingRatio = 0.3;

	UPROPERTY(Config, EditAnywhere, Category="Placement|Camera", meta=(ClampMin="0.1", ClampMax="1"))
	double PlacementCameraFrameFill = 0.9;

	UPROPERTY(Config, EditAnywhere, Category="Placement|Camera", meta=(ClampMin="0", Units="cm"))
	double PlacementCameraMaxLead = 700.0;

	UPROPERTY(Config, EditAnywhere, Category="Placement|Camera", meta=(ClampMin="0"))
	double PlacementCameraFollowRate = 6.0;

	// 화면 중심에서 테두리까지 정규화한 팬 시작·최대 반응 거리다.
	UPROPERTY(Config, EditAnywhere, Category="Placement|Camera", meta=(ClampMin="0", ClampMax="1"))
	FVector2D PlacementCameraScrollRange = FVector2D(0.3, 0.8);
};
