# 경기 BGM 음량과 연속 재생

## 설정 위치

- [DefaultGame.ini](../../Config/DefaultGame.ini#L109)의 `[/Script/MWUCMFrontend.MWUCMWorldMusic]` 섹션에서 `RacingMusicVolume`을 조절한다. 기존 `0.48`을 `0.80`으로 올렸다. 값은 0~1 범위의 선형 재생 배율이다.
- 같은 섹션의 `RacingTracks`가 여섯 곡의 재생 순서를 소유한다. 곡이 끝날 때 다음 곡으로 넘어가고 마지막 곡 다음에는 첫 곡으로 돌아간다. 메뉴와 최종 시상의 기본 음량은 `MusicVolume`이다.

## 수정 위치

- [MWUCMWorldMusic.cpp](../../Plugins/MWUCMFrontend/Source/MWUCMFrontend/Private/MWUCMWorldMusic.cpp#L22)에서 경기 음악을 사용할 단계에 트랙 선택·배치, 경기 준비, 카운트다운, Racing, 중간 정산을 포함했다. 현행 게임 상태 알림을 구독해 로컬 음악 선택에만 반영한다.
- 라운드 번호가 바뀔 때 곡 번호를 전진시키던 처리를 제거했다. 단계가 바뀌어도 같은 곡을 요청하므로 [기존 지속 재생 서비스](../../Plugins/MWUCMFrontend/Source/MWUCMFrontend/Private/MWUCMContinuousMusic.cpp#L16)가 재생 중인 컴포넌트를 유지한다. 로드할 수 없는 곡은 기존 경로로 건너뛰고, 목록이 비면 테마곡을 사용한다.
- 기존 메뉴곡과 최종 시상 테마곡 선택은 그대로 사용한다. BGM 여섯 곡은 기존 UVCS `cs:122`에 있다. `Content/Shared/Audio/Racing`의 여섯 원본을 각각 받아 로컬 파일과 SHA-256이 같은 것을 확인했다.

## 검증

- 기준 Git `5dc34ed`, 작업 브랜치 `fix/continuous-race-music`.
- UE 5.8 `MWEditor Win64 Development` 빌드 성공. 기존 아이템 연출의 `UMovieScene::GetBindings` C4996 경고가 출력됐다.
- Cua Driver로 시작한 설원 3인 Listen Server PIE에서 1라운드 선택·배치·카운트다운·주행·중간 정산 및 2라운드 선택을 관측했다. 세 월드에서 `SW_Race_SpaceBoy`가 시작된 뒤 `AudioComponent_3`, `_4`, `_5`가 그대로 재생됐다. 트랙 선택·배치·결승 트리거 통과는 기존 검증 스크립트로 보조했다. [이벤트 기록](../../Saved/ContinuousRaceMusic/events.jsonl) · [PIE 로그](../../Saved/ContinuousRaceMusic/PIE.log)
- 연속 재생 PIE 당시 설정은 `0.65`였다. 최종 `0.80`과 여섯 곡은 새 Unreal 프로세스의 기본 객체 속성 출력에서 확인했다. [설정 로드 로그](../../Saved/ContinuousRaceMusic/config-dump.log)
- 최종 `0.80`을 읽은 후속 3인 PIE에서도 동일한 세 컴포넌트로 중간 정산과 다음 트랙 선택까지 재생했다. [최종 실행 이벤트](../../Saved/ContinuousRaceMusic/retest/events.jsonl)
- 최신 `main`의 #53을 반영한 `ccac90a` 및 UVCS `cs:123`의 3인 PIE에서 같은 곡과 컴포넌트 세 개가 첫 트랙 선택부터 배치, 카운트다운, 주행, 정산, 다음 라운드 선택까지 유지되는 것을 다시 확인했다. [통합 실행 이벤트](../../Saved/AudioPR/retest/events.jsonl)
- 곡이 자연스럽게 끝날 때까지 청취하거나 실제 출력 장치에서 음량을 측정하지는 않았다.
