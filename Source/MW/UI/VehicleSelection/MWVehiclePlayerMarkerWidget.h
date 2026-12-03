#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/VehicleSelection/MWVehicleUITypes.h"
#include "MWVehiclePlayerMarkerWidget.generated.h"

class UImage;
class UTextBlock;
class UTexture2D;

// 기존 원형·화살표 외형에 현재 참가자 데이터만 반영한다.
UCLASS(Abstract)
class MW_API UMWVehiclePlayerMarkerWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    // 참가자별 색·닉네임·로컬 여부로 같은 커서 외형을 갱신한다.
    void SetPresentation(const FMWVehiclePlayerPresentation& Player, bool bShowCursorName = false);
    void SetRacePresentation(FLinearColor PlayerTint, UTexture2D* Portrait, FVector2D Direction);
    FVector2D GetRacePivot() const { return RacePivot; }

    UPROPERTY(EditDefaultsOnly, Category = "MW|Vehicle UI|Marker")
    FText SelectingText;

    // 현재 커서 그림에서 클릭할 끝점. 지정 전 기존 에셋은 Designer 화살표의 끝점을 계산한다.
    UPROPERTY(EditDefaultsOnly, Category="MW|Vehicle UI|Marker")
    bool bUseAuthoredHotspot = false;

    UPROPERTY(EditDefaultsOnly, Category="MW|Vehicle UI|Marker", meta=(EditCondition="bUseAuthoredHotspot",ClampMin="0",ClampMax="1"))
    FVector2D PointerHotspot = FVector2D(.5,.5);

    UPROPERTY(EditDefaultsOnly, Category = "MW|Vehicle UI|Marker")
    FText ConfirmedText;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Vehicle UI|Marker")
    FText HoverText;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Vehicle UI|Marker")
    float SelectingOpacity;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Vehicle UI|Marker")
    float HoverOpacity;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Vehicle UI|Marker")
    float ConfirmedOpacity;

protected:

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> Image_Badge;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UImage> Image_PointerArrow;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Text_Player;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Text_State;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UWidget> LocalIndicator;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> CursorPlayerName;

private:
    UPROPERTY(Transient)
    TObjectPtr<UImage> RacePortrait;

    FVector2D RacePivot = FVector2D(.5, .5);
    FVector2D OriginalDirection = FVector2D(0, -1);
};
