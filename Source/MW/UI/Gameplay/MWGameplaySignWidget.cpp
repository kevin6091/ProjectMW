#include "UI/Gameplay/MWGameplaySignWidget.h"
#include "UI/Gameplay/MWGameplaySign.h"
#include "Widgets/Layout/SBox.h"

TSharedRef<SWidget> UMWGameplaySignWidget::RebuildWidget()
{
    return SAssignNew(Surface, SBox);
}

void UMWGameplaySignWidget::SynchronizeProperties()
{
    Super::SynchronizeProperties();
    // UMG가 속성을 다시 적용할 때도 같은 Slate 호스트에서 최신 Designer 값으로 다시 그린다.
    if (Surface)
    {
        Surface->SetContent(SAssignNew(Sign, SMWGameplaySign).Label(Label).AnimateLoading(bLoading)
            .FaceColor(FaceColor).EdgeColor(EdgeColor).EdgeThickness(EdgeThickness).FontSize(FontSize));
    }
}

void UMWGameplaySignWidget::SetLabel(const FText& InLabel)
{
    Label = InLabel;
    // 마감 시간이 바뀌어도 표지판의 Slate 자식과 기존 표시 상태를 유지한다.
    if (Sign)
    {
        Sign->SetLabel(Label);
    }
}

void UMWGameplaySignWidget::ReleaseSlateResources(bool bReleaseChildren)
{
    Super::ReleaseSlateResources(bReleaseChildren);
    Sign.Reset();
    Surface.Reset();
}
