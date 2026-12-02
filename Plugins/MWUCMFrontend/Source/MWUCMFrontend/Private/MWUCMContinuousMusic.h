#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "MWUCMContinuousMusic.generated.h"

class UAudioComponent;
// true는 실제 자연 종료, false는 해당 항목을 재생할 수 없음을 뜻한다.
DECLARE_DELEGATE_OneParam(FMWRaceMusicEnded, bool);
struct FStreamableHandle;

// 레벨 이동에도 살아 있는 음악 재생만 소유한다. 재생할 곡의 선택은 월드 음악 서브시스템이 담당한다.
UCLASS()
class UMWUCMContinuousMusic : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    // 같은 곡을 다시 요청해도 현재 재생 위치를 유지한다. 다른 게임 인스턴스의 월드는 받지 않는다.
    void RequestTrack(UWorld* World, FSoftObjectPath Track, float Volume, FMWRaceMusicEnded OnEnded = {});

    // 맵 종료가 아닌 게임 인스턴스 종료에서 마지막 음악과 대기 로드를 정리한다.
    virtual void Deinitialize() override;

private:
    static constexpr float MusicFadeSeconds = 0.35f;

    // 월드가 교체되어도 재생 객체가 수거되지 않도록 강한 참조를 유지한다.
    UPROPERTY(Transient)
    TObjectPtr<UAudioComponent> PlayingMusic;

    FSoftObjectPath RequestedTrack;

    TSharedPtr<FStreamableHandle> PendingLoad;

    TWeakObjectPtr<UWorld> RequestWorld;

    float RequestedVolume = 1.f;

    // 오래된 로드 완료를 무시하고 다음 곡 생성 성공 뒤에만 현재 곡을 줄인다.
    void StartLoadedTrack(FSoftObjectPath Track, uint64 Serial);
    void HandleAudioFinished(UAudioComponent* Finished, FSoftObjectPath PlayingTrack);
    FMWRaceMusicEnded WhenTrackEnds;
    uint64 RequestSerial = 0;
};
