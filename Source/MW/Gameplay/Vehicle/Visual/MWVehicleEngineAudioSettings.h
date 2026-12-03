#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "MWVehicleEngineAudioSettings.generated.h"

class USoundWave;
class USoundBase;

// 차량 전체의 기본 배기음 크기와 감쇠 거리를 경기 설정에서 조정한다.
UCLASS(Config = Game, DefaultConfig)
class UMWVehicleEngineAudioSettings : public UObject
{
    GENERATED_BODY()

public:
    UPROPERTY(Config)
    TSoftObjectPtr<USoundWave> Loop;

    UPROPERTY(Config)
    FVector2D PitchRange = FVector2D(0.82, 2.00);

    // 현재 화면에서 직접 운전하는 차량의 정차·전부하 게인이다. 관전·원격은 기존 공간음 범위를 사용한다.
    UPROPERTY(Config, meta = (ClampMin = "0"))
    FVector2D DriverVolumeRange = FVector2D(0.32, 0.85);

    UPROPERTY(Config)
    FVector2D VolumeRange = FVector2D(0.10, 0.38);

    UPROPERTY(Config)
    float ResponseSpeed = 6.0f;

    // 출력 장치 재연결·보이스 할당 실패 때 차량마다 프레임 단위로 재생을 요청하지 않게 한다.
    static constexpr float DefaultRetrySeconds = 1.f;
    UPROPERTY(Config, meta = (ClampMin = "0.01", Units = "s"))
    float RetrySeconds = DefaultRetrySeconds;

    UPROPERTY(Config)
    float InnerRadius = 950.0f;

    UPROPERTY(Config)
    float FalloffDistance = 2500.0f;

    UPROPERTY(Config)
    TSoftObjectPtr<USoundWave> DriftLoop;

    UPROPERTY(Config, meta = (ClampMin = "0"))
    float DriftVolume = 0.50f;

    UPROPERTY(Config, meta = (ClampMin = "0", Units = "s"))
    float DriftFadeSeconds = 0.12f;

    UPROPERTY(Config, EditAnywhere, Category = "Collision")
    TSoftObjectPtr<USoundBase> CollisionSound;

    UPROPERTY(Config, EditAnywhere, Category = "Collision", meta = (Units = "cm/s", ClampMin = "0"))
    float MinimumCollisionAudioSpeed = 300.f;

    UPROPERTY(Config, EditAnywhere, Category = "Collision", meta = (Units = "cm/s", ClampMin = "1"))
    float FullCollisionAudioSpeed = 1600.f;

    UPROPERTY(Config, EditAnywhere, Category = "Collision", meta = (Units = "s", ClampMin = "0"))
    float CollisionAudioCooldown = .18f;
};
