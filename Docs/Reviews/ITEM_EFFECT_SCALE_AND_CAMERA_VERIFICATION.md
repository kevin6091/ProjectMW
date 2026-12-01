# 아이템 효과 크기와 카메라 피드백 검증

2026-12-01 · `feature/item-niagara` · 기존 Niagara 연결 `00d86b6` · UE 5.8

## 편집 위치

- `DA_Item_*`의 `Presentation`에서 사용·비행·충격 Niagara 각각의 기준 폭을 편집한다. 기준 폭은 단위 스케일에서 측정한 폭이다. 실제 폭을 기준 폭으로 나눠 동일한 계산을 적용한다. 길이는 UE의 cm 단위다. [아이템 정의](../../Source/MW/Data/MWItemDefinitionData.h)
- 망치는 기존 타격 위치의 머리 부품, 부스터는 실제 노즐을 우선 측정한다. 장착 무기는 실제 메시 변환을 차량 횡축으로 투영한다. 발사체는 정의에 저장된 메시와 회전에서 폭을 읽고, 지뢰와 박격포의 폭발은 해당 판정의 지름을 기준으로 한다. [장착 아이템](../../Source/MW/Gameplay/Items/MWMountedItemPresentation.cpp) · [부스터](../../Source/MW/Gameplay/Items/MWItemComponentVisual.cpp) · [발사체](../../Source/MW/Gameplay/Items/MWItemBallisticProjectile.cpp) · [지뢰](../../Source/MW/Gameplay/Items/MWPlacedMine.cpp)
- `BP_MWItemFeedbackShake`는 UE Perlin 카메라 셰이크의 공용 패턴을 편집한다. 아이템 정의의 `UseFeedback`과 `HitFeedback`에서 강도와 추적 멈춤 시간을 따로 편집한다. 이번 초기값은 사용 16.7ms, 피격 33.3ms다. 화면이 그 시간을 한 프레임 안에 소비하는 경우에도 멈춘 추적 위치를 한 프레임 적용한다. [카메라 이벤트](../../Source/MW/Gameplay/Items/MWItemComponentVisual.cpp) · [카메라 추적](../../Source/MW/Gameplay/Vehicle/MWVehicleSpringArmComponent.cpp)
- 사용 승인과 실제 넉백 적용 이후에 해당 차주의 카메라에 각각 신호를 보낸다. 기존 스프링암이 잠깐 추적을 멈추며, 게임 월드 시간과 서버 차량 물리는 정상적으로 진행된다. [사용 승인](../../Source/MW/Gameplay/Items/MWItemComponent.cpp) · [피격 처리](../../Source/MW/Gameplay/Vehicle/MWVehiclePawnNetwork.cpp)

## 측정 조건

3인 리슨 서버 PIE에서 `L_Dev_Drive_ItemPickup`의 실제 상자를 획득하고, 조종하는 창에서 `IA_UseItem` 입력을 보냈다. 망치는 범위 안의 원격 차량을, 지뢰는 활성화된 감지 범위에 들어간 차량을 실제로 피격시켰다. 세 창에서 Niagara 인스턴스 수를 따로 세고, 각 창의 최종 카메라 각도와 차량 카메라 컴포넌트의 기본 각도 사이 차이를 기록했다. 폭은 각 효과의 월드 Y축 바운드 최댓값이며 원근에 따른 화면 픽셀 폭과는 다른 값이다.

| 효과 | 기준 → 수정본 폭 |
| --- | ---: |
| 부스터 분사 | 36.5 → 52.1cm |
| 커지기 | 145.2 → 109.1cm |
| 박격포 포구 | 156.4 → 77.3cm |
| 박격포 비행 | 99.9 → 58.5cm |
| 박격포 착탄 | 594.0 → 600.0cm |
| 지뢰 폭발 | 473.0 → 150.0cm |
| 망치 타격 | 352.0 → 186.5cm |

다섯 아이템 시도에서 획득과 각 사용 효과를 서버·두 클라이언트에 각각 한 번씩 확인했다. 망치의 최대 회전 변화는 사용자의 Client 1에서 0.4320°, 맞은 Client 2에서 0.7878°, 서버 관전 창에서 0°였다. 차량 위치가 연속 두 표본 사이에 1cm 이상 이동하고 카메라 추적점이 0.05cm 안에 머문 표본은 부스터 사용에서 1개, 지뢰 피격에서 2개, 원격 차주의 망치 피격에서 1개였다. 박격포는 발사·비행·착탄까지 확인했고 피격 카메라 표본은 망치와 지뢰에서 얻었다.

최종 에디터 빌드와 `MW.Items.MountedPresentationCatalog`, `MW.Items.PickupAndUse`, `MW.Vehicle.ItemHitControl` 자동화 3개가 성공했다.

## UVCS 인계 상태

기본 Niagara 연결은 UVCS `cs:97`에 있다. 이번 크기·카메라 검증본은 `DA_Item_Booster`, `DA_Item_GrowPotion`, `DA_Item_Hammer`, `DA_Item_MineLayer`, `DA_Item_MortarLauncher`, `BP_MWItemFeedbackShake` 총 6개다. 체크인 시 UVCS가 작업 기준 `cs:97`과 서버 `cs:98`의 동기화를 요구했다. `cs:98` 변경 경로는 교통 작업도 남아 있는 `DA_TrackRuntime.uasset`이다. 해당 카탈로그의 로컬본과 팀원 서버본을 보존하기 위해 이번 파일 6개의 게시를 보류했다. [교통 카탈로그 인계 기록](../../Saved/TrafficPortalReview/uvcs-handoff/TRAFFIC_CS96_HANDOFF.md)

- [기준 효과 바운드](../../Saved/ItemNiagara/effect-bounds-before-feedback.json) · [수정본 효과 바운드](../../Saved/ItemNiagara/feedback-effect-bounds.json)
- [수정본 3인 결과](../../Saved/ItemNiagara/feedback-pie-results.json) · [최종 PIE 로그](../../Saved/ItemNiagara/feedback-hold-pie.log) · [최종 빌드](../../Saved/ItemNiagara/feedback-hold-build.log) · [자동화](../../Saved/ItemNiagara/feedback-hold-automation.log)
- [서버 창](../../Saved/ItemNiagara/feedback-p1.png) · [Client 1](../../Saved/ItemNiagara/feedback-p2.png) · [Client 2](../../Saved/ItemNiagara/feedback-p3.png)
