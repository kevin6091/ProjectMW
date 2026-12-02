#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "GameFramework/Actor.h"
#include "MWCourseHazard.generated.h"

class UBoxComponent;
class UCapsuleComponent;
class UChildActorComponent;
class USoundBase;
class ULevelSequence;
class ALevelSequenceActor;

UENUM()
enum class EMWCourseHazardKind : uint8 { Barrier, Bumper };

USTRUCT()
struct FMWCourseHazardDefinition
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) FName Id;
    UPROPERTY(EditAnywhere) FText DisplayName;
    UPROPERTY(EditAnywhere) TSoftClassPtr<AActor> Visual;
    UPROPERTY(EditAnywhere) EMWCourseHazardKind Kind = EMWCourseHazardKind::Barrier;
    UPROPERTY(EditAnywhere) int32 FeatureMask = 0;
    // 충돌 중심·반크기는 원본 루트 기준 cm다. 범퍼는 X를 반경, Z를 반높이로 사용한다.
    UPROPERTY(EditAnywhere) FVector Center = FVector::ZeroVector;
    UPROPERTY(EditAnywhere) FVector HalfExtent = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, meta=(Units="cm/s")) float PushSpeed = 0.f;
    UPROPERTY(EditAnywhere) TArray<TSoftObjectPtr<USoundBase>> HitSounds;
    UPROPERTY(EditAnywhere) TSoftObjectPtr<ULevelSequence> HitReaction;
};

USTRUCT()
struct FMWCourseHazardSlot
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) int32 Mask = 0;
    UPROPERTY(EditAnywhere) FVector Position = FVector::ZeroVector;
    UPROPERTY(EditAnywhere) FRotator Rotation = FRotator::ZeroRotator;
};

USTRUCT()
struct FMWCourseHazardRoad
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) TSoftClassPtr<AActor> Road;
    UPROPERTY(EditAnywhere) TArray<FMWCourseHazardSlot> Slots;
};

UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="MW Course Hazards"))
class UMWCourseHazardSettings : public UDeveloperSettings
{
    GENERATED_BODY()
public:
    UPROPERTY(Config, EditAnywhere) TArray<FMWCourseHazardDefinition> Hazards;
    UPROPERTY(Config, EditAnywhere) TArray<FMWCourseHazardRoad> Roads;
    UPROPERTY(Config, EditAnywhere, meta=(Units="cm")) double SelectionRadius = 0.0;
    const FMWCourseHazardDefinition* FindHazard(FName Id) const;
    const FMWCourseHazardRoad* FindRoad(const TSoftClassPtr<AActor>& Road) const;
    bool Allows(const TSoftClassPtr<AActor>& Road, FName Id, int32 Slot) const;
};

// 도로와 별도로 복제된다. 재선택으로 소유 도로가 없어지면 설치물도 같은 시점에 사라진다.
UCLASS()
class AMWCourseHazard : public AActor
{
    GENERATED_BODY()
public:
    AMWCourseHazard();
    static bool Place(AActor& Road, FName Id, int32 Slot);
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
private:
    UPROPERTY(VisibleAnywhere) TObjectPtr<UChildActorComponent> Visual;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Barrier;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UCapsuleComponent> Bumper;
    UPROPERTY(ReplicatedUsing=Refresh) FName DefinitionId;
    UFUNCTION() void Refresh();
    UFUNCTION() void RoadDestroyed(AActor* Actor);
    UFUNCTION() void Contact(UPrimitiveComponent* Self, AActor* Other, UPrimitiveComponent* Part,
        int32 BodyIndex, bool bSwept, const FHitResult& Hit);
    UPROPERTY(Transient) TObjectPtr<ALevelSequenceActor> ReactionPlayer;
    UFUNCTION(NetMulticast, Unreliable) void PlayContactFeedback(int32 SoundIndex);
};
