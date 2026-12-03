#include "Gameplay/Construction/MWTrackPlacementViewComponent.h"

#include "Components/AudioComponent.h"
#include "Components/SceneComponent.h"
#include "Data/MWInputData.h"
#include "Gameplay/Track/MWTrackRuntimeSubsystem.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Gameplay/Construction/MWPlayerConstructionComponent.h"
#include "Gameplay/Construction/MWTrackConnectionPulse.h"
#include "Gameplay/Construction/MWTrackConstructionComponent.h"
#include "Gameplay/Construction/MWTrackPreview.h"
#include "Gameplay/Construction/MWTrackPresentationSettings.h"
#include "Gameplay/Construction/MWTrackPlacementClearance.h"
#include "InputMappingContext.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "MWGameplayTags.h"
#include "Player/MWGameplayPlayerController.h"
#include "Sound/SoundBase.h"
#include "System/GameState/MWGameplayGameState.h"
#include "System/MWAssetManager.h"
#include "System/MWPlayerState.h"
#include "UI/MWTrackSelectionWidget.h"
#include "UI/Cursor/MWCursorProjection.h"
#include "UnrealClient.h"

const FLinearColor UMWTrackPlacementViewComponent::LocalColor(0.05f, 0.55f, 1.0f);
const FLinearColor UMWTrackPlacementViewComponent::SnapColor(0.1f, 1.0f, 0.35f);
const FLinearColor UMWTrackPlacementViewComponent::RemoteColors[] = {
	FLinearColor(1.0f, 0.42f, 0.08f),
	FLinearColor(0.82f, 0.18f, 0.75f),
	FLinearColor(0.55f, 0.26f, 1.0f)
};

AActor* UMWTrackPlacementViewComponent::GetArrivalGhost(int32 ExpectedSession, int32 MemberId) const
{
    const FGhost* Ghost = SessionId == ExpectedSession ? Ghosts.Find(MemberId) : nullptr;
    return Ghost ? Ghost->Actor.Get() : nullptr;
}

TOptional<FTransform> UMWTrackPlacementViewComponent::GetPendingInstallPose(int32 ExpectedSession) const
{
	return SessionId == ExpectedSession && (bWaitingForReply || bAccepted) ? PendingInstallPose : TOptional<FTransform>();
}

void UMWTrackPlacementViewComponent::Update(float DeltaSeconds, UEnhancedInputComponent* Input)
{
	auto* PC = Cast<AMWGameplayPlayerController>(GetOwner());
	const auto* GS = GetWorld()->GetGameState<AMWGameplayGameState>();
	if (!PC || !PC->IsLocalController() || !GS || GS->GetRoomPhase() != EMWRoomPhase::TrackPlacement)
	{
		if (SessionId != 0)
		{
			ResetView();
		}
		return;
	}
	const auto* Construction = GS->GetConstructionComponent();
	const auto& Session = Construction->GetPlacementSession();
	if (PC->GetConstructionPresentationPhase() == EMWRoomPhase::PreparingConstruction)
	{
		if (SessionId != 0)
		{
			ResetView();
		}
		return;
	}
	if (SessionId != Session.SessionId)
	{
		ResetView();
		SessionId = Session.SessionId;
	}

	const auto* OwnPS = PC->GetPlayerState<AMWPlayerState>();
	TSet<int32> VisiblePlayers;
	bool bOwnPlaced = false;
	bool bOwnReady = false;
	bool bCanPlace = false;
	for (const APlayerState* State : GS->PlayerArray)
	{
		const auto* PS = Cast<AMWPlayerState>(State);
		if (!IsValid(PS) || PS->IsInactive() || PS->GetLobbyMemberId() <= 0)
		{
			continue;
		}
		const auto Player = PS->GetPlayerConstructionComponent()->GetPlacement();
		if (SessionId <= 0 || Player.SessionId != SessionId)
		{
			continue;
		}
		const bool bLocal = PS == OwnPS;
		const bool bPlaced = Player.bPlaced || (bLocal && bAccepted);
		const int32 PlayerId = PS->GetLobbyMemberId();
		if (bLocal)
		{
			bOwnReady = true;
			bOwnPlaced = bPlaced;
		}
		if (bPlaced || !Session.bIsOpen || Construction->IsPlacementReselectionPendingFor(*PS))
		{
			continue;
		}

		const bool bExistingGhost = Ghosts.Contains(PlayerId);
		if (FGhost* Ghost = GetOrCreateGhost(PlayerId, Player, bLocal))
		{
			VisiblePlayers.Add(PlayerId);
			const FTransform PreviousPose = Ghost->Actor->GetActorTransform();
			const bool bWasBlending = Ghost->SnapBlend.IsSet();
			const bool bWasSnapped = Ghost->PreviousSnapTarget.IsSet();
			if (bLocal)
			{
				bCanPlace = UpdateLocalPreview(*PC, Session, *Ghost, DeltaSeconds);
			}
			else
			{
				const double FreeMoveAlpha = FMath::Clamp(DeltaSeconds * 16.0, 0.0, 1.0);
				const bool bTurned = Ghost->bLastRemoteReversed != Player.bReversed;
				Ghost->bLastRemoteReversed = Player.bReversed;
				const FTransform Pose = BlendGhostPose(*Ghost, Player.PreviewTransform, Player.bSnapped, DeltaSeconds, FreeMoveAlpha, bTurned);
				Ghost->Actor->SetActorLocationAndRotation(Pose.GetLocation(), Pose.GetRotation());
			}

			FVector WorldDelta = FVector::ZeroVector;
			if (bExistingGhost && !bWasSnapped && !bWasBlending && !Ghost->SnapBlend.IsSet() && !Ghost->PreviousSnapTarget.IsSet())
			{
				const FVector Center = (Ghost->Ports[0].GetLocation() + Ghost->Ports[1].GetLocation()) * 0.5;
				WorldDelta = Ghost->Actor->GetActorTransform().TransformPosition(Center) - PreviousPose.TransformPosition(Center);
			}
			UpdateVisualPose(*Ghost, WorldDelta, Session.LayoutScale, DeltaSeconds);
		}
	}

	for (auto It = Ghosts.CreateIterator(); It; ++It)
	{
		if (!VisiblePlayers.Contains(It.Key()))
		{
			if (AActor* Ghost = It.Value().Actor.Get())
			{
				Ghost->Destroy();
			}
			It.RemoveCurrent();
		}
	}

	if (Session.bIsOpen && bOwnReady && !bOwnPlaced)
	{
		BindInput(Input);
	}
	else
	{
		CameraPointer.Reset();
		CameraPreviewBounds.Init();
		ClearInput();
	}

	const TCHAR* Status = nullptr;
	if (SessionId <= 0) Status = TEXT("배치 정보를 준비 중입니다.");
	else if (!Session.bIsOpen) Status = TEXT("트랙 배치가 끝났습니다.");
	else if (!bOwnReady) Status = TEXT("참가 정보를 준비 중입니다.");
	else if (bOwnPlaced) Status = TEXT("설치 완료 · 다른 참가자 대기 중");
	else if (LastResult == EMWTrackPlacementResult::CourseChanged) Status = TEXT("코스가 바뀌었습니다. 끝점을 다시 확인하세요.");
	else if (LastResult == EMWTrackPlacementResult::Unavailable) Status = TEXT("설치할 수 없습니다. 위치를 다시 확인하세요.");
	// 승인 대기에는 스냅 안내를 유지해 요청 순간 문구가 잠깐 교체되는 현상을 막는다.
	else if (bWaitingForReply || bCanPlace) Status = TEXT("좌클릭 / Space · 설치");

	if (auto* Widget = Cast<UMWTrackSelectionWidget>(PC->TrackSelectionWidget))
	{
		FText StatusText = Status ? FText::FromString(Status)
            : NSLOCTEXT("MWTrackPlacement", "ApproachAndRotate",
                "끝점에 가까이 가면 스냅됩니다\nQ/E 키로 트랙을 회전할 수 있습니다");
		if (Session.bIsOpen && bOwnReady && !bOwnPlaced)
		{
			if (LastResult == EMWTrackPlacementResult::ReselectionOpened)
			{
				StatusText = NSLOCTEXT("MWTrackPlacement", "PreparingReselection", "배치할 수 있는 트랙이 없어 다시 선택합니다.");
			}
			else if (LastResult == EMWTrackPlacementResult::NoCompatibleTracks)
			{
				StatusText = NSLOCTEXT("MWTrackPlacement", "NotEnoughReselectionOffers", "다시 배치할 수 있는 트랙 후보가 부족합니다.");
			}
			else if (bCanRecoverBlocked)
			{
				StatusText = PreviewFit == EMWTrackPlacementResult::CourseOverlap
					? NSLOCTEXT("MWTrackPlacement", "RecoverOverlap", "기존 트랙과 겹칩니다\n좌클릭 / Space로 다시 선택")
					: NSLOCTEXT("MWTrackPlacement", "RecoverBlocked", "양쪽 방향이 막혔습니다 · 좌클릭 / Space로 다시 선택");
			}
			else if (PreviewFit == EMWTrackPlacementResult::CourseOverlap || (!bCanPlace && LastResult == EMWTrackPlacementResult::CourseOverlap))
			{
				StatusText = NSLOCTEXT("MWTrackPlacement", "TurnAwayFromCourse", "기존 트랙과 겹칩니다 · Q/E로 방향 변경");
			}
			else if (PreviewFit == EMWTrackPlacementResult::BelowPlacementFloor || LastResult == EMWTrackPlacementResult::BelowPlacementFloor)
			{
				StatusText = NSLOCTEXT("MWTrackPlacement", "TurnAboveFloor", "지면에 걸립니다 · Q/E로 방향 변경");
			}
		}
		Widget->ShowPlacementStatus(StatusText);
		const bool bNeedsGuide = Session.bIsOpen && bOwnReady && !bOwnPlaced && !bCanPlace && !bWaitingForReply;
		const FVector Endpoint = Session.OpenEnds.IsEmpty() ? FVector::ZeroVector : Session.OpenEnds[0].WorldFrame.GetLocation();
		Widget->ShowPlacementEndpoint(bNeedsGuide && !Session.OpenEnds.IsEmpty() ? &Endpoint : nullptr);
	}
}

UMWTrackPlacementViewComponent::FGhost* UMWTrackPlacementViewComponent::GetOrCreateGhost(
	int32 PlayerId, const FMWPlayerTrackPlacement& Player, bool bLocal)
{
	if (FGhost* Existing = Ghosts.Find(PlayerId))
	{
		if (AActor* Actor = Existing->Actor.Get())
		{
			if (TSoftClassPtr<AActor>(Actor->GetClass()) == Player.TrackClass)
			{
				return Existing;
			}
			Actor->Destroy();
		}
		Ghosts.Remove(PlayerId);
	}

	UClass* TrackClass = Player.TrackClass.LoadSynchronous();

	if (!TrackClass)
	{
		return nullptr;
	}

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Actor = GetWorld()->SpawnActor<AActor>(TrackClass, Player.PreviewTransform, Params);

	if (!Actor)
	{
		return nullptr;
	}

	Actor->SetReplicates(false);
	Actor->SetActorTickEnabled(false);
	if (auto* Runtime = GetWorld()->GetSubsystem<UMWTrackRuntimeSubsystem>())
	{
		Runtime->SetTrackPreview(*Actor, true);
	}

	FGhost Ghost;
	Ghost.Actor = Actor;
	Ghost.bLastRemoteReversed = Player.bReversed;

	if (!MWTrackSnap::ReadPorts(*Actor, Ghost.Ports))
	{
		Actor->Destroy();
		return nullptr;
	}

	Ghost.GroundPoints = MWTrackPlacementClearance::ReadLocalPoints(*Actor, MakeArrayView(&Ghost.Ports[0], 2));
	for (const FVector& Point : Ghost.GroundPoints)
	{
		Ghost.LocalBounds += Point;
	}
	Actor->SetActorEnableCollision(false);
	const FLinearColor Color = bLocal ? LocalColor : RemoteColors[(PlayerId - 1) % UE_ARRAY_COUNT(RemoteColors)];
	MWTrackPreview::ShowWireframes(*Actor);
	MWTrackPreview::SetWireframeColor(*Actor, Color);
	if (USceneComponent* Wireframes = MWTrackPreview::FindWireframeGroup(*Actor))
	{
		if (const USceneComponent* Parent = Wireframes->GetAttachParent();
			Parent && !Wireframes->IsUsingAbsoluteLocation() && !Wireframes->IsUsingAbsoluteRotation())
		{
			// 표시 그룹의 부모 좌표로 포트 중앙을 옮겨 표시용 회전 피벗을 잡는다.
			const FTransform& ParentWorld = Parent->GetComponentTransform();
			const FTransform& ActorWorld = Actor->GetActorTransform();
			const FVector Center = (Ghost.Ports[0].GetLocation() + Ghost.Ports[1].GetLocation()) * 0.5;
			Ghost.HeldSway.Emplace(FHeldSway{Wireframes, Wireframes->GetRelativeTransform(),
				ParentWorld.InverseTransformPosition(ActorWorld.TransformPosition(Center))});
		}
	}
	return &Ghosts.Add(PlayerId, MoveTemp(Ghost));
}

bool UMWTrackPlacementViewComponent::UpdateLocalPreview(AMWGameplayPlayerController& PC,
	const FMWTrackPlacementSession& Session, FGhost& Ghost, float DeltaSeconds)
{
	if (bWaitingForReply || LastResult == EMWTrackPlacementResult::ReselectionOpened)
	{
		return false;
	}

#if WITH_EDITOR
	const auto PreviousFit = PreviewFit;
#endif
	PreviewFit = EMWTrackPlacementResult::Accepted;
	bCanRecoverBlocked = false;
	FTransform Target;
	bool bSnapped;
	if (!ResolveGhostFromPointer(PC, Session, Ghost, Target, bSnapped))
	{
		if (Ghost.SnapBlend.IsSet())
		{
			// 포인터를 읽을 수 없을 때는 마지막 표시 목표까지 보간만 마치고 입력을 전송하지 않는다.
			const FTransform LastTarget = Ghost.SnapBlend->Target;
			const bool bLastTargetSnapped = Ghost.PreviousSnapTarget.IsSet();
			Ghost.Actor->SetActorTransform(BlendGhostPose(Ghost, LastTarget, bLastTargetSnapped, DeltaSeconds, 1.0));
			SetGhostSnapColor(Ghost, bLastTargetSnapped && !Ghost.SnapBlend.IsSet());
#if WITH_EDITOR
			if (!Ghost.SnapBlend.IsSet() && FParse::Param(FCommandLine::Get(), TEXT("MWVerifyTrackPlacement")))
			{
				UE_LOG(LogTemp, Display, TEXT("MWTrackSnapBlend world=%s ghost=%s completed_without_pointer"),
					*GetWorld()->GetName(), *Ghost.Actor->GetName());
			}
#endif
		}
		return false;
	}
	CameraPointer = Intent.CursorLocation;
	CameraPreviewBounds = Ghost.LocalBounds.TransformBy(Target);
	const bool bTurned = Ghost.bLastLocalReversed != Intent.bReversed;
	Ghost.bLastLocalReversed = Intent.bReversed;
	if (bSnapped)
	{
		PreviewFit = MWTrackPlacementClearance::CheckPort(*Ghost.Actor.Get(), Ghost.GroundPoints,
			Ghost.Ports, Session, Intent.SourcePort, &Ghost.PreviewFit);
		bCanRecoverBlocked = PreviewFit != EMWTrackPlacementResult::Accepted
			&& MWTrackPlacementClearance::CheckPort(*Ghost.Actor.Get(), Ghost.GroundPoints, Ghost.Ports,
				Session, 1 - Intent.SourcePort, &Ghost.PreviewFit) != EMWTrackPlacementResult::Accepted;
#if WITH_EDITOR
		if (PreviewFit != PreviousFit && FParse::Param(FCommandLine::Get(), TEXT("MWVerifyTrackPlacement")))
		{
			UE_LOG(LogTemp, Display, TEXT("MWPlacementPreviewFit world=%s session=%d revision=%d source=%d result=%s"),
				*GetWorld()->GetOutermost()->GetName(), Session.SessionId, Session.CourseRevision, Intent.SourcePort,
				*UEnum::GetValueAsString(PreviewFit));
		}
#endif
	}
	// 거절된 자세에는 도착 색상과 접점 섬광도 같이 막는다.
	const bool bValidSnap = bSnapped && PreviewFit == EMWTrackPlacementResult::Accepted;
	Ghost.Actor->SetActorTransform(BlendGhostPose(Ghost, Target, bValidSnap, DeltaSeconds, 1.0, bTurned));
	const bool bVisiblySnapped = bValidSnap && !Ghost.SnapBlend.IsSet();
	SetGhostSnapColor(Ghost, bVisiblySnapped);

	const double Now = GetWorld()->GetTimeSeconds();
	// 로컬 고스트는 매 프레임 갱신하되 원격 표시용 위치 전송은 초당 20회로 제한한다.
	if (Now >= NextPreviewTime)
	{
		PC.ServerUpdateTrackPlacementPreview(SessionId, ++PreviewSequence, Intent);
		NextPreviewTime = Now + 0.05;
	}
	return bVisiblySnapped;
}

bool UMWTrackPlacementViewComponent::ResolveGhostFromPointer(const AMWGameplayPlayerController& PC,
	const FMWTrackPlacementSession& Session, const FGhost& Ghost, FTransform& OutTarget, bool& bOutSnapped)
{
	FVector2D Screen;
	FVector Origin, Ray;
	if (IntentCourseRevision != Session.CourseRevision)
	{
		IntentCourseRevision = Session.CourseRevision;
		Intent.Target = {};
		Intent.CaptureTarget = {};
		Intent.bSnapRequested = false;
	}
	if (!MWCursorProjection::SampleViewportPointer(PC, Screen) || !PC.DeprojectScreenPositionToWorld(Screen.X, Screen.Y, Origin, Ray)
		|| !MWTrackSnap::UpdateIntentFromRay(Ghost.Ports, Session, Origin, Ray, Intent))
	{
		return false;
	}
	bOutSnapped = MWTrackSnap::Resolve(Ghost.Ports, Session, Intent, OutTarget);
	return true;
}

FTransform UMWTrackPlacementViewComponent::BlendGhostPose(FGhost& Ghost, const FTransform& Target, bool bSnapped,
	float DeltaSeconds, double FreeMoveAlpha, bool bTurned) const
{
	const AActor& Actor = *Ghost.Actor.Get();
	const FTransform& Current = Actor.GetActorTransform();
	const bool bWasSnapped = Ghost.PreviousSnapTarget.IsSet();
	const bool bChangedTarget = bWasSnapped && bSnapped && !Ghost.PreviousSnapTarget->Equals(Target);
	const bool bStartTurn = bTurned && !bWasSnapped && !bSnapped;
	const bool bStartBlend = bWasSnapped != bSnapped || bChangedTarget || bStartTurn;
	if (bStartBlend)
	{
		// 스냅 전 Q/E와 연결 자세 전환은 화면에 그린 마지막 자세부터 이어 간다.
		Ghost.SnapBlend.Emplace(FGhostSnapBlend{Current, Target, 0.0, bStartTurn, {}});
	}
	if (bSnapped)
	{
		Ghost.PreviousSnapTarget = Target;
	}
	else
	{
		Ghost.PreviousSnapTarget.Reset();
		Ghost.SnapPulseAge.Reset();
	}

	const FTransform* Start = &Current;
	double Alpha = bSnapped ? 1.0 : FreeMoveAlpha;
	// 원격의 자유 자세도 포트 중앙을 따라 보간해 Q/E에서 트랙이 크게 휘돌지 않게 한다.
	bool bRotateAroundCenter = !bSnapped;
	if (Ghost.SnapBlend.IsSet())
	{
		FGhostSnapBlend& Blend = Ghost.SnapBlend.GetValue();
		Blend.Target = Target;
		Blend.ElapsedSeconds += DeltaSeconds;
		const auto* Presentation = GetDefault<UMWTrackPresentationSettings>();
		const double Duration = bSnapped ? Presentation->SnapSettleSeconds : Presentation->BlendSeconds;
		const double Progress = FMath::Clamp(Blend.ElapsedSeconds / FMath::Max(Duration, UE_SMALL_NUMBER), 0.0, 1.0);
		Alpha = FMath::InterpEaseOut(0.0, 1.0, Progress, 2.0);
		bool bJustReachedContact = false;
		if (bSnapped)
		{
			// 끝점에 빠르게 도달한 뒤 아주 조금 넘어가고 원래 스냅 자세에 정착한다.
			const double TimeLeft = Progress - 1.0;
			const double BackOut = 1.0 + TimeLeft * TimeLeft * (2.25 * TimeLeft + 1.25);
			const double Gap = FVector::Distance(Blend.Start.GetLocation(), Target.GetLocation());
			const double Overshoot = FMath::Max(0.0, Presentation->SnapOvershoot);
			Alpha = FMath::Min(BackOut, 1.0 + Overshoot / FMath::Max3(Gap, Overshoot, static_cast<double>(UE_SMALL_NUMBER)));
			if (!Blend.ContactElapsedSeconds.IsSet() && Alpha >= 1.0)
			{
				// 한 프레임에 끝점을 지나친 경우에도 처음 닿는 프레임은 정확한 연결 자세로 그린다.
				Alpha = 1.0;
				Blend.ContactElapsedSeconds = Blend.ElapsedSeconds;
				Ghost.SnapPulseAge = 0.0;
				bJustReachedContact = true;
				PulseSnapContact(Ghost, Target);
			}
		}
#if WITH_EDITOR
		if ((bStartBlend || bJustReachedContact || Progress >= 1.0) &&
			FParse::Param(FCommandLine::Get(), TEXT("MWVerifyTrackPlacement")))
		{
			const TCHAR* Event = bStartBlend ? TEXT("begin") : Progress >= 1.0 ? TEXT("end") : TEXT("contact");
			UE_LOG(LogTemp, Display, TEXT("MWTrackSnapBlend world=%s ghost=%s %s mode=%s elapsed=%.4f alpha=%.4f gap_cm=%.3f contact=%d"),
				*GetWorld()->GetName(), *Actor.GetName(), Event,
				Blend.bRotateAroundCenter ? TEXT("turn") : bChangedTarget ? TEXT("retarget")
					: bSnapped ? TEXT("snap") : TEXT("release"), Blend.ElapsedSeconds,
				Alpha, FVector::Distance(Blend.Start.GetLocation(), Target.GetLocation()), bJustReachedContact);
		}
#endif
		if (Progress >= 1.0)
		{
			Ghost.SnapBlend.Reset();
			return Target;
		}
		Start = &Blend.Start;
		bRotateAroundCenter = Blend.bRotateAroundCenter;
	}
	else if (Alpha >= 1.0)
	{
		return Target;
	}
	const FQuat Rotation = FQuat::Slerp(Start->GetRotation(), Target.GetRotation(), Alpha);
	FVector Location = FMath::Lerp(Start->GetLocation(), Target.GetLocation(), Alpha);
	if (bRotateAroundCenter)
	{
		// BP 피벗이 도로 밖에 있어도 양쪽 포트의 중앙이 커서에서 벗어나지 않게 회전한다.
		const FVector PortCenter = (Ghost.Ports[0].GetLocation() + Ghost.Ports[1].GetLocation()) * 0.5;
		const FVector Center = FMath::Lerp(Start->TransformPosition(PortCenter), Target.TransformPosition(PortCenter), Alpha);
		Location = Center - Rotation.RotateVector(Target.GetScale3D() * PortCenter);
	}
	return FTransform(Rotation, Location, Target.GetScale3D());
}

void UMWTrackPlacementViewComponent::PulseSnapContact(const FGhost& Ghost, const FTransform& Target) const
{
	auto* PC = CastChecked<AMWGameplayPlayerController>(GetOwner());
	const auto* GS = GetWorld()->GetGameState<AMWGameplayGameState>();
	auto* Widget = Cast<UMWTrackSelectionWidget>(PC->TrackSelectionWidget);
	if (!GS || !Widget)
	{
		return;
	}

	// 원격 보간이 늦게 끝났을 때 이미 바뀐 끝점에서 섬광을 재생하지 않는다.
	const auto& Ends = GS->GetConstructionComponent()->GetPlacementSession().OpenEnds;
	if (Ends.IsEmpty())
	{
		return;
	}
	const FVector Contact = Ends[0].WorldFrame.GetLocation();
	const auto ReachesContact = [&Target, &Contact](const FTransform& Port)
	{
		return Target.TransformPosition(Port.GetLocation()).Equals(Contact, SnapContactTolerance);
	};
	if (ReachesContact(Ghost.Ports[0]) || ReachesContact(Ghost.Ports[1]))
	{
		Widget->PulsePlacementEndpoint(Contact);
#if WITH_EDITOR
		if (FParse::Param(FCommandLine::Get(), TEXT("MWVerifyTrackPlacement")))
		{
			UE_LOG(LogTemp, Display, TEXT("MWPlacementContact world=%s ghost=%s point=%s"),
				*GetWorld()->GetOutermost()->GetName(), *Ghost.Actor->GetName(), *Contact.ToCompactString());
		}
#endif
	}
}

void UMWTrackPlacementViewComponent::UpdateVisualPose(FGhost& Ghost, const FVector& WorldDelta, double LayoutScale, float DeltaSeconds) const
{
	if (!Ghost.HeldSway.IsSet())
	{
		return;
	}
	FHeldSway& Sway = Ghost.HeldSway.GetValue();
	USceneComponent* Wireframes = Sway.Wireframes.Get();
	if (!Wireframes || !Wireframes->GetAttachParent())
	{
		return;
	}

	const auto* Presentation = GetDefault<UMWTrackPresentationSettings>();
	// 화면 확대율과 무관하게 모델의 수평 이동을 표시 좌표계로 옮긴다.
	const FTransform& Parent = Wireframes->GetAttachParent()->GetComponentTransform();
	const FVector PlanarDelta(WorldDelta.X, WorldDelta.Y, 0.0);
	const FVector Direction = Parent.InverseTransformVectorNoScale(PlanarDelta.GetSafeNormal());
	const FVector Up = Parent.InverseTransformVectorNoScale(FVector::UpVector);
	const FVector Axis = FVector::CrossProduct(Up, Direction).GetSafeNormal();
	const double FullDelta = Presentation->HeldSwayFullSpeed * LayoutScale * DeltaSeconds;
	const double Amount = FullDelta > UE_SMALL_NUMBER ? FMath::Min(1.0, PlanarDelta.Size() / FullDelta) : 0.0;
	const double Angle = FMath::DegreesToRadians(Amount * Presentation->HeldSwayMaxDegrees);
	const FQuat DesiredTilt = Axis.IsNearlyZero() ? FQuat::Identity : FQuat(Axis, Angle);
	const double Follow = FMath::Clamp(DeltaSeconds / FMath::Max(Presentation->BlendSeconds, UE_SMALL_NUMBER), 0.0, 1.0);
	const FQuat Tilt = FQuat::Slerp(Sway.Tilt, DesiredTilt, Follow);

	double DisplayScale = 1.0;
	if (Ghost.SnapPulseAge.IsSet() && Presentation->SnapPulseSeconds > 0.0)
	{
		const double Progress = Ghost.SnapPulseAge.GetValue() / Presentation->SnapPulseSeconds;
		DisplayScale += (Presentation->SnapPeakScale - 1.0)
			* MWTrackConnectionPulse::Evaluate(Progress, Presentation->ConnectionPulseKeys);
		Ghost.SnapPulseAge.GetValue() += DeltaSeconds;
		if (Progress >= 1.0)
		{
			Ghost.SnapPulseAge.Reset();
		}
	}
	if (Tilt.Equals(Sway.Tilt) && DisplayScale == Sway.DisplayScale)
	{
		return;
	}
	Sway.Tilt = Tilt;
	Sway.DisplayScale = DisplayScale;

	// 크기와 기울기는 와이어프레임에만 적용한다. 확정 좌표와 연결점은 고스트의 기존 루트를 사용한다.
	const FVector Location = Sway.Center + Tilt.RotateVector((Sway.RestPose.GetLocation() - Sway.Center) * DisplayScale);
	Wireframes->SetRelativeTransform(FTransform(Tilt * Sway.RestPose.GetRotation(), Location,
		Sway.RestPose.GetScale3D() * DisplayScale));
#if WITH_EDITOR
	if (FParse::Param(FCommandLine::Get(), TEXT("MWVerifyTrackPlacement")))
	{
		UE_LOG(LogTemp, Display, TEXT("MWTrackGhostVisual world=%s ghost=%s sway_deg=%.2f wire_scale=%.4f"),
			*GetWorld()->GetOutermost()->GetName(), *GetNameSafe(Ghost.Actor.Get()), FMath::RadiansToDegrees(Tilt.GetAngle()), DisplayScale);
	}
#endif
}

void UMWTrackPlacementViewComponent::SetGhostSnapColor(FGhost& Ghost, bool bSnapped) const
{
	if (Ghost.bSnapped == bSnapped)
	{
		return;
	}
	Ghost.bSnapped = bSnapped;
	if (AActor* Actor = Ghost.Actor.Get())
	{
		MWTrackPreview::SetWireframeColor(*Actor, bSnapped ? SnapColor : LocalColor);
	}
	if (bSnapped)
	{
		// 내 고스트가 유효한 접합 자세에 도달할 때만 소리를 내고 유지·거절 상태에서는 반복하지 않는다.
		const auto& Settings = *GetDefault<UMWTrackPresentationSettings>();
		if (USoundBase* Sound = Settings.SnapSound.LoadSynchronous())
		{
			const UAudioComponent* Audio = UGameplayStatics::SpawnSound2D(this, Sound, Settings.SnapSoundVolume);
			if (FParse::Param(FCommandLine::Get(), TEXT("MWVerifyTrackPlacement")))
			{
				UE_LOG(LogTemp, Display, TEXT("MWTrackSnapSound world=%s sound=%s playing=%d"),
					*GetWorld()->GetOutermost()->GetName(), *Sound->GetName(), Audio && Audio->IsPlaying());
			}
		}
	}
}

void UMWTrackPlacementViewComponent::BindInput(UEnhancedInputComponent* Input)
{
	if (!Input || BoundInput.Get() == Input)
	{
		return;
	}
	if (!bTriedLoadingInput)
	{
		bTriedLoadingInput = true;
		InputData = UMWAssetManager::Get().LoadAssetSynchronous<UMWInputData>(MWGameplayTags::Asset_Input_PlaceConstruction);
	}
	const auto* Accept = InputData ? InputData->FindInputActionByTag(MWGameplayTags::Input_Accept) : nullptr;
	const auto* Turn = InputData ? InputData->FindInputActionByTag(MWGameplayTags::Input_Turn) : nullptr;
	if (!Accept || !Turn || !InputData->GetMappingContext())
	{
		return;
	}
	auto* PC = CastChecked<AMWGameplayPlayerController>(GetOwner());
	auto* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer());
	if (!Subsystem)
	{
		return;
	}
	ClearInput();
	BoundInput = Input;
	InputBindings.Add(Input->BindAction(Accept, ETriggerEvent::Started, this, &ThisClass::HandleAccept).GetHandle());
	InputBindings.Add(Input->BindAction(Turn, ETriggerEvent::Started, this, &ThisClass::HandleTurn).GetHandle());
	FModifyContextOptions Options;
	Options.bIgnoreAllPressedKeysUntilRelease = true;
	Subsystem->AddMappingContext(InputData->GetMappingContext(), 1, Options);
}

void UMWTrackPlacementViewComponent::ClearInput()
{
	if (InputBindings.IsEmpty())
	{
		return;
	}
	if (auto* Input = BoundInput.Get())
	{
		for (uint32 Handle : InputBindings)
		{
			Input->RemoveBindingByHandle(Handle);
		}
	}
	auto* PC = CastChecked<AMWGameplayPlayerController>(GetOwner());
	if (auto* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
	{
		Subsystem->RemoveMappingContext(InputData->GetMappingContext());
	}
	BoundInput.Reset();
	InputBindings.Reset();
}

void UMWTrackPlacementViewComponent::HandleTurn()
{
	if (!bWaitingForReply && !bAccepted)
	{
		Intent.bReversed = !Intent.bReversed;
		LastResult = EMWTrackPlacementResult::Accepted;
	}
}

void UMWTrackPlacementViewComponent::HandleAccept()
{
	if (bWaitingForReply || bAccepted || LastResult == EMWTrackPlacementResult::ReselectionOpened)
	{
		return;
	}

	auto* PC = CastChecked<AMWGameplayPlayerController>(GetOwner());
	const auto* GS = GetWorld()->GetGameState<AMWGameplayGameState>();
	const auto* PS = PC->GetPlayerState<AMWPlayerState>();
	if (!PC->IsLocalController() || !GS || !PS || PC->GetConstructionPresentationPhase() != EMWRoomPhase::TrackPlacement)
	{
		return;
	}

	const auto& Session = GS->GetConstructionComponent()->GetPlacementSession();
	const auto& Player = PS->GetPlayerConstructionComponent()->GetPlacement();
	if (!Session.bIsOpen || Session.SessionId != SessionId || Player.SessionId != SessionId || Player.bPlaced)
	{
		return;
	}

	// 확정 입력은 미리보기 틱보다 먼저 들어올 수 있으므로 지금 커서 위치로 다시 판정한다.
	FGhost* Ghost = Ghosts.Find(PS->GetLobbyMemberId());
	FTransform ResolvedTarget;
	bool bSnapped;
	if (!Ghost || !Ghost->Actor.IsValid() || !ResolveGhostFromPointer(*PC, Session, *Ghost, ResolvedTarget, bSnapped) || !bSnapped)
	{
		return;
	}

	FMWTrackPlacementIntent Request = Intent;
	const auto Fit = MWTrackPlacementClearance::CheckPort(*Ghost->Actor.Get(), Ghost->GroundPoints,
		Ghost->Ports, Session, Intent.SourcePort);
	if (Fit != EMWTrackPlacementResult::Accepted)
	{
		Request.bRecoverBlocked = !MWTrackPlacementClearance::FitsEitherCoursePort(*Ghost->Actor.Get(),
			Ghost->GroundPoints, Ghost->Ports, Session, Session.OpenEnds[0], Session.PlacedTracks);
		// 서버 응답을 기다리는 동안 거절될 자세를 확정 색상으로 바꾸지 않는다.
		PendingInstallPose.Reset();
		bWaitingForReply = true;
		PC->ServerPlaceTrack(SessionId, Session.CourseRevision, Request);
		return;
	}

#if WITH_EDITOR
	const FTransform Visual = Ghost->Actor->GetActorTransform();
#endif
	// 확정 입력이 보간보다 먼저 들어오면 클릭으로 판정한 위치에서 서버 응답을 기다린다.
	Ghost->SnapBlend.Reset();
	Ghost->PreviousSnapTarget = ResolvedTarget;
	Ghost->Actor->SetActorTransform(ResolvedTarget);
	SetGhostSnapColor(*Ghost, true);

#if WITH_EDITOR
	if (FParse::Param(FCommandLine::Get(), TEXT("MWVerifyTrackPlacement")))
	{
		const FVector P = ResolvedTarget.GetLocation(), Scale = ResolvedTarget.GetScale3D();
		const FQuat Q = ResolvedTarget.GetRotation();
		float X = 0.f, Y = 0.f;
		PC->GetMousePosition(X, Y);
		UE_LOG(LogTemp, Display, TEXT("MWPlacement accept world=%s member=%d session=%d revision=%d target=%d:%d source=%d pointer=(%.1f,%.1f) resolved=(%.9f,%.9f,%.9f) quat=(%.9f,%.9f,%.9f,%.9f) scale=(%.9f,%.9f,%.9f) visual_gap_cm=%.3f visual_gap_deg=%.3f locked_gap_cm=%.6f locked_gap_deg=%.6f"),
			*GetWorld()->GetName(), PS->GetLobbyMemberId(), SessionId, Session.CourseRevision,
			Intent.Target.PieceId, Intent.Target.PortIndex, Intent.SourcePort, X, Y,
			P.X, P.Y, P.Z, Q.X, Q.Y, Q.Z, Q.W, Scale.X, Scale.Y, Scale.Z,
			FVector::Distance(P, Visual.GetLocation()), FMath::RadiansToDegrees(Q.AngularDistance(Visual.GetRotation())),
			FVector::Distance(P, Ghost->Actor->GetActorLocation()),
			FMath::RadiansToDegrees(Q.AngularDistance(Ghost->Actor->GetActorQuat())));
	}
#endif
	bWaitingForReply = true;
	PendingInstallPose = ResolvedTarget;
	PC->ServerPlaceTrack(SessionId, Session.CourseRevision, Intent);
}

void UMWTrackPlacementViewComponent::HandlePlacementReply(int32 ReplySessionId, EMWTrackPlacementResult Result)
{
	if (SessionId != ReplySessionId || !bWaitingForReply)
	{
		return;
	}
	bWaitingForReply = false;
	bAccepted = Result == EMWTrackPlacementResult::Accepted;
	if (!bAccepted) PendingInstallPose.Reset();
	LastResult = Result;
}

void UMWTrackPlacementViewComponent::ResetView()
{
	IntentCourseRevision = INDEX_NONE;
	CameraPointer.Reset();
	CameraPreviewBounds.Init();
	PendingInstallPose.Reset();
	ClearInput();
	for (const auto& Entry : Ghosts)
	{
		if (AActor* Actor = Entry.Value.Actor.Get())
		{
			Actor->Destroy();
		}
	}
	Ghosts.Reset();
	Intent = {};
	SessionId = 0;
	PreviewSequence = 0;
	NextPreviewTime = 0.0;
	bWaitingForReply = false;
	bAccepted = false;
	PreviewFit = EMWTrackPlacementResult::Accepted;
	bCanRecoverBlocked = false;
	LastResult = EMWTrackPlacementResult::Accepted;
}
