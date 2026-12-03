// 기존 경기 상태와 아이템 이벤트를 표시하는 HUD다. 서버 결과를 자체 타이머로 확정하지 않는다.

#include "UI/Gameplay/MWGameplayHUDSubsystem.h"

#include "Brushes/SlateImageBrush.h"
#include "UI/Gameplay/MWArrivalScreen.h"
#include "Components/NativeWidgetHost.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Blueprint/UserWidget.h"
#include "Components/SceneComponent.h"
#include "Data/MWItemDefinitionData.h"
#include "Data/MWVehicleDefinitionData.h"
#include "Engine/GameViewportClient.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Framework/Application/SlateApplication.h"
#include "Gameplay/Vehicle/MWVehiclePawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MWGameplayTags.h"
#include "Misc/Paths.h"
#include "Player/MWGameplayPlayerController.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Fonts/FontMeasure.h"
#include "Styling/CoreStyle.h"
#include "System/GameState/MWGameplayGameState.h"
#include "System/MWAssetManager.h"
#include "System/MWPlayerState.h"
#include "UI/Gameplay/MWGameplaySign.h"
#include "UI/Gameplay/MWGameplaySignWidget.h"
#include "UI/Gameplay/MWMatchResultsWidget.h"
#include "UI/Gameplay/MWRaceHUDWidget.h"
#include "UI/Cursor/MWPointerCursor.h"
#include "UI/Cursor/MWRemoteCursorOverlay.h"
#include "UI/VehicleSelection/MWVehicleSelectionWidget.h"
#include "UObject/Package.h"
#include "Widgets/SNullWidget.h"
#include "UI/Common/MWParticipantPalette.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

DEFINE_LOG_CATEGORY_STATIC(LogMWInGameUI, Log, All);

class UMWGameplayHUDSubsystem::SMWGameplayHUD : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SMWGameplayHUD)
    {
    }
    SLATE_ARGUMENT(APlayerController*, Controller)
    SLATE_ARGUMENT(FMWPIEHUDPreview, PIEPreview)
    SLATE_ATTRIBUTE(EMWItemId, HeldItem)
    SLATE_ATTRIBUTE(bool, MatchResultsActive)
    SLATE_ARGUMENT(TSharedPtr<SWidget>, RaceHUD)
    SLATE_ARGUMENT(UMWRemoteCursorOverlay*, RivalIndicators)
    SLATE_ARGUMENT(UUserWidget*, Panels)
    SLATE_END_ARGS()

    // 기존 경기 상태를 읽는 표지판·대기판·아이템 슬롯의 Slate 구조와 설정 자원을 준비한다.
    void Construct(const FArguments& Args)
    {
        Controller = Args._Controller;
        PIEPreview = Args._PIEPreview;
        HeldItem = Args._HeldItem;
        MatchResultsActive = Args._MatchResultsActive;
        RivalIndicators = Args._RivalIndicators;
        if (const auto* Indicators = RivalIndicators.Get())
        {
            RivalPointerClass.Reset(Indicators->PointerWidgetClass.LoadSynchronous());
        }
        const auto* Settings = GetDefault<UMWGameplayHUDSubsystem>();
        InitializeLayout(*Settings);
        UUserWidget* Panels = Args._Panels;
        UNativeWidgetHost* IconHost = nullptr;
        if (Panels)
        {
            WaitingBoard = Panels->GetWidgetFromName(TEXT("WaitingBoard"));
            SelectSign = Panels->GetWidgetFromName(TEXT("SelectSign"));
            BuildSign = Panels->GetWidgetFromName(TEXT("BuildSign"));
            ItemSlot = Cast<USizeBox>(Panels->GetWidgetFromName(TEXT("ItemSlot")));
            FinishDeadlineSign = Cast<UMWGameplaySignWidget>(Panels->GetWidgetFromName(TEXT("FinishDeadlineSign")));
            if (FinishDeadlineSign.IsValid())
            {
                FinishDeadlinePattern = FinishDeadlineSign->Label;
                FinishDeadlineSign->SetVisibility(ESlateVisibility::Collapsed);
            }
            // WBP가 배치하고, 기존 Slate 모델이 갱신하는 명단 그리드와 아이콘은 호스트에 연결한다.
            auto* RosterHost = Cast<UNativeWidgetHost>(Panels->GetWidgetFromName(TEXT("RosterHost")));
            if (RosterHost) RosterHost->SetContent(SAssignNew(Roster, SGridPanel));
            IconHost = Cast<UNativeWidgetHost>(Panels->GetWidgetFromName(TEXT("ItemIconHost")));
            if (ItemSlot.IsValid()) ItemDesignSize = ItemSlot->GetWidthOverride();

            const auto LogMissingBinding = [Panels](bool bBound, const TCHAR* Binding)
            {
                if (!bBound)
                    UE_LOG(LogMWInGameUI, Warning, TEXT("경기 화면 %s의 %s 바인딩이 없거나 타입이 다릅니다."),
                        *Panels->GetClass()->GetPathName(), Binding);
            };
            LogMissingBinding(WaitingBoard.IsValid(), TEXT("WaitingBoard"));
            LogMissingBinding(RosterHost != nullptr, TEXT("RosterHost (NativeWidgetHost)"));
            LogMissingBinding(SelectSign.IsValid(), TEXT("SelectSign"));
            LogMissingBinding(BuildSign.IsValid(), TEXT("BuildSign"));
            LogMissingBinding(ItemSlot.IsValid(), TEXT("ItemSlot (SizeBox)"));
            LogMissingBinding(IconHost != nullptr, TEXT("ItemIconHost (NativeWidgetHost)"));
            LogMissingBinding(FinishDeadlineSign.IsValid(), TEXT("FinishDeadlineSign (MW Gameplay Sign)"));
        }
        // 안내 시간은 화면 생성 때 한 번 읽고, 경기 단계가 바뀔 때 기존 시계를 다시 시작한다.
        ConstructionPromptSeconds = FMath::IsFinite(Settings->ConstructionPromptSeconds)
                                        ? FMath::Max(0.f, Settings->ConstructionPromptSeconds) : 0.f;
        InitializeItemTiming(*Settings);
        UMaterialInterface* IconMaterial = Settings->ItemIconMaterial.LoadSynchronous();
        UMWAssetManager& AssetManager = UMWAssetManager::Get();
        for (const FGameplayTag Id : AssetManager.GetAssetIdsUnderRoot(MWGameplayTags::Asset_Item))
        {
            const auto* Item = AssetManager.LoadAssetSynchronous<UMWItemDefinitionData>(Id);
            if (Item && Item->HasValidDefinition())
            {
                AddHeldItemIcon(Item->ItemId, Item->DisplayName, Item->Icon, Item->IconContentCenter, IconMaterial);
            }
        }
        for (const TSoftObjectPtr<UTexture2D>& Icon : Settings->ItemRouletteIcons)
        {
            if (UTexture2D* Texture = Icon.LoadSynchronous())
            {
                const FVector2D TextureSize(Texture->GetSizeX(), Texture->GetSizeY());
                const FVector2D IconSize = TextureSize * (ItemLayout.IconSize / FMath::Max(1.0, TextureSize.GetMax()));
                RouletteTextures.Emplace(Texture);
                RouletteBrushes.Emplace(FSlateImageBrush(Texture, IconSize));
            }
        }
        ForceVolatile(true);
        if (IconHost)
        {
            IconHost->SetContent(SNew(SOverlay)
                + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
                [SNew(SImage).Image_Lambda([this] { return GetItemSlotBrush(); })
                    .RenderTransformPivot(FVector2D(.5,.5))
                    .RenderTransform_Lambda([this]() -> TOptional<FSlateRenderTransform>
                    {
                        const FHeldItemIcon* Icon = RouletteStep == INDEX_NONE ? HeldIcons.Find(DisplayedItem) : nullptr;
                        const FVector2D Offset = Icon ? Icon->Offset : FVector2D::ZeroVector;
                        return FSlateRenderTransform(ItemIconScale, Offset * ItemIconScale);
                    })
                    .ColorAndOpacity_Lambda([this] { return FSlateColor(FLinearColor(1,1,1,ItemIconOpacity)); })
                    .Visibility_Lambda([this] { return GetItemSlotBrush() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })]
                + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
                [SNew(STextBlock).Text_Lambda([this] { return GetItemSlotLabel(); }).Font(Art.Font(24.f))
                    .ColorAndOpacity_Lambda([this] { return FSlateColor(FLinearColor(.72f,.75f,.80f,ItemIconOpacity)); })
                    .Visibility_Lambda([this] { return !GetItemSlotBrush() && DisplayedItem != EMWItemId::None
                        ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })]);
        }
        ChildSlot[SNew(SOverlay)
            + SOverlay::Slot()[MWGameplayUI::FitDesignCanvas(Panels ? Panels->TakeWidget() : SNullWidget::NullWidget)]
            + SOverlay::Slot()[MWGameplayUI::FitDesignCanvas(Args._RaceHUD.ToSharedRef(), HAlign_Right, VAlign_Bottom)]
            + SOverlay::Slot()[RivalIndicators.IsValid() ? RivalIndicators->TakeWidget() : SNullWidget::NullWidget]
            + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
            [SNew(SBorder).Padding(28).BorderBackgroundColor(FLinearColor(0.025f, 0.035f, 0.05f, 0.94f))
                .Visibility_Lambda([this] { return !PIEPreview.IsEnabled() && !ResultsText().IsEmpty() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
                [SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 20)).Text_Lambda([this] { return ResultsText(); })]]];
    }

    void UpdateFinishDeadline(const AMWGameplayGameState* State)
    {
        if (!FinishDeadlineSign.IsValid())
        {
            return;
        }
        // 패널의 외형은 WBP에서 편집한다. 남은 시간은 서버가 설정한 마감 시각만 표시한다.
        const bool bVisible = !PIEPreview.IsEnabled() && State && State->GetRoomPhase() == EMWRoomPhase::Racing
            && State->GetProgressRef().PhaseEndServerTime > 0.0;
        const int64 Seconds = bVisible ? FMath::CeilToInt64(State->GetPhaseSecondsRemaining()) : INDEX_NONE;
        if (Seconds == DisplayedDeadlineSeconds)
        {
            return;
        }
        DisplayedDeadlineSeconds = Seconds;
        FinishDeadlineSign->SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
        if (bVisible)
        {
            FinishDeadlineSign->SetLabel(FText::Format(FinishDeadlinePattern, FText::AsNumber(Seconds)));
        }
    }

    FText ResultsText() const
    {
        if (MatchResultsActive.Get()) return FText::GetEmpty();
        const auto* PC = Controller.Get();
        const auto* GS = PC ? PC->GetWorld()->GetGameState<AMWGameplayGameState>() : nullptr;
        if (!GS) return FText::GetEmpty();
        const auto Progress = GS->GetProgress();
        const bool bFinal = Progress.Phase == EMWRoomPhase::MatchResults;
        if ((!bFinal && Progress.Phase != EMWRoomPhase::RoundResults) || Progress.ResultsEpoch != Progress.RoundEpoch) return FText::GetEmpty();
        FString Text = bFinal ? TEXT("최종 경기 결과\n\n") : FString::Printf(TEXT("라운드 %d 결과\n\n"), Progress.RoundIndex);
        for (const auto& Entry : Progress.Results)
        {
            FString Name = FString::Printf(TEXT("플레이어 %d"), Entry.MemberId);
            for (const APlayerState* Base : GS->PlayerArray)
            {
                const auto* Player = Cast<AMWPlayerState>(Base);
                if (Player && Player->GetLobbyMemberId() == Entry.MemberId && !Player->GetPlayerName().IsEmpty()) { Name = Player->GetPlayerName(); break; }
            }
            FString Rank = FString::Printf(TEXT("%d위"), bFinal ? Entry.FinalRank : Entry.RoundRank);
            // 리타이어한 참가자는 라운드 결과에 완주 순위 대신 미완주 상태를 표시한다.
            if (!bFinal && Entry.RaceStatus == EMWRaceStatus::Retired) Rank = TEXT("리타이어");
            else if (!bFinal && !Entry.bRaceParticipant) Rank = TEXT("관전");
            Text += FString::Printf(TEXT("%s  %s  ·  +%d점  ·  누적 %d점%s\n"), *Rank, *Name,
                Entry.CheckpointScore + Entry.FinishScore, Entry.TotalScore, Entry.RaceStatus == EMWRaceStatus::Eliminated ? TEXT("  (탈락)") : TEXT(""));
        }
        if (!bFinal) Text += FString::Printf(TEXT("\n다음 진행까지 %.0f초"), FMath::CeilToDouble(GS->GetPhaseSecondsRemaining()));
        return FText::FromString(Text);
    }

    // 표시 단계·룰렛 시간·차량 닉네임 정보를 갱신한다. 서버 경기 단계를 자체 변경하지 않는다.
    virtual void Tick(const FGeometry& Geometry, double CurrentTime, float DeltaTime) override
    {
        const auto* PC = Controller.Get();
        const auto* GS = PC ? PC->GetWorld()->GetGameState<AMWGameplayGameState>() : nullptr;
        const auto* Vehicle = PC ? PC->GetPawn<AMWVehiclePawn>() : nullptr;
        UpdateRivalIndicators(Geometry, Controller.Get(), GS, DeltaTime);
        UpdateFinishDeadline(GS);
        const bool bItemPhase = PIEPreview.bItemSlot || (GS && GS->GetRoomPhase() == EMWRoomPhase::Racing);
        const bool bShowItemSlot = bItemPhase && Vehicle && Vehicle->GetItemComponent();
        // 각 패널의 바인딩만 검사한다. 안내판 한 개가 없어도 아이템 슬롯은 기존 동작을 유지한다.
        if (ItemSlot.IsValid())
        {
            ItemSlot->SetVisibility(bShowItemSlot ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
            if (bShowItemSlot)
            {
                const FVector2f ViewportSize(Geometry.GetLocalSize());
                const float CanvasScale = FMath::Min(ViewportSize.X / MWGameplayUI::DesignWidth,
                                                     ViewportSize.Y / MWGameplayUI::DesignHeight) *
                                          Geometry.GetAccumulatedLayoutTransform().GetScale();
                if (CanvasScale > UE_SMALL_NUMBER)
                {
                    // 화면이 작으면 슬롯을 최소 픽셀 크기까지 키우되 WBP의 기본 크기보다 작게 줄이지 않는다.
                    const float SlotSize = FMath::Clamp(ItemLayout.MinimumPixels / CanvasScale, ItemDesignSize,
                                                       FMath::Max(ItemDesignSize, MWGameplayUI::DesignHeight * ItemLayout.MaximumHeightFraction));
                    ItemSlot->SetWidthOverride(SlotSize);
                    ItemSlot->SetHeightOverride(SlotSize);
                }
            }
            UpdateItemSlot(bShowItemSlot ? Vehicle : nullptr, CurrentTime);
        }
        if (PIEPreview.IsEnabled() || !GS)
            return;

        const bool bHasRoom = GS->GetRoomSettings().MapThemeId.IsValid();
        const auto* GameplayPC = Cast<AMWGameplayPlayerController>(PC);
        const EMWRoomPhase Phase = GameplayPC ? GameplayPC->GetConstructionPresentationPhase() : GS->GetRoomPhase();
        const bool bCovered = PC->GetGameInstance()->GetSubsystem<UMWArrivalScreen>()->IsCovered();
        // 가림막 뒤에서 안내의 표시 시간이 소진되지 않도록 화면을 공개할 때부터 시간을 잰다.
        if (bCovered || !LastPhase.IsSet() || Phase != LastPhase.GetValue())
        {
            LastPhase = Phase;
            PhaseStarted = CurrentTime;
        }

        const bool bShowWaiting = bHasRoom && Phase == EMWRoomPhase::PreparingRace && !PC->GetPawn();
        if (WaitingBoard.IsValid())
        {
            WaitingBoard->SetVisibility(bShowWaiting && Roster ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
            if (bShowWaiting && Roster && CurrentTime >= NextRosterRefresh)
            {
                RefreshRoster(*GS);
                NextRosterRefresh = CurrentTime + .25;
            }
        }

        if (SelectSign.IsValid())
            SelectSign->SetVisibility(bHasRoom && Phase == EMWRoomPhase::PreparingConstruction &&
                                              CurrentTime - PhaseStarted < ConstructionPromptSeconds
                                          ? ESlateVisibility::HitTestInvisible
                                          : ESlateVisibility::Collapsed);
        if (BuildSign.IsValid())
            BuildSign->SetVisibility(bHasRoom && Phase == EMWRoomPhase::TrackPlacement &&
                                             CurrentTime - PhaseStarted < ConstructionPromptSeconds
                                         ? ESlateVisibility::HitTestInvisible
                                         : ESlateVisibility::Collapsed);
    }

    EMWWaitingBoardReadiness GetWaitingBoardReadiness() const
    {
        if (!WaitingBoard.IsValid() || !Roster) return EMWWaitingBoardReadiness::Unavailable;
        return WaitingBoard->IsVisible() && bRosterBuilt && !DisplayedCells.IsEmpty()
            ? EMWWaitingBoardReadiness::Ready : EMWWaitingBoardReadiness::Pending;
    }

    // 차량 이름과 방향 표식은 카메라 투영 결과를 동일한 HUD 좌표계로 변환한다.
    virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
                          FSlateWindowElementList& DrawElements, int32 LayerId, const FWidgetStyle& Style,
                          bool bParentEnabled) const override
    {
        const int32 TopLayer =
            SCompoundWidget::OnPaint(Args, Geometry, CullingRect, DrawElements, LayerId, Style, bParentEnabled);
        APlayerController* PC = Controller.Get();
        const auto* GS = PC ? PC->GetWorld()->GetGameState<AMWGameplayGameState>() : nullptr;
        if (PIEPreview.IsEnabled() || !GS || !PC->GetPawn() || !FSlateApplication::IsInitialized())
            return TopLayer;

        const EMWRoomPhase Phase = GS->GetRoomPhase();
        if (Phase != EMWRoomPhase::PreparingRace && Phase != EMWRoomPhase::Countdown &&
            Phase != EMWRoomPhase::Racing)
            return TopLayer;

        int32 ViewportWidth = 0;
        int32 ViewportHeight = 0;
        PC->GetViewportSize(ViewportWidth, ViewportHeight);
        if (ViewportWidth <= 0 || ViewportHeight <= 0)
            return TopLayer;
        const FVector2D PixelToOverlay = Geometry.GetLocalSize() / FVector2D(ViewportWidth, ViewportHeight);
        const auto FontMeasure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
        const FVector2D OverlaySize = Geometry.GetLocalSize();
        const double NameScale = FMath::Min(OverlaySize.X / MWGameplayUI::DesignWidth, OverlaySize.Y / MWGameplayUI::DesignHeight);
        FSlateFontInfo NameFont = Art.Font(FMath::Max(11.0, 30.0 * NameScale));
        NameFont.OutlineSettings.OutlineSize = FMath::Max(1, FMath::RoundToInt(3.0 * NameScale));
        NameFont.OutlineSettings.OutlineColor = FLinearColor(.035f, .025f, .02f);
        for (const APlayerState* State : GS->PlayerArray)
        {
            const auto* Vehicle = State ? State->GetPawn<AMWVehiclePawn>() : nullptr;
            if (!IsValid(Vehicle) || !Vehicle->GetRootComponent() || State->GetPlayerName().IsEmpty())
                continue;

            const FBoxSphereBounds& Bounds = Vehicle->GetRootComponent()->Bounds;
            // 차량 루트의 충돌 경계 위에 이름을 두고 화면 좌표로 투영해 카메라 거리 변화에 대응한다.
            const FVector NameAnchor = Bounds.Origin + FVector::UpVector * (Bounds.BoxExtent.Z + Bounds.SphereRadius * .12);
            FVector2D Position;
            const bool bProjected = PC->ProjectWorldLocationToScreen(NameAnchor, Position);
            const FText Name = FText::AsCultureInvariant(State->GetPlayerName().ToUpper());
            const FVector2D Size = FontMeasure->Measure(Name, NameFont);
            if (!bProjected || Position.X < 0 || Position.Y < 0 || Position.X > ViewportWidth || Position.Y > ViewportHeight)
                continue;

            Position = Position * PixelToOverlay - FVector2D(Size.X * .5, Size.Y * 1.25);
            FSlateDrawElement::MakeText(DrawElements, TopLayer + 1,
                                        Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Position)), Name,
                                        NameFont, ESlateDrawEffect::None, GetPlayerTint(State));
            if (!bLoggedNameplate)
            {
                UE_LOG(LogMWInGameUI, Verbose, TEXT("Rendered vehicle nameplate in %s"),
                       *GetNameSafe(PC->GetWorld()));
                bLoggedNameplate = true;
            }
        }
        return TopLayer + 1;
    }

private:
    static FBox2D ProjectDrivenVehicle(const APlayerController& PC, FVector2D PixelToOverlay)
    {
        FBox2D ScreenBounds(ForceInit);
        const AMWVehiclePawn* Vehicle = PC.GetPawn<AMWVehiclePawn>();
        if (!Vehicle || PC.GetViewTarget() != Vehicle) return ScreenBounds;

        FVector Origin, Extent;
        Vehicle->GetActorBounds(false, Origin, Extent);
        for (const double X : {-Extent.X, Extent.X})
        for (const double Y : {-Extent.Y, Extent.Y})
        for (const double Z : {-Extent.Z, Extent.Z})
        {
            FVector2D Pixels;
            if (PC.ProjectWorldLocationToScreen(Origin + FVector(X, Y, Z), Pixels))
            {
                ScreenBounds += Pixels * PixelToOverlay;
            }
        }
        return ScreenBounds;
    }

    void UpdateRivalIndicators(const FGeometry& Geometry, APlayerController* PC,
        const AMWGameplayGameState* GS, float DeltaTime)
    {
        UMWRemoteCursorOverlay* Indicators = RivalIndicators.Get();
        if (!Indicators) return;
        Indicators->BeginCursorFrame();

        int32 Width = 0, Height = 0;
        if (PC) PC->GetViewportSize(Width, Height);
        const FVector2D Size = Geometry.GetLocalSize();
        if (!PC || !GS || GS->GetRoomPhase() != EMWRoomPhase::Racing || Width <= 0 || Height <= 0 ||
            Size.GetMin() <= 0 || !RivalPointerClass)
        {
            Indicators->EndCursorFrame();
            return;
        }

        const auto* Settings = GetDefault<UMWGameplayHUDSubsystem>();
        const FVector2D PixelToOverlay = Size / FVector2D(Width, Height);
        const FBox2D DrivenVehicleBounds = ProjectDrivenVehicle(*PC, PixelToOverlay);
        const double MarkerSize = Size.GetMin() * FMath::Clamp(Settings->RivalIndicatorSize, .04f, .24f);
        const FVector2D Center = Size * .5;
        const FVector2D HalfSafe = Center * (1.0 - FMath::Clamp(Settings->RivalIndicatorInset, .01f, .25f) * 2.0)
            - FVector2D(MarkerSize * .5);
        FVector Eye;
        FRotator EyeRotation;
        PC->GetPlayerViewPoint(Eye, EyeRotation);
        TArray<FVector2D, TInlineAllocator<4>> UsedCenters;
        const int32 Epoch = GS->GetProgressRef().RoundEpoch;
        for (const APlayerState* Base : GS->PlayerArray)
        {
            const auto* Player = Cast<AMWPlayerState>(Base);
            const auto* Vehicle = Player ? Player->GetPawn<AMWVehiclePawn>() : nullptr;
            if (!Player || Player == PC->PlayerState || Player->IsInactive() || !IsValid(Vehicle) ||
                Vehicle == PC->GetViewTarget() || Player->GetRoundStateRef().RoundEpoch != Epoch ||
                Player->GetRoundStateRef().RaceStatus != EMWRaceStatus::Active)
            {
                continue;
            }

            FVector2D Pixels;
            const FVector Location = Vehicle->GetActorLocation();
            const bool bProjected = PC->ProjectWorldLocationToScreen(Location, Pixels);
            if (bProjected && Pixels.X >= 0 && Pixels.X <= Width && Pixels.Y >= 0 && Pixels.Y <= Height)
            {
                continue;
            }

            const FVector ViewSpace = EyeRotation.UnrotateVector(Location - Eye);
            FVector2D Direction = bProjected ? Pixels * PixelToOverlay - Center
                                             : FVector2D(ViewSpace.Y, -ViewSpace.Z);
            Direction = Direction.GetSafeNormal();
            if (Direction.IsNearlyZero()) Direction = FVector2D(0, 1);
            const double EdgeDistance = 1.0 / FMath::Max(FMath::Abs(Direction.X) / HalfSafe.X, FMath::Abs(Direction.Y) / HalfSafe.Y);
            FVector2D Position = Center + Direction * EdgeDistance;
            for (int32 Attempt = 0; Attempt < UsedCenters.Num(); ++Attempt)
            {
                if (!UsedCenters.ContainsByPredicate([&](FVector2D Other)
                    { return FVector2D::DistSquared(Other, Position) < FMath::Square(MarkerSize * .72); }))
                {
                    break;
                }
                Position -= Direction * MarkerSize * .72;
            }
            UsedCenters.Add(Position);

            const int32 Member = Player->GetLobbyMemberId();
            auto* Marker = Cast<UMWVehiclePlayerMarkerWidget>(Indicators->FindCursorVisual(Member));
            if (!Marker)
            {
                Marker = CreateWidget<UMWVehiclePlayerMarkerWidget>(PC, RivalPointerClass.Get());
                if (!Marker) continue;
                Marker->TakeWidget();
            }

            const FGameplayTag VehicleId = Player->GetVehicleAssetID();
            auto* Portrait = RivalPortraits.Find(VehicleId);
            if (!Portrait)
            {
                const auto& Thumbnails = GetDefault<UMWVehicleSelectionWidget>()->DefaultVehicleThumbnails;
                Portrait = &RivalPortraits.Emplace(VehicleId, Thumbnails.FindRef(VehicleId).LoadSynchronous());
            }
            Marker->SetRacePresentation(GetPlayerTint(Player), Portrait->Get(), Direction);
            const FMWCursorVisualLayout Layout{FVector2D(MWPointerDesignSize), FVector2D(MarkerSize), Marker->GetRacePivot()};
            // 실제 보간 위치로 겹침을 확인해 표식이 도착하기 전에 흐려지거나 먼저 되돌아오지 않게 한다.
            if (const auto Presented = Indicators->PresentCursor(Member, Epoch, Position, Marker, Layout, DeltaTime))
            {
                const FVector2D HalfMarker(MarkerSize * .5);
                const FBox2D MarkerBounds(*Presented - HalfMarker, *Presented + HalfMarker);
                const bool bCoversVehicle = DrivenVehicleBounds.bIsValid && DrivenVehicleBounds.Intersect(MarkerBounds);
                const float Opacity = bCoversVehicle ? FMath::Clamp(Settings->RivalIndicatorOccludedOpacity, 0.f, 1.f) : 1.f;
                Marker->SetRenderOpacity(FMath::FInterpTo(Marker->GetRenderOpacity(), Opacity, DeltaTime,
                    FMath::Max(1.f, Settings->RivalIndicatorFadeRate)));
            }
        }
        Indicators->EndCursorFrame();
    }
    // 크기 설정은 생성 시 한 번 검증한다. 잘못된 입력은 기존 배치로 복구해 NaN·역전된 Clamp를 막는다.
    void InitializeLayout(const UMWGameplayHUDSubsystem& Settings)
    {
        ItemLayout = Settings.ItemSlotLayout;
        BoardLayout = Settings.WaitingBoardLayout;
        const auto Positive = [](double Value) { return FMath::IsFinite(Value) && Value > 0.0; };
        const auto ValidMargin = [](const FMargin& Margin)
        {
            return FMath::IsFinite(Margin.Left) && FMath::IsFinite(Margin.Top) &&
                   FMath::IsFinite(Margin.Right) && FMath::IsFinite(Margin.Bottom);
        };
        if (!Positive(ItemLayout.MinimumPixels) || !Positive(ItemLayout.IconSize) ||
            !Positive(ItemLayout.MaximumHeightFraction) || ItemLayout.MaximumHeightFraction > 1.f)
            ItemLayout = FMWItemSlotLayout();
        bool bValidBoard = ValidMargin(BoardLayout.CellPadding);
        for (double Value : {double(BoardLayout.HeaderHeight), double(BoardLayout.RowHeight),
                             double(BoardLayout.HeaderFontSize), double(BoardLayout.RowFontSize),
                             BoardLayout.ColumnWidths.X, BoardLayout.ColumnWidths.Y,
                             BoardLayout.ColumnWidths.Z, BoardLayout.ColumnWidths.W})
            bValidBoard &= Positive(Value);
        if (!bValidBoard)
        {
            UE_LOG(LogMWInGameUI, Warning, TEXT("대기판 치수가 잘못되어 기존 기본 배치로 복구합니다."));
            BoardLayout = FMWWaitingBoardLayout();
        }
    }

    // 설정은 화면 생성 때 한 번 복사한다. 진행 중인 연출의 기준이 중간에 바뀌지 않게 한다.
    void InitializeItemTiming(const UMWGameplayHUDSubsystem& Settings)
    {
        RouletteSwitchTimes = Settings.ItemRouletteSwitchTimes;
        UseDurationSeconds = Settings.ItemUseDuration;
        double PreviousTime = 0.0;
        for (const double SwitchTime : RouletteSwitchTimes)
        {
            if (!FMath::IsFinite(SwitchTime) || SwitchTime <= PreviousTime)
            {
                UE_LOG(LogMWInGameUI, Warning,
                       TEXT("아이템 룰렛 시각은 유한한 양수·오름차순이어야 합니다. 룰렛 표시를 생략합니다."));
                RouletteSwitchTimes.Reset();
                break;
            }
            PreviousTime = SwitchTime;
        }
        if (!FMath::IsFinite(UseDurationSeconds) || UseDurationSeconds < 0.f)
        {
            UE_LOG(LogMWInGameUI, Warning,
                   TEXT("아이템 사용 표시 시간은 유한한 0 이상이어야 합니다. 슬롯을 즉시 비웁니다."));
            UseDurationSeconds = 0.f;
        }
    }

    // 실제 보유 값의 변경으로 획득 룰렛과 사용 축소·페이드를 시작한다.
    void UpdateItemSlot(const AMWVehiclePawn* Vehicle, double CurrentTime)
    {
        const EMWItemId CurrentItem = Vehicle ? HeldItem.Get(EMWItemId::None) : EMWItemId::None;
        if (!Vehicle || ItemSlotVehicle.Get() != Vehicle)
        {
            ItemSlotVehicle = Vehicle;
            DisplayedItem = TargetItem = CurrentItem;
            RouletteStep = INDEX_NONE;
            ItemTransitionStart.Reset();
            ItemIconScale = ItemIconOpacity = 1.f;
            return;
        }

        if (CurrentItem != TargetItem)
        {
            TargetItem = CurrentItem;
            ItemTransitionStart = CurrentTime;
            RouletteStep = INDEX_NONE;
            if (CurrentItem != EMWItemId::None)
            {
                DisplayedItem = CurrentItem;
                ItemIconScale = ItemIconOpacity = 1.f;
                if (RouletteBrushes.Num() < 2 || RouletteSwitchTimes.IsEmpty())
                {
                    ItemTransitionStart.Reset();
                    return;
                }
                UE_LOG(LogMWInGameUI, Verbose, TEXT("Item slot roulette started"));
            }
            else
            {
                // 룰렛 도중 바로 사용해도 실제 지급 아이템을 기준으로 사용 연출을 마무리한다.
                UE_LOG(LogMWInGameUI, Verbose, TEXT("Item slot use started"));
            }
        }

        if (!ItemTransitionStart.IsSet())
            return;

        const double Elapsed = CurrentTime - ItemTransitionStart.GetValue();
        if (TargetItem != EMWItemId::None)
        {
            UpdateItemRoulette(Elapsed);
            return;
        }

        const float Progress = UseDurationSeconds > 0.f
                                   ? FMath::Clamp(static_cast<float>(Elapsed / UseDurationSeconds), 0.f, 1.f)
                                   : 1.f;
        ItemIconScale = FMath::InterpEaseOut(1.f, .72f, Progress, 2.f);
        ItemIconOpacity = 1.f - Progress;
        if (Progress >= 1.f)
        {
            DisplayedItem = EMWItemId::None;
            ItemTransitionStart.Reset();
            UE_LOG(LogMWInGameUI, Verbose, TEXT("Item slot use finished"));
        }
    }

    // 시간 간격을 늘리며 표시 아이콘만 돌리고 실제 받은 아이템에 정지한다.
    void UpdateItemRoulette(double Elapsed)
    {
        int32 Step = 0;
        while (Step < RouletteSwitchTimes.Num() && Elapsed >= RouletteSwitchTimes[Step])
        {
            ++Step;
        }
        // 연출이 끝나면 가짜 후보 표시만 해제한다. 아이템 상태의 원본은 기존 아이템 컴포넌트다.
        if (Step == RouletteSwitchTimes.Num())
        {
            RouletteStep = INDEX_NONE;
            ItemTransitionStart.Reset();
            UE_LOG(LogMWInGameUI, Verbose, TEXT("Item slot roulette settled on %s"),
                   *UEnum::GetValueAsString(DisplayedItem));
        }
        else if (Step != RouletteStep)
        {
            RouletteStep = Step;
            UE_LOG(LogMWInGameUI, Verbose, TEXT("Item slot roulette card %d at %.0f ms"), Step + 1,
                   Elapsed * 1000.0);
        }
    }

    struct FHeldItemIcon
    {
        TStrongObjectPtr<UTexture2D> Texture;
        TStrongObjectPtr<UMaterialInstanceDynamic> Material;
        FSlateBrush Brush;
        FText Label;
        FVector2D Offset = FVector2D::ZeroVector;
    };

    void AddHeldItemIcon(EMWItemId ItemId, const FText& Label, const TSoftObjectPtr<UTexture2D>& Texture,
        const FVector2D& ContentCenter, UMaterialInterface* Material)
    {
        FHeldItemIcon& Icon = HeldIcons.Add(ItemId);
        Icon.Label = Label;
        Icon.Texture.Reset(Texture.LoadSynchronous());
        if (!Icon.Texture)
        {
            return;
        }
        const FVector2D TextureSize(Icon.Texture->GetSizeX(), Icon.Texture->GetSizeY());
        const FVector2D IconSize = TextureSize * (ItemLayout.IconSize / FMath::Max(1.0, TextureSize.GetMax()));
        Icon.Offset = (FVector2D(.5, .5) - ContentCenter) * IconSize;
        UObject* IconResource = Icon.Texture.Get();
        if (Material)
        {
            Icon.Material.Reset(UMaterialInstanceDynamic::Create(Material, GetTransientPackage()));
            if (Icon.Material)
            {
                Icon.Material->SetTextureParameterValue(TEXT("ItemIcon"), Icon.Texture.Get());
                IconResource = Icon.Material.Get();
            }
        }
        Icon.Brush = FSlateImageBrush(IconResource, IconSize);
    }

    FText GetItemSlotLabel() const
    {
        if (const FHeldItemIcon* Icon = HeldIcons.Find(DisplayedItem); Icon && !Icon->Label.IsEmpty())
        {
            return Icon->Label;
        }
        return DisplayedItem == EMWItemId::None ? FText::GetEmpty()
            : StaticEnum<EMWItemId>()->GetDisplayNameTextByValue(static_cast<int64>(DisplayedItem));
    }

    const FSlateBrush* GetItemSlotBrush() const
    {
        if (RouletteStep != INDEX_NONE)
        {
            return &RouletteBrushes[RouletteStep % RouletteBrushes.Num()];
        }
        const FHeldItemIcon* Icon = HeldIcons.Find(DisplayedItem);
        return Icon && Icon->Texture ? &Icon->Brush : nullptr;
    }

    // 공통 글꼴과 색으로 대기판 셀을 추가해 참가자 열 배치를 일치시킨다.
    void AddRosterCell(int32 Column, int32 Row, const FText& Text, FLinearColor Tint)
    {
        Roster->AddSlot(Column, Row)
            .Padding(BoardLayout.CellPadding)[SNew(SBox)
                               .WidthOverride(BoardLayout.ColumnWidths[Column])
                               .HeightOverride(Row == 0 ? BoardLayout.HeaderHeight : BoardLayout.RowHeight)
                                   [SNew(SScaleBox)
                                        .Stretch(EStretch::ScaleToFit)
                                        .StretchDirection(EStretchDirection::DownOnly)
                                        .HAlign(HAlign_Left)
                                        .VAlign(VAlign_Center)[SNew(STextBlock)
                                                                   .Text(Text)
                                                                   .ColorAndOpacity(Tint)
                                                                   .Font(Art.Font(Row == 0 ? BoardLayout.HeaderFontSize : BoardLayout.RowFontSize))]]];
    }

    // 기존 GameState의 참가자와 선택 차량·대기 상태를 대기판에 반영한다.
    void RefreshRoster(const AMWGameplayGameState& GS)
    {
        TArray<const AMWPlayerState*> Players;
        for (const APlayerState* State : GS.PlayerArray)
        {
            if (const auto* Player = Cast<AMWPlayerState>(State);
                Player && !Player->IsInactive() && Player->GetLobbyMemberId() > 0)
            {
                Players.Add(Player);
            }
        }
        Players.Sort(
            [](const AMWPlayerState& A, const AMWPlayerState& B)
            {
                return A.GetLobbyMemberId() < B.GetLobbyMemberId();
            });

        TArray<FText> Cells;
        TArray<FLinearColor> VehicleTints;
        for (const AMWPlayerState* Player : Players)
        {
            const auto* Vehicle =
                UMWAssetManager::Get().FindLoadedAsset<UMWVehicleDefinitionData>(Player->GetVehicleAssetID());
            Cells.Add(FText::AsNumber(VehicleTints.Num() + 1));
            Cells.Add(Player->GetPlayerName().IsEmpty() ? NSLOCTEXT("MWGameplayUI", "UnnamedPlayer", "플레이어")
                                                        : FText::AsCultureInvariant(Player->GetPlayerName()));
            Cells.Add(Vehicle ? Vehicle->GetDisplayName() : FText::GetEmpty());
            Cells.Add(Player->GetPawn() ? NSLOCTEXT("MWGameplayUI", "RaceReady", "준비 완료")
                                        : NSLOCTEXT("MWGameplayUI", "RaceWaiting", "기다리는 중"));
            VehicleTints.Add(GetPlayerTint(Player));
        }
        if (bRosterBuilt && Cells.Num() == DisplayedCells.Num() && VehicleTints == DisplayedVehicleTints)
        {
            bool bChanged = false;
            for (int32 Index = 0; Index < Cells.Num() && !bChanged; ++Index)
                bChanged = !Cells[Index].EqualTo(DisplayedCells[Index]);
            if (!bChanged)
                return;
        }

        bRosterBuilt = true;
        DisplayedCells = MoveTemp(Cells);
        DisplayedVehicleTints = MoveTemp(VehicleTints);
        Roster->ClearChildren();
        AddRosterCell(0, 0, NSLOCTEXT("MWGameplayUI", "GridColumn", "위치"), FLinearColor::White);
        AddRosterCell(1, 0, NSLOCTEXT("MWGameplayUI", "DriverColumn", "드라이버"), FLinearColor::White);
        AddRosterCell(2, 0, NSLOCTEXT("MWGameplayUI", "VehicleColumn", "차량"), FLinearColor::White);
        AddRosterCell(3, 0, NSLOCTEXT("MWGameplayUI", "StatusColumn", "상태"), FLinearColor::White);
        constexpr int32 Columns = 4;
        for (int32 Index = 0; Index < DisplayedCells.Num(); ++Index)
        {
            const int32 Column = Index % Columns;
            const int32 Row = Index / Columns;
            AddRosterCell(Column, Row + 1, DisplayedCells[Index],
                          Column == 2 ? DisplayedVehicleTints[Row] : FLinearColor::White);
        }
    }

    // 기존 참가자 식별 기준과 팔레트에서 닉네임·커서 표시 색을 얻는다.
    FLinearColor GetPlayerTint(const APlayerState* State) const
    {
        const auto* Player = Cast<AMWPlayerState>(State);
        return Player ? GetDefault<UMWParticipantPalette>()->GetColorForMember(Player->GetLobbyMemberId())
                      : FLinearColor::White;
    }

    FMWItemSlotLayout ItemLayout;
    FMWWaitingBoardLayout BoardLayout;
    TWeakObjectPtr<APlayerController> Controller;
    TWeakObjectPtr<UMWRemoteCursorOverlay> RivalIndicators;
    TStrongObjectPtr<UClass> RivalPointerClass;
    TMap<FGameplayTag, TStrongObjectPtr<UTexture2D>> RivalPortraits;
    TWeakObjectPtr<UWidget> WaitingBoard;
    TSharedPtr<SGridPanel> Roster;
    TWeakObjectPtr<UWidget> SelectSign;
    TWeakObjectPtr<UWidget> BuildSign;
    TWeakObjectPtr<USizeBox> ItemSlot;
    TWeakObjectPtr<UMWGameplaySignWidget> FinishDeadlineSign;
    FText FinishDeadlinePattern;
    int64 DisplayedDeadlineSeconds = INDEX_NONE;
    float ItemDesignSize = 0.f;
    TAttribute<EMWItemId> HeldItem;
    TAttribute<bool> MatchResultsActive;
    TWeakObjectPtr<const AMWVehiclePawn> ItemSlotVehicle;
    EMWItemId DisplayedItem = EMWItemId::None;
    EMWItemId TargetItem = EMWItemId::None;
    TOptional<double> ItemTransitionStart;
    TArray<double> RouletteSwitchTimes;
    float UseDurationSeconds = 0.f;
    float ItemIconScale = 1.f;
    float ItemIconOpacity = 1.f;
    int32 RouletteStep = INDEX_NONE;
    TArray<TStrongObjectPtr<UTexture2D>> RouletteTextures;
    TArray<FSlateBrush> RouletteBrushes;
    TMap<EMWItemId, FHeldItemIcon> HeldIcons;
    TArray<FText> DisplayedCells;
    TArray<FLinearColor> DisplayedVehicleTints;
    FMWGameplayUIArt Art;
    TOptional<EMWRoomPhase> LastPhase;
    double PhaseStarted = 0.0;
    float ConstructionPromptSeconds = 0.f;
    double NextRosterRefresh = 0.0;
    bool bRosterBuilt = false;
    FMWPIEHUDPreview PIEPreview;
    mutable bool bLoggedNameplate = false;
};

// 일반 게임과 PIE 월드만 대상으로 해 에디터 미리보기에서 런타임 기능이 켜지지 않게 한다.
bool UMWGameplayHUDSubsystem::DoesSupportWorldType(EWorldType::Type Type) const
{
    return Type == EWorldType::Game || Type == EWorldType::PIE;
}

EMWWaitingBoardReadiness UMWGameplayHUDSubsystem::GetWaitingBoardReadiness(const APlayerController& PC) const
{
    // 아직 HUD를 만들지 않은 상태와 필수 대기판 부품이 없는 상태를 구분한다.
    if (!Overlay || ItemController.Get() != &PC || RoomPhase != EMWRoomPhase::PreparingRace)
        return EMWWaitingBoardReadiness::Pending;
    return StaticCastSharedPtr<SMWGameplayHUD>(Overlay)->GetWaitingBoardReadiness();
}

void UMWGameplayHUDSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    if (InWorld.WorldType == EWorldType::PIE)
    {
        // PIE 인스턴스 번호를 제거한 패키지 이름만 비교하므로 맵을 다시 로드하지 않는다.
        const FName PackageName(*UWorld::RemovePIEPrefix(InWorld.GetOutermost()->GetName()));
        const auto MatchesWorld = [PackageName](const TSoftObjectPtr<UWorld>& Map)
        {
            return Map.ToSoftObjectPath().GetLongPackageFName() == PackageName;
        };
        PIEPreview.bSpeedometer = PIESpeedometerMaps.ContainsByPredicate(MatchesWorld);
        PIEPreview.bItemSlot = PIEItemSlotMaps.ContainsByPredicate(MatchesWorld);
    }
}

// 초기 연결 또는 GameState 교체가 필요할 때만 연결용 틱을 허용한다.
bool UMWGameplayHUDSubsystem::IsTickable() const
{
    const UWorld* World = GetWorld();
    if (!World || World->GetNetMode() == NM_DedicatedServer)
    {
        return false;
    }

    const AMWGameplayGameState* GameState = World->GetGameState<AMWGameplayGameState>();
    GameState = IsValid(GameState) ? GameState : nullptr;
    const bool bNeedsStateBinding = ObservedGameState.Get() != GameState || (!GameState && RoomPhase.IsSet());

    // 오버레이 생성 전이라도 원본 상태가 사라졌으면 이전 구독과 캐시를 정리한다.
    const bool bCanAttach = GameState || PIEPreview.IsEnabled();
    return bNeedsStateBinding || (!Overlay && bCanAttach);
}

// 로컬 Controller와 Viewport가 준비됐을 때 기존 HUD 오버레이를 한 번 연결한다.
void UMWGameplayHUDSubsystem::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    UWorld* World = GetWorld();
    if (!World)
    {
        return;
    }

    RefreshGameStateBinding();
    if (Overlay || (!ObservedGameState.IsValid() && !PIEPreview.IsEnabled()))
    {
        return;
    }

    auto* GameInstance = World->GetGameInstance();
    auto* PC =
        GameInstance ? Cast<AMWGameplayPlayerController>(GameInstance->GetFirstLocalPlayerController(World)) : nullptr;
    auto* GameViewport = GameInstance ? GameInstance->GetGameViewportClient() : nullptr;
    if (!GameViewport || !PC || PC->GetWorld() != World || !PC->GetLocalPlayer() || !PC->HasActorBegunPlay())
        return;

    ItemController = PC;
    PC->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::HandlePossessedPawnChanged);
    HandlePossessedPawnChanged(nullptr, PC->GetPawn());

    // WBP는 월드당 한 번 만들고 UObject 참조를 유지해 Slate 표시 중 수집되지 않게 한다.
    const auto* Settings = GetDefault<UMWGameplayHUDSubsystem>();
    UClass* WidgetClass = Settings->RaceHUDWidgetClass.LoadSynchronous();
    RaceHUDWidget = WidgetClass ? CreateWidget<UMWRaceHUDWidget>(PC, WidgetClass) : nullptr;
    RivalIndicators = CreateWidget<UMWRemoteCursorOverlay>(PC, UMWRemoteCursorOverlay::StaticClass());
    if (!RaceHUDWidget)
    {
        UE_LOG(LogMWInGameUI, Error, TEXT("경기 HUD WBP를 만들 수 없습니다. RaceHUDWidgetClass 설정을 확인하세요."));
    }

    const TWeakObjectPtr<UMWGameplayHUDSubsystem> WeakThis(this);
    UClass* PanelsClass = Settings->MatchPanelsClass.LoadSynchronous();
    MatchPanels = PanelsClass ? CreateWidget<UUserWidget>(PC, PanelsClass) : nullptr;
    if (!MatchPanels)
        UE_LOG(LogMWInGameUI, Error, TEXT("경기 화면 WBP를 로드할 수 없습니다. MatchPanelsClass=%s"),
            *Settings->MatchPanelsClass.ToSoftObjectPath().ToString());
    Overlay = SNew(SMWGameplayHUD).Panels(MatchPanels)
                  .Controller(PC)
                  .Visibility(EVisibility::HitTestInvisible)
                  .PIEPreview(PIEPreview)
                  .MatchResultsActive_Lambda([WeakThis]
                  {
                      const auto* HUD = WeakThis.Get();
                      return HUD && IsValid(HUD->MatchResultsWidget);
                  })
                  .RaceHUD(RaceHUDWidget ? RaceHUDWidget->TakeWidget() : SNullWidget::NullWidget)
                  .RivalIndicators(RivalIndicators)
                  .HeldItem_Lambda(
                      [WeakThis]
                      {
                          const UMWGameplayHUDSubsystem* HUD = WeakThis.Get();
                          return HUD ? HUD->HeldItem : EMWItemId::None;
                      });
    Viewport = GameViewport;
    GameViewport->AddViewportWidgetContent(Overlay.ToSharedRef(), 20);
    RefreshMatchResults();
    UE_LOG(LogMWInGameUI, Verbose, TEXT("Attached gameplay HUD in %s to %s"), *GetNameSafe(World), *GetNameSafe(PC));
}

// 초기 조회와 이벤트 구독을 같은 곳에서 처리해 HUD 생성 전에 바뀐 단계도 놓치지 않는다.
void UMWGameplayHUDSubsystem::RefreshGameStateBinding()
{
    AMWGameplayGameState* GameState = GetWorld()->GetGameState<AMWGameplayGameState>();
    GameState = IsValid(GameState) ? GameState : nullptr;
    if (ObservedGameState.Get() == GameState)
    {
        if (!GameState)
        {
            RoomPhase.Reset();
        }
        return;
    }

    if (AMWGameplayGameState* Previous = ObservedGameState.Get())
    {
        Previous->OnGameplayStateChanged.RemoveDynamic(this, &ThisClass::HandleGameplayStateChanged);
    }

    RemoveMatchResults();
    ReleaseMatchResultsPreload();
    ObservedGameState = GameState;
    if (GameState)
    {
        GameState->OnGameplayStateChanged.AddUniqueDynamic(this, &ThisClass::HandleGameplayStateChanged);
    }

    HandleGameplayStateChanged();
}

void UMWGameplayHUDSubsystem::HandleGameplayStateChanged()
{
    const AMWGameplayGameState* GameState = ObservedGameState.Get();
    if (!GameState || GameState->GetWorld() != GetWorld())
    {
        RemoveMatchResults();
        RoomPhase.Reset();
        return;
    }

    RoomPhase = GameState->GetRoomPhase();
    if (RoomPhase == EMWRoomPhase::Countdown || RoomPhase == EMWRoomPhase::Racing)
    {
        PrefetchMatchResults(*GameState);
    }
    UE_LOG(LogMWInGameUI, Verbose, TEXT("[MWRaceHUD] 경기 단계 갱신. World=%s Phase=%s"),
           *GetNameSafe(GetWorld()), *UEnum::GetValueAsString(RoomPhase.GetValue()));
    RefreshMatchResults();
}

// 이 기능의 틱 비용을 엔진 통계에서 구분할 수 있도록 식별자를 반환한다.
TStatId UMWGameplayHUDSubsystem::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UMWGameplayHUDSubsystem, STATGROUP_Tickables);
}

// 월드가 닫힐 때 실제 Viewport 오버레이와 아이템 구독을 먼저 제거한다.
void UMWGameplayHUDSubsystem::OnWorldEndPlay(UWorld& World)
{
    RemoveOverlay();
    Super::OnWorldEndPlay(World);
}

// 월드 종료 경로가 달라도 같은 오버레이·구독 정리를 수행한다.
void UMWGameplayHUDSubsystem::Deinitialize()
{
    RemoveOverlay();
    Super::Deinitialize();
}

// 이전 아이템 구독을 먼저 끊고 새 소유 Pawn의 현재 값과 이벤트를 함께 연결한다.
void UMWGameplayHUDSubsystem::HandlePossessedPawnChanged(APawn*, APawn* NewPawn)
{
    if (UMWItemComponent* OldItems = ObservedItems.Get())
    {
        OldItems->OnHeldItemChanged.RemoveDynamic(this, &ThisClass::HandleHeldItemChanged);
    }

    const auto* Vehicle = Cast<AMWVehiclePawn>(NewPawn);
    UMWItemComponent* Items = Vehicle ? Vehicle->GetItemComponent() : nullptr;
    ObservedItems = Items;
    if (Items)
    {
        Items->OnHeldItemChanged.AddUniqueDynamic(this, &ThisClass::HandleHeldItemChanged);
    }
    HandleHeldItemChanged(Items ? Items->GetCurrentItemId() : EMWItemId::None);
}

// 실제 받은 보유 아이템만 표시 모델에 반영한다. 룰렛이 지급 결과를 다시 정하지 않는다.
void UMWGameplayHUDSubsystem::HandleHeldItemChanged(EMWItemId ItemId)
{
    if (HeldItem != ItemId)
    {
        HeldItem = ItemId;
        UE_LOG(LogMWInGameUI, Verbose, TEXT("Item HUD state: %s"), *UEnum::GetValueAsString(HeldItem));
    }
}

bool UMWGameplayHUDSubsystem::RestoreMatchResultsInput(APlayerController& Controller)
{
    return MatchResultsWidget && MatchResultsWidget->RestoreInput(Controller);
}

void UMWGameplayHUDSubsystem::PrefetchMatchResults(const AMWGameplayGameState& State)
{
    const auto& WidgetClass = GetDefault<UMWGameplayHUDSubsystem>()->MatchResultsWidgetClass;
    if (MatchResultsPreload || PIEPreview.IsEnabled() || WidgetClass.IsNull())
    {
        return;
    }

    // 이번 경기 참가자의 결과판과 차량 썸네일을 첫 집계 전에 준비한다.
    TArray<FSoftObjectPath> Paths{WidgetClass.ToSoftObjectPath()};
    const auto& Thumbnails = GetDefault<UMWVehicleSelectionWidget>()->DefaultVehicleThumbnails;
    for (const APlayerState* Base : State.PlayerArray)
    {
        if (const auto* Player = Cast<AMWPlayerState>(Base))
        {
            const auto* Thumbnail = Thumbnails.Find(Player->GetVehicleAssetID());
            if (Thumbnail && !Thumbnail->IsNull()) Paths.AddUnique(Thumbnail->ToSoftObjectPath());
        }
    }

    MatchResultsPreload = UMWAssetManager::GetStreamableManager().RequestAsyncLoad(Paths,
        FStreamableDelegate::CreateUObject(this, &ThisClass::RefreshMatchResults));
}

void UMWGameplayHUDSubsystem::ReleaseMatchResultsPreload()
{
    if (MatchResultsPreload && MatchResultsPreload->IsLoadingInProgress())
    {
        MatchResultsPreload->CancelHandle();
    }
    MatchResultsPreload.Reset();
}

void UMWGameplayHUDSubsystem::RefreshMatchResults()
{
    const auto* State = ObservedGameState.Get();
    if (!State || (State->GetRoomPhase() != EMWRoomPhase::RoundResults && State->GetRoomPhase() != EMWRoomPhase::MatchResults))
    {
        RemoveMatchResults();
        return;
    }

    APlayerController* Controller = ItemController.Get();
    const auto& Progress = State->GetProgressRef();
    // 같은 라운드에서 집계를 끝까지 본 창은 최종 결과에서 합산을 반복하지 않는다.
    const bool bRoundTallySeen = Progress.Phase == EMWRoomPhase::MatchResults
        && AttemptedResultPhase == EMWRoomPhase::RoundResults && AttemptedMatchResultsEpoch == Progress.ResultsEpoch
        && MatchResultsWidget && MatchResultsWidget->HasPresentedRoundTally();
    if (AttemptedResultPhase.IsSet() && AttemptedResultPhase != Progress.Phase)
    {
        RemoveMatchResults();
    }
    if (PIEPreview.IsEnabled() || !Controller || Progress.Results.IsEmpty()
        || Progress.ResultsEpoch != Progress.RoundEpoch || AttemptedMatchResultsEpoch == Progress.ResultsEpoch
        || (MatchResultsPreload && MatchResultsPreload->IsLoadingInProgress()))
    {
        return;
    }

    // 동일 결과가 재복제돼도 화면 전환과 로컬 포커스를 다시 시작하지 않는다.
    AttemptedResultPhase = Progress.Phase;
    AttemptedMatchResultsEpoch = Progress.ResultsEpoch;
    UClass* WidgetClass = GetDefault<UMWGameplayHUDSubsystem>()->MatchResultsWidgetClass.LoadSynchronous();
    auto* Widget = WidgetClass ? CreateWidget<UMWMatchResultsWidget>(Controller, WidgetClass) : nullptr;
    if (Widget && Widget->Present(*State, !bRoundTallySeen))
    {
        MatchResultsWidget = Widget;
    }
    else if (!bRetriedMatchResults && GetWorld())
    {
        // 로드 완료 뒤 바인딩이 준비되는 프레임만 한 번 더 기다리고, 계속 실패하면 기본 요약을 유지한다.
        bRetriedMatchResults = true;
        MatchResultsRetryTimer = GetWorld()->GetTimerManager().SetTimerForNextTick(
            FTimerDelegate::CreateWeakLambda(this, [this]
            {
                MatchResultsRetryTimer.Invalidate();
                AttemptedMatchResultsEpoch = INDEX_NONE;
                RefreshMatchResults();
            }));
    }
    else
    {
        UE_LOG(LogMWInGameUI, Warning, TEXT("경기 결과 WBP를 표시하지 못해 기존 결과 요약을 유지합니다."));
    }
}

void UMWGameplayHUDSubsystem::RemoveMatchResults()
{
    if (UWorld* World = GetWorld(); World && MatchResultsRetryTimer.IsValid())
    {
        World->GetTimerManager().ClearTimer(MatchResultsRetryTimer);
    }
    bRetriedMatchResults = false;
    AttemptedMatchResultsEpoch = INDEX_NONE;
    AttemptedResultPhase.Reset();
    if (MatchResultsWidget)
    {
        auto* Widget = MatchResultsWidget.Get();
        MatchResultsWidget = nullptr;
        Widget->Dismiss();
    }
}

// 실제 구독했던 Controller·ItemComponent와 Viewport에서 연결을 해제한다.
void UMWGameplayHUDSubsystem::RemoveOverlay()
{
    RemoveMatchResults();
    ReleaseMatchResultsPreload();
    if (AMWGameplayGameState* GameState = ObservedGameState.Get())
    {
        GameState->OnGameplayStateChanged.RemoveDynamic(this, &ThisClass::HandleGameplayStateChanged);
    }
    ObservedGameState.Reset();
    RoomPhase.Reset();

    if (APlayerController* PC = ItemController.Get())
    {
        PC->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePossessedPawnChanged);
    }
    ItemController.Reset();
    HandlePossessedPawnChanged(nullptr, nullptr);
    if (Overlay && Viewport.IsValid())
        Viewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
    // Slate 속성은 HUD 모델을 참조하므로 UMG 호스트가 보관하는 콘텐츠를 먼저 분리한다.
    if (MatchPanels)
    {
        for (FName Name : {FName(TEXT("RosterHost")), FName(TEXT("ItemIconHost"))})
            if (auto* Host = Cast<UNativeWidgetHost>(MatchPanels->GetWidgetFromName(Name))) Host->SetContent(SNullWidget::NullWidget);
    }
    MatchPanels = nullptr;
    Overlay.Reset();
    RaceHUDWidget = nullptr;
    RivalIndicators = nullptr;
    Viewport.Reset();
}
