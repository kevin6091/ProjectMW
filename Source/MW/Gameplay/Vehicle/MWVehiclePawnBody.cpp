#include "Gameplay/Vehicle/MWVehiclePawn.h"

#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "Gameplay/Vehicle/MWVehicleMovementComponent.h"

bool AMWVehiclePawn::FindDrivingSurface(const FVector& Position, double SearchDistance, FHitResult& OutHit, bool bSearchAbove) const
{
	const FVector Up = GetActorUpVector();
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(MWDrivingSurface), false, this);
	const FVector Start = bSearchAbove ? Position + Up * SearchDistance : Position;
	return GetWorld()->LineTraceSingleByChannel(OutHit, Start, Position - Up * SearchDistance,
		UMWVehicleMovementComponent::VehicleGroundChannel, Query)
		&& OutHit.IsValidBlockingHit()
		&& FVector::DotProduct(OutHit.ImpactNormal, Up) >=
			FMath::Cos(FMath::DegreesToRadians(VehicleMovement->DriveConfig.MaxGroundAngle));
}

bool AMWVehiclePawn::SetBodyMultipliers(float Size, float Mass, float TransitionDuration)
{
	if (!HasAuthority() || !FMath::IsFinite(Size) || !FMath::IsFinite(Mass) || Size < 1.f || Mass < 1.f
		|| !FMath::IsFinite(TransitionDuration) || TransitionDuration < 0.f)
	{
		return false;
	}
	if (Size == BodySizeMultiplier && Mass == BodyMassMultiplier)
	{
		BodyTransition = {};
		return true;
	}

	// 전환을 시작하기 전에 목표 크기의 충돌체가 들어갈 공간을 확인한다.
	FVector Target;
	if (!FindBodyResizeLocation(Size, Target))
	{
		return false;
	}
	if (TransitionDuration > 0.f)
	{
		BodyTransition = {BodySizeMultiplier, BodyMassMultiplier, Size, Mass, TransitionDuration};
		return true;
	}

	BodyTransition = {};
	ResizeBodyAt(Size, Mass, Target);
	ResetDriveStream();
	return true;
}

void AMWVehiclePawn::TickBodyTransition(float DeltaSeconds)
{
	if (!HasAuthority() || BodyTransition.Duration <= 0.f)
	{
		return;
	}
	const float Elapsed = FMath::Min(BodyTransition.Elapsed + DeltaSeconds, BodyTransition.Duration);
	const float Alpha = FMath::SmoothStep(0.f, BodyTransition.Duration, Elapsed);
	const float Size = FMath::Lerp(BodyTransition.StartSize, BodyTransition.TargetSize, Alpha);
	const float Mass = FMath::Lerp(BodyTransition.StartMass, BodyTransition.TargetMass, Alpha);
	FVector Target;
	// 움직이는 차량이 확대 경로로 들어오면 밀어내지 않고 공간이 날 때까지 현재 크기를 유지한다.
	if (FindBodyResizeLocation(Size, Target))
	{
		ResizeBodyAt(Size, Mass, Target);
		BodyTransition.Elapsed = Elapsed;
		if (Elapsed >= BodyTransition.Duration)
		{
			BodyTransition = {};
		}
	}
}

bool AMWVehiclePawn::FindBodyResizeLocation(float Size, FVector& Target) const
{
	const double Ratio = static_cast<double>(Size) / BodySizeMultiplier;
	const FVector Location = GetActorLocation();
	const FQuat Rotation = GetActorQuat();
	const FVector Extent = CollisionRoot->GetScaledBoxExtent();
	Target = Location;
	if (Ratio != 1.0)
	{
		// 바퀴 밑면을 기준으로 크기를 바꿔 착지 직전에도 새 차체가 노면으로 파고들지 않는다.
		const FVector Normal = VehicleMovement->IsGrounded() ? VehicleMovement->GroundNormal : GetActorUpVector();
		double Support = VehicleMovement->CalculateBoxSupportRadius(Extent, Rotation, Normal);
		for (const USphereComponent* Wheel : WheelSuspensionCollisions)
		{
			Support = FMath::Max(Support, Wheel->GetScaledSphereRadius()
				+ FVector::DotProduct(Location - Wheel->GetComponentLocation(), Normal));
		}
		Target += Normal * Support * (Ratio - 1.0);
	}

	if (Ratio > 1.0)
	{
		const FCollisionQueryParams Query(SCENE_QUERY_STAT(MWVehicleBodyGrowth), false, this);
		const FCollisionResponseParams Responses(CollisionRoot->GetCollisionResponseToChannels());
		if (GetWorld()->OverlapBlockingTestByChannel(Target, Rotation, CollisionRoot->GetCollisionObjectType(),
			FCollisionShape::MakeBox(Extent * Ratio), Query, Responses))
		{
			return false;
		}
	}
	return true;
}

void AMWVehiclePawn::ResizeBodyAt(float Size, float Mass, const FVector& Target)
{
	const float PreviousSize = BodySizeMultiplier;
	if (Size > PreviousSize)
	{
		SetActorLocation(Target, false, nullptr, ETeleportType::TeleportPhysics);
	}
	ApplyBodyMultipliers(Size, Mass);
	if (Size < PreviousSize)
	{
		SetActorLocation(Target, true, nullptr, ETeleportType::TeleportPhysics);
	}
}

void AMWVehiclePawn::ApplyBodyMultipliers(float Size, float Mass)
{
	if (Size != BodySizeMultiplier)
	{
		const double Ratio = static_cast<double>(Size) / BodySizeMultiplier;
		BodySizeMultiplier = Size;
		SetActorScale3D(GetActorScale3D() * Ratio);
	}
	BodyMassMultiplier = Mass;
}
