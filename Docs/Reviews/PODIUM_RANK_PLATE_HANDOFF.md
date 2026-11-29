# 순위별 시상 이름판 검증과 에셋 인계

2026-11-29 · UE 5.8 · `fix/results-podium-recovery`

## 수정 위치

- `Source/MW/UI/Gameplay/MWMatchResultsWidget.h`의 선택적 `PlateAspectExtent`와 `PodiumPlateHeights`로 이름판 높이를 WBP에서 편집한다. `SetResult()`는 순위에 해당하는 양수 높이만 적용한다. 기존 결과 행과 값이 없는 카드의 Designer 기본값을 유지한다.
- `Content/UI/Results/WBP_MatchPodiumCard.uasset`에서 기준 너비 520, 1·2·3위 높이 129.35·120.09·122.93, 이름 슬롯 왼쪽 여백 84를 지정했다. ProjectMW 시상판에 안쪽 테두리와 짧은 변의 마름모 체결 장식을 배치했다. 가운데 한글 등수와 선수색, 차량 배지는 기존 바인딩을 사용한다.

## 3인 PIE와 픽셀 대조

Cua Driver로 시작한 리슨 서버와 클라이언트 두 창에서 7라운드를 진행했다. 테스트 스크립트로 게임의 체크포인트·결승 트리거를 통과시켰으며 점수 계산과 화면 전환은 기존 런타임 경로를 사용했다. 호스트 렌더 1280×722, 클라이언트 표시 800×450. 마지막 라운드에서 세 창이 9단계 집계와 최종 시상까지 진행했다. 최종 Cua PNG에서 259·260·261 이름과 금·은·동 메달이 겹치지 않고 1위 오리 차량이 세 창 모두 표시됐다. 로그의 최종 `WinnerVehicle=1`은 세 월드에서 일치했다.

| 순위 | 참고 영상 F30365 | 이전 R196 | 최종 R320 |
| --- | ---: | ---: | ---: |
| 1위 | 4.024 | 4.473 | 4.098 |
| 2위 | 4.330 | 4.545 | 4.392 |
| 3위 | 4.225 | 4.502 | 4.210 |

비율은 1920×1080으로 환산한 렌더에서 이름판 변 길이의 평균을 사용했다. 메달에 가려진 좌상단 꼭짓점은 반대쪽 변을 연장해 추정했다. 참고 프레임의 180픽셀 정규화 단면에서 어두운 상단 띠는 약 5·8·9픽셀이었다. 현 결과판은 1위 정규화 단면에서 어두운 내부선이 1픽셀로 잡혔고, 2·3위는 같은 어두움 임계값에서 일관되게 검출되지 않았다. 따라서 원본 수치와의 일치는 이름판 종횡비 변화와 화면 구도로 제한된다. 실제 렌더 녹화는 창당 136장, 중앙 간격 69ms이며 중복 CRC와 큐 누락은 0개였다. 프레임 번호는 호스트 R320, 클라이언트 R319가 최종 정착 표본이다.

## Git과 UVCS

`WBP_MatchPodiumCard`만 **UVCS cs:87**로 체크인했다. 서버 재다운로드와 PIE 검증 로컬 파일의 SHA-256은 모두 `E406BDE6D82B23CA04F2EB01F8E0FC66E2A68213F6943E5026D80F1535B87C5A`이다. 이 문서가 들어간 Git 커밋과 cs:87을 짝으로 사용한다. 시험에서 임시 사용한 cs:86 `WBP_MatchResults`와 `WBP_MatchResultRow`는 작업 전 로컬 해시로 복구했다.

## 캡처와 로그

경로는 로컬 워크스페이스 기준이다.

- [cs:86 원본 세 창 재검증](../../Saved/CheckpointResultsReference/Cs86ServerRerun/VERIFICATION.md)
- [시상판 정규화 비교](../../Saved/FinalPresentationHandoff/results/final/verified/podium-rectified-grid.jpg), [픽셀 측정 CSV](../../Saved/FinalPresentationHandoff/results/final/verified/podium-pixels.csv), [테두리 단면](../../Saved/FinalPresentationHandoff/results/final/verified/podium-edge-profiles.jpg)
- Cua Driver 정착 캡처 [호스트](../../Saved/FinalPresentationHandoff/results/final/verified/cua/standings-p1.png), [클라이언트 1](../../Saved/FinalPresentationHandoff/results/final/verified/cua/standings-p2.png), [클라이언트 2](../../Saved/FinalPresentationHandoff/results/final/verified/cua/standings-p3.png)
- [수정 전 영상](../../Saved/PresentationFollowup/podium-final/recordings/final-p1.mp4), 수정 후 [호스트](../../Saved/FinalPresentationHandoff/results/final/verified/recordings/podium-p1.mp4), [클라이언트 1](../../Saved/FinalPresentationHandoff/results/final/verified/recordings/podium-p2.mp4), [클라이언트 2](../../Saved/FinalPresentationHandoff/results/final/verified/recordings/podium-p3.mp4)
- [녹화 프레임 수와 시간](../../Saved/FinalPresentationHandoff/results/final/verified/recordings/podium.json), [서버 해시](../../Saved/FinalPresentationHandoff/results/final/verified/uvcs-handoff.txt), [PIE 로그](../../Saved/FinalPresentationHandoff/results/final/verified/pie.log), [진행 이벤트](../../Saved/FinalPresentationHandoff/results/final/verified/events.jsonl)
