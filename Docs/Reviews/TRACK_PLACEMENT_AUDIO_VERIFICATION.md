# 트랙 스냅과 설치 효과음

## 수정 위치

- [배치 고스트](../../Source/MW/Gameplay/Construction/MWTrackPlacementViewComponent.cpp)에서 로컬 고스트가 유효한 접합 자세에 도달해 초록색으로 바뀌는 순간 기존 짧은 버튼 음을 한 번 사용한다. 거절된 위치와 초록색 유지 상태에는 반복하지 않는다.
- [설치 연출](../../Plugins/MWEnvironmentGameplay/Source/MWEnvironmentGameplay/Private/MWTrackPlacementPop.cpp)에서 서버가 확정한 일반 도로 조각을 처음 관측했을 때 기존 장착 클릭음을 재생한다. 새로 설치한 조각 번호를 기준으로 중복을 막는다. 출발선·종료 조각과 기존 코스는 대상에서 제외한다.
- [게임 설정](../../Config/DefaultGame.ini)의 `[/Script/MW.MWTrackPresentationSettings]`에서 `SnapSound`, `SnapSoundVolume`, `PlacedSound`, `PlacedSoundVolume`을 조정한다. 이미 프로젝트에 있는 UE 음원을 사용했다.

## 검증

- UE 5.8 Editor Win64 Development [최종 빌드](../../Saved/ContinuousRaceMusic/audio-feedback-retest-build.log) 성공.
- 첫 3인 PIE에서는 호스트가 배치 세션을 관측한 첫 갱신에 첫 설치까지 들어 있으면 해당 조각의 소리가 누락됐다. 열린 세션도 재생 조건에 추가하고 새 3인 실행에서 조각 2·3·4 각각에 대해 호스트와 두 클라이언트가 한 번씩 재생을 요청한 총 9개 로그를 확인했다. [PIE 로그](../../Saved/ContinuousRaceMusic/FeedbackRetestPIE.log)
- 위 설치 검증은 기존 서버 요청으로 세 조각을 확정하는 테스트 입력을 사용했다. 개별 플레이어의 수동 포인터 스냅 음량 및 체감은 별도 확인 항목이다.
- 다음 라운드 선택 화면 캡처 · [호스트](../../Saved/ContinuousRaceMusic/retest/host-selection.png) · [클라이언트 1](../../Saved/ContinuousRaceMusic/retest/client1-selection.png) · [클라이언트 2](../../Saved/ContinuousRaceMusic/retest/client2-selection.png)
