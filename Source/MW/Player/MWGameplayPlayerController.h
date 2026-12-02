

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "InputActionValue.h"
#include "Gameplay/Construction/MWTrackSelectionTypes.h"
#include "Gameplay/Construction/MWTrackPlacementTypes.h"
#include "System/MWRoomTypes.h"
#include "MWGameplayPlayerController.generated.h"

class AMWVehiclePawn;
class UEnhancedInputComponent;
class UEnhancedInputLocalPlayerSubsystem;
class UInputMappingContext;
class UMWInputData;
class UUserWidget;
class AMWTrackSelectionBoard;
class UMWTrackPlacementViewComponent;

// 로컬 입력 바인딩과 현재 조종 중인 차량으로의 입력 전달을 담당한다.
UCLASS()
class MW_API AMWGameplayPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AMWGameplayPlayerController();

	virtual void BeginPlay() override;
	virtual void ReceivedPlayer() override;
	virtual void SetPawn(APawn* InPawn) override;
	virtual void OnRep_PlayerState() override;
	virtual void PostSeamlessTravel() override;
	UFUNCTION(BlueprintPure, Category = "MW|Race")
	bool IsLocalRaceReady() const;
	
	UFUNCTION(BlueprintCallable, Category = "MW|Construction")
	void RequestConfirmTrack(int32 SessionId, int32 Revision, int32 OfferId);
	void RestoreArrivalInput();
	EMWRoomPhase GetConstructionPresentationPhase() const;
	AActor* GetTrackPlacementGhost(int32 SessionId, int32 MemberId) const;
	TOptional<FTransform> GetPendingTrackInstallPose(int32 SessionId) const;
	void SetTrackSelectionBoard(AMWTrackSelectionBoard* Board);
	void RequestTrackHover(int32 SessionId, int32 Revision, int32 OfferId);
	void RequestTrackCursor(int32 SessionId, int32 Revision, bool bVisible, const FVector& Position);
	
	UPROPERTY(EditDefaultsOnly, Category = "MW|Construction")
	TSubclassOf<UUserWidget> TrackSelectionWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> TrackSelectionWidget;

protected:
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	
	UFUNCTION(BlueprintImplementableEvent, Category = "MW|Construction")
	void OnTrackSelectionReply(const FMWTrackSelectionReply& Reply);

private:
	friend class UMWTrackPlacementViewComponent;

	void ApplyGameplayInputMode(bool bRestoreConstructionFocus = false);
	void UpdateRaceViewTarget();
	void RefreshDrivingInput();
	void ClearDrivingInput();
	AMWVehiclePawn* GetInputVehicle() const;
	bool IsDrivingInputReady() const;
	void TryReportRaceReady();

	// Construction
	UFUNCTION(Server, Reliable)
	void ServerConfirmTrack(int32 SessionId, int32 Revision, int32 OfferId, int32 RequestId);

	UFUNCTION(Server, Reliable)
	void ServerConfirmTrackWithHazard(int32 SessionId, int32 Revision, int32 OfferId, int32 RequestId, FMWCourseHazardChoice Choice);
	void ConfirmTrackForServer(int32 SessionId, int32 Revision, int32 OfferId, int32 RequestId, const FMWCourseHazardChoice& Choice);

	UFUNCTION(Server, Reliable)
	void ServerRetryTrackSelection(int32 SessionId, int32 Revision);

	UFUNCTION(Client, Reliable)
	void ClientTrackSelectionReply(const FMWTrackSelectionReply& Reply);
	UFUNCTION(Server, Unreliable)
	void ServerUpdateTrackHover(int32 SessionId, int32 Revision, int32 OfferId);
	UFUNCTION(Server, Unreliable)
	void ServerUpdateTrackCursor(int32 SessionId, int32 Revision, int32 Sequence, bool bVisible, FVector_NetQuantize Position);

	UFUNCTION(Server, Unreliable)
	void ServerUpdateTrackPlacementPreview(int32 SessionId, int32 Sequence, const FMWTrackPlacementIntent& Intent);
	UFUNCTION(Server, Reliable)
	void ServerPlaceTrack(int32 SessionId, int32 CourseRevision, const FMWTrackPlacementIntent& Intent);
	UFUNCTION(Server, Reliable)
	void ServerReportRaceReady(int32 RoundEpoch, int32 CourseSessionId, int32 CourseRevision);
	UFUNCTION(Client, Reliable)
	void ClientTrackPlacementReply(int32 SessionId, EMWTrackPlacementResult Result);

	UPROPERTY(VisibleAnywhere, Category = "MW|Construction")
	TObjectPtr<UMWTrackPlacementViewComponent> PlacementView;
	EMWRoomPhase PresentedPhase = EMWRoomPhase::Failed;
	int32 LastReadyRoundEpoch = 0;
	int32 LastReadyCourseSessionId = 0;
	int32 LastReadyCourseRevision = 0;
	double NextRaceReadyReportTime = 0.0;

	void HandleTrackSelectPressed();
	TWeakObjectPtr<AMWTrackSelectionBoard> SelectionBoard;
	TWeakObjectPtr<UEnhancedInputComponent> SelectionInputComponent;
	UPROPERTY(Transient) TObjectPtr<UMWInputData> SelectionInputData;
	uint32 SelectionBindingHandle = 0;
	int32 NextCursorSequence = 0;

	int32 LastTrackSelectionRequestId = 0;
	
	// Driving
	TWeakObjectPtr<AMWVehiclePawn> InputVehicle;
	TWeakObjectPtr<UEnhancedInputComponent> DrivingInputComponent;
	TWeakObjectPtr<UEnhancedInputLocalPlayerSubsystem> DrivingInputSubsystem;
	TWeakObjectPtr<const UInputMappingContext> DrivingMappingContext;
	TArray<uint32> DrivingBindingHandles;

	UPROPERTY(Transient)
	TObjectPtr<UMWInputData> BoundDrivingInputData;

	void HandleAccel(const FInputActionValue& Value);
	void HandleReverse(const FInputActionValue& Value);
	void HandleSteer(const FInputActionValue& Value);
	void StopAccel();
	void StopReverse();
	void StopSteer();
	void StartDrift();
	void StopDrift();

	// 현재 소유한 차량에만 아이템 사용 의도를 전달하고 서버 판정은 ItemComponent에 맡긴다.
	void HandleUseItem();
	void HandleTestGrantRandomItem();

	UFUNCTION(Server, Reliable)
	void ServerGrantTestRandomItem();
};
