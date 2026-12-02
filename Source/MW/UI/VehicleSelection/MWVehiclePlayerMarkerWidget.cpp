// 같은 커서 외형에 참가자별 색·닉네임과 로컬 여부를 적용한다.

#include "UI/VehicleSelection/MWVehiclePlayerMarkerWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "UI/Cursor/MWPointerCursor.h"

// 참가자별 색·닉네임·로컬 여부로 같은 커서 외형을 갱신한다.
void UMWVehiclePlayerMarkerWidget::SetPresentation(const FMWVehiclePlayerPresentation& Player, bool bShowCursorName)
{
    if (!IsValid(Image_Badge) || !IsValid(Text_Player) || !IsValid(Text_State))
        return;
    SetRenderOpacity(Player.bConfirmed ? ConfirmedOpacity : Player.bHoverPreview ? HoverOpacity : SelectingOpacity);
    Image_Badge->SetColorAndOpacity(Player.PlayerTint);
    if (IsValid(Image_PointerArrow))
        Image_PointerArrow->SetColorAndOpacity(Player.PlayerTint);
    Text_Player->SetText(Player.MarkerText);
    // 이름은 커서 옆에 직접 표시한다. 움직이는 마커 위에 별도 툴팁을 띄우지 않는다.
    Text_State->SetText(Player.bConfirmed ? ConfirmedText : Player.bHoverPreview ? HoverText : SelectingText);
    if (IsValid(CursorPlayerName))
    {
        const bool bShowName = bShowCursorName && !Player.PlayerName.IsEmpty();
        if (bShowName && !CursorPlayerName->GetText().IdenticalTo(Player.PlayerName))
        {
            CursorPlayerName->SetText(Player.PlayerName);
        }
        CursorPlayerName->SetVisibility(bShowName ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    }
    if (IsValid(LocalIndicator))
        LocalIndicator->SetVisibility(Player.bLocal ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

void UMWVehiclePlayerMarkerWidget::SetRacePresentation(FLinearColor PlayerTint, UTexture2D* Portrait, FVector2D Direction)
{
    if (!IsValid(Image_Badge)) return;
    if (!RacePortrait)
    {
        auto* Canvas = Cast<UCanvasPanel>(Image_Badge->GetParent());
        const auto* BadgeSlot = Cast<UCanvasPanelSlot>(Image_Badge->Slot);
        if (!Canvas || !BadgeSlot) return;

        // 원래 커서의 배지 영역을 그대로 복제해 선택 차량을 안쪽에 표시한다.
        const FVector2D Center = BadgeSlot->GetAnchors().Minimum * MWPointerDesignSize + BadgeSlot->GetPosition()
            + (FVector2D(.5, .5) - BadgeSlot->GetAlignment()) * BadgeSlot->GetSize();
        RacePivot = (Center / MWPointerDesignSize).ClampAxes(0.0, 1.0);
        const FVector2D PointerDirection = (MWGetPointerHotspot(this) - RacePivot).GetSafeNormal();
        if (!PointerDirection.IsNearlyZero()) OriginalDirection = PointerDirection;
        SetRenderTransformPivot(RacePivot);
        RacePortrait = WidgetTree->ConstructWidget<UImage>();
        UCanvasPanelSlot* PortraitSlot = Canvas->AddChildToCanvas(RacePortrait);
        PortraitSlot->SetLayout(BadgeSlot->GetLayout());
        PortraitSlot->SetZOrder(BadgeSlot->GetZOrder() + 1);
        RacePortrait->SetRenderScale(FVector2D(.75, .75));
        RacePortrait->SetVisibility(ESlateVisibility::HitTestInvisible);
        if (Text_Player) Text_Player->SetVisibility(ESlateVisibility::Collapsed);
        if (Text_State) Text_State->SetVisibility(ESlateVisibility::Collapsed);
        if (CursorPlayerName) CursorPlayerName->SetVisibility(ESlateVisibility::Collapsed);
        if (LocalIndicator) LocalIndicator->SetVisibility(ESlateVisibility::Collapsed);
    }
    Image_Badge->SetColorAndOpacity(PlayerTint);
    if (Image_PointerArrow) Image_PointerArrow->SetColorAndOpacity(PlayerTint);
    if (RacePortrait->GetBrush().GetResourceObject() != Portrait)
    {
        RacePortrait->SetBrushFromTexture(Portrait);
        if (Portrait)
        {
            const FVector2D Size(Portrait->GetSizeX(), Portrait->GetSizeY());
            RacePortrait->SetRenderScale(Size * (.75 / FMath::Max(1.0, Size.GetMax())));
        }
    }
    RacePortrait->SetVisibility(Portrait ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    const double Angle = FMath::RadiansToDegrees(FMath::Atan2(Direction.Y, Direction.X)
        - FMath::Atan2(OriginalDirection.Y, OriginalDirection.X));
    SetRenderTransformAngle(Angle);
    RacePortrait->SetRenderTransformAngle(-Angle);
}
