#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "UObject/SoftObjectPtr.h"
#include "MWTrackPresentationSettings.generated.h"

class UMaterialInterface;
class USoundBase;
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

	// 원본 선택 영역과 후보 대각선은 선택판 메시의 가져오기 배율에 맞춘 로컬 cm 단위다.
	UPROPERTY(Config, EditAnywhere, Category="Selection|Layout", meta=(ClampMin="1", Units="cm"))
	FVector2D SelectionArea = FVector2D(4160.0, 3600.0);

	UPROPERTY(Config, EditAnywhere, Category="Selection|Layout", meta=(ClampMin="1", Units="cm"))
	double SelectionCandidateDiagonal = 1936.0;

	UPROPERTY(Config, EditAnywhere, Category="Selection|Camera", meta=(ClampMin="1", ClampMax="89", Units="deg"))
	double SelectionCameraPitch = 45.0;

	UPROPERTY(Config, EditAnywhere, Category="Selection|Camera", meta=(ClampMin="1", ClampMax="150", Units="deg"))
	double SelectionVerticalFOV = 30.0;

	UPROPERTY(Config, EditAnywhere, Category="Selection|Camera", meta=(ClampMin="0.1", ClampMax="1"))
	double SelectionFrameFill = 0.83;

	UPROPERTY(Config, EditAnywhere, Category="Selection|Camera", meta=(ClampMin="0.5", ClampMax="1"))
	double SelectionFrontEdgeY = 0.81;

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

	UPROPERTY(Config, EditAnywhere, Category="Selection|Audio")
	TSoftObjectPtr<USoundBase> SelectionSound;

	UPROPERTY(Config, EditAnywhere, Category="Selection|Audio", meta=(ClampMin="0"))
	float SelectionSoundVolume = 1.0f;

	UPROPERTY(Config, EditAnywhere, Category="Placement|Audio")
	TSoftObjectPtr<USoundBase> SnapSound;

	UPROPERTY(Config, EditAnywhere, Category="Placement|Audio", meta=(ClampMin="0"))
	float SnapSoundVolume = 0.38f;

	UPROPERTY(Config, EditAnywhere, Category="Placement|Audio")
	TSoftObjectPtr<USoundBase> PlacedSound;

	UPROPERTY(Config, EditAnywhere, Category="Placement|Audio", meta=(ClampMin="0"))
	float PlacedSoundVolume = 0.58f;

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
