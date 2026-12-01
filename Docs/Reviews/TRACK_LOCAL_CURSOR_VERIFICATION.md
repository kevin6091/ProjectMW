# 트랙 선택·배치 본인 커서 복구 검증

2026-11-30 KST. `fix/track-local-cursor`, 기준 main `72575be`. UE 5.8 Win64 Development Editor와 UVCS cs:91 작업공간을 사용했다. 커서 마커는 `WBP_VehiclePlayerMarker_Dev` cs:61이다.

## 재현과 원인 확인

클라이언트 2를 활성화한 상태로 차량 확정부터 트랙 배치까지 진행하고 호스트 창을 처음 활성화했다. 포인터가 활성 뷰포트에 들어갔고 컨트롤러도 커서를 표시하도록 설정돼 있었지만, 이전 화면에서 이어받은 소프트웨어 커서의 Slate 루트 크기는 0×0이었다. 같은 루트에 `SlatePrepass`를 직접 실행하고, 별도 표본에서 `Prepass`를 무효화한 뒤 다시 계산해도 모두 0×0이었다. [직접 재계산 로그](../../Saved/TrackLocalCursorFix/baseline/layout-samples.txt) · [수정 전 호스트 화면](../../Saved/TrackLocalCursorFix/baseline/cua/host-missing.png) · [이전 진단의 새 커서 연결·원래 등록 복원 대조](../../Saved/HostCursorDiagnosis/VERIFICATION.md)

직전 진단에서 동일 WBP를 새 Slate 루트로 연결하면 보이고, 기존 등록을 되돌리면 다시 사라졌다. 화면 누락은 이전 루트의 레이아웃 상태를 재사용하는 경로에서 발생했다. 앞선 월드에서 어떤 엔진 내부 이벤트가 그 루트를 0×0으로 고착시켰는지는 계측 범위 밖이다.

## 수정 위치

- [MWTrackSelectionWidget.cpp](../../Source/MW/UI/MWTrackSelectionWidget.cpp)의 `NativeConstruct`에서 현재 로컬 뷰포트에 선택·배치 전용 커서를 등록한다. 기존 `MWMakePointerCursor`와 마커 WBP를 사용하고, 아직 활성화되지 않은 창도 새 루트의 첫 레이아웃을 등록 전에 계산한다.
- 같은 파일의 `UpdateLocalCursor`는 기존 참가자 팔레트에서 색을 읽는다. PlayerState가 늦게 복제돼도 참가자 번호가 바뀌면 색을 갱신한다. 크기는 기존 공용 표시 크기에 해당 뷰포트의 DPI를 곱한다. 핫스폿과 원격 커서 투영·전송 경로를 그대로 사용한다.
- 같은 파일의 `NativeDestruct`에서 `ReleaseLocalCursor`를 호출한다. 이 화면이 여전히 등록 주체이면 이전 커서와 소프트웨어 커서 사용 설정을 복원한다. 다른 화면이 먼저 등록을 변경한 경우 해당 화면이 커서 소유권을 유지한다. [수명 필드 선언](../../Source/MW/UI/MWTrackSelectionWidget.h)

## Cua Driver 3인 PIE

빠른 전환을 같은 방식으로 재실행했다. 준비·차량·트랙 후보 확정에는 기존 경로를 부르는 로컬 PIE 스크립트를 사용했다. 세 창의 커서 이동·창 활성화와 조각 설치는 실제 Cua Driver 입력으로 실행했다. 비교용 콘솔은 읽기 표본만 사용했고 수정본의 커서 등록을 교체하지 않았다.

| 창 | 게임 뷰포트 | UMG DPI | 첫 활성화에서 본인 커서와 Slate 루트 크기 |
| --- | --- | --- | --- |
| 호스트 | 1280×724 | 0.6697 | 빨강, 103.695×103.695 |
| 클라이언트 1 | 800×486 | 0.4496 | 파랑, 69.606×69.606 |
| 클라이언트 2 | 800×486 | 0.4496 | 초록, 69.606×69.606 |
| 축소한 호스트 | 1080×612 | 0.5661 | 빨강, 87.652×87.652 |

호스트를 줄인 전후 Slate 지시자가 동일해, 등록을 교체하지 않고 크기를 갱신한 것도 확인했다. 호스트와 클라이언트 1 캡처에는 본인과 원격 참가자의 화살표가 함께 표시된다. 세 명이 포트에 스냅시킨 뒤 Space로 각각 조각 2·3·4를 설치했다. 서버와 두 클라이언트가 Racing, 코스 리비전 5에 들어갔고 세 창의 컨트롤러가 `show=0`을 기록했다. 뷰포트의 등록 포인터도 배치용에서 기존 등록으로 돌아갔다.

- [호스트 첫 활성화](../../Saved/TrackLocalCursorFix/fixed/cua/host-first-active.png) · [클라이언트 1 첫 활성화](../../Saved/TrackLocalCursorFix/fixed/cua/client1-first-active.png) · [클라이언트 2](../../Saved/TrackLocalCursorFix/fixed/cua/client2-active.png)
- [축소한 호스트](../../Saved/TrackLocalCursorFix/fixed/cua/host-resized.png) · [설치 직전 호스트](../../Saved/TrackLocalCursorFix/fixed/cua/host-snap-before-install.png)
- Racing [호스트](../../Saved/TrackLocalCursorFix/fixed/cua/racing-p1.png) · [클라이언트 1](../../Saved/TrackLocalCursorFix/fixed/cua/racing-p2.png) · [클라이언트 2](../../Saved/TrackLocalCursorFix/fixed/cua/racing-p3.png)
- [커서 크기·수명 계측](../../Saved/TrackLocalCursorFix/fixed/cursor-samples.txt) · [엔진 로그](../../Saved/TrackLocalCursorFix/pie-fixed.log) · [단계·설치 이벤트](../../Saved/TrackLocalCursorFix/fixed/events.jsonl)

임시 진단 코드를 제거한 Editor 빌드와 기존 `MW.Cursor` 자동화 3개가 통과했다. [Editor 빌드](../../Saved/TrackLocalCursorFix/build-fixed-clean.log) · [자동화 결과](../../Saved/TrackLocalCursorFix/cursor-automation-results.txt)

검증한 경로는 동일 프로세스의 리슨 호스트·클라이언트 두 창이다. 별도 클라이언트 프로세스, 패키징, 타이틀 복귀 화면은 이번 검증에 포함하지 않았다. C++의 위젯 등록·복원만 변경했으므로 설정이나 UVCS 에셋 인계는 필요하지 않다.

## 실제 클릭·다음 라운드·분리 프로세스 확인

원격 `main` `72575be` 기반 통합 `5939f9b`와 UVCS cs:95 작업공간에서 Cua Driver로 검증했다. 같은 프로세스 3인 PIE에서 호스트와 클라이언트 두 명이 가리킨 후보 및 실제 좌클릭 확정 번호가 `6 / 5 / 1`로 일치했다. 첫 배치와 경기 뒤 돌아온 호스트 트랙 선택 화면에서 본인 커서가 다시 보였다. 이때 호스트가 누른 두 번째 라운드 후보도 서버가 확정했다.

분리 PIE에서는 호스트 PID `25148`과 두 원격 PID `26936`, `29456`을 확인했다. 두 원격 클라이언트가 처음 트랙 선택 화면을 열 때 각자의 포인터가 그려졌고, 서버에서 가리킨 번호와 좌클릭 결과가 각각 `5 / 4`로 일치했다. 호스트는 이 실행에서 첫 장면 GPU 프레임 확인 중 45초 제한에 한 차례 걸렸다. 방 나가기 경로로 `L_Title`에 돌아와 경기 생성 화면에 타이틀 커서가 보이는 것을 확인했다. 해당 실행에서 호스트의 정상 로딩 통과는 미확인이다.

화면과 로그는 `Saved/FeatureHandoff/combined/cua/`, `multiprocess/cua/`, `multiprocess/events.jsonl`, `pie-multiprocess.log`에 있다. 커서 변경에 필요한 신규 UVCS 에셋은 없다.
