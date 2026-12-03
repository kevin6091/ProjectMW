#include "Data/MWItemDefinitionData.h"

#include "System/MWAssetManager.h"

UMWItemDefinitionData* UMWItemDefinitionData::FindById(EMWItemId Id)
{
	if (Id == EMWItemId::None)
	{
		return nullptr;
	}
	const FString Name = StaticEnum<EMWItemId>()->GetNameStringByValue(static_cast<int64>(Id));
	if (Name.IsEmpty())
	{
		return nullptr;
	}

	const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*FString::Printf(TEXT("Asset.Item.%s"), *Name)), false);
	UMWItemDefinitionData* Definition = Tag.IsValid()
		? UMWAssetManager::Get().LoadAssetSynchronous<UMWItemDefinitionData>(Tag) : nullptr;
	return Definition && Definition->ItemId == Id && Definition->HasValidDefinition() ? Definition : nullptr;
}

bool UMWItemDefinitionData::HasValidDefinition() const
{
	const auto IsPositive = [](float Value) { return FMath::IsFinite(Value) && Value > 0.f; };
	const auto IsNonNegative = [](float Value) { return FMath::IsFinite(Value) && Value >= 0.f; };
	const bool bHasMountedSequence = !Presentation.VisualClass.IsNull() && !Presentation.Attach.IsNull()
		&& !Presentation.Use.IsNull() && !Presentation.Detach.IsNull();
	switch (ItemId)
	{
	case EMWItemId::Booster:
		return IsPositive(SpeedBoost.Duration)
			&& FMath::IsFinite(SpeedBoost.SpeedMultiplier) && SpeedBoost.SpeedMultiplier >= 1.f
			&& FMath::IsFinite(SpeedBoost.AccelerationMultiplier) && SpeedBoost.AccelerationMultiplier >= 1.f;
	case EMWItemId::Hammer:
		return bHasMountedSequence && AreaHit.UsesPerGrant > 0
			&& IsPositive(AreaHit.ImpactDelay) && IsPositive(AreaHit.UseDuration)
			&& AreaHit.UseDuration >= AreaHit.ImpactDelay
			&& (AreaHit.CenterOffsetFromFront == -1.f || IsNonNegative(AreaHit.CenterOffsetFromFront))
			&& IsPositive(AreaHit.Radius) && IsPositive(AreaHit.HalfHeight) && IsPositive(AreaHit.KnockbackSpeed)
			&& IsNonNegative(AreaHit.ControlLockDuration) && IsNonNegative(AreaHit.SpinDegrees);
	case EMWItemId::GrowPotion:
		return bHasMountedSequence && FMath::IsWithinInclusive(Growth.SizeMultiplier, 1.f, 10.f)
			&& FMath::IsFinite(Growth.MassMultiplier) && Growth.MassMultiplier >= 1.f && IsPositive(Growth.Duration)
			&& FMath::IsWithinInclusive(Growth.TransitionDuration, 0.f, Growth.Duration);
	case EMWItemId::MineLayer:
		return bHasMountedSequence && IsPositive(Mine.PlacementDelay) && IsPositive(Mine.ArmingDelay)
			&& FMath::IsFinite(Mine.Lifetime) && Mine.Lifetime > Mine.ArmingDelay
			&& IsPositive(Mine.PlacementClearance) && IsPositive(Mine.GroundSearchDistance)
			&& IsPositive(Mine.TriggerRadius) && IsPositive(Mine.KnockbackSpeed)
			&& IsNonNegative(Mine.UpwardKnockbackSpeed) && IsNonNegative(Mine.ControlLockDuration);
	case EMWItemId::MortarLauncher:
		return bHasMountedSequence && !Ballistic.MuzzleOffset.ContainsNaN() && IsPositive(Ballistic.LaunchSpeed)
			&& FMath::IsWithinInclusive(Ballistic.LaunchPitch, -90.f, 90.f) && IsPositive(Ballistic.GravityScale)
			&& IsPositive(Ballistic.ProjectileRadius) && IsPositive(Ballistic.MaxFlightTime) && Ballistic.SamplesPerSecond > 0
			&& Ballistic.TraceChannel < ECC_MAX && Ballistic.ProjectileMesh && !Ballistic.ProjectileMeshRotation.ContainsNaN()
			&& IsPositive(Ballistic.ImpactRadius) && IsPositive(Ballistic.KnockbackSpeed)
			&& IsNonNegative(Ballistic.ControlLockDuration) && IsNonNegative(Ballistic.PreviewThickness);
	default:
		return false;
	}
}
