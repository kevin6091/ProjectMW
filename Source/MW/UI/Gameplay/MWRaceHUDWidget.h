#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "System/MWRoomTypes.h"
#include "MWRaceHUDWidget.generated.h"

class AMWVehiclePawn;
class AMWGameplayGameState;
class UImage;
class UMaterialInstanceDynamic;
class UMWGameplaySignWidget;
class UPanelWidget;
class UTextBlock;

// 디자인은 WBP_RaceHUD에 두고 실제 속도와 기존 경기 단계만 전달한다.
UCLASS(Abstract)
class MW_API UMWRaceHUDWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    UFUNCTION(BlueprintPure, Category = "Race HUD")
    int32 GetLiveRank() const { return LiveRank; }

protected:
    virtual void NativePreConstruct() override;

    virtual void NativeConstruct() override;

    virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;

    virtual void NativeDestruct() override;

    // 아래 값은 WBP의 Class Defaults에서 편집한다. 차량 성능에는 영향을 주지 않는다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "계기판", meta = (ClampMin = "30", ClampMax = "600"))
    float MaxSpeedKmh = 120.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "계기판")
    float NeedleStartAngle = -135.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "계기판")
    float NeedleEndAngle = 135.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "계기판", meta = (ClampMin = "1"))
    float NeedleResponse = 12.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "계기판")
    FName SpeedRatioParameter = TEXT("SpeedRatio");

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "경기 안내")
    TMap<EMWRoomPhase, FText> PhaseLabels;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UWidget> Panel_Speed;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> Image_Dial;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> Image_Needle;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Text_Speed;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UWidget> Panel_Phase;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Text_Phase;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UMWGameplaySignWidget> StartWaitSign;

    // Designer에서 눈금 숫자 위젯을 추가·제거해도 자식 개수에 맞춰 상한을 분배한다.
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UPanelWidget> Panel_Ticks;

private:
    void UpdatePhase(TOptional<EMWRoomPhase> Phase);

    void SampleSpeed(const AMWVehiclePawn* Vehicle, double CurrentTime);
    void SampleLiveRank(const AMWGameplayGameState& State);
    void AddLiveRankSign();

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> DialMaterial;
    // Designer가 LiveRankSign을 제공하면 그 외형과 배치를 그대로 사용한다.
    UPROPERTY(Transient, meta = (BindWidgetOptional))
    TObjectPtr<UMWGameplaySignWidget> LiveRankSign;

    TWeakObjectPtr<const AMWVehiclePawn> ObservedVehicle;

    TOptional<EMWRoomPhase> DisplayedPhase;

    float TargetSpeedKmh = 0.f;

    float NeedleSpeedKmh = 0.f;

    float DisplayedRatio = -1.f;

    int32 DisplayedSpeedKmh = INDEX_NONE;
    int32 LiveRank = 0;
    int32 DisplayedRank = 0;

    double NextSpeedSampleTime = 0.0;
};
