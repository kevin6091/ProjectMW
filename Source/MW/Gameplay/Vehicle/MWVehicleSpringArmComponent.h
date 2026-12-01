#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SpringArmComponent.h"
#include "MWVehicleSpringArmComponent.generated.h"

// 기존 SpringArm 설정을 사용하면서 Camera Lag의 프레임 시간 의존성을 줄인다.
UCLASS(Config=Game, ClassGroup=(Camera), meta=(BlueprintSpawnableComponent))
class MW_API UMWVehicleSpringArmComponent : public USpringArmComponent
{
	GENERATED_BODY()

public:
	void ResetCameraLag();
	void HoldItemFeedback(float Duration);

protected:
	// 차체가 커질 때 카메라 거리와 오프셋에 반영하는 비율이다. 0은 기본 거리, 1은 차체 배율을 그대로 사용한다.
	UPROPERTY(Config, EditAnywhere, Category="Camera|Growth", meta=(ClampMin="0", ClampMax="1"))
	float BodyScaleFramingWeight = 1.f;

	virtual void UpdateDesiredArmLocation(bool bDoTrace, bool bDoLocationLag, bool bDoRotationLag, float DeltaTime) override;

private:
	double GetMovingTargetWeight(double TimeScale, double Decay);
	FQuat ShortestRotation(const FQuat& Rotation);

	FQuat PreviousTargetRotation = FQuat::Identity;
	float ItemFeedbackHoldRemaining = 0.f;
	bool bHasCameraHistory = false;
};
