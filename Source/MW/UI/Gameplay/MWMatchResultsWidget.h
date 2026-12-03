#pragma once

#include "Blueprint/UserWidget.h"
#include "Engine/TimerHandle.h"
#include "System/MWRoomTypes.h"
#include "UI/Gameplay/MWWinnerVehicleShowcase.h"
#include "Widgets/Layout/Anchors.h"
#include "MWMatchResultsWidget.generated.h"

class ACameraActor;
class AMWGameplayGameState;
class AMWPlayerState;
class AMWVehiclePawn;
struct FStreamableHandle;
class SButton;
class UBorder;
class UHorizontalBox;
class UImage;
class UNiagaraComponent;
class UNiagaraSystem;
class UProgressBar;
class USizeBox;
class UTextBlock;
class UTexture2D;
class UVerticalBox;
class UWidgetSwitcher;

UENUM(BlueprintType)
enum class EMWMatchResultsScreen : uint8
{
    Inactive,
    FinishShot,
    Tally,
    RoundPositions,
    Winner,
    Standings,
    AwaitingFinalResults
};

USTRUCT(BlueprintType)
struct FMWPodiumMedalMotion
{
    GENERATED_BODY()

    // 메달 중심의 출발점이다. 화면 밖에서 들어오는 경우 0~1 범위를 벗어날 수 있다.
    UPROPERTY(EditAnywhere)
    FVector2D StartAnchor = FVector2D::ZeroVector;

    UPROPERTY(EditAnywhere, meta = (ClampMin = "0", Units = "s"))
    float Delay = 0.f;

    UPROPERTY(EditAnywhere, meta = (ClampMin = "0", Units = "s"))
    float Duration = 0.f;

    UPROPERTY(EditAnywhere, meta = (ClampMin = "1"))
    float StartScale = 1.f;

    UPROPERTY(EditAnywhere, meta = (ClampMin = "1"))
    float EaseOutExponent = 1.f;
};

USTRUCT()
struct FMWPodiumCardPadding
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere)
    FMargin Plate;

    UPROPERTY(EditAnywhere)
    FMargin Medal;
};

// 집계 열과 순위 카드는 동일한 참가자 데이터를 각 WBP의 바인딩으로 표시한다.
UCLASS(Abstract)
class MW_API UMWMatchResultRowWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    void SetResult(const FMWPlayerRoundState& Result, const FText& PlayerName, int32 Rank, UTexture2D* Portrait);
    void SetTallyScore(int32 Score, int32 Target);
    void ShowRank(int32 Rank);
    void SetVehiclePortraitSuppressed(bool bSuppressed);
    void SetPodiumEntry(float MedalAlpha, float PlateAlpha, float NameAlpha, float PortraitAlpha,
        const FVector2D& PlateStart, FVector2D MedalStart, const FGeometry* ViewGeometry = nullptr,
        const FMWPodiumMedalMotion* MedalMotion = nullptr);

private:
    UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> MemberAccent;
    UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> CardBackground;
    UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> RankLabel;
    UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> RankSuffix;
    UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> TallyRankGroup;
    UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> NameLabel;
    UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> TotalScoreLabel;
    UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UProgressBar> ScoreBar;
    UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UImage> TallyFillOutline;
    UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UImage> VehiclePortrait;
    UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> TallyNameMarker;
    UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> TallyScoreMarker;
    UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> TallyVehicleBadge;
    UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidgetSwitcher> RankMedals;
    UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> PodiumMedal;
    UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<USizeBox> PlateAspectExtent;

    // 순위별 판 치수는 시상 카드 WBP에서 편집한다. 해당 순위 값이 없으면 Designer의 기본 치수를 사용한다.
    UPROPERTY(EditDefaultsOnly, Category = "MW|Winner", meta = (ClampMin = "1"))
    TArray<float> PodiumPlateWidths;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Winner", meta = (ClampMin = "1"))
    TArray<float> PodiumPlateHeights;

    // 판과 메달은 같은 카드 안에서 따로 배치한다. 빈 배열이면 Designer 슬롯 여백을 사용한다.
    UPROPERTY(EditDefaultsOnly, Category = "MW|Winner")
    TArray<FMWPodiumCardPadding> PodiumCardPadding;

    // 썸네일 원본의 투명 여백을 고려한 순위별 표시 배율이다.
    UPROPERTY(EditDefaultsOnly, Category = "MW|Winner", meta = (ClampMin = "0.01"))
    TArray<float> PodiumPortraitScales;

    // 판 안에서 차량이 정착할 위치와 크기, 각도를 카드 WBP에서 순위별로 편집한다.
    UPROPERTY(EditDefaultsOnly, Category = "MW|Winner")
    TArray<FWidgetTransform> PodiumPortraitTransforms;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Tally", meta = (ClampMin = "1", ClampMax = "10"))
    int32 ScoreDigits = 1;

    // 0점에도 배지와 점수를 담는 바탕이다. 점수는 이 바탕 위의 가용 높이로 표현한다.
    UPROPERTY(EditDefaultsOnly, Category = "MW|Tally", meta = (ClampMin = "0", ClampMax = "1"))
    float TallyBaseFraction = 0.f;

    // 점수판의 도장 브러시에만 적용한다. 커서·차량·시상은 기존 참가자색을 사용한다.
    UPROPERTY(EditDefaultsOnly, Category = "MW|Tally", meta = (ClampMin = "0", ClampMax = "1"))
    float TallyFillWhiteMix = 0.f;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Tally", meta = (ClampMin = "0", ClampMax = "2"))
    float TallyFillExposure = 1.f;

    // 테두리 브러시의 바탕색에 섞을 참가자색의 비율이다. 0이면 기존 단색 브러시를 유지한다.
    UPROPERTY(EditDefaultsOnly, Category = "MW|Tally", meta = (ClampMin = "0", ClampMax = "1"))
    float TallyOutlineParticipantMix = 0.f;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Winner")
    FVector2D PortraitEntryOffset = FVector2D::ZeroVector;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Winner", meta = (ClampMin = "0.1", ClampMax = "1"))
    float InitialNameScale = 1.f;

    TOptional<int32> ShownScore;
    TOptional<FVector2D> MedalRestScale;
    int32 ShownScaleScore = 0;
    bool bVehiclePortraitSuppressed = false;
};

USTRUCT(BlueprintType)
struct FMWPodiumCameraKey
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, meta = (ClampMin = "0", ClampMax = "1"))
    float Time = 0.f;

    UPROPERTY(EditAnywhere, meta = (Units = "cm"))
    FVector CameraDelta = FVector::ZeroVector;

    UPROPERTY(EditAnywhere, meta = (Units = "cm"))
    FVector AimDelta = FVector::ZeroVector;

    UPROPERTY(EditAnywhere, meta = (Units = "deg"))
    float FieldOfViewDelta = 0.f;

    // 이 키에 닿기 전까지 직전 구도를 유지한 뒤, 중간 위치를 지나지 않고 컷한다.
    UPROPERTY(EditAnywhere)
    bool bCut = false;
};

// 경기 단계는 서버가 소유한다. 이 위젯은 각 창의 점수판과 결승선 연출을 관리한다.
UCLASS(Abstract)
class MW_API UMWMatchResultsWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnFinalCameraSet, APlayerController&, ACameraActor&, const FVector&);
    static FOnFinalCameraSet OnFinalCameraSet;

    bool Present(const AMWGameplayGameState& State, bool bPlayTally);
    bool HasPresentedRoundTally() const { return Screen == EMWMatchResultsScreen::RoundPositions; }
    bool RestoreInput(APlayerController& Controller);
    void Dismiss();
    virtual void ReleaseSlateResources(bool bReleaseChildren) override;

protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void NativeDestruct() override;
    virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;

private:
    // 이전 버전의 WBP를 사용 중인 작업 공간에서도 종료된 화면과 입력을 숨긴다.
    UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> ResultsPanel;
    UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> ContinueButton;
    UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> TallyPanel;
    UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> TallyHeading;
    UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UHorizontalBox> TallyColumns;
    UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<USizeBox> TallyColumnExtent;
    UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> PodiumPanel;
    UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> PodiumFit;
    UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UImage> WinnerForeground;
    UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UVerticalBox> PodiumCards;
    UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> WinnerCardHost;
    UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> RunnerUpCardHost;
    UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> ThirdPlaceCardHost;
    UPROPERTY(Transient) TArray<TObjectPtr<UMWMatchResultRowWidget>> PodiumRevealOrder;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Results")
    TSubclassOf<UMWMatchResultRowWidget> TallyColumnClass;
    UPROPERTY(EditDefaultsOnly, Category = "MW|Results")
    TSubclassOf<UMWMatchResultRowWidget> PodiumCardClass;

    // 열 개수에 따른 폭은 WBP가 보유한다. 빈 항목은 슬롯의 원래 폭을 쓴다.
    UPROPERTY(EditDefaultsOnly, Category = "MW|Tally")
    TMap<int32, float> TallyWidthByPlayerCount;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Finish Shot", meta = (Units = "s", ClampMin = "0"))
    float ShotSeconds = 0.f;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Finish Shot", meta = (Units = "s", ClampMin = "0"))
    float CameraBlendSeconds = 0.f;

    // 결승 소켓 기준의 카메라 위치와 시선이다. 맵 좌표나 특정 테마에 의존하지 않는다.
    UPROPERTY(EditDefaultsOnly, Category = "MW|Finish Shot", meta = (Units = "cm"))
    FVector CameraOffset = FVector::ZeroVector;

    // 가려졌을 때만 순서대로 평가하는 결승 소켓 기준 대체 시점(cm)이다.
    UPROPERTY(EditDefaultsOnly, Category = "MW|Finish Shot")
    TArray<FVector> AlternateCameraOffsets;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Finish Shot", meta = (Units = "cm"))
    FVector LookAtOffset = FVector::ZeroVector;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Finish Shot", meta = (Units = "deg", ClampMin = "0", ClampMax = "179"))
    float CameraFOV = 0.f;

    // 시상 카메라 키는 POSITIONS가 내려간 뒤의 진행률을 기준으로 재생한다.
    UPROPERTY(EditDefaultsOnly, Category = "MW|Finish Shot", meta = (TitleProperty = "Time"))
    TArray<FMWPodiumCameraKey> PodiumCameraKeys;

    // 중간 키에서 멈추지 않고 연속해서 이동할 카메라 경로에서 사용한다.
    UPROPERTY(EditDefaultsOnly, Category = "MW|Finish Shot")
    bool bContinuousPodiumCamera = false;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Finish Shot")
    TObjectPtr<UNiagaraSystem> CelebrationSystem;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Finish Shot")
    FMWWinnerVehicleShot WinnerVehicleShot;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Finish Shot")
    TArray<FVector> CelebrationOffsets;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Finish Shot")
    FVector CelebrationScale = FVector::OneVector;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Tally")
    FText RoundPositionsText;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Tally")
    FText CheckpointStageFormat;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Tally")
    FText CheckpointRemainderText;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Tally")
    FText FinishStageText;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Tally")
    FText FirstFinishBonusText;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Tally")
    FText RoundIntroFormat;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Tally", meta = (Units = "s", ClampMin = "0"))
    float RoundIntroSeconds = 0.f;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Tally", meta = (ClampMin = "0.05", ClampMax = "1"))
    float AwardMotionFraction = 0.6f;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Tally", meta = (Units = "s", ClampMin = "0"))
    float FinishStageSeconds = 0.f;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Tally", meta = (Units = "s", ClampMin = "0"))
    float BonusStageSeconds = 0.f;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Tally", meta = (Units = "s", ClampMin = "0"))
    float StageSeconds = 0.f;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Tally", meta = (Units = "s", ClampMin = "0"))
    float MaxTallySeconds = 0.f;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Tally", meta = (Units = "s", ClampMin = "0"))
    float RoundPositionsHoldSeconds = 0.f;

    // 매치의 최종 결과가 복제된 뒤에만 사용할 별도 재생 예산이다. 0이면 기존 WBP 방식으로 재생한다.
    UPROPERTY(EditDefaultsOnly, Category = "MW|Tally", meta = (Units = "s", ClampMin = "0"))
    float FinalMaxTallySeconds = 0.f;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Tally", meta = (Units = "s", ClampMin = "0"))
    float FinalPositionsHoldSeconds = 0.f;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Tally", meta = (Units = "s", ClampMin = "0"))
    float FinalFinishReadSeconds = 0.f;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Tally", meta = (Units = "s", ClampMin = "0"))
    float FinalBonusReadSeconds = 0.f;

    // 각 카드의 진입에 배분할 시간이다. 1위 카드가 자리를 잡은 뒤의 정지 시간은 별도다.
    UPROPERTY(EditDefaultsOnly, Category = "MW|Winner", meta = (Units = "s", ClampMin = "0"))
    float WinnerSeconds = 0.f;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Winner", meta = (Units = "s", ClampMin = "0"))
    float FirstPlaceHoldSeconds = 0.f;

    // 0이면 각 판의 기존 순차 재생을 사용한다. 양수이면 앞 판이 이동하는 동안 다음 판도 들어온다.
    UPROPERTY(EditDefaultsOnly, Category = "MW|Winner", meta = (Units = "s", ClampMin = "0"))
    float PodiumCardStaggerSeconds = 0.f;

    // 메달은 이름판과 다른 순서로 시작할 수 있다. 배열은 1위부터 순서대로 편집한다.
    UPROPERTY(EditDefaultsOnly, Category = "MW|Winner", meta = (ClampMin = "0"))
    TArray<float> PodiumMedalDelaySeconds;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Winner", meta = (Units = "s", ClampMin = "0"))
    float PodiumMedalEntrySeconds = 0.f;

    // 1위부터 각 메달의 궤적을 편집한다. 항목이 없는 순위는 기존 진입을 사용한다.
    UPROPERTY(EditDefaultsOnly, Category = "MW|Winner")
    TArray<FMWPodiumMedalMotion> PodiumMedalMotions;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Winner")
    FVector2D CardEntryOffset = FVector2D::ZeroVector;

    // 금·은·동 메달의 시작 높이 차이를 뷰포트 높이 비율로 편집한다.
    UPROPERTY(EditDefaultsOnly, Category = "MW|Winner", meta = (ClampMin = "-1", ClampMax = "1"))
    FVector MedalEntryHeightFractions = FVector::ZeroVector;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Winner", meta = (ClampMin = "0", ClampMax = "0.95"))
    float DetailsEntryFraction = 0.35f;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Winner", meta = (ClampMin = "0", ClampMax = "0.95"))
    float PlateEntryFraction = 0.f;

    // 순위별 이름판 시작 비율이다. 설정하지 않은 순위는 공통 비율을 사용한다.
    UPROPERTY(EditDefaultsOnly, Category = "MW|Winner", meta = (ClampMin = "0", ClampMax = "0.95"))
    TArray<float> PodiumPlateEntryFractions;

    UPROPERTY(EditDefaultsOnly, Category = "MW|Winner", meta = (ClampMin = "0", ClampMax = "0.95"))
    float PortraitEntryFraction = 0.35f;

    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "MW|Results", meta = (AllowPrivateAccess = "true"))
    EMWMatchResultsScreen Screen = EMWMatchResultsScreen::Inactive;

    UPROPERTY(Transient) TObjectPtr<ACameraActor> FinishCamera;
    TWeakObjectPtr<AActor> PreviousViewTarget;
    TWeakObjectPtr<AMWPlayerState> WinnerPlayer;
    TWeakObjectPtr<AMWWinnerVehicleShowcase> WinnerShowcase;
    TSoftClassPtr<AMWVehiclePawn> WinnerVehicleClass;
    TSharedPtr<FStreamableHandle> WinnerVehicleClassLoad;
    FIntPoint SettledViewportSize = FIntPoint::ZeroValue;
    FGeometry SettledForegroundGeometry;
    float PodiumPanelOpacity = 1.f;
    bool bWinnerVehicleSpawnAttempted = false;
    TArray<TWeakObjectPtr<UNiagaraComponent>> CelebrationComponents;
    FTransform FinishFrame;
    FVector FinishCameraOrigin = FVector::ZeroVector;
    float FinishCameraBaseFOV = 0.f;
    FVector PodiumCameraTravelScale = FVector::ZeroVector;
    FTimerHandle PresentationTimer;

    struct FScoreStage
    {
        FText Label;
        TArray<int32> Awards;
        float Duration = 0.f;
        float MotionSeconds = 0.f;
        int32 LargestAward = 0;
    };

    TArray<FMWPlayerRoundState> Results;
    TArray<FScoreStage> ScoreStages;
    TArray<int32> DisplayedScores;
    bool bFinalResults = false;
    FAnchors PodiumDesignAnchors = FAnchors(0., 0., 1., 1.);
    int32 BarScaleScore = 0;
    int32 RoundNumber = 0;
    int32 CurrentStage = 0;
    float StageElapsed = 0.f;
    float RevealElapsed = 0.f;
    float FinishShotElapsed = 0.f;
    double RoundEndServerTime = 0.0;

    bool BeginFinishShot(const AMWGameplayGameState& State);
    void FitPodiumToCamera();
    FMWPodiumCameraKey EvaluatePodiumCameraSegment(int32 EndIndex, float Time) const;
    void UpdatePodiumCamera(float SequenceElapsed);
    void PrepareWinnerVehicleClass(const AMWPlayerState& Player);
    float GetWinnerVehicleLead() const;
    float GetPodiumCardStagger() const;
    float GetPodiumDuration() const;
    void UpdateWinnerVehicle(float SequenceElapsed);
    void PlayCelebration();
    void PrepareTally();
    void BeginTally(const AMWGameplayGameState& State);
    void ApplyTallyStartingScores();
    void ShowTallyStage();
    void EndTally();
    void BeginPodiumApproach();
    void BeginPodium();
    void UpdatePodium(float DeltaTime);
    void ShowStandings();
    FReply LeaveFinishedRoom();

    // 기준 화면에 대한 버튼 오른쪽 아래 모서리의 상대 위치. WBP 기본값에서 편집한다.
    UPROPERTY(EditDefaultsOnly, Category = "MW|Results", meta = (ClampMin = "0", ClampMax = "1"))
    FVector2D StandingsExitAnchor = FVector2D(.965, .95);

    TSharedPtr<SButton> LeaveRoomButton;
    void ClearPresentation();
};
