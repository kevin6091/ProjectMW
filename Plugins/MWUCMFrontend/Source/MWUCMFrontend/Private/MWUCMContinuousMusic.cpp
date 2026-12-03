// 게임 인스턴스 수명 동안 음악 재생을 유지하고 월드 이동과 곡 선택을 분리한다.

#include "MWUCMContinuousMusic.h"

#include "Components/AudioComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

DEFINE_LOG_CATEGORY_STATIC(LogMWContinuousMusic, Log, All);

// 같은 곡의 재생 위치는 유지하고 새 곡만 비동기로 요청한다. 다른 게임 인스턴스의 월드는 받지 않는다.
void UMWUCMContinuousMusic::RequestTrack(UWorld* World, FSoftObjectPath Track, float Volume, FMWRaceMusicEnded OnEnded)
{
    if (!IsValid(World) || World->bIsTearingDown || World->GetGameInstance() != GetGameInstance() ||
        World->GetNetMode() == NM_DedicatedServer || Track.IsNull())
    {
        return;
    }

    const bool bSameMode = WhenTrackEnds.IsBound() == OnEnded.IsBound();
    WhenTrackEnds = MoveTemp(OnEnded);
    const bool bNewWorld = RequestWorld.Get() != World;
    RequestWorld = World;
    const bool bVolumeChanged = !FMath::IsNearlyEqual(RequestedVolume, Volume);
    RequestedVolume = Volume;
    // 같은 곡의 반복 요청은 재생 위치를 초기화하지 않는다. 로비 진입과 메뉴 복귀도 여기에 해당한다.
    if (Track == RequestedTrack && bSameMode && (PendingLoad || (IsValid(PlayingMusic) && PlayingMusic->IsPlaying())))
    {
        if (bVolumeChanged && IsValid(PlayingMusic))
        {
            PlayingMusic->AdjustVolume(MusicFadeSeconds, RequestedVolume);
        }
        if (bNewWorld && IsValid(PlayingMusic))
        {
            UE_LOG(LogMWContinuousMusic, Display, TEXT("Continue track=%s component=%s playing=%d world=%s"),
                   *Track.ToString(), *PlayingMusic->GetPathName(), PlayingMusic->IsPlaying(), *World->GetName());
        }
        return;
    }

    if (PendingLoad)
    {
        PendingLoad->CancelHandle();
    }
    PendingLoad.Reset();
    RequestedTrack = Track;
    PendingLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(
        Track, FStreamableDelegate::CreateUObject(this, &ThisClass::StartLoadedTrack, Track, ++RequestSerial));
}

// 오래된 로드 완료를 무시하고 다음 곡 생성 성공 뒤에만 현재 곡을 줄인다.
void UMWUCMContinuousMusic::StartLoadedTrack(FSoftObjectPath Track, uint64 Serial)
{
    // 이전 비동기 요청이 늦게 끝나도 새로 요청한 곡을 덮어쓰지 않게 한다.
    if (Serial != RequestSerial || Track != RequestedTrack)
    {
        return;
    }
    PendingLoad.Reset();
    UWorld* World = RequestWorld.Get();
    if (!IsValid(World) || World->bIsTearingDown || World != GetGameInstance()->GetWorld())
    {
        RequestedTrack.Reset();
        return;
    }
    USoundBase* Sound = Cast<USoundBase>(Track.ResolveObject());
    if (!Sound || (WhenTrackEnds.IsBound() && Sound->IsLooping()))
    {
        // 끝이 없거나 누락된 주행 곡은 건너뛰고, 테마·메뉴 음악의 기존 반복 설정은 존중한다.
        UE_LOG(LogMWContinuousMusic, Warning, TEXT("Unavailable or looping playlist track %s"), *Track.ToString());
        RequestedTrack.Reset();
        FMWRaceMusicEnded Ended = MoveTemp(WhenTrackEnds);
        Ended.ExecuteIfBound(false);
        return;
    }

    // 끝의 두 인수는 레벨 이동 중 재생 유지와 재생 종료 후 자동 소멸이다. 월드 종료 때 음악을 끊지 않는다.
    UAudioComponent* NextMusic = UGameplayStatics::CreateSound2D(World, Sound, 1.f, 1.f, 0.f, nullptr, true, true);
    if (!NextMusic)
    {
        RequestedTrack.Reset();
        return;
    }
    // 다음 곡 생성이 성공한 뒤에만 이전 곡을 줄여 로딩 중 무음 구간을 만들지 않는다.
    if (IsValid(PlayingMusic))
    {
        PlayingMusic->OnAudioFinishedNative.RemoveAll(this);
        PlayingMusic->FadeOut(MusicFadeSeconds, 0.f);
    }
    PlayingMusic = NextMusic;
    PlayingMusic->OnAudioFinishedNative.AddUObject(this, &ThisClass::HandleAudioFinished, Track);
    PlayingMusic->FadeIn(MusicFadeSeconds, RequestedVolume);
    UE_LOG(LogMWContinuousMusic, Display, TEXT("Start track=%s component=%s world=%s"), *Track.ToString(),
           *PlayingMusic->GetPathName(), *World->GetName());
}

void UMWUCMContinuousMusic::HandleAudioFinished(UAudioComponent* Finished, FSoftObjectPath PlayingTrack)
{
    if (Finished != PlayingMusic)
    {
        return;
    }
    PlayingMusic = nullptr;
    if (PendingLoad || RequestedTrack != PlayingTrack || !RequestWorld.IsValid()
        || RequestWorld->bIsTearingDown || RequestWorld.Get() != GetGameInstance()->GetWorld())
    {
        return;
    }
    RequestedTrack.Reset();
    FMWRaceMusicEnded Ended = MoveTemp(WhenTrackEnds);
    Ended.ExecuteIfBound(true);
}

// 맵 종료가 아닌 게임 인스턴스 종료에서 마지막 음악과 대기 로드를 정리한다.
void UMWUCMContinuousMusic::Deinitialize()
{
    // 종료·페이드로 발생한 알림이 다음 곡을 요청하지 않게 한다.
    ++RequestSerial;
    WhenTrackEnds.Unbind();
    if (PendingLoad)
    {
        PendingLoad->CancelHandle();
    }
    PendingLoad.Reset();
    if (IsValid(PlayingMusic))
    {
        PlayingMusic->OnAudioFinishedNative.RemoveAll(this);
        PlayingMusic->Stop();
    }
    PlayingMusic = nullptr;
    RequestWorld.Reset();
    RequestedTrack.Reset();
    Super::Deinitialize();
}
