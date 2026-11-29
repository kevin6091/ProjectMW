# 코스 중간 겹침 방지 검증

2026-11-29 · Client/Server · `fix/track-course-overlap` · UE 5.8 · UVCS cs:86. 배치 연출 변경 `38979f8` 뒤에 겹침 판정 커밋을 쌓았다.

## 수정 위치와 규칙

- `MWTrackCourseOverlap.cpp`는 트랙 카탈로그의 고정 충돌 메시에서 Chaos 삼각형을 읽는다. 박스 형상도 실제 회전·크기로 변환한다. 트리거와 움직이는 기믹은 비교에서 제외한다. 바운드로 멀리 떨어진 쌍을 먼저 제외하고, 남은 두 삼각형의 겹친 수평 영역에서 양쪽 노면 높이를 각각 계산한다. 따라서 곡선 안쪽의 빈 공간이나 높이 차가 있는 입체교차에는 전체 트랙 바운드만으로 거부하지 않는다.
- `MWTrackRuntimeSettings`와 `DefaultGame.ini`에서 노면 높이 범위 18cm, 정상 접합의 깊이 45cm와 반폭 1,600cm를 편집한다. 연결 중인 조각에서도 이 포트 근처의 접합만 허용한다. 연결 조각의 다른 부분과 겹치면 같은 검사를 적용한다.
- `MWTrackPlacementClearance`를 로컬 프리뷰, 서버 프리뷰 복제, 서버 확정, 전원 재선택 후보 검사에서 공유한다. 미리보기는 코스 리비전·선택 포트가 같을 때 결과를 재사용한다. 확정은 현재 서버 코스를 다시 읽는다. 기존 지면 검사는 먼저 실행되고, 두 포트 모두 막히면 현재 라운드 설치를 되돌리고 전원 재선택 경로를 사용한다.
- 투영할 고정 충돌 메시·박스가 없는 클래스에는 기존 지면 검사 경로가 적용된다. 설치 겹침은 참가자가 조합하는 고정 트랙 표면을 대상으로 하고, 움직이는 기믹의 동작 범위와 차량의 주행 여유는 별도 판정이다.

## Cua Driver 3인 PIE

호스트 1280×722, 클라이언트 두 창 800×484에서 설원 매치의 기존 게임 흐름으로 배치에 들어갔다. 같은 장소에서 높이만 바꾸기 위해 임시 Editor 명령으로 서버에 실제 `BP_Track_WoodStraight` 충돌 조각을 게시했다. 이 명령은 검증용으로만 사용했고 제품 코드와 검증 커밋에는 포함하지 않는다.

| 시나리오 | 프리뷰·서버 결과 |
| --- | --- |
| 기존 시작 조각 끝에 일반 직선 연결 | 호스트가 포인터로 설치했다. 서버가 방향 0, 대상 1/0을 승인하고 조각 2를 게시했다. |
| 직선의 중간과 같은 높이에서 교차 | 교차 중심 `(7760.39, 450.00, 6000.00)`cm, 두 포트에서 각각 25m, 상대 높이 0. 세 창 복제 프리뷰는 `snapped=false`였다. 기존 확정 RPC 요청에 서버가 `CourseOverlap`을 반환했고 리비전 3을 유지했다. |
| 같은 XY에서 교차 조각을 850cm 올림 | 세 창 복제 프리뷰가 `snapped=true`로 바뀌었다. 클라이언트 1에서 클릭하자 서버가 같은 대상 2/1을 승인하고 조각 4를 게시했다. 세 창이 리비전 5의 `placed=true`를 수신했다. |
| 루프의 연결 방향이 둘 다 막힘 | 클라이언트 2의 선택 입력으로 세 명 모두 재선택을 열었다. 서버 로그 `pieces=4->1`, `players=3 offers=6`을 확인했고 새 세션에서 시작 트랙만 보존했다. |

[세 창 비교 캡처](../../Saved/PresentationFollowup/overlap/three-windows.jpg) · [동일 높이 소유 창](../../Saved/PresentationFollowup/overlap/cua/same-height-p2.png) · [입체교차 소유 창](../../Saved/PresentationFollowup/overlap/cua/elevated-placed-p2.png) · [첫 전체 PIE 로그](../../Saved/PresentationFollowup/overlap/pie.log) · [리비전·창별 프리뷰 로그](../../Saved/PresentationFollowup/overlap/events.jsonl)

## 최종 빌드 재검증

- 호스트가 직선에 포인터를 올려둔 1.53초 동안 카메라 위치 12표본이 같았고, 세 창 모두 해당 프리뷰의 스냅 상태를 유지했다. 이후 같은 위치에서 클릭해 일반 연결을 승인했다. [카메라 캡처](../../Saved/PresentationFollowup/overlap/final/cua/steady-snap-p1.png) · [카메라·스냅 샘플](../../Saved/PresentationFollowup/overlap/final/events.jsonl)
- 동일 높이 사례는 클라이언트의 `MWPlacementPreviewFit`과 서버 `PlaceTrack`에서 모두 `CourseOverlap`을 기록했다. 높이만 850cm 올려 다시 클릭하자 같은 포트에 설치됐다. [동일 높이 파란색 프리뷰](../../Saved/PresentationFollowup/overlap/final/cua/same-height-preview-p2.png) · [높이 차가 있는 초록색 프리뷰](../../Saved/PresentationFollowup/overlap/final/cua/elevated-snap-p2.png)
- 세 번째 참가자가 30° 곡선을 정상 연결해 5번 조각을 게시했다. 결승 캡이 이어졌고 세 창 모두 Racing에 진입했다. [곡선 프리뷰](../../Saved/PresentationFollowup/overlap/final/cua/curve-preview-p3.png) · [Racing 호스트](../../Saved/PresentationFollowup/overlap/final/cua/racing-p1.png) · [Racing 클라이언트 1](../../Saved/PresentationFollowup/overlap/final/cua/racing-p2.png) · [Racing 클라이언트 2](../../Saved/PresentationFollowup/overlap/final/cua/racing-p3.png) · [최종 PIE 로그](../../Saved/PresentationFollowup/overlap/final/pie.log)
- Editor의 `MW.Construction` 자동화 3개가 통과했다. `CourseSurfaceOverlap`에서 동일 높이, 높이 차, 접합부, 곡선 안쪽 빈 공간, 정상 포트 밖 추가 겹침, 경사 중간 교차를 검사했다. 실제 PIE의 경사 조각은 앞선 연출 검증에서 설치했고 이번 겹침 재검증에서는 자동화로 경사면 교차를 검사했다. [자동화 결과가 포함된 로그](../../Saved/PresentationFollowup/overlap/final/pie.log) · [Editor 빌드](../../Saved/PresentationFollowup/overlap/final/build.log)
