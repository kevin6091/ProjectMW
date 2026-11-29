# 단독 체크포인트 복귀 바닥 표시 검증

2026-11-29 · Client UI · `fix/results-podium-recovery` · 기준 `181baff`.

## 수정 위치

- [MWGameplayHUDSubsystem.cpp](../../Source/MW/UI/Gameplay/MWGameplayHUDSubsystem.cpp)의 `CacheRecoverySlot`이 단독 복귀 차량의 실제 충돌 상자 위치만 기억한다. 기존에는 차량 앞뒤와 양옆의 빈 가이드를 만들기 위해 복귀 때 지면 질의를 최대 네 번 더 했다.
- 같은 파일의 `DrawRecoverySlot`은 실제 차량 아래 세 변의 열린 가이드 한 개를 표시한다. 작아지는 선수색 고리와 끝부분의 분리는 기존 시각 효과로 연결했다.
- [MWGameplayHUDSubsystem.h](../../Source/MW/UI/Gameplay/MWGameplayHUDSubsystem.h)의 `FMWCheckpointRecoveryLayout`에서 빈 가이드 사이 간격 항목을 정리했다. 수정 범위는 로컬 단독 복귀 표시다. 서버 낙사·복귀 조건, 체크포인트 규칙, 조작 복원 타이머는 기준 코드의 동작을 따른다.

## 원본과 3인 PIE

- Switch 원본은 `Make Way - Nintendo Switch Gameplay.mp4` F8260~8348이다. 선두가 게이트를 지날 때 실제 복귀하는 차량 위치에 열린 가이드가 보인다. 이 구간은 단체 복귀다. 영상과 단독 복귀의 서버 발동 조건을 비교하지 않았다.
- 수정 전 ProjectMW `FinishCameraRecovery/final/02-recovery.jpg`는 실제 차량의 가이드 외에 주변 빈 사각형 두 개가 보인다. 증거 표의 ProjectMW 기준 프레임은 렌더 요청 R111이다.
- 수정 후 Cua Driver로 리슨 호스트와 두 클라이언트 PIE를 열었다. 라운드 2에서 체크포인트를 통과한 P1만 트랙 아래로 이동시킨 뒤 실제 낙사·복귀 경로를 테스트했다. `20261129-073509-P1`의 R19에는 열린 가이드 1개와 고리가 보인다. P2·P3는 같은 구간에 조작 가능했고 복귀 활성 상태로 바뀌지 않았다.
- P1 낙사 입력은 1795937709.967, 복귀 잠금 관측은 1795937710.242, 조작 복원은 1795937711.023 UTC 초다. 복귀 활성 관측부터 조작 복원까지 약 0.781초다.
- 각 창의 복귀 구간 실제 렌더를 62장씩 저장했다. 캡처 간격 중앙값은 P1 33ms, P2·P3 32ms다. WBP 파일과 서버 규칙을 이 수정에 포함하지 않았다.

로컬 실행 자료는 `Saved/PresentationFollowup`에 있다. `recovery-comparison.jpg` 왼쪽부터 Switch F8300, 이전 ProjectMW, 변경 후 R19다. `recovery-reference-and-pie.mp4`에는 Switch와 P1 복귀 녹화가 나란히 나온다. `recordings/individual-p1.mp4`부터 `individual-p3.mp4`까지 각 창의 영상이며, `events.jsonl`에 각 플레이어의 활성·복원 시각을 저장했다. 엔진 로그는 `results-proof-pie.log`다.
