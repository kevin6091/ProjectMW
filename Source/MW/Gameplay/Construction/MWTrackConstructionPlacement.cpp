#include "Gameplay/Construction/MWTrackConstructionComponent.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Gameplay/Construction/MWPlayerConstructionComponent.h"
#include "Gameplay/Construction/MWTrackPreview.h"
#include "Gameplay/Construction/MWTrackPlacementClearance.h"
#include "Gameplay/Track/MWTrackRuntimeSubsystem.h"
#include "Gameplay/Track/MWTrackRuntimeSettings.h"
#include "LogChannel.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Player/Cursor/MWPlayerCursorComponent.h"
#include "System/GameState/MWGameplayGameState.h"
#include "System/MWPlayerState.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

bool UMWTrackConstructionComponent::FPreparedTrack::SetTransform(const FTransform& Transform) const
{
	AActor* Track = Actor.Get();
	return Track && Track->SetActorTransform(Transform, false, nullptr, ETeleportType::TeleportPhysics);
}

FMWTrackEndId UMWTrackConstructionComponent::FPreparedTrack::GetHeldPort(int32 CourseRevision, double Now) const
{
	// 이전 리비전과 만료된 프리뷰는 새 확정의 해제 여유를 열어 주지 않는다.
	return HeldPortRevision == CourseRevision && Now - HeldPortSampleTime <= UMWPlayerCursorComponent::ExpirySeconds
		? HeldPortTarget : FMWTrackEndId{};
}

void UMWTrackConstructionComponent::FPreparedTrack::Destroy() const
{
	if (AActor* Track = Actor.Get())
	{
		Track->Destroy();
	}
}

bool UMWTrackConstructionComponent::PrepareTrack(const TSoftClassPtr<AActor>& TrackClass, const FVector& Origin, bool bSinglePort,
	FPreparedTrack& OutTrack, FText& OutError)
{
	// 일반 조각과 시작·종료 조각 모두 같은 BP 참조로 준비한다.
	UClass* Class = TrackClass.LoadSynchronous();
	if (!Class || Class->HasAnyClassFlags(CLASS_Abstract))
	{
		OutError = FText::FromString(FString::Printf(TEXT("트랙 BP를 불러올 수 없습니다. %s"), *TrackClass.ToString()));
		return false;
	}

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Track = GetWorld()->SpawnActor<AActor>(Class, FTransform(Origin), Params);
	if (!Track)
	{
		OutError = FText::FromString(TEXT("배치할 트랙을 만들 수 없습니다."));
		return false;
	}

	// 서버는 BP에서 포트를 직접 읽고 설치 전까지 Actor를 숨겨 둔다.
	OutTrack.Actor = Track;
	OutTrack.bEnableCollision = Track->GetActorEnableCollision();
	OutTrack.bEnableTick = Track->IsActorTickEnabled();
	Track->SetReplicates(false);
	Track->SetActorHiddenInGame(true);
	Track->SetActorTickEnabled(false);
	if (auto* Runtime = GetWorld()->GetSubsystem<UMWTrackRuntimeSubsystem>())
	{
		Runtime->SetTrackPreview(*Track, true);
	}
	const bool bHasPorts = bSinglePort ? MWTrackSnap::ReadFirstPort(*Track, OutTrack.Ports[0])
		: MWTrackSnap::ReadPorts(*Track, OutTrack.Ports);
	if (!bHasPorts)
	{
		OutError = FText::FromString(FString::Printf(
			TEXT("%s의 연결점을 확인해 주세요."), *GetNameSafe(Class)));
		OutTrack.Destroy();
		return false;
	}
	OutTrack.GroundPoints = MWTrackPlacementClearance::ReadLocalPoints(*Track,
		MakeArrayView(&OutTrack.Ports[0], bSinglePort ? 1 : 2));
	Track->SetActorEnableCollision(false);
	return true;
}

void UMWTrackConstructionComponent::PublishTrack(const FPreparedTrack& Prepared, const FTransform& Transform,
	FMWTrackEndId ConnectedTo, int32 PortIndex)
{
	AActor* Track = Prepared.Actor.Get();
	check(Track);
	// 설치된 도로와 같은 위치에 있던 미리보기 선을 도로가 보이기 전에 숨긴다.
	MWTrackPreview::HideWireframes(*Track);
	Track->SetActorHiddenInGame(false);
	Track->SetActorEnableCollision(Prepared.bEnableCollision);
	Track->SetActorTickEnabled(Prepared.bEnableTick);
	Track->bAlwaysRelevant = true;
	Track->SetReplicates(true);
	// 설치 도로는 움직이지 않는다. 생성 패킷의 양자화 오차는 확정 Transform으로 보정한다.
	Track->SetReplicateMovement(false);
	if (auto* Runtime = GetWorld()->GetSubsystem<UMWTrackRuntimeSubsystem>())
	{
		Runtime->SetTrackPreview(*Track, false);
	}
	Track->ForceNetUpdate();

	const int32 PieceId = PlacementSession.PlacedTracks.Num() + 1;
	TInlineComponentArray<UPrimitiveComponent*> Primitives(Track);
	const bool bRequiresCollision = Primitives.ContainsByPredicate([](const UPrimitiveComponent* Part)
	{
		return Part->IsQueryCollisionEnabled();
	});
	FMWPlacedTrack& Placed = PlacementSession.PlacedTracks.AddDefaulted_GetRef();
	Placed.PieceId = PieceId;
	Placed.Actor = Track;
	Placed.WorldTransform = Transform;
	Placed.ConnectedTo = ConnectedTo;
	Placed.ConnectedPortIndex = PortIndex;
	Placed.TrackClass = TSoftClassPtr<AActor>(Track->GetClass());
	Placed.bRequiresCollision = bRequiresCollision;
	Placed.bCheckpoint = GetWorld()->GetSubsystem<UMWTrackRuntimeSubsystem>()->IsCheckpointTrack(*Track);
	// 게시 직후에는 지연 생성하는 Runtime 충돌이 없을 수 있어 표시 메시도 범위에 포함한다.
	PlacementSession.CourseBounds += Track->GetComponentsBoundingBox(true);
	++PlacementSession.CourseRevision;
}

bool UMWTrackConstructionComponent::IsCourseReadyForRace(int32 SessionId, int32 CourseRevision) const
{
	if (SessionId <= 0 || CourseRevision <= 0 || PlacementSession.SessionId != SessionId
		|| PlacementSession.CourseRevision != CourseRevision || PlacementSession.bIsOpen
		|| PlacementSession.PlacedTracks.IsEmpty())
	{
		return false;
	}
	for (const FMWPlacedTrack& Track : PlacementSession.PlacedTracks)
	{
		if (!IsValid(Track.Actor) || !Track.Actor->HasActorBegunPlay() || Track.Actor->IsActorBeingDestroyed()
			|| !Track.Actor->GetActorTransform().Equals(Track.WorldTransform))
		{
			return false;
		}
		if (!Track.bRequiresCollision)
		{
			continue;
		}
		if (!Track.Actor->GetActorEnableCollision())
		{
			return false;
		}
		bool bFoundCollision = false;
		TInlineComponentArray<UPrimitiveComponent*> Primitives(Track.Actor);
		for (const UPrimitiveComponent* Part : Primitives)
		{
			if (Part->IsQueryCollisionEnabled())
			{
				if (!Part->IsRegistered()) return false;
				if (const auto* Mesh = Cast<UStaticMeshComponent>(Part))
				{
					if (!Mesh->GetStaticMesh()) continue;
					if (Mesh->GetStaticMesh()->IsCompiling()) return false;
				}
				// 빈 인스턴스 Models 그룹 등 엔진이 물리 본체를 만들지 않는 표시는 제외한다.
				if (!Part->ShouldCreatePhysicsState()) continue;
				bFoundCollision = true;
				if (!Part->IsPhysicsStateCreated()) return false;
			}
		}
		if (!bFoundCollision)
		{
			return false;
		}
	}
	return true;
}

void UMWTrackConstructionComponent::OnRep_PlacementSession()
{
	for (const auto& Placed : PlacementSession.PlacedTracks)
	{
		if (IsValid(Placed.Actor))
		{
			// 컴포넌트 표시 상태는 Actor의 생성 정보와 별개라 수신 쪽에서도 적용한다.
			MWTrackPreview::HideWireframes(*Placed.Actor);
			if (!Placed.Actor->GetActorTransform().Equals(Placed.WorldTransform))
			{
				Placed.Actor->SetActorTransform(Placed.WorldTransform, false, nullptr, ETeleportType::TeleportPhysics);
			}
		}
	}
	OnPlacementSessionChanged.Broadcast();
}

bool UMWTrackConstructionComponent::BeginPlacement(const FTransform& BuildFrame, double LayoutScale, FText& OutError)
{
	auto* GS = Cast<AMWGameplayGameState>(GetOwner());

	if (!HasServerAuthority()
		|| !GS
		|| GS->GetRoomPhase() != EMWRoomPhase::TrackPlacement
		|| !IsAllSelectionsConfirmed()
		|| PlacementSession.bIsOpen
		|| BuildFrame.ContainsNaN()
		|| !BuildFrame.GetRotation().IsNormalized()
		|| !FMath::IsFinite(LayoutScale)
		|| LayoutScale < 1.0)
	{
		OutError = FText::FromString(TEXT("트랙 배치를 시작할 수 없습니다."));
		return false;
	}
	const auto* Settings = GetDefault<UMWTrackRuntimeSettings>();
	const auto& StartTrackClass = Settings->StartTrackClass;
	const auto& FinishTrackClass = Settings->FinishTrackClass;
	const bool bExtending = !PlacementSession.PlacedTracks.IsEmpty();
	FMWPlacedTrack* PreviousTail = bExtending ? PlacementSession.PlacedTracks.FindByPredicate([this](const FMWPlacedTrack& Track)
		{ return Track.PieceId == NextRoundEnd.Id.PieceId; }) : nullptr;
	if (bExtending && (!NextRoundEnd.Id.IsValid() || !PreviousTail || !IsValid(PreviousTail->Actor)
		|| !IsValid(PlacementSession.PlacedTracks.Last().Actor)
		|| PlacementSession.PlacedTracks.Last().TrackClass != FinishTrackClass
		|| !(PlacementSession.PlacedTracks.Last().ConnectedTo == NextRoundEnd.Id)))
	{
		OutError = FText::FromString(TEXT("이전 코스의 확장 연결점을 확인할 수 없습니다."));
		return false;
	}
	
	if (StartTrackClass.IsNull() || FinishTrackClass.IsNull() || StartTrackClass == FinishTrackClass)
	{
		OutError = FText::FromString(TEXT("프로젝트 설정에서 코스의 시작 및 종료 트랙 BP를 지정해 주세요."));
		return false;
	}
	const FVector BuildOrigin = bExtending ? NextRoundEnd.WorldFrame.GetLocation() : BuildFrame.GetLocation();

	TMap<TWeakObjectPtr<AMWPlayerState>, FPreparedTrack> PreparedTracks;
	TMap<TWeakObjectPtr<AMWPlayerState>, FMWPlayerTrackPlacement> PlayerPlacements;
	FPreparedTrack Starter;
	FPreparedTrack EndCap;
	const auto DiscardPrepared = [&PreparedTracks, &Starter, &EndCap]()
	{
		for (const auto& Entry : PreparedTracks)
		{
			Entry.Value.Destroy();
		}
		Starter.Destroy();
		EndCap.Destroy();
	};

	for (const auto& Participant : Participants)
	{
		AMWPlayerState* PS = Participant.Get();
		if (!PS || PS->IsInactive())
		{
			continue;
		}
		const auto Selection = PS->GetPlayerConstructionComponent()->GetSelection();
		const auto* Offer = SelectionSession.Offers.FindByPredicate([&Selection](const FMWTrackOffer& Item)
		{
			return Item.OfferId == Selection.SelectedOfferId;
		});
		if (!Selection.bConfirmed || Selection.SelectionSessionId != SelectionSession.SelectionSessionId
			|| Selection.OffersRevision != SelectionSession.OffersRevision || !Offer
			|| Offer->ClaimedByMemberId != PS->GetLobbyMemberId())
		{
			DiscardPrepared();
			OutError = FText::FromString(TEXT("아직 확정하지 않은 트랙이 있습니다."));
			return false;
		}

		FPreparedTrack& Prepared = PreparedTracks.Add(Participant);
		if (!PrepareTrack(Offer->TrackClass, BuildOrigin, false, Prepared, OutError))
		{
			DiscardPrepared();
			return false;
		}
		auto& Player = PlayerPlacements.Add(Participant);
		Player.SessionId = SelectionSession.SelectionSessionId;
		Player.TrackClass = Offer->TrackClass;
	}

	if (PreparedTracks.IsEmpty())
	{
		OutError = FText::FromString(TEXT("배치에 참가할 플레이어가 없습니다."));
		return false;
	}

	// 종료 조각까지 미리 검증해, 배치를 다 끝낸 뒤 에셋이나 연결점 오류로 멈추는 일을 막는다.
	if ((!bExtending && !PrepareTrack(StartTrackClass, BuildOrigin, true, Starter, OutError))
		|| !PrepareTrack(FinishTrackClass, BuildOrigin, true, EndCap, OutError))
	{
		DiscardPrepared();
		return false;
	}
	FMWTrackPlacementGround Ground;
	Ground.FloorZ = Settings->TrackPlacementFloorZ;
	Ground.FinishTrackClass = FinishTrackClass;
	Ground.FinishPort = EndCap.Ports[0];
	Ground.FinishLocalPoints = EndCap.GroundPoints;

	FMWOpenTrackEnd OpenEnd;
	if (bExtending)
	{
		FTransform EndTransform;
		// 이전 결승 캡은 새 캡과 같은 접점에 있으므로 교체 대상 자체는 검사에서 뺀다.
		if (MWTrackPlacementClearance::CheckFinish(*GetWorld(), Ground, NextRoundEnd,
			MakeArrayView(PlacementSession.PlacedTracks).LeftChop(1), EndTransform) != EMWTrackPlacementResult::Accepted
			|| !EndCap.SetTransform(EndTransform)
			|| !GetWorld()->GetSubsystem<UMWTrackRuntimeSubsystem>()->PrepareCourseCheckpoint(
				*PreviousTail->Actor, NextRoundEnd.WorldFrame, FVector(50, 1350, 1250)))
		{
			DiscardPrepared();
			OutError = FText::FromString(TEXT("다음 종료 트랙 또는 이전 결승의 체크포인트를 준비하지 못했습니다."));
			return false;
		}
		PreviousTail->bCheckpoint = true;
		OpenEnd = NextRoundEnd;
		// 새 조각을 모두 준비한 뒤에만 이전 종료 캡을 제거한다. 도로와 PieceId는 보존한다.
		PlacementSession.PlacedTracks.Last().Actor->Destroy();
		PlacementSession.PlacedTracks.Pop();
		++PlacementSession.CourseRevision;
		PlacementSession.CourseBounds = FBox(ForceInit);
		for (const FMWPlacedTrack& Track : PlacementSession.PlacedTracks)
		{
			if (IsValid(Track.Actor)) PlacementSession.CourseBounds += Track.Actor->GetComponentsBoundingBox(true);
		}
	}
	else
	{
		FTransform StartGrid;
		if (!MWTrackSnap::ReadStartGrid(*Starter.Actor.Get(), StartGrid))
		{
			DiscardPrepared();
			OutError = FText::FromString(TEXT("시작 트랙의 StartGrid 기준점을 확인해 주세요."));
			return false;
		}
		const FTransform StartTransform = StartGrid.Inverse() * FTransform(BuildFrame.GetRotation(), BuildOrigin);
		if (!MWTrackPlacementClearance::FitsWithFinish(Starter.GroundPoints, Ground, StartTransform, Starter.Ports[0])
			|| !Starter.SetTransform(StartTransform))
		{
			DiscardPrepared();
			OutError = FText::FromString(TEXT("시작 트랙을 설치할 수 없습니다."));
			return false;
		}
		PublishTrack(Starter, StartTransform);
		OpenEnd = {{1, 0}, Starter.Ports[0] * StartTransform};
	}
	PlacementSession.OpenEnds.Reset();
	PlacementSession.OpenEnds.Add(OpenEnd);
	// 일반 트랙 BP의 기본 진행축은 +Y다. 자유 미리보기는 레벨의 출발 방향을 기준으로 돌린다.
	PlacementSession.PreviewYaw = FRotator::NormalizeAxis((bExtending ? OpenEnd.WorldFrame.Rotator().Yaw : BuildFrame.Rotator().Yaw) - 90.0);

	RoundStartEnd = OpenEnd;
	PlacementSession.BaseCoursePieceCount = PlacementSession.PlacedTracks.Num();
	RoundStartCourseBounds = PlacementSession.CourseBounds;
	PlacementParticipants.Reset();
	for (const auto& Entry : PlayerPlacements) PlacementParticipants.Add(Entry.Key);

	PendingEndCap = EndCap;
	PendingTracks = MoveTemp(PreparedTracks);
	PlacementSession.BuildOrigin = BuildOrigin;
	PlacementSession.LayoutScale = LayoutScale;
	PlacementSession.Ground = MoveTemp(Ground);
	PlacementSession.SessionId = SelectionSession.SelectionSessionId;
	PlacementSession.bIsOpen = true;
	int32 OffsetIndex = 0;
	for (auto& Entry : PlayerPlacements)
	{
		if (AMWPlayerState* PS = Entry.Key.Get())
		{
			// 아직 포인터를 보내지 않은 플레이어의 프리뷰는 출발 도로 옆에 둔다.
			FMWTrackPlacementIntent Intent;
			Intent.CursorLocation = BuildOrigin + BuildFrame.GetUnitAxis(EAxis::Y) * (600.0 * LayoutScale * ++OffsetIndex);
			Entry.Value.PreviewTransform = MWTrackSnap::MakeRawTransform(PendingTracks.FindChecked(Entry.Key).Ports, PlacementSession, Intent);
			PS->GetPlayerConstructionComponent()->SetPlacementForServer(Entry.Value);
			// 서버가 설치할 조각을 받은 참가자에게만 배치 포인터 전송을 허용한다.
			PS->GetCursorComponent()->OpenStreamForServer(MWCursorContexts::TrackPlacement, EMWCursorSpace::World);
		}
	}
	
	EndSelection();
	OutError = FText::GetEmpty();
	
	UE_LOG(LogMWServer, Log, TEXT("[MWTrackPlacement] Opened session=%d players=%d"),
		PlacementSession.SessionId, PendingTracks.Num());
	return true;
}

UMWTrackConstructionComponent::FPreparedTrack* UMWTrackConstructionComponent::FindPendingTrack(
	APlayerController* Requester, int32 SessionId)
{
	const auto* GS = Cast<AMWGameplayGameState>(GetOwner());
	if (!HasServerAuthority() || !GS || GS->GetRoomPhase() != EMWRoomPhase::TrackPlacement
		|| !PlacementSession.bIsOpen || PlacementSession.SessionId != SessionId
		|| IsPlacementReselectionOpen() || !IsValid(Requester) || Requester->GetWorld() != GetWorld())
	{
		return nullptr;
	}
	AMWPlayerState* PS = Requester->GetPlayerState<AMWPlayerState>();
	if (!IsValid(PS) || PS->IsInactive() || PS->GetOwner() != Requester || !GS->PlayerArray.Contains(PS))
	{
		return nullptr;
	}
	return PendingTracks.Find(TWeakObjectPtr<AMWPlayerState>(PS));
}

void UMWTrackConstructionComponent::UpdatePlacementPreview(APlayerController* Requester, int32 SessionId,
	int32 Sequence, const FMWTrackPlacementIntent& Intent)
{
	FPreparedTrack* Prepared = FindPendingTrack(Requester, SessionId);
	const double Now = FPlatformTime::Seconds();
	if (!Prepared || !Prepared->Actor.IsValid() || Sequence <= Prepared->LastPreviewSequence || Now < Prepared->NextPreviewTime
		|| !MWTrackSnap::IsInBuildArea(Intent, PlacementSession))
	{
		return;
	}
	Prepared->LastPreviewSequence = Sequence;
	Prepared->NextPreviewTime = Now + 1.0 / 30.0;

	auto* Component = Requester->GetPlayerState<AMWPlayerState>()->GetPlayerConstructionComponent();
	auto Player = Component->GetPlacement();
	FTransform Display;
	const bool bTouchesPort = MWTrackSnap::Resolve(Prepared->Ports, PlacementSession, Intent, Display,
		Prepared->GetHeldPort(PlacementSession.CourseRevision, Now));
	Prepared->HeldPortTarget = bTouchesPort ? Intent.Target : FMWTrackEndId{};
	Prepared->HeldPortRevision = PlacementSession.CourseRevision;
	Prepared->HeldPortSampleTime = Now;
	const bool bSnapped = bTouchesPort && MWTrackPlacementClearance::CheckPort(*Prepared->Actor.Get(), Prepared->GroundPoints,
			Prepared->Ports, PlacementSession, Intent.SourcePort, &Prepared->PreviewFit) == EMWTrackPlacementResult::Accepted;

	if (Player.bSnapped != bSnapped || Player.bReversed != Intent.bReversed || !Player.PreviewTransform.Equals(Display))
	{
		Player.bSnapped = bSnapped;
		Player.bReversed = Intent.bReversed;
		Player.PreviewTransform = Display;
		Component->SetPlacementForServer(Player);
	}
}

EMWTrackPlacementResult UMWTrackConstructionComponent::PlaceTrack(APlayerController* Requester,
	int32 SessionId, int32 CourseRevision, const FMWTrackPlacementIntent& Intent)
{
	FPreparedTrack* Prepared = FindPendingTrack(Requester, SessionId);
	if (bCommittingPlacement || !Prepared || !Prepared->Actor.IsValid() || PlacementSession.OpenEnds.Num() != 1
		|| !MWTrackSnap::IsInBuildArea(Intent, PlacementSession))
	{
		return EMWTrackPlacementResult::Unavailable;
	}
	if (CourseRevision != PlacementSession.CourseRevision)
	{
		return EMWTrackPlacementResult::CourseChanged;
	}

	FTransform Transform;
	if (!MWTrackSnap::Resolve(Prepared->Ports, PlacementSession, Intent, Transform,
		Prepared->GetHeldPort(CourseRevision, FPlatformTime::Seconds())))
	{
#if WITH_EDITOR
		if (FParse::Param(FCommandLine::Get(), TEXT("MWVerifyTrackPlacement")))
		{
			UE_LOG(LogMWServer, Display, TEXT("[MWTrackPlacement] Port volume rejected session=%d revision=%d target=%d/%d source=%d"),
				SessionId, CourseRevision, Intent.Target.PieceId, Intent.Target.PortIndex, Intent.SourcePort);
		}
#endif
		return EMWTrackPlacementResult::NotSnapped;
	}

	auto* PS = Requester->GetPlayerState<AMWPlayerState>();
	TGuardValue<bool> CommitGuard(bCommittingPlacement, true);
	if (Intent.bRecoverBlocked)
	{
		// 복구에서도 설치할 수 있는 포트가 하나라도 있으면 현재 라운드를 유지한다.
		if (MWTrackPlacementClearance::FitsEitherCoursePort(*Prepared->Actor.Get(), Prepared->GroundPoints,
			Prepared->Ports, PlacementSession, PlacementSession.OpenEnds[0], PlacementSession.PlacedTracks))
		{
			return EMWTrackPlacementResult::CourseChanged;
		}
		return OpenPlacementReselection(PS->GetLobbyMemberId());
	}

	const int32 FreePort = 1 - Intent.SourcePort;
	const EMWTrackPlacementResult Fit = MWTrackPlacementClearance::CheckPort(*Prepared->Actor.Get(),
		Prepared->GroundPoints, Prepared->Ports, PlacementSession, Intent.SourcePort);
	if (Fit != EMWTrackPlacementResult::Accepted)
	{
		UE_LOG(LogMWServer, Log, TEXT("[MWTrackPlacement] Rejected result=%s member=%d session=%d revision=%d target=%d/%d source=%d"),
			*UEnum::GetValueAsString(Fit), PS->GetLobbyMemberId(), SessionId, CourseRevision,
			Intent.Target.PieceId, Intent.Target.PortIndex, Intent.SourcePort);
		return Fit;
	}

	const int32 PieceId = PlacementSession.PlacedTracks.Num() + 1;
	const FMWOpenTrackEnd NextEnd{{PieceId, FreePort}, Prepared->Ports[FreePort] * Transform};
	const FMWPlacedTrack PendingTail{.PieceId = PieceId, .WorldTransform = Transform,
		.TrackClass = TSoftClassPtr<AActor>(Prepared->Actor->GetClass())};
	const bool bLastPlayer = PendingTracks.Num() == 1;
	FTransform EndTransform;
	// 마지막 조각과 종료 캡의 배치를 모두 확인한 뒤 두 Actor를 공개한다.
	if (!Prepared->SetTransform(Transform) || (bLastPlayer && !PositionEndCap(NextEnd, EndTransform, &PendingTail)))
	{
		return EMWTrackPlacementResult::Unavailable;
	}

	auto* Component = PS->GetPlayerConstructionComponent();
	auto Player = Component->GetPlacement();
	PublishTrack(*Prepared, Transform, Intent.Target, Intent.SourcePort);
	PlacementSession.OpenEnds[0] = NextEnd;
	PendingTracks.Remove(TWeakObjectPtr<AMWPlayerState>(PS));
	// 설치가 끝난 참가자의 포인터는 남은 참가자의 배치 화면에서 제거한다.
	PS->GetCursorComponent()->CloseStreamForServer();
	Player.bPlaced = true;
	Player.PreviewTransform = Transform;
	Component->SetPlacementForServer(Player);
	if (bLastPlayer)
	{
		FinishPlacement(NextEnd, EndTransform);
	}
	GetOwner()->ForceNetUpdate();
	UE_LOG(LogMWServer, Log, TEXT("[MWTrackPlacement] Placed piece=%d member=%d target=%d/%d source=%d"),
		PieceId, PS->GetLobbyMemberId(), Intent.Target.PieceId, Intent.Target.PortIndex, Intent.SourcePort);
	OnPlacementSessionChanged.Broadcast();
	return EMWTrackPlacementResult::Accepted;
}

EMWTrackPlacementResult UMWTrackConstructionComponent::OpenPlacementReselection(int32 RequestingMemberId)
{
	TArray<AMWPlayerState*> Players;
	for (const auto& Participant : PlacementParticipants)
	{
		if (AMWPlayerState* Player = Participant.Get()) Players.Add(Player);
	}
	Players.Sort([](const AMWPlayerState& A, const AMWPlayerState& B)
	{
		return A.GetLobbyMemberId() < B.GetLobbyMemberId();
	});
	const int32 PreviousSession = PlacementSession.SessionId;
	const int32 PreviousPieceCount = PlacementSession.PlacedTracks.Num();
	FText Error;
	if (Players.Num() != PlacementParticipants.Num() || !BeginSelectionInternal(Players, Error, true))
	{
		UE_LOG(LogMWServer, Warning, TEXT("[MWTrackPlacement] Reselection unavailable member=%d session=%d error=%s"),
			RequestingMemberId, PreviousSession, *Error.ToString());
		return EMWTrackPlacementResult::NoCompatibleTracks;
	}
	UE_LOG(LogMWServer, Log, TEXT("[MWTrackPlacement] Reselection opened trigger=%d previous=%d session=%d players=%d offers=%d pieces=%d->%d revision=%d"),
		RequestingMemberId, PreviousSession, PlacementSession.SessionId, Players.Num(), SelectionSession.Offers.Num(),
		PreviousPieceCount, PlacementSession.PlacedTracks.Num(), PlacementSession.CourseRevision);
	return EMWTrackPlacementResult::ReselectionOpened;
}

void UMWTrackConstructionComponent::RollbackRoundPlacementForReselection(const TArray<AMWPlayerState*>& Players)
{
	// 새 선택 후보가 준비된 뒤에만 현 라운드의 도로를 되돌린다. 출발과 이전 라운드 도로는 남긴다.
	for (int32 Index = PlacementSession.PlacedTracks.Num() - 1; Index >= PlacementSession.BaseCoursePieceCount; --Index)
	{
		if (AActor* Actor = PlacementSession.PlacedTracks[Index].Actor.Get(); IsValid(Actor))
		{
			Actor->Destroy();
		}
	}
	PlacementSession.PlacedTracks.SetNum(PlacementSession.BaseCoursePieceCount, EAllowShrinking::No);
	PlacementSession.CourseBounds = RoundStartCourseBounds;
	PlacementSession.OpenEnds.Reset();
	PlacementSession.OpenEnds.Add(RoundStartEnd);

	for (const auto& Entry : PendingTracks) Entry.Value.Destroy();
	PendingTracks.Reset();

	// 새로운 배치 세션으로 바꿔 되돌리기 전의 확정·고스트 요청을 서버에서 거절한다.
	PlacementSession.SessionId = SelectionSession.SelectionSessionId;
	++PlacementSession.CourseRevision;
	for (AMWPlayerState* Player : Players)
	{
		FMWPlayerTrackPlacement Placement;
		Placement.SessionId = PlacementSession.SessionId;
		Player->GetPlayerConstructionComponent()->SetPlacementForServer(Placement);
	}
	OnPlacementSessionChanged.Broadcast();
}

void UMWTrackConstructionComponent::ResumePlacementAfterReselection()
{
	// 후보를 모두 확인한 뒤 한 번에 배치를 재개한다.
	for (const auto& Participant : PlacementParticipants)
	{
		const AMWPlayerState* PS = Participant.Get();
		const auto* Player = PS ? PS->GetPlayerConstructionComponent() : nullptr;
		const auto* Offer = Player ? ReselectionOffers.Find(Player->GetSelection().SelectedOfferId) : nullptr;
		if (!Offer || !Offer->Actor.IsValid())
		{
			const int32 FailedSessionId = PlacementSession.SessionId;
			CancelPlacement();
			OnConstructionFailed.Broadcast(FailedSessionId, TEXT("다시 선택한 트랙을 준비하지 못했습니다."));
			return;
		}
	}

	for (const auto& Participant : PlacementParticipants)
	{
		AMWPlayerState* PS = Participant.Get();
		auto* Component = PS->GetPlayerConstructionComponent();
		const int32 OfferId = Component->GetSelection().SelectedOfferId;
		FPreparedTrack Prepared = MoveTemp(ReselectionOffers.FindChecked(OfferId));
		ReselectionOffers.Remove(OfferId);

		FMWPlayerTrackPlacement Player;
		Player.SessionId = PlacementSession.SessionId;
		Player.TrackClass = TSoftClassPtr<AActor>(Prepared.Actor->GetClass());
		FMWTrackPlacementIntent Initial;
		Initial.CursorLocation = RoundStartEnd.WorldFrame.GetLocation();
		Player.PreviewTransform = MWTrackSnap::MakeRawTransform(Prepared.Ports, PlacementSession, Initial);
		PendingTracks.Add(Participant, MoveTemp(Prepared));
		Component->SetPlacementForServer(Player);
		PS->GetCursorComponent()->OpenStreamForServer(MWCursorContexts::TrackPlacement, EMWCursorSpace::World);
	}
	UE_LOG(LogMWServer, Log, TEXT("[MWTrackPlacement] Reselection confirmed placement=%d players=%d retained_pieces=%d"),
		PlacementSession.SessionId, PendingTracks.Num(), PlacementSession.PlacedTracks.Num());
	EndSelection();
}

bool UMWTrackConstructionComponent::PositionEndCap(const FMWOpenTrackEnd& Tail, FTransform& OutTransform,
	const FMWPlacedTrack* PendingTail) const
{
	if (!PendingEndCap.Actor.IsValid())
	{
		return false;
	}
	return MWTrackPlacementClearance::CheckFinish(*GetWorld(), PlacementSession.Ground, Tail,
		PlacementSession.PlacedTracks, OutTransform, PendingTail) == EMWTrackPlacementResult::Accepted
		&& PendingEndCap.SetTransform(OutTransform);
}

void UMWTrackConstructionComponent::FinishPlacement(const FMWOpenTrackEnd& Tail, const FTransform& EndTransform)
{
	NextRoundEnd = Tail;
	// 종료 캡까지 코스에 등록한다.
	PublishTrack(PendingEndCap, EndTransform, Tail.Id, 0);

	PendingEndCap = {};
	PlacementParticipants.Reset();
	PlacementSession.OpenEnds.Reset();
	PlacementSession.bIsOpen = false;

	GetOwner()->ForceNetUpdate();

	// 코스 전체가 성공적으로 확정된 뒤 보고한다.
	OnPlacementFinished.Broadcast(PlacementSession.SessionId, PlacementSession.CourseRevision);
}

void UMWTrackConstructionComponent::RemovePlacementPlayer(AMWPlayerState* Player)
{
	FPreparedTrack Prepared;
	if (HasServerAuthority() && Player
		&& PendingTracks.RemoveAndCopyValue(TWeakObjectPtr<AMWPlayerState>(Player), Prepared))
	{
		Player->GetCursorComponent()->CloseStreamForServer();
		Prepared.Destroy();
		if (PendingTracks.IsEmpty())
		{
			FTransform EndTransform;
			if (PlacementSession.OpenEnds.Num() == 1 && PositionEndCap(PlacementSession.OpenEnds[0], EndTransform))
			{
				FinishPlacement(PlacementSession.OpenEnds[0], EndTransform);
				return;
			}
			
			const int32 FailedSessionId = PlacementSession.SessionId;

			CancelPlacement();
			if (auto* GS = Cast<AMWGameplayGameState>(GetOwner()))
			{
				OnConstructionFailed.Broadcast(FailedSessionId, FString(TEXT("남은 코스를 정상적으로 확정하지 못했습니다.")));
			}
		}
	}
}

void UMWTrackConstructionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CancelPlacement();
	Super::EndPlay(EndPlayReason);
}

void UMWTrackConstructionComponent::CancelPlacement()
{
	if (!HasServerAuthority() || !PlacementSession.bIsOpen)
	{
		return;
	}
	if (IsPlacementReselectionOpen()) EndSelection();
	// 이미 설치한 도로는 월드가 정리한다. 취소 시에는 서버의 미확정 Actor만 파괴한다.
	for (const auto& Entry : PendingTracks)
	{
		if (AMWPlayerState* PS = Entry.Key.Get()) PS->GetCursorComponent()->CloseStreamForServer();
		Entry.Value.Destroy();
	}
	PendingTracks.Reset();
	PlacementParticipants.Reset();
	PendingEndCap.Destroy();
	PendingEndCap = {};
	PlacementSession.bIsOpen = false;
	GetOwner()->ForceNetUpdate();
}
