#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MWPlacedMine.generated.h"

struct FMWItemMineData;
class UNiagaraSystem;
class USoundBase;
class UChildActorComponent;
class USphereComponent;

UCLASS(Config = Game, NotBlueprintable, Transient)
class AMWPlacedMine : public AActor
{
    GENERATED_BODY()

public:
    AMWPlacedMine();
    void Initialize(const FMWItemMineData& Data);

    UPROPERTY(Config, EditDefaultsOnly, Category = "MW|Mine")
    TSoftClassPtr<AActor> MineVisualClass;

    UPROPERTY(Config, EditDefaultsOnly, Category = "MW|Mine", meta = (ClampMin = "0.01"))
    float PlacedVisualScale = 1.f;

    UPROPERTY(Config, EditDefaultsOnly, Category = "MW|Mine")
    TSoftObjectPtr<UNiagaraSystem> ExplosionEffect;

    UPROPERTY(Config, EditDefaultsOnly, Category = "MW|Mine")
    TSoftObjectPtr<USoundBase> ArmedSound;

    UPROPERTY(Config, EditDefaultsOnly, Category = "MW|Mine")
    TSoftObjectPtr<USoundBase> ExplosionSound;

protected:
    virtual void BeginPlay() override;

private:
    void Arm();

    UFUNCTION(NetMulticast, Unreliable)
    void MulticastPlayArmedSound();

    UFUNCTION()
    void HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent,
        int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

    UFUNCTION(NetMulticast, Reliable)
    void MulticastExplode();

    UPROPERTY()
    TObjectPtr<USphereComponent> Trigger;

    UPROPERTY()
    TObjectPtr<UChildActorComponent> Visual;

    float ArmingDelay = 0.f;
    float Lifetime = 0.f;
    float KnockbackSpeed = 0.f;
    float UpwardKnockbackSpeed = 0.f;
    float ControlLockDuration = 0.f;
    bool bArmed = false;
};
