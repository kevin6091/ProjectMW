# 트랙 선택판 원본 대조

2026-12-02 · 기준 영상 `Make Way - Nintendo Switch Gameplay.mp4`(1920×1080, 60fps)

일반 경기 첫 선택은 도로 여섯 개를 제시한다. 각 참가자는 도로 하나를 선택한다. 재선택에서는 서버가 설치 가능성을 다시 검사하며, 참가자 수만큼의 도로가 확보돼야 진행한다. 코스와 함께 움직이는 교통·다리·발판 등은 해당 도로의 기믹이다. [서버의 후보 생성·재선택 규칙](../../Source/MW/Gameplay/Construction/MWTrackConstructionComponent.cpp) · [선택 규격](../../Source/MW/Gameplay/Construction/MWTrackSelectionTypes.h)

## 원단과 프레임

원본 `Battle Mode.glb`의 `Blueprint Box/Models` 아래에 상판 `Tarp`, 받침 `Frame`과 줄 `Cables`, 접힌 천 `Folds`가 있다. 앞쪽으로 내려오는 천 두 조각, 왼쪽 한 조각, 윗면 세 조각이 서로 다른 위치에서 가장자리와 실루엣을 만든다. `Shadow Caster`는 그림자용이다. 파란색 천 무늬와 가장자리 투명도는 원본 `T_blueprintTarp`와 전용 불투명도 텍스처에서 온다. 프로젝트에 복원한 메시와 표면 에셋은 `Gameplay/Tracks/Art/SelectionBoard`에 있다. [복원한 메시](../../Content/Gameplay/Tracks/Art/SelectionBoard/SM_TrackSelectionBoard.uasset) · [복원한 표면](../../Content/Gameplay/Tracks/Art/SelectionBoard/M_TrackSelectionBoard.uasset)

원본 `tarp1.obj`의 평면 치수는 X 160, Z 101.5다. 부모 `Models`의 배율 (1.5, 1.5, 2)를 적용한 상판은 240×203, 가로/깊이 비는 약 1.182다. 영상 36초의 상판 네 모서리는 왼쪽 뒤부터 시계 방향으로 대략 (423, 123), (1497, 123), (1743, 870), (173, 870)px이다. 뒤쪽은 화면 폭의 55.9%, 앞쪽은 81.8%다. 앞에서 아래로 처지는 부분은 약 y=993px까지 내려간다. 이 값은 원근을 포함한 윤곽이다. [원본 다섯 라운드 정지 화면](Evidence/RaceFinal/selection-board-switch-five-rounds.jpg)

## 여섯 후보의 위치와 크기

PC 원본의 `PickController`는 선택 영역 260×225 안에 후보 수에 따라 행·열을 계산한다. 여섯 개라면 로컬 X 방향 세 칸, Z 방향 두 칸이다. 실제 배치에서는 슬롯 순서를 섞은 뒤 피커의 기준점, 수평 −45° 회전, 각 모델의 선택 중심 보정과 렌더링 경계에 따른 높이를 적용한다. 영상에서는 뒤·중간·앞에 좌우 두 조각씩 보인다. 같은 자리에서도 원형 루프·급커브·직선의 화면상 중심과 외곽은 달라진다. [라운드별 관측 화면](Evidence/RaceFinal/selection-board-switch-five-rounds.jpg) · [화면 측정값](Evidence/RaceFinal/selection-board-switch-marks.csv)

| PC 원본에서 읽은 항목 | 값 또는 계산 |
| --- | --- |
| 레이아웃 소유자 | `level2`의 `Pick Controller` (GameObject 115, MonoBehaviour 2037). 위치 배열은 실행 중 생성한다. |
| 간격 | X = 260/3 ≈ 86.667, Z = 225/2 = 112.5. 레이아웃 로컬 X 세 값은 −86.667, 0, +86.667이며 Z 두 값은 −43.333, +69.167이다. 첫 Z는 원본 계산에서 X 간격의 절반을 뺀다. |
| 크기 정규화 | 후보 수에 따라 목표 길이를 160에서 62.5까지 보간한다. 6개에서는 121이다. 이 길이와 프리팹의 실제 렌더 경계 대각선의 비에 원본 크기 곡선을 적용한다. |
| 카메라 | `Building Camera` (MonoBehaviour 1963)의 선택 오프셋은 (200, 240, −200). 해당 벡터의 하향 경사각은 약 40.32°다. |

34.00, 101.80, 179.45, 269.00, 375.23초를 각각 다른 라운드에서 뽑았다. 각 프레임에서 확인되는 후보는 여섯 개다. 노란 사각형과 CSV는 정해진 탐색 구간 안에서 청록색 픽셀 좌표의 2~98백분위 범위를 표시한다. 희미한 선, 이웃 조각, 천의 밝은 무늬가 일부 섞이므로 피벗·충돌체·개별 메시의 정확한 화면 경계를 이 값으로 대체할 수 없다. PC 배포본에서 확인한 내부 좌표와 Switch 영상 관측은 서로 다른 출처다.

## 일반 경기에서 확인한 결과

경기 맵에 저장된 `SM_TrackSelectionBoard`와 `M_TrackSelectionBoard`를 그대로 사용한다. 기존 코드는 경기 시작 시 이 메시를 자체 제작한 격자판으로 교체했다. 해당 교체를 제거하고 선택판의 세 축에 같은 배율을 적용했다. 카메라는 천 처짐을 포함한 전체 상자의 중심 대신 상판 앞 모서리의 상대 화면 위치를 사용한다. 후보의 전시 크기는 실제 메시의 대각선과 회전·호버에 필요한 간격으로 정한다. 설치되는 도로 크기에는 이 계산을 적용하지 않는다.

설원 3인 PIE에서 서버와 두 클라이언트 모두 같은 도로 클래스 여섯 개, 클릭 영역 여섯 개, 원본 판과 머티리얼, 균일 배율 6.25를 읽었다. 서버 창은 1130×476, 클라이언트 두 창은 900×508이었다. 선택 단계 첫 측정에서 가림 처리가 임시로 숨긴 장식은 각 9·9·8개였고, 경기 대기·카운트다운·주행에서는 모두 0개였다. 세 명의 설치 후 세 창이 Racing에 도달했다. [도로·선택 영역과 단계별 로그](Evidence/RaceFinal/road-only-match.json) · [원본 및 변경 전후](Evidence/RaceFinal/selection-board-comparison.jpg) · [실제 주행 세 창](Evidence/RaceFinal/course-start-three.jpg)

## 원본과 에셋 식별값

Switch 영상 36초의 1920px 화면에서 상판 앞쪽 폭은 약 1570px(81.8%), 뒤쪽 폭은 1074px(55.9%)다. 최종 cs:108 설원 경기의 900×508 클라이언트에서는 앞쪽 약 733px(81.4%), 뒤쪽 약 505px(56.1%)였다. 천과 프레임의 색 경계에서 읽어 픽셀 단위 오차가 있다. 원본은 초지이고 후보 종류도 다르다.

판을 크게 잡은 첫 시험에서 뒤쪽 후보가 회전하며 화면 상단에 걸렸다. 각 후보의 메시 경계와 최대 호버 배율로 회전 반경을 구해 판 안쪽에 중심을 두고, 후보를 다시 만들 때는 원래 슬롯 중심에서 다시 계산한다. 최종 세 창의 첫 화면에서 클릭 영역과 도로 여섯 개를 모두 확인했다. 이 캡처는 이 라운드에서 추첨된 후보의 첫 자세를 보여 준다. [세 창 첫 화면](Evidence/RaceFinal/six-roads-three-windows.jpg) · [창 크기·후보·화면 좌표](Evidence/RaceFinal/cs108-final-match.json)

| 자료 | SHA-256 |
| --- | --- |
| 원본 `Battle Mode.glb` | `ed7bfc3ccc9832fc1ea29df2ea627c8efa01e930d8347bf66516fff79bd75885` |
| `Pick Controller` 직렬화 데이터 | `b180e6af650b36805bc565a3503e53bb4444b367f502e5a3b0241dba25df8e36` |
| `Building Camera` 직렬화 데이터 | `f099f6739a637f1658c0a5bcffcd7dda1c2d65766ed7acd9a738689f74828695` |
| 복원된 `SM_TrackSelectionBoard.uasset` | `5ef04337cdf714c3f2987defbe3c372e77a340424674dcf9f3e7e86687aaade3` |
