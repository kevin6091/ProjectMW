#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "MWTrackPlacementTypes.generated.h"

class AActor;

USTRUCT(BlueprintType)
struct FMWTrackEndId
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) int32 PieceId = 0;
	UPROPERTY(BlueprintReadOnly) int32 PortIndex = INDEX_NONE;

	bool IsValid() const { return PieceId > 0 && (PortIndex == 0 || PortIndex == 1); }
	bool operator==(const FMWTrackEndId& Other) const
	{
		return PieceId == Other.PieceId && PortIndex == Other.PortIndex;
	}
};

USTRUCT(BlueprintType)
struct FMWOpenTrackEnd
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) FMWTrackEndId Id;
	// +X는 코스 바깥, +Z는 도로 위쪽이다.
	UPROPERTY(BlueprintReadOnly) FTransform WorldFrame = FTransform::Identity;
};

USTRUCT(BlueprintType)
struct FMWPlacedTrack
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) int32 PieceId = 0;
	UPROPERTY(BlueprintReadOnly) TObjectPtr<AActor> Actor;
	UPROPERTY(BlueprintReadOnly) FTransform WorldTransform = FTransform::Identity;
	UPROPERTY(BlueprintReadOnly) FMWTrackEndId ConnectedTo;
	UPROPERTY(BlueprintReadOnly) int32 ConnectedPortIndex = INDEX_NONE;
	UPROPERTY(BlueprintReadOnly) TSoftClassPtr<AActor> TrackClass;
	// 서버에서 실제 질의 충돌을 가진 조각만 충돌 준비를 요구한다. 장식용 종료 캡도 보존한다.
	UPROPERTY(BlueprintReadOnly) bool bRequiresCollision = true;
	UPROPERTY(BlueprintReadOnly) bool bCheckpoint = false;
};

// 클라이언트가 숨은 서버 액터 없이도 종료 조각의 바닥과 코스 간섭을 검사한다.
USTRUCT()
struct FMWTrackPlacementGround
{
	GENERATED_BODY()

	UPROPERTY() double FloorZ = 0.0;
	UPROPERTY() TSoftClassPtr<AActor> FinishTrackClass;
	UPROPERTY() FTransform FinishPort = FTransform::Identity;
	UPROPERTY() TArray<FVector> FinishLocalPoints;
};

USTRUCT(BlueprintType)
struct FMWTrackPlacementSession
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) int32 SessionId = 0;
	UPROPERTY(BlueprintReadOnly) int32 CourseRevision = 0;
	UPROPERTY(BlueprintReadOnly) bool bIsOpen = false;
	UPROPERTY(BlueprintReadOnly) FVector BuildOrigin = FVector::ZeroVector;
	// 기준 트랙을 출발 슬롯 방향으로 돌린 각도를 공용 미리보기의 기본 방향으로 쓴다.
	UPROPERTY(BlueprintReadOnly) double PreviewYaw = 0.0;
	UPROPERTY(BlueprintReadOnly) double LayoutScale = 1.0;
	UPROPERTY() FMWTrackPlacementGround Ground;
	// 이 수 이하의 도로는 이번 라운드의 설치를 되돌려도 유지된다.
	UPROPERTY() int32 BaseCoursePieceCount = 0;
	UPROPERTY(BlueprintReadOnly) FBox CourseBounds = FBox(ForceInit);
	UPROPERTY(BlueprintReadOnly) TArray<FMWOpenTrackEnd> OpenEnds;
	UPROPERTY(BlueprintReadOnly) TArray<FMWPlacedTrack> PlacedTracks;
};

USTRUCT(BlueprintType)
struct FMWPlayerTrackPlacement
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) int32 SessionId = 0;
	UPROPERTY(BlueprintReadOnly) TSoftClassPtr<AActor> TrackClass;
	UPROPERTY(BlueprintReadOnly) FTransform PreviewTransform = FTransform::Identity;
	UPROPERTY(BlueprintReadOnly) bool bSnapped = false;
	UPROPERTY(BlueprintReadOnly) bool bPlaced = false;
	UPROPERTY(BlueprintReadOnly) bool bReversed = false;
};

// 미리보기와 확정 요청에 동일한 입력을 사용한다. 최종 설치 Transform은 서버가 계산한다.
USTRUCT()
struct FMWTrackPlacementIntent
{
	GENERATED_BODY()

	UPROPERTY() FVector_NetQuantize CursorLocation = FVector::ZeroVector;
	UPROPERTY() bool bReversed = false;
	// 근처 끝점의 각도만 따라가는 상태와 실제 스냅 요청을 구분한다.
	UPROPERTY() bool bSnapRequested = false;
	// 확정 요청에도 마지막 진입 표본을 담아, 유실될 수 있는 미리보기 패킷에 의존하지 않는다.
	UPROPERTY() FMWTrackEndId CaptureTarget;
	UPROPERTY() FVector_NetQuantize10 CaptureOffset = FVector::ZeroVector;
	UPROPERTY() bool bRecoverBlocked = false;
	UPROPERTY() FMWTrackEndId Target;
	UPROPERTY() int32 SourcePort = INDEX_NONE;
};

UENUM()
enum class EMWTrackPlacementResult : uint8
{
	Accepted,
	Unavailable,
	CourseChanged,
	NotSnapped,
	BelowPlacementFloor,
	ReselectionOpened,
	NoCompatibleTracks,
	CourseOverlap
};
