#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Gameplay/Construction/MWTrackSelectionTypes.h"
#include "MWTrackSelectionBoard.generated.h"

class UCameraComponent;
class UBoxComponent;
class UStaticMeshComponent;
class AMWGameplayGameState;
class AMWGameplayPlayerController;
struct FMWTrackPlacementSession;

// 실제 트랙 BP를 로컬 월드에 전시한다. 설치된 코스 Actor와는 별도 수명이다.
UCLASS()
class MW_API AMWTrackSelectionBoard : public AActor
{
	GENERATED_BODY()
public:
	AMWTrackSelectionBoard();
	virtual void Tick(float DeltaSeconds) override;
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	// 복구 요청은 전시 액터만 비워 같은 후보를 다시 만들게 한다. 서버의 선택 세션은 유지한다.
	void RetryArrivalOffers() { ClearOffers(); }
	void CollectArrivalMaterials(const FMWTrackSelectionSession& Session, TArray<UMaterialInterface*>& Materials, FString& Pending) const;
	int32 FindHoveredOffer() const;
	bool HandleHazardClick(int32 OfferId);
	FMWCourseHazardChoice GetHazardChoice(int32 OfferId) const;
	bool GetCursorPosition(FVector& OutPosition) const;
	FVector GetBuildOrigin() const;
	FVector ProjectSelectionCursor(const FVector& BoardWorldPosition) const;
	double GetLayoutScale() const { return LayoutScale; }

protected:
	virtual void BeginPlay() override;
	UPROPERTY(EditAnywhere, Category="Selection", meta=(ClampMin="1.0"))
	double LayoutScale = 1.0;

	// 레벨에 저장된 값을 유지하기 위해 기존 프로퍼티 이름을 쓴다.
	UPROPERTY(EditAnywhere, Category="Selection", meta=(DisplayName="Frame Course During Placement"))
	bool bUseTopDownPlacementCamera = true;

	// 메시와 배치는 경기 레벨에서 지정한다. 전시 배경이 없는 맵에서도 후보를 선택할 수 있다.
	UPROPERTY(VisibleAnywhere, Category="Selection")
	TObjectPtr<UStaticMeshComponent> SelectionBackdrop;

	UPROPERTY(VisibleAnywhere, Category="Selection") TObjectPtr<USceneComponent> SelectionStage;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> Camera;
	// 레벨에 저장된 이전 3칸 배열이 새 생성자에서 만든 6칸을 덮어쓰지 않게 한다.
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> SlotAnchors;
	UPROPERTY(Transient) TArray<TObjectPtr<UBoxComponent>> SlotHitAreas;
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> SlotVisualPivots;

private:
	static constexpr double RowSpacing = 1260.0;
	static constexpr double ColumnSpacing = 1120.0;
	static constexpr double BoardHeight = 80.0;
	// 도로 여섯 칸을 유지하고 마지막 한 줄에 선택 설치물만 따로 전시한다.
	static constexpr int32 DisplayRows = MWTrackSelection::Rows + 1;
	static const FVector SlotExtent;
	static const FVector SelectionExtent;
	static const FVector SelectionViewDirection;

	static void FrameBounds(FMinimalViewInfo& View, const FBox& Bounds, double Aspect, double ScreenFraction);
	void InitializeSelectionFabric();
	void UpdateSelectionFabric() const;
	FVector ClosestPlacementPathPoint(const FMWTrackPlacementSession& Session, const FVector& Position, const FVector& Fallback);

	bool BuildOffers(const FMWTrackSelectionSession& Session);
	void ClearOffers();
	TOptional<double> GetBackdropTop() const;
	void FrameSelection(FMinimalViewInfo& View, const APlayerController* PC) const;
	void UpdateSelectionStage(const FMWTrackPlacementSession& Course, const APlayerController& PC);
	void RefreshOffers(const AMWGameplayGameState& GameState, const FMWTrackSelectionSession& Session, float DeltaSeconds);
	UPROPERTY(Transient) TMap<int32, TObjectPtr<AActor>> Offers;
	TArray<FMWTrackOffer> DisplayOffers;
	FName SelectedHazard;
	UPROPERTY(Transient) TObjectPtr<AActor> HazardPreview;
	void UpdateHazardPreview();
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> FabricSections;
	TArray<FVector> FabricRestLocations;
	TWeakObjectPtr<AMWGameplayPlayerController> Viewer;
	TOptional<FVector> PlacementCameraLocation;
	int32 PlacementCameraSession = 0;
	int32 PlacementCameraCourseRevision = INDEX_NONE;
	int32 PlacementPathRevision = INDEX_NONE;
	TArray<TPair<FVector, FVector>> PlacementPath;
	int32 SessionId = 0;
	int32 Revision = 0;
	FVector StageOffset = FVector::ZeroVector;
	double CandidateYaw = 0.0;
	int32 LocalHover = INDEX_NONE;
	TSet<int32> HoveredOffers;
	TMap<int32, double> HoverPulseElapsed;
	int32 SentHover = INDEX_NONE;
	double LastHoverTime = -1;
	double LastCursorTime = -1;
};
