#pragma once

#include "Engine/DeveloperSettings.h"
#include "Gameplay/Track/MWTrackRuntimeTypes.h"
#include "MWTrackRuntimeSettings.generated.h"

class AActor;
class USoundBase;

UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "MW Track Runtime"))
class MW_API UMWTrackRuntimeSettings : public UDeveloperSettings
{
    GENERATED_BODY()

public:
    // 모든 맵에서 사용하는 시작·종료 BP다. 두 클래스는 후보 추첨에서도 제외한다.
    UPROPERTY(Config, EditAnywhere, Category = "Tracks")
    TSoftClassPtr<AActor> StartTrackClass;

    UPROPERTY(Config, EditAnywhere, Category = "Tracks")
    TSoftClassPtr<AActor> FinishTrackClass;

    // 시작 BP에서 경기 출발 위치와 가로 폭을 읽을 체크무늬 메시 컴포넌트다.
    UPROPERTY(Config, EditAnywhere, Category = "Start Grid")
    FName StartLineMeshComponent;

    // 실제 신호등의 빨간 행(위에서부터)과 초록 행을 바인딩한다.
    UPROPERTY(Config, EditAnywhere, Category = "Start Signal")
    TArray<FName> RedSignalRows;

    UPROPERTY(Config, EditAnywhere, Category = "Start Signal")
    FName GreenSignalRow;

    UPROPERTY(Config, EditAnywhere, Category = "Start Signal")
    FName SignalIntensityParameter;

    UPROPERTY(Config, EditAnywhere, Category = "Start Signal")
    FName SignalColorParameter;

    UPROPERTY(Config, EditAnywhere, Category = "Start Signal", meta = (Units = "s", ClampMin = "0.1"))
    float StartSignalStepSeconds = 1.f;

    UPROPERTY(Config, EditAnywhere, Category = "Start Signal", meta = (ClampMin = "0", ClampMax = "1"))
    float UnlitSignalColorScale = 0.12f;

    UPROPERTY(Config, EditAnywhere, Category = "Start Signal")
    TSoftObjectPtr<USoundBase> CountdownSound;

    UPROPERTY(Config, EditAnywhere, Category = "Start Signal")
    TSoftObjectPtr<USoundBase> GoSound;

    // 시작 그리드의 로컬 축으로 카메라와 초점을 지정한다.
    UPROPERTY(Config, EditAnywhere, Category = "Start Camera")
    FVector StartCameraOffset = FVector::ZeroVector;

    UPROPERTY(Config, EditAnywhere, Category = "Start Camera")
    FVector StartCameraFocus = FVector::ZeroVector;

    UPROPERTY(Config, EditAnywhere, Category = "Start Camera", meta = (Units = "s", ClampMin = "0.01"))
    float StartCameraBlendSeconds = 0.45f;

    // 현재 시작·종료 BP를 바꿔도 코스 전용 조각이 일반 후보에 섞이지 않게 한다.
    UPROPERTY(Config, EditAnywhere, Category = "Tracks")
    TArray<TSoftClassPtr<AActor>> CourseOnlyTracks;

    // 현재 테마의 평면 바닥과 서버 건설 하한이 같은 월드 높이를 사용한다.
    UPROPERTY(Config, EditAnywhere, Category = "Placement", meta = (Units = "cm"))
    double TrackPlacementFloorZ = 0.0;

    UPROPERTY(Config, EditAnywhere, Category = "Placement", meta = (Units = "cm", ClampMin = "0.0"))
    double TrackOverlapHeightBand = 18.0;

    UPROPERTY(Config, EditAnywhere, Category = "Placement", meta = (Units = "cm", ClampMin = "0.0"))
    double TrackOverlapSeamDepth = 45.0;

    UPROPERTY(Config, EditAnywhere, Category = "Placement", meta = (Units = "cm", ClampMin = "0.0"))
    double TrackOverlapSeamHalfWidth = 1600.0;

    // 두 끝점에 각각 붙는 상자의 반크기다. X는 진행 방향, Y는 도로 폭, Z는 높이다.
    UPROPERTY(Config, EditAnywhere, Category = "Placement|Port")
    FVector PortCaptureHalfSize = FVector(75.0, 68.0, 25.0);

    UPROPERTY(Config, EditAnywhere, Category = "Placement|Port")
    FVector PortHoldHalfSize = FVector(110.0, 97.0, 39.0);

    // 전원에게 공개한 후보 준비 실패 뒤 동시에 들어온 재시도 요청을 한 번만 처리한다.
    UPROPERTY(Config, EditAnywhere, Category = "Placement", meta = (Units = "s", ClampMin = "0.1"))
    float ReselectionRetryCooldown = 1.0f;

    // 주행·출입문·다음 차량 대기 시간을 같은 비율로 조정한다.
    UPROPERTY(Config, EditAnywhere, Category = "Hazards", meta = (ClampMin = "0.01"))
    double TrafficCycleRate = 1.0;

    // 문에 맞춰 작아진 차종의 노면 배율이다. 출입구 안에서는 항상 통과 배율을 적용한다.
    UPROPERTY(Config, EditAnywhere, Category = "Hazards")
    TMap<TSoftClassPtr<AActor>, double> TrafficRoadScaleByClass;

    UPROPERTY(Config, EditAnywhere, Category = "Hazards")
    FMWTrackHazardImpact TrafficImpact;

    UPROPERTY(Config, EditAnywhere, Category = "Hazards")
    FMWTrackHazardImpact TrainImpact;
};
