# 드리프트 타이어 자국 크기와 잔상 검증

2026-11-29 · Client 차량 표시 · `fix/vehicle-drift-feedback` · 기준 `origin/main@5a4006d`.

Switch 영상 `Make Way - Nintendo Switch Gameplay.mp4`의 F4233–F4326(1:10.55–1:12.10)에서 곡선 통과 때 차량 뒤 짧고 옅은 흔적이 보인다. 영상만으로 밝은 입자가 배기구에서 나오는지 드리프트 입력에서 나오는지는 확정하기 어렵다. 이번 비교에서는 원본처럼 주행 화면에 남는 타이어 자국의 폭과 잔상을 줄이는 범위를 잡았다.

## 수정 위치

- [MWVehiclePawn.h](../../Source/MW/Gameplay/Vehicle/MWVehiclePawn.h)에서 차종 BP의 `MW · Visual · Skid Marks`에 너비/타이어 반경 0.36, 수명 0.55초, 시작 불투명도 0.48을 노출했다. 기존 너비는 반경의 0.65배였고, 자국은 해당 슬롯이 덮어써질 때까지 남았다.
- [MWVehicleSkidMarkComponent.cpp](../../Source/MW/Gameplay/Vehicle/Visual/MWVehicleSkidMarkComponent.cpp)에서 실제 접지점으로 그린 자국을 개별적으로 감쇠한다. 기존 `M_MW_TireSkid`의 인스턴스 데이터에 알파를 전달한다. 마지막 자국이 사라지면 컴포넌트 틱을 끈다. 신규 에셋은 없고 기존 차종별 접지점, 이동·충돌·복제 입력은 유지한다.

## 3인 PIE

Cua Driver로 호스트와 클라이언트 둘을 열었다. 설원 경기에서 기존 출발 위치부터 실제 가속·조향·드리프트 입력을 차례로 넣었다. 화면에는 각 소유 차량 뒤에 짧은 두 줄이 생기고 조향 해제 뒤 옅어지는 모습이 보였다. 카메라와 차량 모델은 Switch 표본과 다르다. 아래 시각은 각 차의 가속 시험 시작을 0으로 둔 현장 표본이다.

| 창 | 활성 첫 관측 | 마지막 활성 관측 | 알파 0·틱 종료 확인 | 진입 / 유지 / 이탈 렌더 |
| --- | --- | --- | --- | --- |
| 호스트 FRED | 1.42초 | 2.62초 | 2.77초 | R26 / R39 / R59 |
| 클라이언트 1 DOUG | 1.56초 | 2.51초 | 2.76초 | R45 / R56 / R79 |
| 클라이언트 2 MAMMOTH | 1.43초 | 2.56초 | 2.67초 | R62 / R76 / R98 |

세 창에서 시작 최대 알파 0.48과 종료 알파 0을 각각 기록했다. 원격 차량의 자국 복제는 기존 구현에서 지원하지 않으며 이번 변경도 소유 창 표시를 대상으로 한다. 항목별 비교는 로컬 `Saved/PresentationFollowup/drift`의 `drift-3-views.jpg`, `reference-and-p1.mp4`, `drift-frame-pairs.csv`에 있다. 창별 영상 `recordings/drift-p1.mp4`~`drift-p3.mp4`는 실제 렌더 66/74/74장(간격 중앙값 약 39ms)이다. `events.jsonl`과 `pie.log`에 활성 표본 및 녹화 경로가 있다.
