#include "UI/Gameplay/MWRaceHUDWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "GameFramework/PawnMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Gameplay/Construction/MWTrackConstructionComponent.h"
#include "Gameplay/Construction/MWTrackSnap.h"
#include "Gameplay/Vehicle/MWVehiclePawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "System/GameState/MWGameplayGameState.h"
#include "System/MWPlayerState.h"
#include "UI/Gameplay/MWGameplayHUDSubsystem.h"
#include "UI/Gameplay/MWGameplaySignWidget.h"

void UMWRaceHUDWidget::NativePreConstruct()
{
    Super::NativePreConstruct();

    // 상한을 바꾸면 Designer 미리보기의 눈금 숫자도 함께 바뀐다.
    TArray<UTextBlock*> Labels;
    if (Panel_Ticks)
    {
        for (UWidget* Child : Panel_Ticks->GetAllChildren())
        {
            if (UTextBlock* Label = Cast<UTextBlock>(Child))
            {
                Labels.Add(Label);
            }
        }
    }

    for (int32 Index = 0; Index < Labels.Num(); ++Index)
    {
        const float Fraction = Labels.Num() > 1 ? static_cast<float>(Index) / (Labels.Num() - 1) : 0.f;
        Labels[Index]->SetText(FText::AsNumber(FMath::RoundToInt(MaxSpeedKmh * Fraction)));
    }

    if (IsDesignTime() && Image_Needle)
    {
        Image_Needle->SetRenderTransformAngle(NeedleStartAngle);
    }
}

void UMWRaceHUDWidget::NativeConstruct()
{
    Super::NativeConstruct();

    ObservedVehicle.Reset();
    DisplayedPhase.Reset();
    DisplayedSpeedKmh = INDEX_NONE;
    LiveRank = 0;
    DisplayedRank = 0;
    DisplayedRatio = -1.f;
    NextSpeedSampleTime = 0.0;
    TargetSpeedKmh = 0.f;
    NeedleSpeedKmh = 0.f;
    Panel_Speed->SetVisibility(ESlateVisibility::Collapsed);
    Panel_Phase->SetVisibility(ESlateVisibility::Collapsed);
    if (StartWaitSign)
    {
        StartWaitSign->SetVisibility(ESlateVisibility::Collapsed);
    }
    DialMaterial = Image_Dial ? Image_Dial->GetDynamicMaterial() : nullptr;
    AddLiveRankSign();
}

void UMWRaceHUDWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
    Super::NativeTick(Geometry, DeltaTime);

    const APlayerController* PC = GetOwningPlayer();
    const UWorld* World = GetWorld();
    const auto* HUD = World ? World->GetSubsystem<UMWGameplayHUDSubsystem>() : nullptr;
    const TOptional<EMWRoomPhase> Phase = HUD ? HUD->GetObservedRoomPhase() : TOptional<EMWRoomPhase>();
    const AMWVehiclePawn* Vehicle = IsValid(PC) ? PC->GetPawn<AMWVehiclePawn>() : nullptr;
    const FMWPIEHUDPreview Preview = HUD ? HUD->GetPIEPreview() : FMWPIEHUDPreview{};
    const bool bDriving = Preview.bSpeedometer || (Phase.IsSet() && Phase.GetValue() == EMWRoomPhase::Racing);
    const bool bShowSpeed = bDriving && IsValid(PC) && PC->IsLocalController() && IsValid(Vehicle);

    Panel_Speed->SetVisibility(bShowSpeed ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    // 개발 맵에서는 아이템 슬롯만 미리 보는 경우에도 실제 경기 단계 배지를 숨긴다.
    UpdatePhase(Preview.IsEnabled() ? TOptional<EMWRoomPhase>() : Phase);
    SampleSpeed(bShowSpeed ? Vehicle : nullptr, World ? World->GetTimeSeconds() : 0.0);
    if (LiveRankSign)
    {
        LiveRankSign->SetVisibility(bShowSpeed && LiveRank > 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
        if (LiveRank > 0 && LiveRank != DisplayedRank)
        {
            DisplayedRank = LiveRank;
            // 경기 표지는 언어 설정에 관계없이 영문 서수를 사용한다. 11~13은 끝자리와 무관하게 th다.
            const TCHAR* Suffix = TEXT("th");
            if (LiveRank % 100 < 11 || LiveRank % 100 > 13)
            {
                switch (LiveRank % 10)
                {
                case 1: Suffix = TEXT("st"); break;
                case 2: Suffix = TEXT("nd"); break;
                case 3: Suffix = TEXT("rd"); break;
                default: break;
                }
            }
            LiveRankSign->SetLabel(FText::AsCultureInvariant(FString::Printf(TEXT("%d%s"), LiveRank, Suffix)));
        }
    }

    if (!bShowSpeed)
    {
        return;
    }

    // 바늘만 보간한다. 원본 속도나 조향·서버 보정 값을 수정하지 않는다.
    NeedleSpeedKmh = FMath::FInterpTo(NeedleSpeedKmh, TargetSpeedKmh, DeltaTime, FMath::Max(1.f, NeedleResponse));
    const float Ratio = FMath::Clamp(NeedleSpeedKmh / FMath::Max(1.f, MaxSpeedKmh), 0.f, 1.f);
    if (!FMath::IsNearlyEqual(DisplayedRatio, Ratio, .0001f))
    {
        DisplayedRatio = Ratio;
        Image_Needle->SetRenderTransformAngle(FMath::Lerp(NeedleStartAngle, NeedleEndAngle, Ratio));
        if (DialMaterial)
        {
            DialMaterial->SetScalarParameterValue(SpeedRatioParameter, Ratio);
        }
    }
}

void UMWRaceHUDWidget::SampleSpeed(const AMWVehiclePawn* Vehicle, double CurrentTime)
{
    if (ObservedVehicle.Get() != Vehicle)
    {
        ObservedVehicle = Vehicle;
        DisplayedSpeedKmh = INDEX_NONE;
        LiveRank = 0;
        NextSpeedSampleTime = 0.0;
        TargetSpeedKmh = 0.f;
        NeedleSpeedKmh = 0.f;
        DisplayedRatio = -1.f;
    }

    if (!Vehicle || CurrentTime < NextSpeedSampleTime)
    {
        return;
    }

    NextSpeedSampleTime = CurrentTime + .1;
    if (const AMWGameplayGameState* State = Vehicle->GetWorld()->GetGameState<AMWGameplayGameState>())
    {
        SampleLiveRank(*State);
    }
    const UPawnMovementComponent* Movement = Vehicle->GetMovementComponent();
    if (!Movement)
    {
        Panel_Speed->SetVisibility(ESlateVisibility::Collapsed);
        return;
    }

    // 기존 HUD의 측정식을 유지한다. 횡방향 속도 처리 방식은 이번 분석에서 변경하지 않는다.
    const double SpeedKmh = Movement->Velocity.Size2D() * .036;
    TargetSpeedKmh = FMath::IsFinite(SpeedKmh) ? static_cast<float>(SpeedKmh) : 0.f;
    const int32 RoundedSpeed = FMath::RoundToInt(TargetSpeedKmh);
    if (DisplayedSpeedKmh != RoundedSpeed)
    {
        DisplayedSpeedKmh = RoundedSpeed;
        Text_Speed->SetText(FText::AsNumber(RoundedSpeed));
    }
}

void UMWRaceHUDWidget::AddLiveRankSign()
{
    auto* Canvas = Cast<UCanvasPanel>(Panel_Speed->GetParent());
    const auto* SpeedSlot = Cast<UCanvasPanelSlot>(Panel_Speed->Slot);
    if (LiveRankSign || !Canvas || !SpeedSlot) return;

    LiveRankSign = WidgetTree->ConstructWidget<UMWGameplaySignWidget>(UMWGameplaySignWidget::StaticClass(), TEXT("LiveRankSign"));
    LiveRankSign->FontSize = Text_Speed->GetFont().Size;
    LiveRankSign->SetVisibility(ESlateVisibility::Collapsed);
    UCanvasPanelSlot* RankSlot = Canvas->AddChildToCanvas(LiveRankSign);
    RankSlot->SetAnchors(SpeedSlot->GetAnchors());
    RankSlot->SetAlignment(FVector2D(.5, 1.0));
    const double SignSize = SpeedSlot->GetSize().GetMin() / 3.0;
    RankSlot->SetSize(FVector2D(SignSize));
    RankSlot->SetZOrder(SpeedSlot->GetZOrder() + 1);
    // 계기판 WBP 슬롯의 기준점과 크기를 사용한다. PIE에서 자식 캐시 기하가 비어도 같은 위치에 붙는다.
    const FVector2D Top = SpeedSlot->GetPosition()
        + (FVector2D(.5, 0.0) - SpeedSlot->GetAlignment()) * SpeedSlot->GetSize();
    RankSlot->SetPosition(Top - FVector2D(0.0, LiveRankSign->FontSize * .25));
}

void UMWRaceHUDWidget::SampleLiveRank(const AMWGameplayGameState& State)
{
    const APlayerController* Controller = GetOwningPlayer();
    const AMWPlayerState* Local = Controller ? Controller->GetPlayerState<AMWPlayerState>() : nullptr;
    const auto* Construction = State.GetConstructionComponent();
    const FMWGameplayProgress& Progress = State.GetProgressRef();
    LiveRank = 0;
    if (!Local || !Construction || Local->GetRoundStateRef().RoundEpoch != Progress.RoundEpoch ||
        Local->GetRoundStateRef().RaceStatus != EMWRaceStatus::Active)
    {
        return;
    }

    const FMWTrackPlacementSession& Course = Construction->GetPlacementSession();
    if (Course.SessionId != Progress.CourseSessionId || Course.CourseRevision != Progress.CourseRevision ||
        Course.PlacedTracks.IsEmpty())
    {
        return;
    }

    // 체크포인트 구간 안에서 연결 포트에 투영한다. 교차하거나 겹친 다른 층의 조각으로 순위가 건너뛰지 않는다.
    struct FSegment { FVector Start, End; int32 Checkpoint; };
    TArray<FSegment, TInlineAllocator<32>> Segments;
    int32 Checkpoint = 0;
    for (const FMWPlacedTrack& Piece : Course.PlacedTracks)
    {
        FMWTrackPortFrames Ports;
        const bool bTwoPorts = IsValid(Piece.Actor) && MWTrackSnap::ReadPorts(*Piece.Actor, Ports);
        const bool bStartWithSinglePort = !bTwoPorts && &Piece == &Course.PlacedTracks[0] && IsValid(Piece.Actor)
            && MWTrackSnap::ReadStartGrid(*Piece.Actor, Ports[0]) && MWTrackSnap::ReadFirstPort(*Piece.Actor, Ports[1]);
        if (bTwoPorts || bStartWithSinglePort)
        {
            const int32 Entry = Piece.ConnectedPortIndex == 1 ? 1 : 0;
            Segments.Add({Piece.WorldTransform.TransformPosition(Ports[Entry].GetLocation()),
                          Piece.WorldTransform.TransformPosition(Ports[1 - Entry].GetLocation()), Checkpoint});
        }
        if (Piece.bCheckpoint)
        {
            ++Checkpoint;
        }
    }

    const auto AlongTrack = [&Segments](const AMWPlayerState& Driver)
    {
        const APawn* Pawn = Driver.GetPawn();
        double ProgressAlong = 0.0;
        double Nearest = TNumericLimits<double>::Max();
        if (Pawn)
        {
            const FVector Location = Pawn->GetActorLocation();
            for (int32 Index = 0; Index < Segments.Num(); ++Index)
            {
                const FSegment& Segment = Segments[Index];
                if (Segment.Checkpoint != Driver.GetRoundStateRef().CheckpointsPassed) continue;
                const FVector Direction = Segment.End - Segment.Start;
                const double Fraction = FMath::Clamp(FVector::DotProduct(Location - Segment.Start, Direction) /
                    FMath::Max(1.0, Direction.SizeSquared()), 0.0, 1.0);
                const double Distance = FVector::DistSquared(Location, Segment.Start + Direction * Fraction);
                if (Distance < Nearest)
                {
                    Nearest = Distance;
                    ProgressAlong = Index + Fraction;
                }
            }
        }
        return ProgressAlong;
    };

    const int32 LocalCheckpoints = Local->GetRoundStateRef().CheckpointsPassed;
    const double LocalAlong = AlongTrack(*Local);
    LiveRank = 1;
    for (const APlayerState* Player : State.PlayerArray)
    {
        const auto* Other = Cast<AMWPlayerState>(Player);
        if (!Other || Other == Local || Other->IsInactive()) continue;
        const FMWPlayerRoundState& Round = Other->GetRoundStateRef();
        if (Round.RoundEpoch != Progress.RoundEpoch || !Round.bRaceParticipant) continue;
        if (Round.RaceStatus == EMWRaceStatus::Finished ||
            (Round.RaceStatus == EMWRaceStatus::Active && Other->GetPawn() &&
             (Round.CheckpointsPassed > LocalCheckpoints ||
              (Round.CheckpointsPassed == LocalCheckpoints && AlongTrack(*Other) > LocalAlong))))
        {
            ++LiveRank;
        }
    }
}

void UMWRaceHUDWidget::UpdatePhase(TOptional<EMWRoomPhase> Phase)
{
    if (DisplayedPhase == Phase)
    {
        return;
    }

    DisplayedPhase = Phase;
    const FText* Label = Phase.IsSet() ? PhaseLabels.Find(Phase.GetValue()) : nullptr;
    const bool bHasLabel = Label && !Label->IsEmpty();
    const bool bUseStartSign = StartWaitSign && Phase == EMWRoomPhase::Countdown && bHasLabel;
    if (StartWaitSign)
    {
        StartWaitSign->SetVisibility(bUseStartSign ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    }
    if (bUseStartSign)
    {
        StartWaitSign->SetLabel(*Label);
    }
    Panel_Phase->SetVisibility(bHasLabel && !bUseStartSign ? ESlateVisibility::HitTestInvisible
                                                          : ESlateVisibility::Collapsed);
    Text_Phase->SetText(bHasLabel && !bUseStartSign ? *Label : FText::GetEmpty());
}

void UMWRaceHUDWidget::NativeDestruct()
{
    DialMaterial = nullptr;
    ObservedVehicle.Reset();
    DisplayedPhase.Reset();

    Super::NativeDestruct();
}
