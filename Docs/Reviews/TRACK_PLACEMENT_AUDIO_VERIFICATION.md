# 트랙 선택·스냅·설치 효과음

## 수정 위치

- [선택 응답](../../Source/MW/Player/MWGameplayPlayerController.cpp)에서 서버가 승인한 요청의 선택음을 해당 플레이어에게 한 번 재생한다. 마지막 선택으로 위젯을 먼저 닫아도 컨트롤러가 응답을 받고, 같은 요청 번호의 응답을 다시 받아도 재생하지 않는다. 프런트엔드에서 사용 중인 선택음을 재사용한다.
- [배치 고스트](../../Source/MW/Gameplay/Construction/MWTrackPlacementViewComponent.cpp)에서 로컬 고스트가 유효한 접합 자세에 도달해 초록색으로 바뀌는 순간 기존 짧은 버튼 음을 한 번 사용한다. 거절된 위치와 초록색 유지 상태에는 반복하지 않는다.
- [설치 연출](../../Plugins/MWEnvironmentGameplay/Source/MWEnvironmentGameplay/Private/MWTrackPlacementPop.cpp)에서 서버가 확정한 일반 도로 조각을 처음 관측했을 때 기존 장착 클릭음을 재생한다. 새로 설치한 조각 번호를 기준으로 중복을 막는다. 출발선·종료 조각과 기존 코스는 대상에서 제외한다.
- [게임 설정](../../Config/DefaultGame.ini)의 `[/Script/MW.MWTrackPresentationSettings]`에서 `SelectionSoundVolume`을 `0.80`으로 설정했다. BGM `0.80`에서 배치 효과를 구분할 수 있도록 `SnapSoundVolume`은 `0.38`에서 `0.75`, `PlacedSoundVolume`은 `0.58`에서 `0.90`으로 올렸다. 세 음원 모두 기존 프로젝트 에셋을 사용한다.
- 선택·스냅·설치 음원 세 개를 UVCS `cs:122` 기준으로 내려받아 로컬과 SHA-256이 일치하는 것을 확인했다.

## 2026-12-03 3인 PIE 검증

- 기존 실행은 `SoloAudioInFirstPIEClient=True`로 시작했다. UE 5.8의 `PlayLevel.cpp`는 리슨 서버의 첫 번째 오디오 장치를 솔로로 두고 두 클라이언트 장치를 음소거한다. 새 검증 실행은 `EnableGameSound=True`, `SoloAudioInFirstPIEClient=False`, `CreateAudioDeviceForEveryPlayer=True`로 시작했다. 이 설정은 이번 PIE 실행 인자다.
- UE 5.8 Editor Win64 Development 빌드 성공. [빌드 로그](../../Saved/TrackSoundFollowup/build.log)
- 3인 경기에서 선택 승인 3건 모두 해당 월드의 선택음 컴포넌트 `playing=1`을 기록했다. 클라이언트의 앞선 선택 거절 2건에서는 재생하지 않았다. 실제 배치 단계에서 세 창 각각 스냅 재생을 확인했고 수동 확정한 조각 2·3·4에서 설치음 9건을 기록했다. 세 창 모두 이어서 Racing에 진입했다. [PIE 로그](../../Saved/TrackSoundFollowup/ReplayPIE.log) · [실행 이벤트](../../Saved/TrackSoundFollowup/events.jsonl)
- 호스트의 엔진 믹서 오디오를 48 kHz 스테레오로 34.07초 기록했다. 호스트 창에서 진행한 스냅과 설치 구간에 신호가 들어왔다. 호스트 장치가 음소거된 첫 선택 구간은 무음이며, 세 창의 스피커 출력 체감은 이 녹음으로 판단할 수 없다. [호스트 믹서 WAV](../../Saved/TrackSoundFollowup/PIE-host.wav)
- Cua Driver로 확인한 설치 대기 및 주행 캡처. [설치 대기](../../Saved/TrackSoundFollowup/host-before-install.png) · [호스트](../../Saved/TrackSoundFollowup/host.png) · [클라이언트 1](../../Saved/TrackSoundFollowup/client-1.png) · [클라이언트 2](../../Saved/TrackSoundFollowup/client-2.png)

## 최신 main 통합 확인

- 기준 `2364eb8`과 통합 실행 코드 `ccac90a`. 차량 Pawn과 Controller의 `.cpp`·`.h` 네 파일에 #53 차량 강제 복원과 변경 경로가 겹쳤다. 실제 변경 구간은 차량 복원의 입력·스트림 처리와 오디오의 Tick·종료·선택 응답으로 나뉘며, 시험 병합과 실제 기능 브랜치 반영에서 충돌이 없었다.
- UE 5.8 `MWEditor Win64 Development` 빌드 성공. `MW.Vehicle.RolloverRecovery`, `MW.Construction.PreviewMatchesSnap`, `MW.Construction.PlacementClearance` 세 검사 통과. [빌드 로그](../../Saved/AudioPR/build.log) · [자동화 로그](../../Saved/AudioPR/Automation.log)
- UVCS `cs:123`의 3인 PIE에서 자동 설치 입력으로 조각 2·3·4에 대해 설치음 `playing=1` 9건을 확인했다. 2라운드에 Cua Driver로 원격 클라이언트 1·2에서 서로 다른 트랙을 직접 선택했고, 각 월드의 정상 선택 요청 `request=1`에 대해 `playing=1`을 확인했다. 수동 스냅 3건은 앞선 실행에서 확인했다. [통합 PIE 로그](../../Saved/AudioPR/PIE-Retest.log)
