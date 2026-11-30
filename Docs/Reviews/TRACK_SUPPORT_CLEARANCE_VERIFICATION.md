# 트랙 설치 철골의 주행면 관통 수정

2026-11-30 · Client 연출·Art · UE 5.8 Editor · 로컬 `integration/race-presentation-review`.

기존 받침 높이는 고정 노면 중앙의 아래쪽 충돌면 한 점으로 계산했다. 철골 메시의 폭과 앞뒤 깊이에 경사나 뱅크가 걸리면, 받침 머리가 낮은 쪽의 노면을 넘어갈 수 있었다.

[`MWTrackSupports.cpp`](../../Plugins/MWEnvironmentGameplay/Source/MWEnvironmentGameplay/Private/MWTrackSupports.cpp)의 `FitScaffoldHead`는 회전과 스케일을 반영한 철골의 실제 바운드 영역에서 고정 노면의 아래쪽 접점을 검사한다. 가장 낮게 맞닿는 높이를 철골의 상단으로 삼는다. 메시 피벗이 바운드 중심에서 벗어난 경우는 가로·세로 오프셋을 보정한다. 해당 조각에 이미 설치된 연출은 기존 수명과 공개 순서에 따라 생성한다.

설치 불티와 연기는 별도로 맺은 노면 위쪽 접점을 사용한다. 철골 메시가 생성되기 전에도 파티클만 갱신할 수 있게 했다. 받침은 기존과 같이 충돌·내비게이션을 생성하지 않는 로컬 시각 요소다.

## Cua Driver 3인 PIE

코스 B 라운드 2에서 경사 스트레이트, 높아지는 곡선과 타이어 교량을 서버 배치 판정으로 이어서 설치했다. 세 창에서 같은 교량을 진입 측면으로 잡아 프레임을 보관했다. 바닥과 연결되는 철골이 보이고, 촬영한 교량 상판 위에서 철골을 확인하지 못했다.

| 조각 | 기존 중앙 기준 (cm) | 적용한 상단 (cm) | 높이 차 (cm) |
| --- | ---: | ---: | ---: |
| 4 높아지는 곡선 | 6347.60 | 6246.59 | 101.01 |
| 5 경사 스트레이트 | 7402.12 | 7318.00 | 84.12 |
| 6 타이어 교량 | 10124.66 | 7983.57 | 2141.09 |

교량의 중앙 트레이스는 타이어 장식과 거리가 있는 아래쪽 주행면을 대표하지 못했다. 조각 5와 6의 설치는 기존 0.44초 공개 대기와 0.22초 조립 설정으로 실행됐다. 검사 범위는 설치된 조각 자체의 고정 충돌 노면과 샘플 위치다. 다른 조각과 상하로 겹친 모든 입체 교차 상황이나 전체 카탈로그는 이 촬영에서 확인하지 않았다.

- [서버 화면](../../Saved/PodiumLightingReview/B/cua/support-p1.png) · [클라이언트 1](../../Saved/PodiumLightingReview/B/cua/support-p2.png) · [클라이언트 2](../../Saved/PodiumLightingReview/B/cua/support-p3.png)
- [측정 좌표](../../Saved/PodiumLightingReview/B/support-target.json) · [세 월드의 상단과 순차 조립 로그](../../Saved/PodiumLightingReview/track-support-clearance.log) · [Editor 빌드](../../Saved/PodiumLightingReview/build-corrected.log)

## 다른 트랙과 겹치는 지지대

철골이 지지하는 조각과 별도로, 다른 조각의 고정 주행면이 철골의 회전된 설치 영역과 겹치는지 검사한다. 바운드가 교차하는 위치의 좁은 영역을 샘플링하고, 철골 머리부터 바닥까지 트레이스해 실제 고정 노면이 내부에 걸릴 때만 철골을 생략한다. 단순한 XY 투영 겹침은 허용된다.

각 철골의 생성 정보와 층 컴포넌트는 조각 ID에 연결된다. 하부 도로가 나중에 설치되거나 클라이언트에서 늦게 준비되면 해당 철골의 기존 층들만 제거한다. 하부 도로가 사라지면 시간 계산을 이어서 다시 표시할 수 있다. 연기와 불티는 설치 이벤트에서 별도로 관리한다.

A 코스 3인 PIE의 설치 세션 9에서 두 설치 순서를 확인했다.

| 설치 순서 | 서버 및 두 클라이언트 로그 |
| --- | --- |
| 아래 10번 도로가 먼저 설치되고 위에 16번 스쿨버스 경사로 존재 | 세 창에서 16번 지지대를 `blocker=10`으로 기록했고 16번 철골 층은 생성하지 않았다. |
| 위 18번 대형 회전교차로의 철골 한 층이 먼저 생성되고 아래 22번 트랙 설치 | 기존 `piece=18 layer=1/1` 뒤, 세 창에서 `piece=18 blocker=22`를 기록했다. 해당 층을 제거했다. |

카메라 화면에 걸리는 시각적 철골의 가림은 별도 시상 작업에서 검증했다. [두 설치 순서 로그](../../Saved/PodiumLightingReview/track-overlap-install-orders.log) · [A 설치 좌표와 단계](../../Saved/PodiumLightingReview/A-clearance/events.jsonl) · [Editor 빌드](../../Saved/PodiumLightingReview/build-clearance-motion-final.log)
