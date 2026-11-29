# 체크포인트 복귀 바닥 표시 제거

2026-11-29 · Client UI · `fix/results-podium-recovery`. 이 변경은 16:40의 `4a3bbdc`에서 차량 밑에 남겨 두었던 복귀 표시도 제거한다.

## 변경 위치

`MWGameplayHUDSubsystem.cpp`의 복귀 전용 지면 투영, 슬롯의 세 변, 수축 고리와 사라지는 파편을 그리던 코드를 제거했다. 복귀 차량의 충돌 상자를 저장하던 상태도 같이 걷었다. `CheckpointRecoveryLayout`에는 화면 플래시와 하단 선수 표식의 페이드 값만 남겼다. `Config/DefaultGame.ini`에서 `MarkerFadeSeconds`는 기존 0.16초를 이어받는다.

차량 복귀 조건, 단독·단체 복귀 판정, 입력 권한과 차량 표시 코드는 변경 대상에 포함되지 않는다. WBP나 노면 에셋도 이 커밋과 별도다.

## 실행 결과

cs:86 결과 화면과 호스트 한 창·클라이언트 두 창으로 설원 경기의 두 번째 라운드에 들어갔다. 먼저 실제 체크포인트를 통과시킨 뒤 호스트 차량을 바닥 아래로 이동해 기존 서버 복귀 처리에 진입시켰다. 호스트의 입력은 대기 중 내려갔다가 **0.818초** 뒤 복구됐다. 두 클라이언트의 로컬 차량에는 단독 복귀 대기가 생기지 않았다.

| 시점 | 세 창 공통 렌더 요청 번호 | 관측 |
| --- | --- | --- |
| 복귀 진입 | R004 | 소유 창의 하단 선수 표식이 보이고 차량 아래 슬롯·고리가 0개였다. |
| 복귀 대기 | R014 | 화면 표시와 코스의 원래 도색이 보였다. 차량 아래에 복귀 표시가 없었다. |
| 재출발 직전 | R023 | 바닥 표시와 파편이 0개였다. |
| 재출발 이후 | R030 | 소유 창의 입력이 다시 활성화됐고 바닥 표시는 0개였다. |

세 창의 영상은 각각 실제 렌더 요청 62장, 표본 간격 중앙값 33ms, 중복 프레임 0장이었다. 운전을 대신한 것은 검증 하네스의 낙하 시작 위치이며 복귀 동작과 입력 판정은 게임의 기존 경로에서 처리했다. 단체 복귀와 차량 외형 점멸은 이 단독 낙하 시험으로 별도 판정하지 않았다.

[제거 전 소유 창 녹화](../../Saved/PresentationFollowup/recordings/individual-p1.mp4) · [제거 후 3인 연속 캡처](../../Saved/FinalPresentationHandoff/results/recovery-three-views.jpg) · [호스트 녹화](../../Saved/FinalPresentationHandoff/results/recordings/clean-floor-p1.mp4) · [클라이언트 1](../../Saved/FinalPresentationHandoff/results/recordings/clean-floor-p2.mp4) · [클라이언트 2](../../Saved/FinalPresentationHandoff/results/recordings/clean-floor-p3.mp4) · [시간표·입력 로그](../../Saved/FinalPresentationHandoff/results/events.jsonl)
