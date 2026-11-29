# 트랙 설치 표시 개선 검증

2026-11-29 · Client UI/연출 · `fix/track-placement-feedback` · UE 5.8 · UVCS cs:86.

## 원본 분석 문서와 대응

참조 문서는 `C:/Users/user/.codex/visualizations/2026/10/23/01a167d1-8a87-7f82-a7bd-e24bc9760d4a/MakeWay_트랙_설치_카메라와_선택판_천_분석.md`다. PC 영상 `2026-10-30 13-56-11.mp4`와 Switch 영상 `Make Way - Nintendo Switch Gameplay.mp4`의 경로는 `C:/Users/user/Videos/`와 그 아래 `4K Video Downloader+/`다.

| 분석 문서 | 현재 구현 |
| --- | --- |
| §1 설치 카메라, PC 1:21–1:25 및 Switch 0:40.5–0:45.5 | `MWTrackSelectionBoard::CalcCamera`에서 코스 전체 AABB 대신 열린 끝점, 플레이어 본인의 유효 포인터, 들고 있는 조각 바운드를 사용한다. 접근 중에는 익숙한 화면 좌표가 카메라 이동 때문에 다른 월드 위치를 가리키지 않도록 현재 시점을 유지한다. 월드 이격 상한과 따라가는 속도는 `MWTrackPresentationSettings`의 편집값이다. 원격 포인터 평균과 기존 코스 중심선 추적은 이 변경 범위에 없다. |
| §2 선택판 앞 천 두 조각 | 프로젝트의 `SM_TrackSelectionBoard`는 단일 메시다. 확인한 작업 폴더에 앞 천 두 조각을 독립적으로 움직일 팀 제작 메시가 없었다. 기존 선택판 동작으로 남겼다. |
| §3 확정 섬광과 골조, Switch 0:43.416 및 PC 1:44.133 | `MWTrackSupports::RefreshTrackSupports`에서 공통 설치 불티·연기가 골조 높이와 지지대 에셋에 종속되던 조건을 분리했다. 이미 설치한 도로에는 재선택 때 효과를 재생하지 않는다. 기존 불티·연기 에셋, 철골 조립, 층별 공개 순서를 사용한다. 별도 목재 파편 에셋은 추가하지 않았다. |
| §4 자유 이동 | `MWTrackPlacementViewComponent`가 양쪽 포트 중앙의 월드 이동을 읽고, 표시 메시 부모 좌표계로 변환해 좌우·앞뒤 기울기를 계산한다. Q/E 전환과 스냅 진입·해제 때는 이동 표본을 건너뛴다. |
| §4 스냅 반동과 실물 반동 | `MWTrackConnectionPulse`의 확대·축소·재확대 곡선을 공유한다. 프리뷰는 첫 접촉 섬광 뒤 0.171초 동안, 실물은 서버 공개 뒤 0.343초 동안 반동을 그린다. 말단 포트와 서버 확정 위치는 표시 스케일과 독립적이다. |
| §4 BoxCollider 기반 포트 범위 | ProjectMW의 스냅 진입·유지 및 클릭 재판정 경로를 사용한다. 원본 씬 단위를 UE cm로 직접 옮길 수 없어 트리거 부피는 변경 대상에서 제외했다. |

## Cua Driver 3인 PIE

호스트 1280×722와 클라이언트 두 창 800×484에서 설원 코스를 열었다. 호스트의 짧은 경사와 클라이언트 1의 루프는 Cua Driver 포인터로 설치했고, 클라이언트 2는 검증 스크립트로 기존 서버 설치 요청을 보냈다. 서버에서 2·3·4번 조각이 각각 게시되고 세 창 모두 Racing의 `Course=1/5`에 진입했다.

- 루프 접점은 세 월드에서 `(2691.31, 450.00, 6583.61)`cm로 같았다. `MWPlacementContact`가 먼저 찍힌 뒤, 소유 창에서 표시 스케일이 `1.1489 → 0.9336 → 1.0499`, 나머지 두 창에서 `1.1247 → 0.9342 → 1.0462`를 지났다. 이 수치는 실제 틱 표본이며 곡선 키의 최대·최소값은 각각 1.15와 0.925다.
- 루프 실물도 세 월드에서 1보다 큰 확대, 1보다 작은 축소, 약 1.06의 재확대를 지나 원래 표시 상태로 복귀했다. 짧은 경사를 게시한 직후 섬광과 불티가 시작했고, 폭 2526.78cm·3층 골조의 공개 지연은 0.44초였다.
- 첫 여백 설정에서 호스트의 카메라–끝점 거리가 약 380.7m였다. 설정을 낮춘 재검증에서 첫 끝점 기준 139.6m, 두 클라이언트는 132.2m였다. 세 번째 열린 연결부로 이동했을 때도 코스 길이와 무관하게 같은 기준 거리로 수렴했다. 루프 상단 일부가 좁은 창에서 잘려 조각의 실제 로컬 형상 바운드를 반영했다. 뒤이은 800×484 창에서 이동 중 루프의 월드 바운드 투영은 `X=329–545, Y=166–426`으로 화면 안에 들어왔다. [루프 프레이밍 캡처](../../Saved/PresentationFollowup/overlap/cua/loop-framed-p3.png)
- Switch 분석의 첫 스냅 섬광은 0:42.916, 설치 섬광은 0:43.416이다. 둘 사이 0.500초는 원본 참가자의 확정 대기다. PIE 캡처 중 GPU 메모리 경고가 있었으므로 원본 60fps 영상과 동일한 프레임 간격은 판정하지 않았다.

첫 확정 영상의 사건 표본은 호스트 R139/144/145/146, 클라이언트 두 창 R139/143/145/146이다. 설치 직전, 섬광, 반동, 골조 조립을 각각 지정한 시간과 가장 가까운 실제 렌더 프레임으로 읽었다. 캡처 간격 중앙값은 32ms였고 선택한 영상에 중복 프레임은 없었다.

[세 창 첫 설치 비교](../../Saved/PresentationFollowup/placement/second-run/first-placement-grid.jpg) · [루프 소유 창](../../Saved/PresentationFollowup/placement/second-run/cua/curve-snapped-p2.png) · [PIE 원본 로그](../../Saved/PresentationFollowup/placement/second-run/pie.log) · [카메라 계측](../../Saved/PresentationFollowup/placement/second-run/events.jsonl) · [호스트 실제 렌더 영상](../../Saved/PresentationFollowup/placement/second-run/recordings/first-placement-p1.mp4)
