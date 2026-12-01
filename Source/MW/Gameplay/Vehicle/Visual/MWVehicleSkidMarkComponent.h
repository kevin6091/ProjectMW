#pragma once

#include "Components/InstancedStaticMeshComponent.h"
#include "MWVehicleSkidMarkComponent.generated.h"

// 바닥 접촉을 표시용 ISM 자국으로 만들며 원격 복제·차량 물리와 분리한다.
UCLASS()
class UMWVehicleSkidMarkComponent : public UInstancedStaticMeshComponent
{
    GENERATED_BODY()

public:
    UMWVehicleSkidMarkComponent();
    void Configure(float InWidthPerRadius, float InLifetime, float InOpacity);

    // 바퀴별 바닥 접촉을 확인하고 간격·면 방향이 이어질 때만 자국을 추가한다.
    void SampleWheel(int32 WheelIndex, const FVector& WheelCenter, double RadiusCm,
                     const UPrimitiveComponent& DriveCollision);

    void ResetTrail()
    {
        PreviousContacts.Reset();
    }

private:
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

    static constexpr int32 MaxMarksPerVehicle = 384;
    static constexpr int32 OpacityDataIndex = 0;
    static constexpr double PlaneSizeCm = 100.0;
    static constexpr double SurfaceLiftCm = 0.8;
    static constexpr double MaxGapCm = 160.0;

    struct FWheelContact
    {
        FVector Position;

        FVector Normal;
    };

    struct FVisibleMark
    {
        double StartedAt;
        float Opacity;
    };

    // 오래된 인스턴스를 재사용해 차량당 자국 수를 제한한다.
    void AddMark(const FTransform& Transform);

    TMap<int32, FWheelContact> PreviousContacts;
    TMap<int32, FVisibleMark> VisibleMarks;

    int32 NextMarkToReplace = 0;
    float WidthPerRadius = 0.f;
    float Lifetime = 0.f;
    float PeakOpacity = 0.f;
};
