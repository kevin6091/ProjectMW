#include "Gameplay/Vehicle/Visual/MWVehicleEngineAudioSettings.h"

#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Gameplay/Vehicle/MWVehicleMovementComponent.h"
#include "Gameplay/Vehicle/MWVehiclePawn.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWave.h"
#include "System/GameState/MWGameplayGameState.h"

void AMWVehiclePawn::NotifyCollisionAudio(float ImpactSpeed)
{
    const auto* Driver = Cast<APlayerController>(GetController());
    const auto* State = GetWorld()->GetGameState<AMWGameplayGameState>();
    const auto& Settings = *GetDefault<UMWVehicleEngineAudioSettings>();
    if (!HasAuthority() || !Driver || !State || State->GetRoomPhase() != EMWRoomPhase::Racing ||
        Settings.CollisionSound.IsNull() || ImpactSpeed < Settings.MinimumCollisionAudioSpeed)
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now >= NextCollisionAudioTime)
    {
        NextCollisionAudioTime = Now + Settings.CollisionAudioCooldown;
        const float FullSpeed = FMath::Max(Settings.MinimumCollisionAudioSpeed + 1.f, Settings.FullCollisionAudioSpeed);
        const float Volume = FMath::GetMappedRangeValueClamped(
            FVector2f(Settings.MinimumCollisionAudioSpeed, FullSpeed), FVector2f(.35f, 1.f), ImpactSpeed);
        ClientPlayCollisionAudio(Volume);
    }
}

void AMWVehiclePawn::ClientPlayCollisionAudio_Implementation(float Volume)
{
    const auto* Driver = Cast<APlayerController>(GetController());
    if (Driver && Driver->IsLocalController() && Driver->GetViewTarget() == this)
    {
        UGameplayStatics::PlaySound2D(this, GetDefault<UMWVehicleEngineAudioSettings>()->CollisionSound.LoadSynchronous(), Volume);
    }
}

void AMWVehiclePawn::UpdateDriveAudio(float DeltaSeconds)
{
    if (GetNetMode() == NM_DedicatedServer)
    {
        return;
    }

    const auto* State = GetWorld()->GetGameState<AMWGameplayGameState>();
    if (!State || State->GetRoomPhase() != EMWRoomPhase::Racing)
    {
        StopDriveAudio();
        return;
    }

    const auto& Settings = *GetDefault<UMWVehicleEngineAudioSettings>();
    const APlayerController* Driver = Cast<APlayerController>(GetController());
    const UGameInstance* Instance = GetGameInstance();
    const bool bDriverView = Driver && Driver->GetLocalPlayer() && Driver->GetPawn() == this
        && Driver->GetViewTarget() == this && Instance && Instance->GetNumLocalPlayers() == 1;
    UpdateDriftAudio(bDriverView);

    const float MaxSpeed = VehicleMovement->GetUnboostedForwardSpeed();
    if (Settings.Loop.IsNull() || MaxSpeed <= UE_SMALL_NUMBER)
    {
        return;
    }

    // 이 차량은 RPM을 복제하지 않는다. 모든 창에서 예측 또는 서버 스냅샷의 전후진 속도를 사용한다.
    const double ForwardSpeed = FMath::Abs(FVector::DotProduct(GetVelocity(), GetActorForwardVector()));
    const float SpeedLoad = static_cast<float>(FMath::Clamp(ForwardSpeed / MaxSpeed, 0.0, 1.0));
    // 실제 가속 전에 밟는 순간의 반응은 해당 차량을 조종하는 창에서만 적용한다.
    const float Pedal = IsLocallyControlled() ? FMath::Max(DriveInput.Throttle, DriveInput.Reverse) : 0.f;
    const float Load = SpeedLoad + (1.f - SpeedLoad) * FMath::Clamp(Pedal, 0.f, 1.f) * 0.25f;
    if (!EngineAudio)
    {
        if (bEngineAudioLoadFailed)
        {
            return;
        }
        USoundWave* Loop = Settings.Loop.LoadSynchronous();
        bEngineAudioLoadFailed = !IsValid(Loop);
        if (bEngineAudioLoadFailed)
        {
            UE_LOG(LogTemp, Warning, TEXT("[MWVehicleEngineAudio] 배기음 루프 로드 실패: %s"), *Settings.Loop.ToString());
            return;
        }

        EngineAudio = NewObject<UAudioComponent>(this, TEXT("VehicleEngineAudio"), RF_Transient);
        EngineAudio->bAutoActivate = false;
        EngineAudio->bStopWhenOwnerDestroyed = true;
        EngineAudio->SetupAttachment(DrivePresentation);
        EngineAudio->SetSound(Loop);
        AddInstanceComponent(EngineAudio);
        EngineAudio->RegisterComponent();
    }

    // 같은 기기에서 여러 리스너가 듣거나 다른 차를 관전하면 본인용 중앙 음성이 새어 나가지 않게 한다.
    const bool bUseWorldSound = !bDriverView;
    if (!EngineAudio->bOverrideAttenuation || EngineAudio->AttenuationOverrides.bSpatialize != bUseWorldSound)
    {
        FSoundAttenuationSettings Attenuation;
        Attenuation.bAttenuate = bUseWorldSound;
        Attenuation.bSpatialize = bUseWorldSound;
        Attenuation.AttenuationShapeExtents = FVector(Settings.InnerRadius, 0, 0);
        Attenuation.FalloffDistance = Settings.FalloffDistance;
        EngineAudio->AdjustAttenuation(Attenuation);
    }
    const float TargetMix = bDriverView ? 1.f : 0.f;
    EngineDriverMix = EngineAudio->IsActive()
        ? FMath::FInterpTo(EngineDriverMix, TargetMix, DeltaSeconds, Settings.ResponseSpeed) : TargetMix;

    // Play()는 장치가 없으면 조용히 반환하며, 이미 시작한 보이스도 나중에 종료될 수 있다.
    const bool bPlaying = EngineAudio->IsPlaying();
    const double Now = GetWorld()->GetTimeSeconds();
    if (!bPlaying && Now < NextEngineAudioAttempt)
    {
        return;
    }
    const float NextLoad = bPlaying
        ? FMath::FInterpTo(EngineAudioLoad, Load, DeltaSeconds, Settings.ResponseSpeed)
        : Load;
    if (!bPlaying || !FMath::IsNearlyEqual(EngineAudioLoad, NextLoad))
    {
        EngineAudioLoad = NextLoad;
        EngineAudio->SetPitchMultiplier(FMath::Lerp(Settings.PitchRange.X, Settings.PitchRange.Y, EngineAudioLoad));
    }
    // 페달이 그대로여도 운전·관전 전환을 반영한다. 재생 중인 루프의 위상은 유지된다.
    const float WorldGain = FMath::Lerp(Settings.VolumeRange.X, Settings.VolumeRange.Y, EngineAudioLoad);
    const float DriverGain = FMath::Lerp(Settings.DriverVolumeRange.X, Settings.DriverVolumeRange.Y, EngineAudioLoad);
    const float Gain = FMath::Max(0.f, FMath::Lerp(WorldGain, DriverGain, EngineDriverMix));
    if (!FMath::IsNearlyEqual(EngineAudio->VolumeMultiplier, Gain))
    {
        EngineAudio->SetVolumeMultiplier(Gain);
    }
    if (!bPlaying)
    {
        // PlayWhenSilent로 가상화된 보이스는 계속 활성 상태이므로 여기서 다시 시작되지 않는다.
        const float RetrySeconds = FMath::IsFinite(Settings.RetrySeconds) && Settings.RetrySeconds > 0.f
            ? Settings.RetrySeconds : UMWVehicleEngineAudioSettings::DefaultRetrySeconds;
        NextEngineAudioAttempt = Now + RetrySeconds;
        EngineAudio->Play();
    }
}

void AMWVehiclePawn::UpdateDriftAudio(bool bDriverView)
{
    // 키 입력만으로 소리를 내면 정차·공중·후진 중에도 타이어 마찰음이 난다.
    const bool bDrifting = bDriverView && CanDrive() && VehicleMovement->IsDriftControlActive();
    if (bDrifting == bDriftAudioActive)
    {
        return;
    }
    bDriftAudioActive = bDrifting;
    const auto& Settings = *GetDefault<UMWVehicleEngineAudioSettings>();
    if (!bDrifting)
    {
        if (DriftAudio)
        {
            DriftAudio->FadeOut(Settings.DriftFadeSeconds, 0.f);
        }
        return;
    }

    if (!DriftAudio && !Settings.DriftLoop.IsNull() && !bDriftAudioLoadFailed)
    {
        USoundWave* Sound = Settings.DriftLoop.LoadSynchronous();
        bDriftAudioLoadFailed = !Sound;
        if (!Sound)
        {
            UE_LOG(LogTemp, Warning, TEXT("[MWVehicleAudio] 드리프트 루프 로드 실패: %s"), *Settings.DriftLoop.ToString());
            return;
        }
        DriftAudio = UGameplayStatics::CreateSound2D(this, Sound, 1.f, 1.f, 0.f, nullptr, false, false);
    }
    if (DriftAudio)
    {
        DriftAudio->FadeIn(Settings.DriftFadeSeconds, Settings.DriftVolume);
    }
}

void AMWVehiclePawn::StopDriveAudio()
{
    if (EngineAudio && EngineAudio->IsPlaying())
    {
        EngineAudio->Stop();
    }
    NextEngineAudioAttempt = 0.0;
    EngineAudioLoad = 0.f;
    if (DriftAudio && DriftAudio->IsPlaying())
    {
        DriftAudio->Stop();
    }
    bDriftAudioActive = false;
}
