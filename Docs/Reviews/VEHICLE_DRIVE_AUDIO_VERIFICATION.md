# 부스터 거리 감쇠와 드리프트 효과음

## 부스터

- [발사음·루프 생성](../../Source/MW/Gameplay/Items/MWItemComponentVisual.cpp)에서 기존 두 음원을 모두 부스터 노즐에 붙인다. 재생 전에 구형 거리 감쇠를 설정한다. 이전에는 발사와 루프 모두 감쇠 설정 없이 재생했다.
- [게임 설정](../../Config/DefaultGame.ini)의 `[/Script/MW.MWItemComponent]`에서 `BoosterAudioInnerRadius=900.0`, `BoosterAudioFalloffDistance=1500.0`을 편집한다. 리스너가 노즐에서 9m 이내면 본래 음량을 쓰고 9~24m 사이에서 줄어든다. 기존 부스터 종료 시점에 루프를 정리한다.

## 드리프트

- [차량 음향](../../Source/MW/Gameplay/Vehicle/Visual/MWVehicleEngineAudio.cpp)에서 직접 운전 중인 차량이 기존 `IsDriftControlActive()`를 만족할 때 타이어 마찰 루프를 재생한다. 해당 판정은 접지, 전진 속도, 조향, 드리프트 입력, 컨트롤 잠금을 검사한다. 조건을 벗어나면 0.12초 페이드아웃하고, 경기 단계 종료·차량 종료 시 재생을 정리한다.
- `[/Script/MW.MWVehicleEngineAudioSettings]`의 `DriftLoop`, `DriftVolume=0.50`, `DriftFadeSeconds=0.12`가 조정 위치다. 원격 드리프트 음을 위한 새 RPC나 복제 상태는 추가하지 않았다.
- 새 원본 합성 음원은 48kHz 모노 PCM으로 3초 루프를 제작했다. 로컬 에셋 `Content/Gameplay/Vehicles/Art/EngineAudio/SW_MW_TireDriftLoop.uasset`의 SHA-256은 `E62D5723CD93929735CD505F456038E730C5A65719635566D3A028D07C711ECC`. UVCS 신규 항목 `AD`이며 인계 전 별도 체크인이 필요하다. 기존 UE 에셋과 UVCS 수정본은 건드리지 않았다.

## 검증

- [Editor 빌드](../../Saved/ContinuousRaceMusic/audio-feedback-build.log) 및 [설치음 보완 포함 빌드](../../Saved/ContinuousRaceMusic/audio-feedback-retest-build.log) 성공.
- [3인 경기 PIE 이벤트](../../Saved/ContinuousRaceMusic/retest/events.jsonl)에서 호스트가 실제로 드리프트 상태에 들어갔을 때 마찰음이 재생됐고, 입력 해제 뒤 정지했다. 활성 표본 속도는 약 21.44m/s였다. 가속과 조향은 기존 차량 입력 경로로 넣었다.
- 별도 [3인 아이템 시험](../../Saved/ContinuousRaceMusic/BoosterRangePIE.log)에서 실물 상자를 획득하고 부스터를 사용했다. 호스트 및 클라이언트 2명의 [실행 컴포넌트 속성](../../Saved/ContinuousRaceMusic/booster-range/audio-components.json) 6건 모두 공간화와 선형 감쇠, 내측 900cm, 감쇠 1500cm였다. 발사 시 카메라부터 노즐까지 세 거리는 7.37m, 10.25m, 13.85m였다. 재생 속성은 확인했고 장거리 출력 음량을 실제 장치에서 계측하지는 않았다.
