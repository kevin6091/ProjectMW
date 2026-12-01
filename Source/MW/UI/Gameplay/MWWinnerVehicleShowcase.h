#pragma once

#include "GameFramework/Actor.h"
#include "Math/InterpCurve.h"
#include "MWWinnerVehicleShowcase.generated.h"

class AMWVehiclePawn;
class UMeshComponent;
class USkeletalMeshComponent;
class UNiagaraComponent;
class UNiagaraSystem;
class UImage;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;
struct FSceneViewProjectionData;

USTRUCT()
struct FMWPodiumRibbon
{
    GENERATED_BODY()

    // 차량 기준 시작점·굽힘점·끝점. 카메라 영상의 폭과 높이를 단위로 사용한다.
    UPROPERTY(EditAnywhere)
    FVector2D Start = FVector2D::ZeroVector;

    UPROPERTY(EditAnywhere)
    FVector2D Bend = FVector2D::ZeroVector;

    UPROPERTY(EditAnywhere)
    FVector2D End = FVector2D::ZeroVector;

    UPROPERTY(EditAnywhere, meta = (ClampMin = "0", ClampMax = "1"))
    float Width = 0.f;

    UPROPERTY(EditAnywhere)
    FLinearColor Tint = FLinearColor::Transparent;

    // 정착 시작부터 마지막 차량 키까지 궤적을 옮기고 감쇠한다. 1이면 기존 궤적을 유지한다.
    UPROPERTY(EditAnywhere, meta = (ClampMin = "0", ClampMax = "1"))
    float SettleStart = 1.f;

    UPROPERTY(EditAnywhere)
    FVector2D SettledOffset = FVector2D::ZeroVector;

    UPROPERTY(EditAnywhere, meta = (ClampMin = "0", ClampMax = "1"))
    float SettledWidthFraction = 1.f;

    UPROPERTY(EditAnywhere, meta = (ClampMin = "0", ClampMax = "1"))
    float SettledOpacityFraction = 1.f;
};

USTRUCT()
struct FMWWinnerVehicleKey
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, meta = (ClampMin = "0", ClampMax = "1"))
    float Time = 0.f;

    UPROPERTY(EditAnywhere)
    FVector2D ScreenAnchor = FVector2D(.5, .5);

    UPROPERTY(EditAnywhere, meta = (ClampMin = "0.01", ClampMax = "1"))
    float WidthFraction = .05f;

    // 결승 카메라의 방향에 대한 차량 자세. 화면에 배치할 때 카메라 위치는 따로 계산한다.
    UPROPERTY(EditAnywhere)
    FRotator ViewRotation = FRotator::ZeroRotator;
};

USTRUCT()
struct FMWWinnerVehicleShot
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, meta = (ClampMin = "0", Units = "s"))
    float LeadSeconds = 0.f;

    UPROPERTY(EditAnywhere)
    TArray<FMWWinnerVehicleKey> Keys;

    UPROPERTY(EditAnywhere)
    TObjectPtr<UNiagaraSystem> Trail;

    UPROPERTY(EditAnywhere, meta = (ClampMin = "0.01"))
    float TrailScale = 1.f;

    UPROPERTY(EditAnywhere, meta = (ClampMin = "0", ClampMax = "1"))
    FVector2D TrailTime = FVector2D::ZeroVector;

    // 순위 정착 뒤에도 남는 궤적은 결과 화면이 닫힐 때 시상 차량과 함께 정리한다.
    UPROPERTY(EditAnywhere)
    bool bTrailUntilDismissed = false;

    UPROPERTY(EditAnywhere)
    FMWPodiumRibbon ForegroundRibbon;

    // WBP가 정한 합성 영역만 그리며, 큰 창에서도 캡처 폭은 이 예산으로 제한한다.
    UPROPERTY(EditAnywhere, meta = (ClampMin = "1"))
    int32 ForegroundMaxWidth = 640;

    // 시상차 중심에서의 보조광 조도다. 0이면 코스 조명만 사용한다.
    UPROPERTY(EditAnywhere, meta = (ClampMin = "0", Units = "lx"))
    float ForegroundFillLux = 0.f;

    // 카메라 앞·옆·위 방향 오프셋. 단위는 시상차 바운드 반경이다.
    UPROPERTY(EditAnywhere)
    FVector ForegroundFillOffset = FVector(-2.6, -.8, 1.2);

    bool IsValid() const;
};

// 로컬 결과 화면이 소유하는 차량 외형. 복제·충돌·Pawn 동작 없이 정해진 자세만 그린다.
UCLASS(NotPlaceable)
class AMWWinnerVehicleShowcase final : public AActor
{
    GENERATED_BODY()

public:
    AMWWinnerVehicleShowcase();
    bool Initialize(APlayerController& Controller, AMWVehiclePawn* Vehicle, TSubclassOf<AMWVehiclePawn> VehicleClass);
    bool Present(const FMWWinnerVehicleShot& Shot, float Alpha, UImage* Overlay);

protected:
    void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    void AddVisual(const UMeshComponent& Source, const FTransform& Part, USkeletalMeshComponent* LiveSkeletal);
    void PrepareMotion(const FMWWinnerVehicleShot& Shot);
    void UpdateTrail(const FMWWinnerVehicleShot& Shot, float Alpha);
    bool CaptureForeground(UImage& Overlay, UMaterialInterface& Material, const FSceneViewProjectionData& Projection,
        const FMWWinnerVehicleShot& Shot, const FVector2D& Anchor, double SizeFraction, float Alpha);

    TWeakObjectPtr<APlayerController> Viewer;
    TWeakObjectPtr<AActor> RacerHiddenByShowcase;
    TWeakObjectPtr<UNiagaraComponent> ActiveTrail;
    TWeakObjectPtr<UImage> ForegroundImage;
    TWeakObjectPtr<UMaterialInterface> AuthoredForegroundMaterial;
    UPROPERTY(Transient) TObjectPtr<USceneCaptureComponent2D> ForegroundCapture;
    UPROPERTY(Transient) TObjectPtr<UPointLightComponent> ForegroundFill;
    UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> ForegroundTarget;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ForegroundMaterial;
    FBox ModelBounds = FBox(ForceInit);
    FInterpCurveVector ScreenMotion;
    TArray<FQuat> MotionRotations;
    TArray<FQuat> MotionControls;
    bool bTrailStarted = false;
};
