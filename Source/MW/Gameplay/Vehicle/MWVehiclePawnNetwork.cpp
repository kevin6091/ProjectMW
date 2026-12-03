#include "Gameplay/Vehicle/MWVehiclePawn.h"
#include "Gameplay/Items/MWItemComponent.h"
#include "Gameplay/Vehicle/MWVehicleMovementComponent.h"
#include "Gameplay/Vehicle/MWVehicleSpringArmComponent.h"
#include "Gameplay/Vehicle/MWVehiclePresentationComponent.h"
#include "Gameplay/Track/MWTrackRuntimeComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "Misc/ScopeExit.h"
#include "Net/UnrealNetwork.h"
#include "LogChannel.h"
#include "System/GameState/MWGameplayGameState.h"

namespace
{
const UMWTrackRuntimeComponent* FindSnapshotLift(const FMWVehicleDriveSnapshot& Snapshot)
{
	const AActor* Track = Snapshot.TrackLiftBase.Get();
	return Track ? Track->FindComponentByClass<UMWTrackRuntimeComponent>() : nullptr;
}

FVector GetLiftPresentationLocation(const FMWVehicleDriveSnapshot& Snapshot)
{
	const UMWTrackRuntimeComponent* Lift = FindSnapshotLift(Snapshot);
	return Lift ? FVector(Snapshot.Location) + Lift->GetLiftWorldOffset() - FVector(Snapshot.TrackLiftOffset)
		: FVector(Snapshot.Location);
}

FVector ExtrapolateDriveLocation(const FVector& Location, const FVector& Velocity, double Lead, double PlanarLead)
{
	return Location + FVector(Velocity.X * PlanarLead, Velocity.Y * PlanarLead, Velocity.Z * Lead);
}

double GetPresentationCorrectionSpeed(double MovementSpeed)
{
	constexpr double MinimumSpeed = 120.0;
	constexpr double SpeedFraction = 0.15;
	return FMath::Max(MinimumSpeed, MovementSpeed * SpeedFraction);
}

double GetPlanarLead(double Lead, float ItemSpinYawRate, double ItemControlLockRemaining)
{
	return ItemSpinYawRate != 0.f ? FMath::Clamp(ItemControlLockRemaining, 0.0, Lead) : Lead;
}
}

bool AMWVehiclePawn::IsNewerSequence(uint32 Candidate, uint32 Previous)
{
	const uint32 Difference = Candidate - Previous;
	return Difference != 0 && Difference < (1u << 31);
}

bool AMWVehiclePawn::NeedsDriveCorrection(const FMWVehicleDriveSnapshot& Prediction, const FMWVehicleDriveSnapshot& Server)
{
	// 움직이는 중에는 작은 오차를 허용하고, 정지하면 복제 정밀도에 가깝게 맞춘다.
	const bool bStopped = Prediction.Velocity.IsNearlyZero(1.0) && Server.Velocity.IsNearlyZero(1.0)
		&& FMath::IsNearlyZero(Prediction.ImpactYawRate) && FMath::IsNearlyZero(Server.ImpactYawRate)
		&& FMath::IsNearlyZero(Prediction.ItemSpinYawRate) && FMath::IsNearlyZero(Server.ItemSpinYawRate);
	const double LocationTolerance = bStopped ? 0.15 : 3.0;
	const double RotationTolerance = bStopped ? 0.15 : 1.0;
	return !Prediction.Location.Equals(Server.Location, LocationTolerance)
		|| !Prediction.Rotation.Equals(Server.Rotation, RotationTolerance)
		|| !Prediction.Velocity.Equals(Server.Velocity, 5.f)
		|| Prediction.bGrounded != Server.bGrounded
		|| (Prediction.bGrounded && Server.bGrounded
			&& !Prediction.GroundNormal.Equals(Server.GroundNormal, GroundNormalTolerance))
		|| FMath::Abs(Prediction.ImpactYawRate - Server.ImpactYawRate) > 2.f
		|| Prediction.ItemSpinYawRate != Server.ItemSpinYawRate
		|| Prediction.SizeMultiplier != Server.SizeMultiplier || Prediction.MassMultiplier != Server.MassMultiplier
		|| (Prediction.ItemControlLockRemaining > 0.f) != (Server.ItemControlLockRemaining > 0.f)
		|| FMath::Abs(Prediction.ItemControlLockRemaining - Server.ItemControlLockRemaining) > DriveStep
		|| FMath::Abs(Prediction.SuspensionSpeed - Server.SuspensionSpeed) > 10.f;
}

bool AMWVehiclePawn::IsValidDriveInput(const FMWVehicleDriveInput& Input)
{
	return FMath::IsWithinInclusive(Input.Throttle, 0.f, 1.f)
		&& FMath::IsWithinInclusive(Input.Reverse, 0.f, 1.f)
		&& FMath::IsWithinInclusive(Input.Steering, -1.f, 1.f);
}

double AMWVehiclePawn::GetDriveServerTime() const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World->GetGameState();
	return !HasAuthority() && GameState ? GameState->GetServerWorldTimeSeconds() : World->GetTimeSeconds();
}

double AMWVehiclePawn::GetDrivePredictionTime() const
{
	// 미확인 입력 수에는 왕복 전송 시간이 포함된다. 이를 공개 시각에 더하면 상대를 미래로 예측하게 된다.
	return GetDriveServerTime() - FMath::Clamp(DriveStepTime, 0.f, DriveStep);
}

void AMWVehiclePawn::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AMWVehiclePawn, ServerDriveSnapshot);
	DOREPLIFETIME(AMWVehiclePawn, CheckpointBlinkStartedAt);
}

void AMWVehiclePawn::ResetDriveStream()
{
	ResetDrivePresentation();
	if (!HasAuthority())
	{
		return;
	}

	QueuedServerMoves.Reset();
	LastProcessedMoveId = 0;
	DriveStepTime = 0.f;
	SnapshotTime = 0.f;
	RemoteInputSilence = 0.f;
	RemoteInputGapTime = 0.f;
	bHadRemoteInput = false;
	bContactSnapshotPending = false;
	PublishDriveSnapshot(true);
	ForceNetUpdate();
}

void AMWVehiclePawn::OnRep_ServerDriveSnapshot()
{
	// 소유 차량은 서버 배율로 충돌과 예측을 보정한다. 원격 차량은 TickProxyDrive에서 보간한다.
	if (GetLocalRole() != ROLE_SimulatedProxy)
	{
		ApplyBodyMultipliers(ServerDriveSnapshot.SizeMultiplier, ServerDriveSnapshot.MassMultiplier);
	}
	// Controller가 없는 표시 차량도 동일한 충돌 해제/복원 경로를 실행한다.
	RefreshDrivePermission();
}

void AMWVehiclePawn::RequestManualRolloverRecovery()
{
	if (IsLocallyControlled() && CanDrive() && !IsItemControlLocked() && ServerDriveSnapshot.StreamId != 0)
	{
		ServerRequestManualRolloverRecovery(ServerDriveSnapshot.StreamId);
	}
}

void AMWVehiclePawn::ServerRequestManualRolloverRecovery_Implementation(uint32 StreamId)
{
	// 현재 소유 차량과 주행 스트림을 검증한다. 이전 복귀나 차량 교체에서 지연된 입력은 버린다.
	const auto* Driver = Cast<APlayerController>(GetController());
	if (!HasAuthority() || !Driver || Driver->GetPawn() != this
		|| StreamId == 0 || StreamId != ServerDriveSnapshot.StreamId || !CanDrive() || IsItemControlLocked())
	{
		return;
	}
	if (VehicleMovement->TryStartManualRolloverRecovery())
	{
		BeginRolloverDriveStream();
	}
}

void AMWVehiclePawn::BeginRolloverDriveStream()
{
	// 자동·수동 복원 모두 이전 입력 재생을 끊고 서버 중간 자세를 새 스트림으로 보낸다.
	DriveInput = FMWVehicleDriveInput{};
	ResetDriveStream();
}

bool AMWVehiclePawn::IsItemControlLocked() const
{
	return VehicleMovement && VehicleMovement->IsItemControlLocked();
}

void AMWVehiclePawn::ApplyItemHit(const FVector& KnockbackVelocity, float ControlLockDuration, float SpinDegrees,
	EMWItemId SourceItem)
{
	if (!HasAuthority() || !CanDrive() || KnockbackVelocity.ContainsNaN() || KnockbackVelocity.IsNearlyZero())
	{
		return;
	}

	constexpr float MaxItemKnockbackSpeed = 2000.f;
	// 커지기로 질량이 늘면 피격 속도와 회전 속도가 줄어든다. 입력 제한 시간은 별도로 계산한다.
	VehicleMovement->ApplyExternalVelocityChange(
		KnockbackVelocity.GetClampedToMaxSize(MaxItemKnockbackSpeed) / BodyMassMultiplier);

	if (FMath::IsFinite(ControlLockDuration) && ControlLockDuration > KINDA_SMALL_NUMBER && FMath::IsFinite(SpinDegrees))
	{
		const float PreviousDuration = VehicleMovement->ItemControlLockRemaining;
		const float Duration = FMath::Max(PreviousDuration, FMath::Min(ControlLockDuration, 3.f));
		VehicleMovement->ItemControlLockRemaining = Duration;
		if (SpinDegrees > 0.f)
		{
			const float SpinSign = FVector::DotProduct(KnockbackVelocity.GetSafeNormal(), GetActorRightVector())
				< -KINDA_SMALL_NUMBER ? -1.f : 1.f;
			VehicleMovement->ItemSpinYawRate = SpinSign * FMath::Clamp(SpinDegrees / Duration, 0.f, 1440.f) / BodyMassMultiplier;
		}
		else if (Duration > PreviousDuration)
		{
			// 지뢰나 박격포가 회전 중인 차량의 제한 시간을 늘려도 남은 회전량은 유지한다.
			VehicleMovement->ItemSpinYawRate *= PreviousDuration / Duration;
		}
	}
	PublishDriveSnapshot(false);
	ForceNetUpdate();
	if (SourceItem != EMWItemId::None && ItemComponent)
	{
		ItemComponent->ClientPresentItemFeedback(SourceItem, true);
	}
}

void AMWVehiclePawn::PublishDriveSnapshot(bool bNewStream)
{
	FMWVehicleDriveSnapshot Snapshot = ServerDriveSnapshot;
	VehicleMovement->CaptureDriveSnapshot(Snapshot);
	Snapshot.bDriveAllowed = bDriveAllowed;
	Snapshot.bFinishCollisionDisabled = bFinishCollisionDisabled;
	Snapshot.TrackHazardImpactId = TrackHazardImpactId;
	const auto* GS = GetWorld()->GetGameState<AMWGameplayGameState>();
	Snapshot.RoundEpoch = GS ? GS->GetProgressRef().RoundEpoch : 0;

	if (!bNewStream
		&& Snapshot.LastProcessedMoveId == LastProcessedMoveId
		&& Snapshot.TrackHazardImpactId == ServerDriveSnapshot.TrackHazardImpactId
		&& Snapshot.bDriveAllowed == ServerDriveSnapshot.bDriveAllowed
		&& Snapshot.bFinishCollisionDisabled == ServerDriveSnapshot.bFinishCollisionDisabled
		&& Snapshot.RoundEpoch == ServerDriveSnapshot.RoundEpoch
		&& Snapshot.Location == ServerDriveSnapshot.Location
		&& Snapshot.TrackLiftBase == ServerDriveSnapshot.TrackLiftBase
		&& Snapshot.TrackLiftOffset == ServerDriveSnapshot.TrackLiftOffset
		&& Snapshot.Rotation == ServerDriveSnapshot.Rotation
		&& Snapshot.Velocity == ServerDriveSnapshot.Velocity
		&& Snapshot.ImpactYawRate == ServerDriveSnapshot.ImpactYawRate
		&& Snapshot.ItemControlLockRemaining == ServerDriveSnapshot.ItemControlLockRemaining
		&& Snapshot.ItemSpinYawRate == ServerDriveSnapshot.ItemSpinYawRate
		&& Snapshot.SuspensionSpeed == ServerDriveSnapshot.SuspensionSpeed
		&& Snapshot.SizeMultiplier == ServerDriveSnapshot.SizeMultiplier
		&& Snapshot.MassMultiplier == ServerDriveSnapshot.MassMultiplier
		&& Snapshot.bGrounded == ServerDriveSnapshot.bGrounded
		&& Snapshot.bRolloverRecovering == ServerDriveSnapshot.bRolloverRecovering
		&& (!Snapshot.bGrounded || Snapshot.GroundNormal.Equals(ServerDriveSnapshot.GroundNormal, GroundNormalTolerance)))
	{
		return;
	}

	if (bNewStream && ++Snapshot.StreamId == 0)
	{
		// 0은 아직 서버 상태를 받은 적 없는 클라이언트에 예약한다.
		++Snapshot.StreamId;
	}
	Snapshot.LastProcessedMoveId = LastProcessedMoveId;
	Snapshot.ServerTimeSeconds = GetDriveServerTime();
	++Snapshot.Revision;
	ServerDriveSnapshot = Snapshot;
}

void AMWVehiclePawn::TickNetworkDrive(float DeltaTime)
{
	if (HasAuthority())
	{
		TickAuthorityDrive(DeltaTime);
		return;
	}

	const bool bPredicting = GetLocalRole() == ROLE_AutonomousProxy && IsLocallyControlled();
	if (bPredicting != bWasPredicting)
	{
		AppliedStreamId = 0;
		AppliedRevision = 0;
		DriveStepTime = 0.f;
		SendTime = 0.f;
		PredictedMoves.Reset();
		PredictedContactMotions.Reset();
		LastAckedContactMotions.Reset();
		ProxySnapshots.Reset();
		bPredictionBufferFull = false;
		ResetDrivePresentation();
		bWasPredicting = bPredicting;
	}

	if (ServerDriveSnapshot.StreamId == 0)
	{
		return;
	}
	if (bPredicting && !ServerDriveSnapshot.bRolloverRecovering)
	{
		if (!ProxySnapshots.IsEmpty())
		{
			// 복원 재생이 끝난 소유자는 최신 서버 자세·ACK에서 다시 예측한다.
			ProxySnapshots.Reset();
			AppliedStreamId = 0;
		}
		TickPredictedDrive(DeltaTime);
	}
}

void AMWVehiclePawn::ServerSubmitDriveMoves_Implementation(uint32 StreamId, const TArray<FMWVehicleMoveCommand>& Moves)
{
	RefreshDrivePermission();
	if (VehicleMovement->RolloverRecovery.IsSet() || !CanDrive()
		|| StreamId != ServerDriveSnapshot.StreamId || StreamId == 0 || !GetNetConnection()
		|| !IsPlayerControlled() || IsLocallyControlled() || Moves.Num() > MaxMovesPerPacket)
	{
		return;
	}

	for (const FMWVehicleMoveCommand& Move : Moves)
	{
		// 엔진이 RPC 소유 연결을 확인한다. 서버는 현재 스트림의 미처리 입력만 보관한다.
		const uint32 Ahead = Move.MoveId - LastProcessedMoveId;
		if (Ahead == 0 || Ahead > MaxPendingMoves || QueuedServerMoves.Contains(Move.MoveId) || !IsValidDriveInput(Move.Input))
		{
			continue;
		}
		QueuedServerMoves.Add(Move.MoveId, Move.Input);
		RemoteInputSilence = 0.f;
		bHadRemoteInput = true;
	}
}

void AMWVehiclePawn::TickAuthorityDrive(float DeltaTime)
{
	if (VehicleMovement->RolloverRecovery.IsSet())
	{
		return;
	}
	if (!CanDrive())
	{
		// Tick과 스냅샷 경로는 유지한다. 중력·관성·다른 차량의 충격만 차단한다.
		VehicleMovement->ResetDriveInput();
		VehicleMovement->StopMovementImmediately();
		DriveStepTime = 0.f;
		PublishDriveSnapshot();
		return;
	}
	const bool bRemoteDriver = IsPlayerControlled() && !IsLocallyControlled();
	if (bRemoteDriver && bHadRemoteInput)
	{
		RemoteInputSilence += DeltaTime;
		if (RemoteInputSilence >= RemoteInputTimeout)
		{
			// 오래 끊긴 스트림을 폐기하고, 새 입력이 도착할 때까지 중립 입력으로 진행한다.
			UE_LOG(LogMWVehicleNet, Verbose, TEXT("%s drive stream %u reset: input timeout at ACK %u"),
				*GetName(), ServerDriveSnapshot.StreamId, LastProcessedMoveId);
			ResetDriveStream();
		}
	}

	const bool bWasSpinning = VehicleMovement->ItemSpinYawRate != 0.f;
	DriveStepTime = FMath::Min(DriveStepTime + DeltaTime, MaxDriveStepTime);
	while (DriveStepTime >= DriveStep)
	{
		FMWVehicleDriveInput StepInput;
		if (bRemoteDriver && bHadRemoteInput)
		{
			// 누락된 순번은 재전송을 기다린다. 한 틱에 쓸 시간은 서버에서만 적립한다.
			const uint32 ExpectedMove = LastProcessedMoveId + 1;
			if (!QueuedServerMoves.RemoveAndCopyValue(ExpectedMove, StepInput))
			{
				// 뒤 순번만 계속 도착하면 입력 침묵 타이머가 초기화된다. 같은 누락은 별도로 센다.
				if (!QueuedServerMoves.IsEmpty())
				{
					RemoteInputGapTime += DeltaTime;
					if (RemoteInputGapTime >= RemoteInputTimeout)
					{
						UE_LOG(LogMWVehicleNet, Verbose, TEXT("%s drive stream %u reset: missing move %u (%d queued)"),
							*GetName(), ServerDriveSnapshot.StreamId, ExpectedMove, QueuedServerMoves.Num());
						ResetDriveStream();
					}
				}
				break;
			}
			RemoteInputGapTime = 0.f;
			LastProcessedMoveId = ExpectedMove;
		}
		else if (!bRemoteDriver && GetController())
		{
			StepInput = DriveInput;
		}
		VehicleMovement->SetDriveInput(StepInput);
		PreviousDriveTransform = CollisionRoot->GetComponentTransform();
		bHasPreviousDriveTransform = true;
		VehicleMovement->SimulateDriveStep(DriveStep);
		if (!CanDrive())
		{
			// 결승 Overlap은 이동 스텝 도중 발생할 수 있다. 남은 적립 시간도 여기서 폐기한다.
			VehicleMovement->ResetDriveInput();
			VehicleMovement->StopMovementImmediately();
			DriveStepTime = 0.f;
			PublishDriveSnapshot();
			ForceNetUpdate();
			return;
		}
		DriveStepTime -= DriveStep;
	}

	SnapshotTime += DeltaTime;
	const bool bSpinEnded = bWasSpinning && VehicleMovement->ItemSpinYawRate == 0.f;
	if (bContactSnapshotPending || bSpinEnded || SnapshotTime >= SnapshotInterval)
	{
		SnapshotTime = FMath::Fmod(SnapshotTime, SnapshotInterval);
		PublishDriveSnapshot();
		if (bContactSnapshotPending || bSpinEnded)
		{
			// 같은 ACK에서도 충돌이나 피격 정지가 발생하면 즉시 보낸다.
			bContactSnapshotPending = false;
			ForceNetUpdate();
		}
	}
}

void AMWVehiclePawn::TickPredictedDrive(float DeltaTime)
{
	TOptional<FVector> PreviousTrackImpactPresentation;
	// 표시를 위해 과거 위치에 둔 상대 루트는 이번 예측 Sweep에서 빼고, 아래에서 별도로 검사한다.
	TArray<AMWVehiclePawn*, TInlineAllocator<3>> ContactSources;
	for (TActorIterator<AMWVehiclePawn> It(GetWorld()); It; ++It)
	{
		AMWVehiclePawn* Other = *It;
		const UBoxComponent* OtherBox = Other->CollisionRoot;
		if (Other != this && Other->ServerDriveSnapshot.StreamId != 0 && Other->ServerDriveSnapshot.bDriveAllowed
			&& Other->VehicleMovement->bDriveConfigReady
			&& OtherBox->IsQueryCollisionEnabled() && !CollisionRoot->GetMoveIgnoreActors().Contains(Other)
			&& CollisionRoot->GetCollisionResponseToChannel(OtherBox->GetCollisionObjectType()) == ECR_Block
			&& OtherBox->GetCollisionResponseToChannel(CollisionRoot->GetCollisionObjectType()) == ECR_Block)
		{
			ContactSources.Add(Other);
			CollisionRoot->IgnoreActorWhenMoving(Other, true);
		}
	}
	ON_SCOPE_EXIT
	{
		for (AMWVehiclePawn* Other : ContactSources)
		{
			CollisionRoot->IgnoreActorWhenMoving(Other, false);
		}
	};

	if (AppliedStreamId != ServerDriveSnapshot.StreamId)
	{
		PredictedMoves.Reset();
		PredictedContactMotions.Reset();
		LastAckedContactMotions.Reset();
		NextMoveId = ServerDriveSnapshot.LastProcessedMoveId + 1;
		DriveStepTime = 0.f;
		VehicleMovement->ApplyDriveSnapshot(ServerDriveSnapshot);
		LastAuthoritativeSnapshot = ServerDriveSnapshot;
		ResetDrivePresentation();
		bPredictionBufferFull = false;
		AppliedStreamId = ServerDriveSnapshot.StreamId;
		AppliedRevision = ServerDriveSnapshot.Revision;
	}
	else if (IsNewerSequence(ServerDriveSnapshot.Revision, AppliedRevision))
	{
		ReconcilePredictedDrive(PreviousTrackImpactPresentation);
		AppliedRevision = ServerDriveSnapshot.Revision;
	}
	if (!CanDrive())
	{
		// 정지 중에도 최신 서버 위치는 받되 예측·입력 송신·과거 입력 재실행은 하지 않는다.
		VehicleMovement->StopMovementImmediately();
		DriveStepTime = 0.f;
		SendTime = 0.f;
		return;
	}

	DriveStepTime = FMath::Min(DriveStepTime + DeltaTime, MaxDriveStepTime);
	while (DriveStepTime >= DriveStep && PredictedMoves.Num() < MaxPendingMoves)
	{
		FPredictedMove& Move = PredictedMoves.AddDefaulted_GetRef();
		Move.Command.MoveId = NextMoveId++;
		Move.Command.Input = IsValidDriveInput(DriveInput) ? DriveInput : FMWVehicleDriveInput{};
		const double ContactTime = GetDriveServerTime() - DriveStepTime;
		Move.ResultTime = ContactTime + DriveStep;
		for (const AMWVehiclePawn* Other : ContactSources)
		{
			FMWVehicleContactSample Sample;
			if (GetContactPrediction(Other, ContactTime, Sample))
			{
				Move.Contacts.Add(Sample);
			}
		}
		SimulatePredictedMove(Move);
		DriveStepTime -= DriveStep;
	}
	if (PreviousTrackImpactPresentation.IsSet())
	{
		// 첫 화면 이동은 이번 프레임의 반동 거리 안에서 시작한다. 아래 표시 단계가 같은 프레임에
		// 더할 수 있는 보정 거리도 미리 빼서, 재실행한 과거 입력이 첫 이동에 더해지지 않게 한다.
		const FVector Error = PreviousTrackImpactPresentation.GetValue() - GetLocalDrivePresentation().GetLocation();
		const double Speed = VehicleMovement->Velocity.Size();
		const double RecoilDistance = FMath::Max(0.0, Speed - GetPresentationCorrectionSpeed(Speed)) * DeltaTime;
		PresentationCorrectionOffset = Error - Error.GetClampedToMaxSize(RecoilDistance);
		bLimitTrackImpactCorrection = !PresentationCorrectionOffset.IsNearlyZero();
	}
	const bool bBufferFull = PredictedMoves.Num() == MaxPendingMoves;
	if (bPredictionBufferFull != bBufferFull)
	{
		UE_LOG(LogMWVehicleNet, Verbose, TEXT("%s prediction buffer %s at ACK %u"), *GetName(),
			bBufferFull ? TEXT("full") : TEXT("resumed"), LastAuthoritativeSnapshot.LastProcessedMoveId);
		bPredictionBufferFull = bBufferFull;
	}
	if (bBufferFull)
	{
		// 연결이 돌아왔을 때 멈춰 있던 동안의 최신 입력을 한 번에 여러 스텝 적용하지 않는다.
		DriveStepTime = FMath::Min(DriveStepTime, DriveStep);
	}

	SendTime += DeltaTime;
	if (SendTime >= SendInterval && !PredictedMoves.IsEmpty())
	{
		SendTime = FMath::Fmod(SendTime, SendInterval);
		// 미확인 입력의 앞부분은 유실 복구에, 뒷부분은 ACK를 기다리지 않고 최신 입력을 보내는 데 쓴다.
		TArray<FMWVehicleMoveCommand> Batch;
		const int32 NumMoves = PredictedMoves.Num();
		const int32 BatchSize = FMath::Min(MaxMovesPerPacket, NumMoves);
		Batch.Reserve(BatchSize);
		for (int32 Index = 0; Index < BatchSize; ++Index)
		{
			const int32 MoveIndex = Index < MaxMovesPerPacket / 2 ? Index : Index + NumMoves - BatchSize;
			Batch.Add(PredictedMoves[MoveIndex].Command);
		}
		ServerSubmitDriveMoves(AppliedStreamId, Batch);
	}
}

void AMWVehiclePawn::SimulatePredictedMove(FPredictedMove& Move, bool bReplaying)
{
	// 저장한 원본과 ACK 시점의 상대 추정치를 복원한다. 화면에 보이는 과거 위치는 읽지 않는다.
	TArray<FMWVehicleContactSample, TInlineAllocator<3>> Contacts = Move.Contacts;
	const double StepTime = Move.ResultTime - DriveStep;
	for (FMWVehicleContactSample& Contact : Contacts)
	{
		FMWVehicleContactSample Latest;
		if (GetContactPrediction(Cast<AMWVehiclePawn>(Contact.Vehicle.ResolveObjectPtr()), StepTime, Latest)
			&& Latest.StreamId == Contact.StreamId && Latest.SourceTime <= StepTime
			&& Latest.SourceTime > Contact.SourceTime)
		{
			// 새 서버 자료가 이 시각까지 도착했다면 이전 추측보다 우선한다.
			Contact = Latest;
		}
		// 내 차와 상대를 같은 시각으로 평가하되 오래된 자료로 계속 멀리 추정하지 않는다.
		const double Lead = FMath::Clamp(StepTime - Contact.SourceTime, 0.0, MaxContactExtrapolation);
		const double PlanarLead = GetPlanarLead(Lead, Contact.SourceItemSpinYawRate, Contact.SourceItemControlLockRemaining);
		Contact.Location = ExtrapolateDriveLocation(Contact.SourceLocation, Contact.SourceVelocity, Lead, PlanarLead);
		if (PlanarLead < Lead)
		{
			Contact.Velocity.X = 0.0;
			Contact.Velocity.Y = 0.0;
		}
		FRotator Rotation = Contact.SourceRotation.Rotator();
		Rotation.Yaw += Contact.ImpactYawRate * Lead
			+ Contact.GetItemSpinAngle(Contact.SourceTime, Contact.SourceTime + Lead);
		Contact.Rotation = Rotation.Quaternion();
	}
	for (int32 Index = PredictedContactMotions.Num() - 1; Index >= 0; --Index)
	{
		FPredictedContactMotion& Motion = PredictedContactMotions[Index];
		FMWVehicleContactSample* Sample = Contacts.FindByPredicate([&Motion](const FMWVehicleContactSample& Contact)
		{
			return Contact.Vehicle == Motion.Vehicle && Contact.StreamId == Motion.StreamId;
		});
		if (!Sample)
		{
			PredictedContactMotions.RemoveAtSwap(Index, 1, EAllowShrinking::No);
			continue;
		}
		const bool bServerShowsImpact = IsNewerSequence(Sample->Revision, Motion.Revision)
			&& FVector::DistSquared(Sample->Velocity, Motion.Velocity) < FVector::DistSquared(Sample->Velocity, Motion.BeforeImpactVelocity);
		if (bServerShowsImpact || Motion.RemainingTime <= 0.f)
		{
			// 새 스냅샷이 박스 반대편으로 건너뛰더라도 중간 접촉을 빠뜨리지 않는다.
			const FVector DesiredEnd = Sample->Location + Sample->Velocity * DriveStep;
			Sample->CorrectionDelta = DesiredEnd - Motion.Location - Sample->Velocity * DriveStep;
			Sample->Location = Motion.Location;
			Motion.Location = DesiredEnd;
			Motion.Rotation = Sample->Rotation;
			Motion.Velocity = Sample->Velocity;
			Motion.ImpactYawRate = Sample->ImpactYawRate;
			Motion.Revision = Sample->Revision;
			Motion.RemainingTime = 0.f;
		}
		else
		{
			Sample->Location = Motion.Location;
			Sample->Velocity = Motion.Velocity;
			Sample->Rotation = Motion.Rotation;
			Sample->ImpactYawRate = Motion.ImpactYawRate;
			Motion.Location += Motion.Velocity * DriveStep;
			FRotator Rotation = Motion.Rotation.Rotator();
			Rotation.Yaw += Motion.ImpactYawRate * DriveStep + Sample->GetItemSpinAngle(StepTime, Move.ResultTime);
			Motion.Rotation = Rotation.Quaternion();
			Motion.ImpactYawRate *= FMath::Exp(-MWVehicleImpactYawDamping * DriveStep);
			Motion.RemainingTime -= DriveStep;
		}
	}
	for (const FMWVehicleContactSample& Sample : Contacts)
	{
		if (!PredictedContactMotions.ContainsByPredicate([&Sample](const FPredictedContactMotion& Entry)
		{
			return Entry.Vehicle == Sample.Vehicle && Entry.StreamId == Sample.StreamId;
		}))
		{
			FPredictedContactMotion& Motion = PredictedContactMotions.AddDefaulted_GetRef();
			Motion.Vehicle = Sample.Vehicle;
			Motion.StreamId = Sample.StreamId;
			Motion.Revision = Sample.Revision;
			Motion.Location = Sample.Location + Sample.Velocity * DriveStep;
			Motion.Rotation = Sample.Rotation;
			Motion.Velocity = Sample.Velocity;
			Motion.ImpactYawRate = Sample.ImpactYawRate;
		}
	}

	FMWVehiclePredictedImpact Impact;
	VehicleMovement->SetDriveInput(Move.Command.Input);
	PreviousDriveTransform = CollisionRoot->GetComponentTransform();
	bHasPreviousDriveTransform = true;
	VehicleMovement->SimulateDriveStep(DriveStep, Contacts, &Impact);
	VehicleMovement->CaptureDriveSnapshot(Move.Result);

	if (Impact.SampleIndex != INDEX_NONE)
	{
		const FMWVehicleContactSample& Sample = Contacts[Impact.SampleIndex];
		if (!bReplaying)
		{
			AMWVehiclePawn* Other = Cast<AMWVehiclePawn>(Sample.Vehicle.ResolveObjectPtr());
			NotifyDriveContact(Other, Impact.Normal);
			if (Other)
			{
				Other->NotifyDriveContact(this, -Impact.Normal);
			}
		}
		FPredictedContactMotion* Motion = PredictedContactMotions.FindByPredicate([&Sample](const FPredictedContactMotion& Entry)
		{
			return Entry.Vehicle == Sample.Vehicle;
		});
		if (!Motion)
		{
			Motion = &PredictedContactMotions.AddDefaulted_GetRef();
		}

		// 다음 스텝에는 상대도 밀린 위치에 있다고 가정한다. 실제 상대 Pawn이나 화면은 건드리지 않는다.
		Motion->Vehicle = Sample.Vehicle;
		Motion->StreamId = Sample.StreamId;
		Motion->Revision = Sample.Revision;
		Motion->RemainingTime = PredictedContactLifetime;
		Motion->BeforeImpactVelocity = Move.Contacts[Impact.SampleIndex].Velocity;
		Motion->Velocity = Sample.Velocity + Impact.OtherVelocityDelta;
		Motion->Location = Sample.Location + (Sample.Velocity * DriveStep + Sample.CorrectionDelta) * Impact.Fraction
			+ Motion->Velocity * (DriveStep * (1.0 - Impact.Fraction));
		FRotator Rotation = Sample.Rotation.Rotator();
		Rotation.Yaw += Sample.ImpactYawRate * DriveStep + Sample.GetItemSpinAngle(StepTime, Move.ResultTime);
		Motion->Rotation = Rotation.Quaternion();
		Motion->ImpactYawRate = FMath::Clamp(Sample.ImpactYawRate + Impact.OtherYawRateDelta, -150.f, 150.f);
	}
	Move.ContactMotions = PredictedContactMotions;
}

void AMWVehiclePawn::ReconcilePredictedDrive(TOptional<FVector>& PreviousTrackImpactPresentation)
{
	const uint32 Ack = ServerDriveSnapshot.LastProcessedMoveId;
	const uint32 PreviousAck = LastAuthoritativeSnapshot.LastProcessedMoveId;
	const bool bSameAck = Ack == PreviousAck;
	if (!bSameAck && !IsNewerSequence(Ack, PreviousAck))
	{
		return;
	}
	const bool bNewTrackImpact = ServerDriveSnapshot.TrackHazardImpactId != LastAuthoritativeSnapshot.TrackHazardImpactId;

	int32 AckedCount = 0;
	while (AckedCount < PredictedMoves.Num() && !IsNewerSequence(PredictedMoves[AckedCount].Command.MoveId, Ack))
	{
		++AckedCount;
	}

	// ACK가 같아도 상대가 내 차량을 밀 수 있다. 이때는 같은 ACK의 이전 서버 상태와 비교한다.
	const FMWVehicleDriveSnapshot* Comparison = bSameAck ? &LastAuthoritativeSnapshot : nullptr;
	TArray<FPredictedContactMotion, TInlineAllocator<3>> AckedContactMotions = LastAckedContactMotions;
	if (AckedCount > 0)
	{
		const FPredictedMove& LastAcked = PredictedMoves[AckedCount - 1];
		if (LastAcked.Command.MoveId == Ack)
		{
			Comparison = &LastAcked.Result;
			AckedContactMotions = LastAcked.ContactMotions;
		}
	}
	const bool bNeedsCorrection = bNewTrackImpact || !Comparison || NeedsDriveCorrection(*Comparison, ServerDriveSnapshot);
	for (FPredictedContactMotion& Motion : AckedContactMotions)
	{
		if (bNeedsCorrection && Comparison && Motion.RemainingTime > 0.f)
		{
			// 내 위치를 서버에 맞출 때 붙어 있는 상대 추정치도 같은 양만큼 옮겨 초기 겹침을 막는다.
			Motion.Location += FVector(ServerDriveSnapshot.Location) - FVector(Comparison->Location);
		}
	}
	if (AckedCount > 0)
	{
		PredictedMoves.RemoveAt(0, AckedCount, EAllowShrinking::No);
	}
	if (!bSameAck || bNeedsCorrection)
	{
		LastAuthoritativeSnapshot = ServerDriveSnapshot;
		LastAckedContactMotions = AckedContactMotions;
	}

	if (!bNeedsCorrection)
	{
		return;
	}

	const FTransform PreviousPresentation = DrivePresentation->GetComponentTransform();
	const FTransform PreviousRoot = CollisionRoot->GetComponentTransform();
	// ACK 시점에 살아 있던 상대의 임시 반응도 복원해 같은 접촉을 처음부터 다시 만들지 않는다.
	PredictedContactMotions = AckedContactMotions;
	VehicleMovement->ApplyDriveSnapshot(ServerDriveSnapshot);
	PreviousDriveTransform = CollisionRoot->GetComponentTransform();
	bHasPreviousDriveTransform = false;
	for (FPredictedMove& Move : PredictedMoves)
	{
		SimulatePredictedMove(Move, true);
	}

	// 보정 오프셋은 원본 충돌체가 아니라 화면에 표시할 현재 시각의 위치를 기준으로 구한다.
	const FTransform CorrectedRoot = CollisionRoot->GetComponentTransform();
	PresentationCorrectionOffset = FVector::ZeroVector;
	PresentationCorrectionRotation = FQuat::Identity;
	if (bNewTrackImpact || (bLimitTrackImpactCorrection && !bContactPresentationPending))
	{
		PreviousTrackImpactPresentation = PreviousPresentation.GetLocation();
		if (bNewTrackImpact) FollowTrackImpactWithCamera();
	}
	else
	{
		const FTransform CorrectedPresentation = GetLocalDrivePresentation();
		const double VisibleDistance = FVector::Dist(PreviousPresentation.GetLocation(), CorrectedPresentation.GetLocation());
		const double VisibleAngle = FMath::RadiansToDegrees(PreviousPresentation.GetRotation().AngularDistance(CorrectedPresentation.GetRotation()));
		if (VisibleDistance <= MaxVisualCorrectionDistance && VisibleAngle <= MaxVisualCorrectionAngle)
		{
			PresentationCorrectionOffset = PreviousPresentation.GetLocation() - CorrectedPresentation.GetLocation();
			PresentationCorrectionRotation = (PreviousPresentation.GetRotation() * CorrectedPresentation.GetRotation().Inverse()).GetNormalized();
		}
	}
	UE_LOG(LogMWVehicleNet, Verbose, TEXT("%s corrected stream %u ack %u (same=%d); replaying %d moves; root delta %.1f cm / %.1f deg"),
		*GetName(), ServerDriveSnapshot.StreamId, Ack, bSameAck, PredictedMoves.Num(),
		FVector::Dist(PreviousRoot.GetLocation(), CorrectedRoot.GetLocation()),
		FMath::RadiansToDegrees(PreviousRoot.GetRotation().AngularDistance(CorrectedRoot.GetRotation())));
}

void AMWVehiclePawn::SmoothDrivePresentation(float DeltaTime)
{
	// 평상시 짧은 표시 예측과 서버 보정 완화는 서로 다른 값으로 관리한다.
	// 카메라와 차체가 같은 표시 기준을 공유하게 한다.
	const bool bNearContact = ContactPresentationTime > 0.f && !ContactPresentationNormal.IsNearlyZero();
	const float Remaining = FMath::Exp2(-DeltaTime / (bNearContact ? 0.035f : PresentationHalfLife));
	if (bLimitTrackImpactCorrection)
	{
		// 큰 ACK 오차는 다음 프레임에도 한꺼번에 따라잡지 않는다. 평소 감쇠량이 제한 안으로 들어오면 원래 경로로 돌아간다.
		const FVector Correction = PresentationCorrectionOffset * (1.0 - Remaining);
		const double MaxCorrection = GetPresentationCorrectionSpeed(VehicleMovement->Velocity.Size()) * DeltaTime;
		bLimitTrackImpactCorrection = !bContactPresentationPending && Correction.SizeSquared() > FMath::Square(MaxCorrection);
		if (bLimitTrackImpactCorrection)
		{
			PresentationCorrectionOffset -= Correction.GetClampedToMaxSize(MaxCorrection);
		}
	}
	if (!bLimitTrackImpactCorrection)
	{
		PresentationCorrectionOffset = PresentationCorrectionOffset.IsNearlyZero(0.05)
			? FVector::ZeroVector : PresentationCorrectionOffset * Remaining;
	}
	PresentationCorrectionRotation = PresentationCorrectionRotation.IsIdentity(UE_KINDA_SMALL_NUMBER)
		? FQuat::Identity : FQuat::Slerp(FQuat::Identity, PresentationCorrectionRotation, Remaining);
	const FTransform Presentation = GetLocalDrivePresentation();
	DrivePresentation->SetWorldLocationAndRotation(Presentation.GetLocation() + PresentationCorrectionOffset,
		(PresentationCorrectionRotation * Presentation.GetRotation()).GetNormalized());
}

FTransform AMWVehiclePawn::GetLocalDrivePresentation() const
{
	const FTransform Current = CollisionRoot->GetComponentTransform();
	if (!CanDrive())
	{
		return Current;
	}
	// 과거 화면을 한 스텝 늦게 재생하지 않고, 계산 뒤 남은 8.33ms 미만의 시간만 현재까지 추정한다.
	const float Remainder = FMath::Clamp(DriveStepTime, 0.f, DriveStep);
	FRotator Rotation = Current.Rotator();
	if (bHasPreviousDriveTransform)
	{
		Rotation.Yaw += FMath::FindDeltaAngleDegrees(PreviousDriveTransform.Rotator().Yaw, Rotation.Yaw) * (Remainder / DriveStep);
	}
	TArray<FMWVehicleContactSample, TInlineAllocator<3>> Contacts;
	const double SimulationTime = GetDrivePredictionTime();
	for (TActorIterator<AMWVehiclePawn> It(GetWorld()); It; ++It)
	{
		FMWVehicleContactSample Contact;
		if (GetContactPrediction(*It, SimulationTime, Contact, true))
		{
			Contacts.Add(Contact);
		}
	}
	const FTransform Desired(Rotation, Current.GetLocation() + VehicleMovement->Velocity * Remainder, Current.GetScale3D());
	return VehicleMovement->LimitDrivePresentation(Current, Desired, Remainder, Contacts);
}

void AMWVehiclePawn::ResetDrivePresentation()
{
	bLimitTrackImpactCorrection = false;
	ProxyAirborneHeightOffset = 0.0;
	bHasProxyPresentation = false;
	PreviousDriveTransform = CollisionRoot->GetComponentTransform();
	bHasPreviousDriveTransform = false;
	PresentationCorrectionOffset = FVector::ZeroVector;
	PresentationCorrectionRotation = FQuat::Identity;
	ContactPresentationTime = 0.f;
	ContactPresentationWeight = 0.f;
	ContactPresentationOther.Reset();
	bContactPresentationPending = false;
	DrivePresentation->SetRelativeLocationAndRotation(FVector::ZeroVector, FQuat::Identity);
	ResetGroundVisual();
	if (UMWVehicleSpringArmComponent* SpringArm = Cast<UMWVehicleSpringArmComponent>(CameraBoom))
	{
		SpringArm->ResetCameraLag();
	}
}

void AMWVehiclePawn::FollowTrackImpactWithCamera()
{
	if (GetNetMode() != NM_DedicatedServer)
	{
		CastChecked<UMWVehicleSpringArmComponent>(CameraBoom)->FollowTrackImpact();
	}
}

void AMWVehiclePawn::TickProxyDrive(float DeltaTime)
{
	FMWVehicleDriveSnapshot Presentation = GetProxyDrivePresentation(DeltaTime);
	ApplyBodyMultipliers(Presentation.SizeMultiplier, Presentation.MassMultiplier);
	UpdateNearbyPresentation(Presentation, DeltaTime);
	VehicleMovement->ApplyDriveSnapshot(Presentation);
	UpdateProxyDisplayPose(Presentation, DeltaTime);
}

void AMWVehiclePawn::UpdateProxyDisplayPose(const FMWVehicleDriveSnapshot& Presentation, float DeltaTime)
{
	FTransform Pose(Presentation.Rotation, Presentation.Location);
	const FMWVehicleDriveSnapshot& Latest = ServerDriveSnapshot;
	if (!Latest.bDriveAllowed || Presentation.TrackLiftBase.IsValid() || Latest.TrackLiftBase.IsValid()
		|| bContactPresentationPending || ContactPresentationWeight > UE_KINDA_SMALL_NUMBER)
	{
		ProxyAirborneHeightOffset = 0.0;
	}
	else
	{
		double DesiredHeightOffset = 0.0;
		if (!Presentation.bGrounded && !Latest.bGrounded)
		{
			// 공중 높이 표시만 재생 버퍼보다 앞당기고 기존 스냅샷 외삽 한도를 지킨다.
			const double Lead = FMath::Clamp(
				Latest.ServerTimeSeconds + MaxProxyExtrapolation - ProxyPlaybackTime, 0.0, ProxyBufferTime);
			DesiredHeightOffset = Presentation.Velocity.Z * Lead;
		}
		constexpr double HeightCatchupRate = 30.0;
		ProxyAirborneHeightOffset = FMath::FInterpTo(ProxyAirborneHeightOffset, DesiredHeightOffset,
			FMath::Clamp(DeltaTime, 0.0f, MaxDriveStepTime), HeightCatchupRate);
		if (!FMath::IsNearlyZero(ProxyAirborneHeightOffset, 0.01))
		{
			FTransform Ahead = Pose;
			Ahead.AddToTranslation(FVector::UpVector * ProxyAirborneHeightOffset);
			Pose.SetLocation(VehicleMovement->LimitDrivePresentation(Pose, Ahead, DeltaTime, {}).GetLocation());
		}
	}

	// 차체 높이 완충은 이번 프레임의 보간 자세에서 다시 계산한다.
	DrivePresentation->SetWorldLocationAndRotation(Pose.GetLocation(), Pose.GetRotation());
}

bool AMWVehiclePawn::GetContactPrediction(const AMWVehiclePawn* Other, double ServerTime,
	FMWVehicleContactSample& OutContact, bool bUseContactMotion) const
{
	if (!IsValid(Other) || Other == this || !Other->VehicleMovement->bDriveConfigReady
		|| !Other->CollisionRoot->IsQueryCollisionEnabled() || Other->ServerDriveSnapshot.StreamId == 0
		|| CollisionRoot->GetCollisionResponseToChannel(Other->CollisionRoot->GetCollisionObjectType()) != ECR_Block
		|| Other->CollisionRoot->GetCollisionResponseToChannel(CollisionRoot->GetCollisionObjectType()) != ECR_Block)
	{
		return false;
	}
	const FMWVehicleDriveSnapshot& Snapshot = Other->ServerDriveSnapshot;
	if (HasAuthority() ? !Other->CanDrive() : !Snapshot.bDriveAllowed)
	{
		// 잠긴 차량은 일반 Box Sweep의 움직이지 않는 장애물로 처리한다.
		return false;
	}
	OutContact.Vehicle = FObjectKey(Other);
	OutContact.StreamId = Snapshot.StreamId;
	OutContact.Revision = Snapshot.Revision;
	OutContact.Extent = Other->CollisionRoot->GetScaledBoxExtent();
	OutContact.Tuning = Other->VehicleMovement->GetContactTuning();
	if (!HasAuthority())
	{
		// 접촉 예측에는 화면의 보간 크기 대신 위치와 같은 시각의 서버 차체 상태를 쓴다.
		OutContact.Extent *= Snapshot.SizeMultiplier / Other->BodySizeMultiplier;
		OutContact.Tuning.Mass *= Snapshot.MassMultiplier / Other->BodyMassMultiplier;
	}
	OutContact.SourceTime = Snapshot.ServerTimeSeconds;
	OutContact.SourceLocation = Snapshot.Location;
	OutContact.SourceVelocity = Snapshot.Velocity;
	OutContact.SourceRotation = Snapshot.Rotation.Quaternion();
	OutContact.SourceItemControlLockRemaining = Snapshot.ItemControlLockRemaining;
	OutContact.SourceItemSpinYawRate = Snapshot.ItemSpinYawRate;
	if (HasAuthority())
	{
		OutContact.Location = Other->GetActorLocation();
		OutContact.Rotation = Other->GetActorQuat();
		OutContact.Velocity = Other->VehicleMovement->Velocity;
		OutContact.ImpactYawRate = Other->VehicleMovement->ImpactYawRate;
		return true;
	}
	const double Age = ServerTime - Snapshot.ServerTimeSeconds;
	const double Lead = FMath::Clamp(Age, 0.0, MaxContactExtrapolation);
	const double PlanarLead = GetPlanarLead(Lead, Snapshot.ItemSpinYawRate, Snapshot.ItemControlLockRemaining);
	OutContact.Location = ExtrapolateDriveLocation(Snapshot.Location, Snapshot.Velocity, Lead, PlanarLead);
	FRotator Rotation = Snapshot.Rotation;
	Rotation.Yaw += Snapshot.ImpactYawRate * Lead
		+ OutContact.GetItemSpinAngle(Snapshot.ServerTimeSeconds, Snapshot.ServerTimeSeconds + Lead);
	OutContact.Rotation = Rotation.Quaternion();
	const double SourceAge = GetDriveServerTime() - Snapshot.ServerTimeSeconds;
	OutContact.Velocity = SourceAge <= MaxContactSampleAge ? FVector(Snapshot.Velocity) : FVector::ZeroVector;
	if (PlanarLead < Lead)
	{
		OutContact.Velocity.X = 0.0;
		OutContact.Velocity.Y = 0.0;
	}
	OutContact.ImpactYawRate = Snapshot.ImpactYawRate;
	if (bUseContactMotion)
	{
		const FPredictedContactMotion* Motion = PredictedContactMotions.FindByPredicate([Other, &Snapshot](const FPredictedContactMotion& Entry)
		{
			return Entry.Vehicle == FObjectKey(Other) && Entry.StreamId == Snapshot.StreamId;
		});
		if (Motion)
		{
			const double MotionTime = GetDrivePredictionTime();
			const double MotionLead = FMath::Clamp(ServerTime - MotionTime, 0.0, static_cast<double>(DriveStep));
			OutContact.Location = Motion->Location + Motion->Velocity * MotionLead;
			OutContact.Velocity = Motion->Velocity;
			FRotator MotionRotation = Motion->Rotation.Rotator();
			MotionRotation.Yaw += Motion->ImpactYawRate * MotionLead
				+ OutContact.GetItemSpinAngle(MotionTime, MotionTime + MotionLead);
			OutContact.Rotation = MotionRotation.Quaternion();
			OutContact.ImpactYawRate = Motion->ImpactYawRate;
		}
	}
	return true;
}

void AMWVehiclePawn::NotifyDriveContact(AMWVehiclePawn* Other, const FVector& Normal)
{
	ContactPresentationOther = Other;
	ContactPresentationNormal = Normal.GetSafeNormal2D();
	ContactPresentationTime = 0.18f;
	bContactPresentationPending = true;
}

void AMWVehiclePawn::UpdateDrivePresentation(float DeltaTime)
{
	ContactPresentationTime = FMath::Max(0.f, ContactPresentationTime - DeltaTime);
	const bool bLocalDriver = IsLocallyControlled() || !IsPlayerControlled();
	if (bLocalDriver)
	{
		PresentationTick->SetLocalPrerequisite(nullptr);
	}
	if (HasAuthority() && VehicleMovement->RolloverRecovery.IsSet())
	{
		// 서버 화면은 이 프레임에 충돌 검사를 마친 자세를 표시한다.
		DrivePresentation->SetWorldLocationAndRotation(CollisionRoot->GetComponentLocation(), CollisionRoot->GetComponentQuat());
	}
	else if (!HasAuthority() && ServerDriveSnapshot.bRolloverRecovering)
	{
		ProxyAirborneHeightOffset = 0.0;
		// 소유자와 관전자 모두 같은 서버 회전 샘플을 보간한다.
		const FMWVehicleDriveSnapshot Presentation = GetProxyDrivePresentation(DeltaTime);
		VehicleMovement->ApplyDriveSnapshot(Presentation);
		DrivePresentation->SetWorldLocationAndRotation(Presentation.Location, Presentation.Rotation);
	}
	else if (HasAuthority())
	{
		if (bLocalDriver)
		{
			SmoothDrivePresentation(DeltaTime);
		}
		else
		{
			FMWVehicleDriveSnapshot Presentation = GetProxyDrivePresentation(DeltaTime);
			UpdateNearbyPresentation(Presentation, DeltaTime);
			UpdateProxyDisplayPose(Presentation, DeltaTime);
		}
	}
	else if (GetLocalRole() == ROLE_AutonomousProxy && IsLocallyControlled())
	{
		SmoothDrivePresentation(DeltaTime);
	}
	else if (ServerDriveSnapshot.StreamId != 0)
	{
		TickProxyDrive(DeltaTime);
	}
	bContactPresentationPending = false;
}

void AMWVehiclePawn::UpdateNearbyPresentation(FMWVehicleDriveSnapshot& Presentation, float DeltaTime)
{
	AMWVehiclePawn* LocalVehicle = nullptr;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* LocalController = It->Get();
		if (LocalController && LocalController->IsLocalController())
		{
			LocalVehicle = Cast<AMWVehiclePawn>(LocalController->GetPawn());
			break;
		}
	}
	PresentationTick->SetLocalPrerequisite(LocalVehicle && LocalVehicle != this ? LocalVehicle->PresentationTick : nullptr);
	if (!LocalVehicle || LocalVehicle == this)
	{
		SmoothProxyPresentation(Presentation, DeltaTime);
		return;
	}
	FMWVehicleContactSample Contact;
	const double PresentationTime = LocalVehicle->GetDrivePredictionTime() + FMath::Clamp(LocalVehicle->DriveStepTime, 0.f, DriveStep);
	if (!LocalVehicle->GetContactPrediction(this, PresentationTime, Contact, true))
	{
		SmoothProxyPresentation(Presentation, DeltaTime);
		return;
	}
	const FTransform LocalPose = LocalVehicle->DrivePresentation->GetComponentTransform();
	const FVector Direction = (Contact.Location - LocalPose.GetLocation()).GetSafeNormal2D();
	if (Direction.IsNearlyZero())
	{
		SmoothProxyPresentation(Presentation, DeltaTime);
		return;
	}
	const auto Radius = [](const FVector& Axis, const FQuat& Rotation, const FVector& Extent)
	{
		return FMath::Abs(Axis | Rotation.GetAxisX()) * Extent.X
			+ FMath::Abs(Axis | Rotation.GetAxisY()) * Extent.Y
			+ FMath::Abs(Axis | Rotation.GetAxisZ()) * Extent.Z;
	};
	const double LocalRadius = Radius(Direction, LocalPose.GetRotation(), LocalVehicle->CollisionRoot->GetScaledBoxExtent());
	const double RemoteRadius = Radius(Direction, Contact.Rotation, Contact.Extent);
	const double Gap = FVector::Dist2D(LocalPose.GetLocation(), Contact.Location) - LocalRadius - RemoteRadius;
	const double ClosingSpeed = (LocalVehicle->VehicleMovement->Velocity - Contact.Velocity) | Direction;
	const bool bRecentContact = ContactPresentationOther == LocalVehicle && ContactPresentationTime > 0.f;
	// 표시 시점 차이를 짧게 몰아서 따라잡지 않도록, 필요한 보정 시간만큼 일찍 근접 표시를 준비한다.
	const double CorrectionSpeed = GetPresentationCorrectionSpeed(Contact.Velocity.Size());
	const double CatchupTime = FVector::Dist(Contact.Location, Presentation.Location) / CorrectionSpeed;
	const double ApproachTime = FMath::Clamp(CatchupTime + 0.3, 0.5, 2.5);
	const bool bApproaching = ClosingSpeed > 20.0 && Gap < ClosingSpeed * ApproachTime + 50.0;
	const bool bNearContact = Gap < 35.0 || bApproaching || bRecentContact;
	ContactPresentationWeight = bContactPresentationPending && bRecentContact ? 1.f
		: FMath::FInterpConstantTo(ContactPresentationWeight, bNearContact ? 1.f : 0.f,
			DeltaTime, bNearContact ? 10.f : 4.f);
	if (bNearContact && Gap < 35.0)
	{
		LocalVehicle->ContactPresentationNormal = -Direction;
		LocalVehicle->ContactPresentationTime = FMath::Max(LocalVehicle->ContactPresentationTime, 0.1f);
	}
	// 내 차가 서버 보정을 완화하는 동안 붙어 있는 두 외형은 같은 보정 좌표계를 쓴다.
	// 충돌체나 예측 원본은 바꾸지 않으므로 입력 처리와 서버 판정에 표시 지연을 더하지 않는다.
	const FVector LocalSimulationLocation = LocalPose.GetLocation() - LocalVehicle->PresentationCorrectionOffset;
	const FQuat LocalCorrection = LocalVehicle->PresentationCorrectionRotation;
	FVector NearbyLocation = LocalPose.GetLocation() + LocalCorrection.RotateVector(
		Contact.Location - LocalSimulationLocation);
	if (const AActor* LiftTrack = Presentation.TrackLiftBase.Get())
	{
		// 근접 보정이 과거의 월드 높이를 다시 넣지 않도록 발판 이동축의 높이는 유지한다.
		const FVector LiftAxis = LiftTrack->GetActorUpVector();
		NearbyLocation += LiftAxis * ((FVector(Presentation.Location) - NearbyLocation) | LiftAxis);
	}
	const FQuat NearbyRotation = (LocalCorrection * Contact.Rotation).GetNormalized();
	// 멀리서는 기존 보간을 유지하고, 닿기 전에는 예측에 사용한 같은 위치로 표시 시점을 맞춘다.
	Presentation.Location = FMath::Lerp(FVector(Presentation.Location), NearbyLocation, ContactPresentationWeight);
	Presentation.Rotation = FQuat::Slerp(Presentation.Rotation.Quaternion(), NearbyRotation, ContactPresentationWeight).Rotator();
	Presentation.Velocity = FMath::Lerp(FVector(Presentation.Velocity), Contact.Velocity, ContactPresentationWeight);
	SmoothProxyPresentation(Presentation, DeltaTime);
	const FVector Normal = bRecentContact ? LocalCorrection.RotateVector(ContactPresentationNormal)
		: (NearbyLocation - LocalPose.GetLocation()).GetSafeNormal2D();
	const FTransform Adjusted = LocalVehicle->VehicleMovement->ConstrainContactPresentation(LocalPose,
		FTransform(Presentation.Rotation, Presentation.Location), Contact.Extent, Normal,
		bContactPresentationPending && bRecentContact);
	Presentation.Location = Adjusted.GetLocation();
	// 접촉 정렬까지 끝난 위치에서 다음 프레임을 시작한다. 정렬 이전의 오차를 다시 적용하지 않는다.
	LastProxyPresentation.Location = Presentation.Location;
}

void AMWVehiclePawn::SmoothProxyPresentation(FMWVehicleDriveSnapshot& Presentation, float DeltaTime)
{
	const UMWTrackRuntimeComponent* Lift = FindSnapshotLift(Presentation);
	const FVector LiftOffset = Lift ? Lift->GetLiftWorldOffset() : FVector::ZeroVector;
	// 실제 접촉은 같은 프레임의 충돌 후 위치·속도를 보여 준다. 일반 표시 보정 때문에 충격을 늦추지 않는다.
	if (bHasProxyPresentation && !bContactPresentationPending && DeltaTime > 0.f && DeltaTime <= MaxDriveStepTime)
	{
		// 이동 속도는 바로 반영한다. 보간↔예측 전환과 새 패킷의 위치 차이는 별도의 제한 속도로 줄인다.
		const FVector Velocity = Presentation.Velocity;
		// 주행 속도에 포함되지 않은 발판 이동량은 제한 속도로 따라잡을 오차로 취급하지 않는다.
		const FVector LiftDelta = Lift && Presentation.TrackLiftBase == LastProxyPresentation.TrackLiftBase
			? LiftOffset - FVector(LastProxyPresentation.TrackLiftOffset) : FVector::ZeroVector;
		const FVector Expected = FVector(LastProxyPresentation.Location)
			+ LiftDelta + (FVector(LastProxyPresentation.Velocity) + Velocity) * (DeltaTime * 0.5);
		const FVector Error = FVector(Presentation.Location) - Expected;
		const double CorrectionSpeed = GetPresentationCorrectionSpeed(Velocity.Size());
		const double Alpha = 1.0 - FMath::Exp2(-DeltaTime / ProxyCorrectionHalfLife);
		Presentation.Location = Expected + (Error * Alpha).GetClampedToMaxSize(CorrectionSpeed * DeltaTime);
		const double RotationAlpha = 1.0 - FMath::Exp2(-DeltaTime / 0.035f);
		Presentation.Rotation = FQuat::Slerp(LastProxyPresentation.Rotation.Quaternion(),
			Presentation.Rotation.Quaternion(), RotationAlpha).Rotator();
	}
	LastProxyPresentation = Presentation;
	LastProxyPresentation.TrackLiftOffset = LiftOffset;
	bHasProxyPresentation = true;
}

FMWVehicleDriveSnapshot AMWVehiclePawn::GetProxyDrivePresentation(float DeltaTime)
{
	const double ServerNow = GetDriveServerTime();
	if (AppliedStreamId != ServerDriveSnapshot.StreamId || ProxySnapshots.IsEmpty())
	{
		// 텔레포트나 조종 변경은 이전 경로와 이어서 보간하지 않는다.
		bHasProxyPresentation = false;
		ContactPresentationWeight = 0.f;
		ContactPresentationTime = 0.f;
		ContactPresentationOther.Reset();
		bContactPresentationPending = false;
		AppliedStreamId = ServerDriveSnapshot.StreamId;
		AppliedRevision = ServerDriveSnapshot.Revision;
		ProxySnapshots.Reset();
		ProxySnapshots.Add(ServerDriveSnapshot);
		ProxyAirborneHeightOffset = 0.0;
		ProxyInterpolationDelay = FMath::Clamp(ServerNow - ServerDriveSnapshot.ServerTimeSeconds, 0.0, 0.30) + ProxyBufferTime;
		ProxyPlaybackTime = ServerDriveSnapshot.ServerTimeSeconds - ProxyBufferTime;
		FMWVehicleDriveSnapshot Presentation = ServerDriveSnapshot;
		Presentation.Location = GetLiftPresentationLocation(Presentation);
		return Presentation;
	}

	bool bNewTrackImpact = false;
	if (IsNewerSequence(ServerDriveSnapshot.Revision, AppliedRevision))
	{
		AppliedRevision = ServerDriveSnapshot.Revision;
		const double SampleTime = ServerDriveSnapshot.ServerTimeSeconds;
		const FMWVehicleDriveSnapshot& Last = ProxySnapshots.Last();
		bNewTrackImpact = ServerDriveSnapshot.TrackHazardImpactId != Last.TrackHazardImpactId;
		if (bNewTrackImpact)
		{
			// 피격 전 위치 이력은 버리고 즉시 반동을 반영한다. 클라이언트는 새 속도로 지난 지연 시간까지 소급 이동하지 않는다.
			ProxySnapshots.Reset();
			ProxySnapshots.Add(ServerDriveSnapshot);
			ProxyPlaybackTime = HasAuthority()
				? FMath::Max(ProxyPlaybackTime, FMath::Clamp(ServerNow, SampleTime, SampleTime + MaxProxyExtrapolation))
				: SampleTime;
			bHasProxyPresentation = false;
			ProxyAirborneHeightOffset = 0.0;
			FollowTrackImpactWithCamera();
		}
		else if (SampleTime > Last.ServerTimeSeconds)
		{
			// 정지 중에는 같은 스냅샷을 보내지 않는다. 새 움직임을 정지 구간 전체로 늘려 보간하지 않는다.
			if (SampleTime - Last.ServerTimeSeconds > 0.2 && !Last.TrackLiftBase.IsValid() && Last.Velocity.IsNearlyZero(1.0)
				&& FMath::IsNearlyZero(Last.ImpactYawRate) && FMath::IsNearlyZero(Last.ItemSpinYawRate))
			{
				FMWVehicleDriveSnapshot Hold = Last;
				Hold.ServerTimeSeconds = SampleTime - SnapshotInterval;
				ProxySnapshots.Add(Hold);
			}
			ProxySnapshots.Add(ServerDriveSnapshot);
		}
		else if (SampleTime == Last.ServerTimeSeconds)
		{
			ProxySnapshots.Last() = ServerDriveSnapshot;
		}
		if (ProxySnapshots.Num() > MaxProxySnapshots)
		{
			ProxySnapshots.RemoveAt(0, ProxySnapshots.Num() - MaxProxySnapshots, EAllowShrinking::No);
		}

		const double DesiredDelay = FMath::Clamp(ServerNow - SampleTime, 0.0, 0.30) + ProxyBufferTime;
		ProxyInterpolationDelay = FMath::Lerp(ProxyInterpolationDelay, DesiredDelay, 0.12);
	}
	else if (ServerDriveSnapshot.Revision == AppliedRevision
		&& ProxySnapshots.Last().TrackLiftBase != ServerDriveSnapshot.TrackLiftBase)
	{
		// 트랙 액터가 늦게 매핑되어 같은 리비전으로 참조를 받으면 마지막 샘플을 갱신한다.
		ProxySnapshots.Last() = ServerDriveSnapshot;
	}

	// 패킷 도착 시점으로 돌아가지 않고 서버 시간축을 재생한다. 시간 오차는 재생 속도로 조금씩 줄인다.
	if (!bNewTrackImpact)
	{
		const double TargetTime = ServerNow - ProxyInterpolationDelay;
		const double TimeError = TargetTime - ProxyPlaybackTime;
		ProxyPlaybackTime += FMath::Min(static_cast<double>(DeltaTime), 0.10) * FMath::Clamp(1.0 + TimeError * 3.0, 0.85, 1.15);
	}
	// 자료가 끊겼을 때 재생 시각까지 계속 앞서가면 새 패킷이 온 한 프레임에 먼 거리를 건너뛴다.
	// 실제 표시 가능한 마지막 추정 시각에 머물고, 재수신 뒤에는 남은 구간을 연속 재생한다.
	ProxyPlaybackTime = FMath::Min(ProxyPlaybackTime, ProxySnapshots.Last().ServerTimeSeconds + MaxProxyExtrapolation);
	while (ProxySnapshots.Num() > 2 && ProxySnapshots[1].ServerTimeSeconds <= ProxyPlaybackTime)
	{
		ProxySnapshots.RemoveAt(0, 1, EAllowShrinking::No);
	}

	const FMWVehicleDriveSnapshot& First = ProxySnapshots[0];
	FMWVehicleDriveSnapshot Presentation = First;
	Presentation.Location = GetLiftPresentationLocation(First);
	if (ProxySnapshots.Num() >= 2)
	{
		const FMWVehicleDriveSnapshot& Next = ProxySnapshots[1];
		const double Duration = Next.ServerTimeSeconds - First.ServerTimeSeconds;
		const double Alpha = FMath::Clamp((ProxyPlaybackTime - First.ServerTimeSeconds) / Duration, 0.0, 1.0);
		Presentation.Location = FMath::Lerp(FVector(Presentation.Location), GetLiftPresentationLocation(Next), Alpha);
		Presentation.TrackLiftBase = Alpha < 0.5 ? First.TrackLiftBase : Next.TrackLiftBase;
		Presentation.Rotation = FQuat::Slerp(First.Rotation.Quaternion(), Next.Rotation.Quaternion(), Alpha).Rotator();
		Presentation.Velocity = FMath::Lerp(FVector(First.Velocity), FVector(Next.Velocity), Alpha);
		Presentation.ImpactYawRate = FMath::Lerp(First.ImpactYawRate, Next.ImpactYawRate, Alpha);
		Presentation.SizeMultiplier = FMath::Lerp(First.SizeMultiplier, Next.SizeMultiplier, Alpha);
		Presentation.MassMultiplier = FMath::Lerp(First.MassMultiplier, Next.MassMultiplier, Alpha);
		Presentation.bGrounded = Alpha < 0.5 ? First.bGrounded : Next.bGrounded;
		Presentation.GroundNormal = Alpha < 0.5 ? First.GroundNormal : Next.GroundNormal;
	}

	const FMWVehicleDriveSnapshot& Latest = ProxySnapshots.Last();
	if (ProxyPlaybackTime > Latest.ServerTimeSeconds)
	{
		const double Elapsed = ProxyPlaybackTime - Latest.ServerTimeSeconds;
		const double Lead = FMath::Min(Elapsed, MaxProxyExtrapolation);
		Presentation = Latest;
		const double PlanarLead = GetPlanarLead(Lead, Latest.ItemSpinYawRate, Latest.ItemControlLockRemaining);
		Presentation.Location = ExtrapolateDriveLocation(GetLiftPresentationLocation(Latest), Latest.Velocity, Lead, PlanarLead);
		if (PlanarLead < Lead)
		{
			Presentation.Velocity.X = 0.0;
			Presentation.Velocity.Y = 0.0;
		}
		Presentation.Rotation.Yaw += Latest.ImpactYawRate * Lead
			+ Latest.ItemSpinYawRate * FMath::Min(Lead, static_cast<double>(Latest.ItemControlLockRemaining));
		if (!bNewTrackImpact && Elapsed >= MaxProxyExtrapolation - UE_SMALL_NUMBER)
		{
			// 장시간 입력 유실 동안 마지막 속도로 계속 화면 밖까지 밀어내지 않는다.
			Presentation.Velocity = FVector::ZeroVector;
			Presentation.ImpactYawRate = 0.f;
		}
	}
	const float PresentationAge = static_cast<float>(FMath::Max(0.0, ProxyPlaybackTime - Presentation.ServerTimeSeconds));
	Presentation.ItemControlLockRemaining = FMath::Max(0.f, Presentation.ItemControlLockRemaining - PresentationAge);
	if (Presentation.ItemControlLockRemaining <= 0.f)
	{
		Presentation.ItemSpinYawRate = 0.f;
	}
	return Presentation;
}
