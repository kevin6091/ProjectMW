#include "Gameplay/Vehicle/MWVehicleSpringArmComponent.h"

#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "Gameplay/Vehicle/MWVehiclePawn.h"
#include "PhysicsEngine/PhysicsSettings.h"

double UMWVehicleSpringArmComponent::GetMovingTargetWeight(double TimeScale, double Decay)
{
	// 아주 짧은 프레임에서도 1-exp(-x)의 소수점 손실과 0으로 나누는 일을 피한다.
	if (TimeScale < 0.0001)
	{
		return 1.0 - TimeScale * 0.5 + TimeScale * TimeScale / 6.0;
	}
	return (1.0 - Decay) / TimeScale;
}

FQuat UMWVehicleSpringArmComponent::ShortestRotation(const FQuat& Rotation)
{
	const FQuat Normalized = Rotation.GetNormalized();
	return Normalized.W < 0.0 ? Normalized * -1.0 : Normalized;
}

void UMWVehicleSpringArmComponent::ResetCameraLag()
{
	bHasCameraHistory = false;
	ItemFeedbackHoldRemaining = 0.f;
}

void UMWVehicleSpringArmComponent::HoldItemFeedback(float Duration)
{
	ItemFeedbackHoldRemaining = FMath::Max(ItemFeedbackHoldRemaining, Duration);
}

void UMWVehicleSpringArmComponent::UpdateDesiredArmLocation(bool bDoTrace, bool bDoLocationLag,
	bool bDoRotationLag, float DeltaTime)
{
	// 카메라 추적 시간만 잠깐 멈춘다. 차량 물리와 경기 시간은 계속 진행한다.
	const float HeldTime = FMath::Min(FMath::Max(DeltaTime, 0.f), ItemFeedbackHoldRemaining);
	ItemFeedbackHoldRemaining -= HeldTime;
	// 남은 시간이 이번 프레임보다 짧아도 표시에서는 멈춘 자세를 한 번 보여 준다.
	DeltaTime = HeldTime > 0.f ? 0.f : DeltaTime;
	if (bClampToMaxPhysicsDeltaTime)
	{
		DeltaTime = FMath::Min(DeltaTime, UPhysicsSettings::Get()->MaxPhysicsDeltaTime);
	}
	// 차체 전환의 보간을 그대로 따라가되 카메라가 물러나는 양은 프레이밍 설정으로 줄인다.
	const AMWVehiclePawn* Vehicle = Cast<AMWVehiclePawn>(GetOwner());
	const float BodyScale = Vehicle ? Vehicle->GetBodySizeMultiplier() : 1.f;
	const float FramingScale = FMath::Lerp(1.f, BodyScale, FMath::Clamp(BodyScaleFramingWeight, 0.f, 1.f));
	const float ArmLength = TargetArmLength * FramingScale;
	const FVector ArmOrigin = GetComponentLocation() + TargetOffset * FramingScale;
	const FQuat TargetRotation = GetTargetRotation().Quaternion();
	FVector DesiredLocation = ArmOrigin;
	FQuat DesiredRotation = TargetRotation;

	if (bHasCameraHistory && DeltaTime <= 0.f)
	{
		// 일시 정지처럼 시간이 진행되지 않은 틱에서 Lag가 갑자기 사라지지 않게 한다.
		DesiredLocation = HeldTime > 0.f || (bDoLocationLag && CameraLagSpeed > 0.f) ? PreviousDesiredLoc : ArmOrigin;
		DesiredRotation = HeldTime > 0.f || (bDoRotationLag && CameraRotationLagSpeed > 0.f)
			? PreviousDesiredRot.Quaternion() : TargetRotation;
	}
	else if (bHasCameraHistory)
	{
		// 이전 목표와 현재 목표 사이가 직선으로 움직였다고 가정한 지수 감쇠의 해를 사용한다.
		// 등속 주행 시 뒤따르는 거리가 FPS에 따라 달라지지 않으므로 차체와 카메라가 흔들리지 않는다.
		if (bDoLocationLag && CameraLagSpeed > 0.f)
		{
			const double TimeScale = CameraLagSpeed * static_cast<double>(DeltaTime);
			const double Decay = FMath::Exp(-TimeScale);
			const double TargetWeight = GetMovingTargetWeight(TimeScale, Decay);
			DesiredLocation += (PreviousDesiredLoc - PreviousArmOrigin) * Decay
				- (ArmOrigin - PreviousArmOrigin) * TargetWeight;
		}
		if (bDoRotationLag && CameraRotationLagSpeed > 0.f)
		{
			const double TimeScale = CameraRotationLagSpeed * static_cast<double>(DeltaTime);
			const double Decay = FMath::Exp(-TimeScale);
			const double TargetWeight = GetMovingTargetWeight(TimeScale, Decay);
			const FQuat PreviousError = ShortestRotation(PreviousDesiredRot.Quaternion() * PreviousTargetRotation.Inverse());
			const FQuat TargetDelta = ShortestRotation(TargetRotation * PreviousTargetRotation.Inverse());
			// 회전 차이를 가장 짧은 방향으로 풀어 Yaw가 -180/180도를 지날 때도 연속성을 유지한다.
			const FQuat ErrorLog = PreviousError.Log() * Decay - TargetDelta.Log() * TargetWeight;
			DesiredRotation = (ErrorLog.Exp() * TargetRotation).GetNormalized();
		}
	}

	if (bDoLocationLag && CameraLagMaxDistance > 0.f)
	{
		DesiredLocation = ArmOrigin + (DesiredLocation - ArmOrigin).GetClampedToMaxSize(CameraLagMaxDistance);
	}
	PreviousArmOrigin = ArmOrigin;
	PreviousTargetRotation = TargetRotation;
	PreviousDesiredLoc = DesiredLocation;
	PreviousDesiredRot = DesiredRotation.Rotator();
	bHasCameraHistory = true;

#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
	if (bDrawDebugLagMarkers)
	{
		DrawDebugSphere(GetWorld(), ArmOrigin, 5.f, 8, FColor::Green);
		DrawDebugSphere(GetWorld(), DesiredLocation, 5.f, 8, FColor::Yellow);
	}
#endif

	DesiredLocation -= DesiredRotation.GetForwardVector() * ArmLength;
	DesiredLocation += DesiredRotation.RotateVector(SocketOffset * FramingScale);
	FVector ResultLocation = DesiredLocation;
	UnfixedCameraPosition = DesiredLocation;
	bIsCameraFixed = false;
	if (bDoTrace && ArmLength != 0.f)
	{
		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(MWVehicleCamera), false, GetOwner());
		FHitResult Hit;
		GetWorld()->SweepSingleByChannel(Hit, ArmOrigin, DesiredLocation, FQuat::Identity, ProbeChannel,
			FCollisionShape::MakeSphere(ProbeSize), QueryParams);
		ResultLocation = BlendLocations(DesiredLocation, Hit.Location, Hit.bBlockingHit, DeltaTime);
		bIsCameraFixed = ResultLocation != DesiredLocation;
	}
	const FTransform CameraTransform(DesiredRotation, ResultLocation);
	const FTransform RelativeCameraTransform = CameraTransform.GetRelativeTransform(GetComponentTransform());
	RelativeSocketLocation = RelativeCameraTransform.GetLocation();
	RelativeSocketRotation = RelativeCameraTransform.GetRotation();
	UpdateChildTransforms();
}
