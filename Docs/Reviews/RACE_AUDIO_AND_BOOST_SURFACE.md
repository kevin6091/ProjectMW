# 가속판 진입 단차와 아이템 효과음 검증

2026-12-02. `fix/race-final-followup`에서 UVCS `cs:107` 기반 로컬 에셋으로 확인했다.

## 가속판 진입 단차

가속 트리거를 가진 카탈로그 행은 `WoodRamp_SchoolBus`, `WoodRamp_FlamingHoop`, `WoodLoop_Left`, `WoodLoop_Right` 네 개다. 두 점프 경사로는 그레이팅 표시 메시가 `UseComplexAsSimple`과 `Pawn Block`으로 설정돼 있었다. 도로 위에 떠 있는 삼각형 모서리에서 차량이 표시 메시와 다시 충돌할 수 있었다. 두 루프의 가속 트리거에는 이 그레이팅이 없다.

두 경사로 BP 안에서 각 방향의 장식 프레임·데칼·그레이팅 세 부품을 함께 해당 도로 메시의 기울기와 높이에 맞추고 그레이팅의 충돌을 껐다. 실제 접지와 가속은 각각 기존 도로 충돌체와 기존 가속 트리거가 담당한다. 진행 방향은 트랙 로컬 Y 기준이다.

| 트랙 | 방향 | 데칼 정점과 도로의 기존 높이 차 | 저장 후 새 프로세스에서 실측 | 구동 차량 통과·가속 |
| --- | --- | --- | --- | --- |
| SchoolBus | +Y | 59.25~105.05cm | 1.00~1.19cm | 통과·발동 |
| SchoolBus | −Y | 140.25~186.05cm | 1.00~1.19cm | 통과·발동 |
| FlamingHoop | +Y | 44.51~81.87cm | 1.00~1.10cm | 통과·발동 |
| FlamingHoop | −Y | 44.51~81.87cm | 1.00~1.10cm | 통과·발동 |

독립 게임 실행에서 실제 테스트 차량을 시험 경사로의 진입점에 놓고 정지 상태에서 전진 입력을 넣었다. 각 방향에서 가속판 중심을 11m 지난 지점까지 도달했으며 중간에 `IsTrackBoostActive()`가 참이 됐다. 이 판정 범위는 가속판을 빠져나오는 구간이다. 점프 공백에서 반대편까지 착지하는 구간, 좌우 루프 완주는 별도 주행 항목이다. 수치의 ‘높이 차’는 데칼 메시의 각 정점에서 수직 투영한 실제 BP 도로 메시와의 차이다.

[가속판 수정 전·보정값](Evidence/RaceFinal/boost_fit_applied.json) · [저장 후 재측정](Evidence/RaceFinal/boost_fit_measure.json) · [입력·좌표·가속 시계열](Evidence/RaceFinal/boost-drive-game.json)

## 효과음의 소유 위치와 검증 방법

원본 `ITEM_FULL_SOURCE_INVENTORY.csv`의 직렬화 참조에서 지뢰 설치기는 `Lay Mine`을, 지뢰 감지기는 무장 순간에 `Mine Armed`를 사용한다. 지뢰 폭발의 `ExplosionController`는 `Rocket Explosion`, 박격포 폭발의 별도 `ExplosionController`는 `Mortar Explosion`을 참조한다. 현역 다섯 아이템의 `WeaponAnimator`가 공통 `Weapon Attach`와 `Weapon Detach`를 참조한다. `Booster Fire`와 `Booster Loop`는 회수한 원음이다. 이 두 클립은 해당 인벤토리에서 이름 후보로 분류되어 직접적인 원본 호출 필드가 확인되지 않았다.

- `MWItemComponentVisual.cpp`에서 실제 노즐에 부스터 시작음과 루프를 붙인다. 루프는 발사 시작 애니메이션이 끝난 뒤 재생하고, 서버 종료 시각과 동기화한 배기 종료·외형 폐기에서 멈춘다. `DA_Item_Booster.Presentation.LoopSound`로 음원을 선택하고 기존 `SoundWave`의 반복 속성을 켰다.
- `MWPlacedMine.cpp`는 서버가 무장했을 때의 일회성 알림과 기폭 멀티캐스트에서 각각 무장음·폭발음을 재생한다. 수명이 끝나거나 경기가 종료되어 지뢰가 사라질 때는 기폭 알림이 발생하지 않는다. 음원 참조는 기존 지뢰 설정과 함께 `DefaultGame.ini`에서 관리한다.
- 장착·분리 공통 음원은 `MWMountedItemPresentation` 설정에 둔다. 실제로 장착·분리 시퀀스를 시작한 시점에 재생한다. 이펙트와 음원에 필요한 소프트 참조는 `MWAssetManager::ModifyCook`에 포함시켰다.

사운드 검증은 `L_Dev_Drive_ItemPickup` 독립 게임과 실제 오디오 믹서에서 진행했다. 단일 아이템 풀의 상자에 차량이 겹치고, 사용 입력이 수락된 뒤 활성 `WaveInstance`와 감쇠를 적용한 믹서 게인을 약 0.1초 간격으로 기록했다. 디버그 명령으로 직접 음원을 재생하지 않았다. 이 검사는 게임 믹서에 실제로 출력된 소리를 검증한다. 스피커에서 들리는 음량의 체감과 네트워크 지연별 재생 차이는 포함하지 않는다.

## 최종 빌드 믹서 측정

시간 단위는 각 게임에서 검사를 시작한 후의 초다. 표의 단일 시각은 믹서에서 처음 관측한 시각이며, 범위는 첫 관측부터 마지막 관측까지다. 다섯 번 모두 획득음과 장착음이 재생됐다. 모든 기재 음원의 측정 최대 게인은 1.0이었고, 사용 후 11초 시점에 다섯 차량의 장착 슬롯이 비어 있었다.

| 아이템 | 획득·장착 | 사용 후 고유 음원 | 분리음 첫 관측 |
| --- | ---: | --- | ---: |
| 부스터 | 0.433 | 발사 1.133, 노즐 루프 1.333~3.033. 분리 이후 11초까지 루프 재생 없음 | 3.133 |
| 지뢰 | 0.442 | 설치 1.142, 무장 1.864, 차량 재접촉 기폭 3.875 | 1.451 |
| 망치 | 0.437 | 스윙 1.137, 첫 타격 1.237. 잔여 횟수 소진까지 반복 입력 | 4.637 |
| 박격포 | 0.442 | 발사 1.142, 착탄 폭발 2.142 | 1.342 |
| 대형화 | 0.461 | 성장 1.161 | 1.962 |

[원본 참조·아이템별 믹서 기록](Evidence/RaceFinal/item-audio-summary.json) · [부스터 데이터와 반복 속성](Evidence/RaceFinal/booster-audio-authored.json)

## 가속 통과·음향 시험에 사용한 UVCS 에셋

| 경로 | SHA-256 |
| --- | --- |
| `Content/Gameplay/Tracks/BP_Track_WoodRamp_SchoolBus.uasset` | `61E70DBFFFAF7429021134F3FDAE91929B88E422711BB8FA893723E92AB76D2B` |
| `Content/Gameplay/Tracks/BP_Track_WoodRamp_FlamingHoop.uasset` | `A56637B497BA4709207889921E092ECD7BC77CE7FC9E4A7FFEE6AAF17F6F1D7A` |
| `Content/Gameplay/Items/Data/DA_Item_Booster.uasset` | `E896F22BE5ACE5B6EF15D96EE36995222E90CE7BE1B37055F0E33519FB7BB3DB` |
| `Content/Gameplay/Items/Art/Audio/S_MW_Booster_Loop_c0e57cd0.uasset` | `D9C4477590A19E794B05EB73164D9FA15D07F3DE1BB46F1380FF8961DADFD442` |

표의 램프 BP 해시는 가속 통과 주행을 기록한 시점의 값이다. 이후 같은 BP에 진입·이탈부 Niagara를 추가했다. 최종 인계 파일의 SHA-256은 별도 목록에 기록했다. [최종 에셋 해시](Evidence/RaceFinal/local-asset-sha256.json)
