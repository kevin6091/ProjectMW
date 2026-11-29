# 트랙 포트 부피 스냅 검증

2026-11-29 · UE 5.8 · `fix/track-course-overlap`

## 수정 위치

- `MWTrackSnap.cpp`에서 후보 탐색 범위와 모델 방향 정렬을 유지한다. 정렬된 두 포트의 국소 X·Y·Z 이격을 포트 상자 반크기 합과 비교한다. X는 경로 방향, Y는 도로 폭, Z는 높이다. 경사에서는 포트 회전 좌표계로 환산한다.
- `MWTrackRuntimeSettings.h`와 `DefaultGame.ini`에 진입 반크기 `(75,68,25)`와 유지 반크기 `(110,97,39)`를 설정했다. 두 상자가 겹칠 수 있는 중심 이격은 각 값의 두 배에 `LayoutScale`을 곱한다. 기존 전진 축의 150·220 UE cm 경계를 유지하고 폭과 높이에 별도 허용치를 두었다.
- `MWTrackPlacementViewComponent.cpp`의 프리뷰는 코스 리비전이 바뀌면 유지 상태를 비운다. 클릭 순간에는 현재 포인터를 다시 투영한다. `MWTrackConstructionPlacement.cpp`는 같은 리비전에서 서버가 확인한 이전 접촉 표본에만 유지 범위를 허용한다. 기존 커서 표본 만료 시간(0.75초), 지면·같은 높이 겹침 검사와 설치 좌표 계산을 사용한다.

## 확인 결과

| 검증 | 결과 |
| --- | --- |
| 새 배치의 유지 범위 직접 확정 | 서버 재현 요청 X=180×LayoutScale에서 `Port volume rejected`를 기록하고 리비전 1 유지. |
| 3인 실제 스냅·유지·해제 | 호스트의 Cua Driver 포인터를 기본 단위 X=125 → 180 → 265 순으로 옮겼다. 125에서 세 창에 스냅이 복제됐다. 180에서 스냅이 유지됐으며 265에서 세 창 모두 풀렸다. |
| 같은 높이의 교차 | P2 프리뷰와 서버가 모두 `CourseOverlap`을 기록했다. 코스 리비전 3 유지. |
| 850cm 높이 차 교차 | 세 창에 스냅이 복제됐다. P2의 실제 Cua 클릭으로 서버 설치가 완료됐다. |
| 일반 직선과 곡선 | P1 직선과 P3 30도 곡선을 Cua Driver로 확정했다. 세 창 모두 코스에서 Racing으로 진입했다. P2·P3의 안정된 고스트와 클릭 좌표 위치 차는 각각 0.000cm였다. |

검증용 Editor 스크립트는 후보 클래스와 높이 조건을 만들고 서버에 거절 사례를 요청했다. 정상 설치의 확정 입력은 세 창에서 각각 Cua Driver 클릭으로 넣었다. Editor 빌드가 통과했고 `MW.Construction` 자동화 네 개가 모두 성공했다. 새 `PortVolume` 테스트는 회전된 포트 모서리, 신규 클릭과 유지의 차이, 다른 연결부에서 유지가 열리지 않는 경우, 높이 차를 확인한다.

- 세 상태 Cua 이미지 [진입](../../Saved/FinalPresentationHandoff/tracks/verified/cua/snap-inside-p1.png), [유지](../../Saved/FinalPresentationHandoff/tracks/verified/cua/snap-held-p1.png), [이탈](../../Saved/FinalPresentationHandoff/tracks/verified/cua/snap-released-p1.png)
- P2 Cua 이미지 [같은 높이 거절](../../Saved/FinalPresentationHandoff/tracks/verified/cua/same-height-rejected-p2.png), [높이 차에서 스냅](../../Saved/FinalPresentationHandoff/tracks/verified/cua/elevated-snap-p2.png)
- 출발선 [호스트](../../Saved/FinalPresentationHandoff/tracks/verified/cua/racing-p1.png), [클라이언트 1](../../Saved/FinalPresentationHandoff/tracks/verified/cua/racing-p2.png), [클라이언트 2](../../Saved/FinalPresentationHandoff/tracks/verified/cua/racing-p3.png)
- [관측 이벤트](../../Saved/FinalPresentationHandoff/tracks/verified/events.jsonl), [Editor 실행·테스트 로그](../../Saved/FinalPresentationHandoff/tracks/pie.log)
