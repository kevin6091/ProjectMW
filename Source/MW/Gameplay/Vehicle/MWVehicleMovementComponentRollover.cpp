#include "Gameplay/Vehicle/MWVehicleMovementComponent.h"
#include "Gameplay/Vehicle/MWVehiclePawn.h"

#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/ScopedMovementUpdate.h"
#include "Engine/World.h"

void UMWVehicleMovementComponent::ResetRolloverRecovery()
{
	RolloverRecovery.Reset();
	LastRolloverSampleTime.Reset();
	RolloverCandidateSince.Reset();
	LastGroundedForward = FVector::ZeroVector;
}

bool UMWVehicleMovementComponent::TryStartRolloverRecovery(double SampleTime)
{
	if (RolloverRecovery.IsSet())
	{
		return false;
	}

	const AMWVehiclePawn* Vehicle = Cast<AMWVehiclePawn>(PawnOwner);
	if (!Vehicle || !Vehicle->HasAuthority() || !Vehicle->CanDrive() || !bDriveConfigReady
		|| !UpdatedPrimitive || DriveConfig.RolloverRecoveryDelay <= 0.f)
	{
		ResetRolloverRecovery();
		return false;
	}

	if (bGrounded || TrackLiftBase.IsValid())
	{
		// 루프나 리프트가 차체를 지지하면 주행 중인 자세로 취급한다.
		ResetRolloverRecovery();
		if (bGrounded)
		{
			LastGroundedForward = UpdatedPrimitive->GetForwardVector();
		}
		return false;
	}

	const FCollisionShape Shape = UpdatedPrimitive->GetCollisionShape();
	if (!Shape.IsBox())
	{
		ResetRolloverRecovery();
		return false;
	}

	const FVector Extent = Shape.GetBox();
	const FVector Location = UpdatedPrimitive->GetComponentLocation();
	const FQuat Rotation = UpdatedPrimitive->GetComponentQuat();
	const double Elapsed = LastRolloverSampleTime.IsSet() ? SampleTime - LastRolloverSampleTime.GetValue() : 0.0;

	// 충돌로 갈 곳이 없어도 내부 속도는 남을 수 있다. 실제 이동과 회전에서 차체 끝이 움직인 거리를 추정한다.
	const double Travel = FVector::Distance(Location, LastRolloverLocation)
		+ Extent.Size() * Rotation.AngularDistance(LastRolloverRotation);
	LastRolloverSampleTime = SampleTime;
	LastRolloverLocation = Location;
	LastRolloverRotation = Rotation;

	FHitResult Support;
	if (Elapsed <= 0.0 || Travel > DriveConfig.RolloverRecoveryMaxSpeed * Elapsed
		|| !FindRolloverSupport(Extent, DriveConfig.RolloverRecoveryMinTilt, Support))
	{
		RolloverCandidateSince.Reset();
		return false;
	}

	if (!RolloverCandidateSince.IsSet())
	{
		RolloverCandidateSince = SampleTime;
	}
	if (SampleTime - RolloverCandidateSince.GetValue() < DriveConfig.RolloverRecoveryDelay)
	{
		return false;
	}
	if (!TryBeginRolloverRecovery(Extent, Support))
	{
		// 막힌 위치에서 매 검사마다 전체 회전을 다시 스윕하지 않는다.
		RolloverCandidateSince = SampleTime;
		return false;
	}
	return true;
}

bool UMWVehicleMovementComponent::TryStartManualRolloverRecovery()
{
	if (!bDriveConfigReady || !IsValid(UpdatedPrimitive) || RolloverRecovery.IsSet()
		|| bGrounded || TrackLiftBase.IsValid())
	{
		return false;
	}

	const FCollisionShape Shape = UpdatedPrimitive->GetCollisionShape();
	if (!Shape.IsBox())
	{
		return false;
	}

	// 수동 요청은 대기와 자동 전복 각도를 건너뛴다. 정상 접지 각도를 벗어난 차만 가까운 노면에서 세운다.
	const FVector Extent = Shape.GetBox();
	FHitResult Support;
	return FindRolloverSupport(Extent, DriveConfig.MaxGroundAngle, Support)
		&& (TryBeginRolloverRecovery(Extent, Support) || TryStartRolloverRecoveryFromNearbyPose(Extent, Support));
}

bool UMWVehicleMovementComponent::TryStartRolloverRecoveryFromNearbyPose(const FVector& Extent, const FHitResult& Support)
{
	const FVector Start = UpdatedPrimitive->GetComponentLocation();
	const FQuat Rotation = UpdatedPrimitive->GetComponentQuat();
	const FQuat Upright = MakeGroundRotation(Rotation, Support.ImpactNormal, LastGroundedForward);
	const FVector Directions[] = {Upright.GetAxisY(), -Upright.GetAxisY(), Upright.GetAxisX(), -Upright.GetAxisX()};

	// 가까운 후보부터 검사하고 이동 범위를 각 방향의 차체 반경으로 제한한다.
	constexpr int32 ClearanceSteps = 4;
	for (int32 Step = 1; Step <= ClearanceSteps; ++Step)
	{
		for (const FVector& Direction : Directions)
		{
			const double Limit = CalculateBoxSupportRadius(Extent, Upright, Direction);
			const FVector Offset = Direction * (Limit * Step / ClearanceSteps);
			FScopedMovementUpdate ScopedMove(UpdatedPrimitive, EScopedUpdate::DeferredUpdates);
			FHitResult Hit;
			SafeMoveUpdatedComponent(Offset, Rotation, true, Hit);
			if (!IsValid(UpdatedPrimitive))
			{
				ScopedMove.RevertMove();
				return false;
			}

			// 초기 겹침 보정이 발생했다면 실제 도착점에서 노면과 차체 공간을 다시 검사한다.
			const FVector Location = UpdatedPrimitive->GetComponentLocation();
			const FVector Delta = Location - Start;
			FHitResult NearbySupport;
			if (!Hit.bStartPenetrating && !Hit.IsValidBlockingHit() && FVector::DotProduct(Delta, Direction) > UE_SMALL_NUMBER
				&& Delta.Size() <= Limit + UE_KINDA_SMALL_NUMBER && !IsVehiclePoseBlocked(Location, Rotation)
				&& FindRolloverSupport(Extent, DriveConfig.MaxGroundAngle, NearbySupport)
				&& TryBeginRolloverRecovery(Extent, NearbySupport))
			{
				return true;
			}
			ScopedMove.RevertMove();
		}
	}
	return false;
}

bool UMWVehicleMovementComponent::TryBeginRolloverRecovery(const FVector& Extent, const FHitResult& Support)
{
	FRolloverRecovery Recovery;
	Recovery.StartRotation = UpdatedPrimitive->GetComponentQuat();
	Recovery.UprightRotation = MakeGroundRotation(Recovery.StartRotation, Support.ImpactNormal, LastGroundedForward);
	Recovery.SupportPoint = Support.ImpactPoint;
	Recovery.SupportNormal = Support.ImpactNormal;
	Recovery.SupportComponent = Support.GetComponent();

	// 처음부터 벽에 막혀 있다면 중간에 차체가 걸리지 않도록 전체 경로를 먼저 검사한다.
	FScopedMovementUpdate Preview(UpdatedPrimitive, EScopedUpdate::DeferredUpdates);
	const bool bClear = TryApplyRolloverPose(Extent, Recovery, Recovery.UprightRotation);
	Preview.RevertMove();
	if (!bClear)
	{
		return false;
	}

	// 주행을 멈추고 서버가 이후 프레임마다 차체와 충돌체를 함께 회전시킨다.
	RolloverRecovery = Recovery;
	StopMovementImmediately();
	ResetDriveInput();
	UpdateComponentVelocity();
	return true;
}

bool UMWVehicleMovementComponent::AdvanceRolloverRecovery(float DeltaTime)
{
	const AMWVehiclePawn* Vehicle = CastChecked<AMWVehiclePawn>(PawnOwner);
	const UPrimitiveComponent* Support = RolloverRecovery->SupportComponent.Get();
	if (!Vehicle->CanDrive() || !UpdatedPrimitive || !Support || !Support->IsQueryCollisionEnabled())
	{
		ResetRolloverRecovery();
		return true;
	}

	const FCollisionShape Shape = UpdatedPrimitive->GetCollisionShape();
	if (!Shape.IsBox())
	{
		ResetRolloverRecovery();
		return true;
	}

	const double Duration = DriveConfig.RolloverRecoveryDuration;
	const double Elapsed = FMath::Min(RolloverRecovery->ElapsedTime + DeltaTime, Duration);
	// 시작과 끝의 회전 속도를 낮추고, 중간에서 가장 빠르게 세운다.
	const double Alpha = FMath::SmoothStep(0.0, 1.0, Elapsed / Duration);
	const FQuat Rotation = FQuat::Slerp(RolloverRecovery->StartRotation, RolloverRecovery->UprightRotation, Alpha);
	if (!TryApplyRolloverPose(Shape.GetBox(), RolloverRecovery.GetValue(), Rotation))
	{
		// 회전 도중 다른 차량이 들어오면 마지막 안전 자세에서 기다린다.
		return false;
	}
	if (!RolloverRecovery.IsSet())
	{
		// 이동 중 Overlap으로 체크포인트 복귀가 일어난 경우 새 자세를 유지한다.
		return true;
	}

	RolloverRecovery->ElapsedTime = Elapsed;
	if (Elapsed < Duration)
	{
		return false;
	}

	ResetRolloverRecovery();
	StopMovementImmediately();
	ResetDriveInput();
	// 바퀴가 내려온 자세에서 접지를 다시 찾아 다음 스텝부터 입력을 적용한다.
	UpdateGroundState();
	UpdateComponentVelocity();
	return true;
}

bool UMWVehicleMovementComponent::FindRolloverSupport(const FVector& Extent, float MinTilt, FHitResult& OutSupport) const
{
	const UWorld* World = GetWorld();
	if (!World || GetGravityZ() >= 0.f)
	{
		return false;
	}

	// 공중 이동이 쓰는 중력 축을 기준으로 찾는다. 정상 접지 검사는 계속 차체 Up을 기준으로 한다.
	const FVector GravityUp = FVector::UpVector;
	const FQuat Rotation = UpdatedPrimitive->GetComponentQuat();
	const double MinWorldTilt = FMath::Max(0.f, MinTilt - DriveConfig.MaxGroundAngle);
	if (FVector::DotProduct(Rotation.GetAxisZ(), GravityUp) > FMath::Cos(FMath::DegreesToRadians(MinWorldTilt)))
	{
		return false;
	}

	const double MinGroundDot = FMath::Cos(FMath::DegreesToRadians(static_cast<double>(DriveConfig.MaxGroundAngle)));
	const double MaxTiltDot = FMath::Cos(FMath::DegreesToRadians(static_cast<double>(MinTilt)));
	const FVector Location = UpdatedPrimitive->GetComponentLocation();
	const double TraceDistance = (Extent.Size() + DriveConfig.GroundProbeDistance) / MinGroundDot;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(VehicleRolloverSupport), false, PawnOwner);
	if (!World->LineTraceSingleByChannel(OutSupport, Location, Location - GravityUp * TraceDistance,
		VehicleGroundChannel, Params) || !OutSupport.IsValidBlockingHit())
	{
		return false;
	}

	const FVector Normal = OutSupport.ImpactNormal;
	if (FVector::DotProduct(Normal, GravityUp) < MinGroundDot
		|| FVector::DotProduct(Rotation.GetAxisZ(), Normal) > MaxTiltDot)
	{
		return false;
	}

	// 중앙에서 찾은 도로가 뒤집힌 박스의 표면과 실제로 가까워야 한다.
	const double Gap = FVector::DotProduct(Location - OutSupport.ImpactPoint, Normal)
		- CalculateBoxSupportRadius(Extent, Rotation, Normal);
	return Gap >= -DriveConfig.GroundProbeSafetyMargin && Gap <= DriveConfig.GroundProbeDistance;
}

bool UMWVehicleMovementComponent::TryApplyRolloverPose(const FVector& Extent, const FRolloverRecovery& Recovery,
	const FQuat& DesiredRotation)
{
	const FVector& Normal = Recovery.SupportNormal;
	const FVector Location = UpdatedPrimitive->GetComponentLocation();
	const FQuat Rotation = UpdatedPrimitive->GetComponentQuat();

	// 실제 Box와 도로 평면에서 여유 높이를 구한다. 같은 노면 위치에서만 차체를 세운다.
	const double PlaneDistance = FVector::DotProduct(Location - Recovery.SupportPoint, Normal);
	const double StartRadius = CalculateBoxSupportRadius(Extent, Rotation, Normal);
	const double EndRadius = CalculateBoxSupportRadius(Extent, DesiredRotation, Normal);
	const FVector StartLocation = Location + Normal * FMath::Max(0.0, StartRadius + DriveConfig.GroundClearance - PlaneDistance);
	const FVector EndLocation = Location + Normal * (EndRadius + DriveConfig.GroundClearance - PlaneDistance);
	if (IsVehiclePoseBlocked(EndLocation, DesiredRotation))
	{
		return false;
	}

	// 공간 확보, 회전, 경사면 높이 맞춤 중 한 단계라도 막히면 이동 전체를 되돌린다.
	FScopedMovementUpdate ScopedMove(UpdatedPrimitive, EScopedUpdate::DeferredUpdates);
	const bool bRequiresRotation = FMath::RadiansToDegrees(Rotation.AngularDistance(DesiredRotation)) > UE_KINDA_SMALL_NUMBER;
	if ((!StartLocation.Equals(Location, UE_KINDA_SMALL_NUMBER) && !TryMoveVehicleToPose(StartLocation, Rotation))
		|| (bRequiresRotation && !TryApplyGroundRotation(DesiredRotation, Normal, Extent))
		|| !TryMoveVehicleToPose(EndLocation, DesiredRotation))
	{
		ScopedMove.RevertMove();
		return false;
	}

	return true;
}
