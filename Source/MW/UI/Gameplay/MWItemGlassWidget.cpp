#include "UI/Gameplay/MWItemGlassWidget.h"
#include "Brushes/SlateImageBrush.h"
#include "LogChannel.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Paths.h"
#include "Widgets/Images/SImage.h"

TSharedRef<SWidget> UMWItemGlassWidget::RebuildWidget()
{
    // SVG 래스터라이저가 실행 프로세스의 작업 폴더와 무관하게 같은 파일을 읽도록 정규화한다.
    const FString VectorPath = FPaths::ConvertRelativePathToFull(
        FPaths::ProjectContentDir() / TEXT("UI/Common/Slate/ItemSlotGlass.svg"));
    if (FPaths::FileExists(VectorPath))
    {
        VectorBrush = MakeShared<FSlateVectorImageBrush>(VectorPath, FVector2D(168, 176));
    }
    else if (!Material)
    {
        // 기본 유리가 빠졌을 때 실패한 브러시가 흰 사각형을 그려도 아이콘이 가려지지 않게 한다.
        UE_LOG(LogMWInGameUI, Warning, TEXT("아이템 슬롯 유리 SVG를 읽을 수 없습니다. %s"), *VectorPath);
    }
    return SAssignNew(Image, SImage);
}
void UMWItemGlassWidget::SynchronizeProperties()
{
    Super::SynchronizeProperties();
    if (!Image) return;
    MaterialBrush.SetResourceObject(Material);
    Image->SetImage(Material ? &MaterialBrush : VectorBrush.Get());
    Image->SetColorAndOpacity(Tint);
    // 그림자가 슬롯 하단으로만 늘어나도록 위쪽을 기준점으로 둔다.
    Image->SetRenderTransformPivot(FVector2D::ZeroVector);
    Image->SetRenderTransform(FSlateRenderTransform(FScale2D(1.f, ShadowHeightRatio)));
}
void UMWItemGlassWidget::ReleaseSlateResources(bool bReleaseChildren)
{
    Super::ReleaseSlateResources(bReleaseChildren);
    Image.Reset();
    VectorBrush.Reset();
}
