#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SpringArmComponent.h"
#include "MWVehicleSpringArmComponent.generated.h"

// 기존 SpringArm 설정을 사용하면서 Camera Lag의 프레임 시간 의존성을 줄인다.
UCLASS(ClassGroup=(Camera), meta=(BlueprintSpawnableComponent))
class MW_API UMWVehicleSpringArmComponent : public USpringArmComponent
{
	GENERATED_BODY()

public:
	void ResetCameraLag();
	void FollowTrackImpact();
	void HoldItemFeedback(float Duration);

protected:
	// 트랙 피격 시 기존 카메라 위치에서 빠른 추적으로 넘어가는 시간이다.
	UPROPERTY(EditAnywhere, Category="Camera|Lag", meta=(Units="s", ClampMin="0.01"))
	float TrackImpactBlendSeconds = 0.10f;

	virtual void UpdateDesiredArmLocation(bool bDoTrace, bool bDoLocationLag, bool bDoRotationLag, float DeltaTime) override;

private:
	double GetMovingTargetWeight(double TimeScale, double Decay);
	FQuat ShortestRotation(const FQuat& Rotation);

	FQuat PreviousTargetRotation = FQuat::Identity;
	FVector TrackImpactBlendOffset = FVector::ZeroVector;
	float TrackImpactBlendElapsed = 0.f;
	float ItemFeedbackHoldRemaining = 0.f;
	bool bHasCameraHistory = false;
	bool bFollowTrackImpact = false;
};
