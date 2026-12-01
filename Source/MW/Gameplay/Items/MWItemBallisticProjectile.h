#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStaticsTypes.h"
#include "MWItemBallisticProjectile.generated.h"

class UStaticMeshComponent;
class UMWItemDefinitionData;

// 발사 시 서버가 산출한 경로를 따라가고, 착탄 시점에 실제 차량을 판정한다.
UCLASS()
class MW_API AMWItemBallisticProjectile : public AActor
{
    GENERATED_BODY()

public:
    AMWItemBallisticProjectile();
    void Initialize(const UMWItemDefinitionData& InDefinition, FPredictProjectilePathResult&& InFlightPath);
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual void Tick(float DeltaSeconds) override;

protected:
    virtual void BeginPlay() override;

private:
    void ResolveImpact(const FHitResult& Hit);

    UFUNCTION(NetMulticast, Reliable)
    void MulticastPresentImpact(FVector_NetQuantize10 ImpactPoint, FVector_NetQuantizeNormal ImpactNormal);

    UPROPERTY(VisibleAnywhere, Category = "MW|Items")
    TObjectPtr<UStaticMeshComponent> Mesh;

    UPROPERTY(Replicated)
    TObjectPtr<const UMWItemDefinitionData> Definition;

    FPredictProjectilePathResult FlightPath;
    float FlightTime = 0.f;
    int32 NextPointIndex = 1;
};
