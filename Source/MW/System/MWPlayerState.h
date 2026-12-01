#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "GameplayTagContainer.h"
#include "System/MWRoomTypes.h"
#include "MWPlayerState.generated.h"

class UMWPlayerCursorComponent;
class UMWPlayerConstructionComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FMWPlayerStateChanged);

UCLASS()
class MW_API AMWPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	AMWPlayerState();
	virtual void CopyProperties(APlayerState* PlayerState) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnRep_PlayerName() override;
	virtual void OnRep_UniqueId() override;

	UFUNCTION(BlueprintPure, Category = "MW|Lobby")
	bool IsRoomHost() const { return bRoomHost; }

	UFUNCTION(BlueprintPure, Category = "MW|Lobby")
	bool IsReady() const { return bReady; }

	UFUNCTION(BlueprintPure, Category = "MW|Lobby")
	int32 GetLobbyMemberId() const { return LobbyMemberId; }

	void SetLobbyFlagsFromServer(bool bInHost, bool bInReady);
	void SetLobbyMemberIdFromServer(int32 Id);

	UFUNCTION(BlueprintPure, Category = "MW|Vehicle")
	FGameplayTag GetVehicleAssetID() const { return VehicleAssetID; }

	// 서버가 승인한 선택 결과를 저장합니다. Server RPC는 아닙니다.
	bool ConfirmVehicleAssetIDFromServer(FGameplayTag InVehicleAssetID);

	// 서버 권한과 예상 차량 ID를 확인한 뒤 기존 복제 값과 변경 알림으로 선택을 해제한다.
	bool ClearVehicleAssetIDFromServer(FGameplayTag ExpectedVehicleID);

	// 공용 개인 상태는 특정 로비 GameState나 Widget을 직접 호출하지 않습니다.
	UPROPERTY(BlueprintAssignable, Category = "MW|Player")
	FMWPlayerStateChanged OnPlayerStateChanged;

	// Construction
	UFUNCTION(BlueprintPure, Category = "MW|Construction")
	UMWPlayerConstructionComponent* GetPlayerConstructionComponent() const { return PlayerConstructionComponent; }

	UFUNCTION(BlueprintPure, Category="MW|Cursor")
	UMWPlayerCursorComponent* GetCursorComponent() const { return CursorComponent; }

	UFUNCTION(BlueprintPure, Category = "MW|Race")
	FMWPlayerRoundState GetRoundState() const
	{
		return PlayerRound;
	}

	// 고빈도 C++ 조회는 체크포인트 가산 이력을 복사하지 않는다.
	const FMWPlayerRoundState& GetRoundStateRef() const { return PlayerRound; }

	// 서버 내부에서 사용하는 일반 함수다. RPC가 아니다.
	void ApplyRoundStateFromServer(const FMWPlayerRoundState& NewState);

private:
	UPROPERTY(VisibleAnywhere, Category = "MW|Construction")
	TObjectPtr<UMWPlayerConstructionComponent> PlayerConstructionComponent;
	// 화면 수명이 끝나면 폐기하는 표시 상태다. CopyProperties로 맵 간 인계하지 않는다.
	UPROPERTY(VisibleAnywhere, Category="MW|Cursor")
	TObjectPtr<UMWPlayerCursorComponent> CursorComponent;

	UPROPERTY(ReplicatedUsing = OnRep_LobbyFlags)
	bool bRoomHost = false;

	UPROPERTY(ReplicatedUsing = OnRep_LobbyFlags)
	bool bReady = false;

	UPROPERTY(ReplicatedUsing = OnRep_LobbyFlags)
	int32 LobbyMemberId = INDEX_NONE;
	UFUNCTION()
	void OnRep_LobbyFlags();

	UPROPERTY(ReplicatedUsing = OnRep_VehicleAssetID)
	FGameplayTag VehicleAssetID = FGameplayTag::EmptyTag;

	UFUNCTION()
	void OnRep_VehicleAssetID();
	void NotifyPlayerStateChanged();


	UPROPERTY(ReplicatedUsing = OnRep_PlayerRound)
	FMWPlayerRoundState PlayerRound;
	UFUNCTION()
	void OnRep_PlayerRound();
};
