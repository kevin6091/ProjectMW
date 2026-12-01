#include "Gameplay/Vehicle/MWVehicleNetworkTypes.h"

bool FMWVehicleDriveSnapshot::NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess)
{
	Ar << StreamId;
	Ar << Revision;
	Ar << LastProcessedMoveId;
	Ar.SerializeIntPacked(TrackHazardImpactId);
	uint8 Allowed = bDriveAllowed ? 1 : 0;
	Ar.SerializeBits(&Allowed, 1);
	if (Ar.IsLoading())
	{
		bDriveAllowed = Allowed != 0;
	}
	uint8 FinishCollisionDisabled = bFinishCollisionDisabled ? 1 : 0;
	Ar.SerializeBits(&FinishCollisionDisabled, 1);
	if (Ar.IsLoading())
	{
		bFinishCollisionDisabled = FinishCollisionDisabled != 0;
	}
	Ar << RoundEpoch;
	bool bLocationSuccess = false;
	bool bVelocitySuccess = false;
	Location.NetSerialize(Ar, Map, bLocationSuccess);
	Rotation.SerializeCompressedShort(Ar);
	Velocity.NetSerialize(Ar, Map, bVelocitySuccess);
	uint8 Grounded = bGrounded ? 1 : 0;
	Ar.SerializeBits(&Grounded, 1);
	if (Ar.IsLoading())
	{
		bGrounded = Grounded != 0;
	}
	uint8 RolloverRecovering = bRolloverRecovering ? 1 : 0;
	Ar.SerializeBits(&RolloverRecovering, 1);
	if (Ar.IsLoading())
	{
		bRolloverRecovering = RolloverRecovering != 0;
	}
	bool bGroundNormalSuccess = false;
	GroundNormal.NetSerialize(Ar, Map, bGroundNormalSuccess);
	Ar << ImpactYawRate;
	uint8 ItemControlLocked = ItemControlLockRemaining > 0.f ? 1 : 0;
	Ar.SerializeBits(&ItemControlLocked, 1);
	if (ItemControlLocked)
	{
		Ar << ItemControlLockRemaining;
		Ar << ItemSpinYawRate;
	}
	else if (Ar.IsLoading())
	{
		ItemControlLockRemaining = 0.f;
		ItemSpinYawRate = 0.f;
	}
	// 소유자의 재실행이 같은 높이 감쇠에서 시작하도록 전달한다.
	Ar << SuspensionSpeed;
	// 커지기 전환 중인 크기와 질량을 주행 상태와 같은 시각으로 보내고, 기본 배율은 생략한다.
	uint8 Resized = SizeMultiplier != 1.f || MassMultiplier != 1.f ? 1 : 0;
	Ar.SerializeBits(&Resized, 1);
	if (Resized)
	{
		Ar << SizeMultiplier;
		Ar << MassMultiplier;
	}
	else if (Ar.IsLoading())
	{
		SizeMultiplier = 1.f;
		MassMultiplier = 1.f;
	}
	Ar << ServerTimeSeconds;
	bOutSuccess = bLocationSuccess && bVelocitySuccess && bGroundNormalSuccess && !Ar.IsError();
	return true;
}
