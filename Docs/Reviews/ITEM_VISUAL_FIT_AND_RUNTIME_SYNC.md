# 아이템 장착 크기·효과 위치와 UVCS 인계

2026-12-01 · `feature/item-niagara` · 비교 기준 `ed3d5fa` · UE 5.8

## 편집 및 실행 경로

- 각 `DA_Item_*`의 `Presentation`에서 사용·비행·충격별 `Relative` 이동, 회전, 크기를 편집한다. 효과의 최종 배율은 기존 기준 폭 대비 실제 폭에 이 배율을 곱한다. 기준점에 큰 메시 임포트 배율이 포함돼도 이를 효과에 한 번 더 곱하지 않는다. [아이템 정의](../../Source/MW/Data/MWItemDefinitionData.h)
- 부스터 본체는 차량 충돌체 폭과 `BoosterMountWidthRatio`를 사용한다. 기존 장착 위치를 기준으로 본체 바닥 높이와 좌우 중심을 맞춘다. 펼쳐지는 조립체의 크기를 조절하므로 접힌 외형은 충돌체보다 더 좁다. 배기 기준점은 실제 노즐이며 Niagara의 로컬 -X가 차량 후방을 향하도록 정렬한다. [부스터 장착·배기](../../Source/MW/Gameplay/Items/MWItemComponentVisual.cpp)
- 첫 검증에서 관측한 원격 차주의 박격포 섬광은 서버와 약 9.3m 차이가 났다. 기존 장착 표시의 복제 데이터에 실제 발사 성공 좌표·방향을 넣었다. 비행 효과는 탄의 비행 방향을 기준으로 메시 뒤쪽 단면에서 시작한다. [실제 발사](../../Source/MW/Gameplay/Items/MWItemComponentBallistic.cpp) · [장착 표시 복제](../../Source/MW/Gameplay/Items/MWItemComponentMounted.cpp) · [비행 및 착탄](../../Source/MW/Gameplay/Items/MWItemBallisticProjectile.cpp)
- 커지기 효과는 실제 물약 모델의 상단 중앙에서 시작한다. 망치가 노면에 닿으면 지뢰 배치의 주행면 탐색을 재사용한다. 지뢰 폭발은 서버의 실제 폭발 위치를 기준으로 한다. 박격포와 망치의 Niagara에는 노면과 같은 높이에서 시작하던 평면 흔적이 있다. 박격포는 기존 착탄 RPC로 서버 충돌면 법선도 전송한다. 두 효과의 `ImpactPlacement.Relative.Translation.Z`에서 충돌면 기준으로 6cm 간격을 준다. [장착 효과](../../Source/MW/Gameplay/Items/MWMountedItemPresentation.cpp) · [착탄](../../Source/MW/Gameplay/Items/MWItemBallisticProjectile.cpp) · [지뢰 폭발](../../Source/MW/Gameplay/Items/MWPlacedMine.cpp)
- 대형화 카메라의 `BodyScaleFramingWeight`는 기존 차량 스프링암과 프로젝트 설정에서 편집한다. 기본 추적 위치와 팔 길이에 차체 크기 증가분의 45%를 적용하며, 차체 크기의 기존 확대·복원 보간과 함께 변한다. 기본 크기에서 기존 카메라 거리로 돌아온다. [프로젝트 설정](../../Config/DefaultGame.ini) · [스프링암](../../Source/MW/Gameplay/Vehicle/MWVehicleSpringArmComponent.cpp)

## 팀원 Runtime 비교

- UVCS `cs:98`의 서버 변경은 `Content/Gameplay/Tracks/Data/DA_TrackRuntime.uasset` 하나다. 동기화 후 로컬 해시 `1E0172BE8A37E415657004881919E1A953CC0B76E7A660F0AD24BD4667229226`가 서버 원본과 일치했다.
- 동기화 전 로컬 파일의 SHA256 `D6541E68B65DEE7BFBE2A6ADE9EB40BC7EA38112C94DCF1FCE1921886BEABEAD`와 복원본의 해시가 일치한다. 로컬과 서버가 공통 트랙 114개를 가지며, 비교한 필드에서 교통 트랙 12개의 모델 참조, 열차 트랙 2개의 레일 좌표·열차 부품 변환, DropBlock 1개의 충돌·모션이 달랐다. 팀원본은 `BP_UCMTraffic_*`, 로컬본은 `BP_TrackTraffic_*` 모델 4종을 참조했다. 교통 차선 필드는 모두 일치했다. DropBlock 비교는 현재 아이템 브랜치로 역직렬화하여 얻은 필드 수치이며 이 문서의 PIE는 교통·열차 주행 검증을 포함하지 않는다.
- UVCS 동기화가 로컬 pending을 임시 선반 `sh:17`에 보존한 뒤 다시 적용했다. 동기화 직후 기존 파일 31개의 SHA256이 모두 같았다. 결과판 행 위젯은 서버본과도 같은 바이트였고 UVCS가 이 경로를 깨끗한 상태로 정리했다. 팀원의 Runtime을 작업 기준으로 사용하고, 교통 브랜치 카탈로그 재적용에 필요한 로컬 복원본을 따로 남겼다. [Runtime 필드 대조](../../Saved/ItemNiagara/runtime-cs98-field-diff.json) · [동기화 전 해시](../../Saved/ItemNiagara/uvcs-pending-before-sync.json) · [Runtime 복원본](../../Saved/TrafficPortalReview/uvcs-handoff/DA_TrackRuntime-D6541E68B65DEE7BFBE2A6ADE9EB40BC7EA38112C94DCF1FCE1921886BEABEAD.uasset)

## 사용·피격 검증

Cua Driver로 `L_Dev_Drive_ItemPickup`에서 리슨 서버와 두 클라이언트를 구동했다. 개발맵의 실제 상자 겹침과 `IA_UseItem` 입력을 사용했다. 부스터·지뢰는 서버, 커지기·망치는 Client 1, 박격포는 Client 2가 사용했다. 서버와 두 클라이언트에서 획득, 사용, 해당하는 발사·비행·착탄/폭발 Niagara가 각 1회였다. 이 테스트 맵의 기본 차량 모델은 InvisiblePilot이다.

| 화면 항목 | `ed3d5fa` | `cs:99` 조정본 PIE |
| --- | ---: | ---: |
| 접힌 부스터 본체 폭 | 16.1cm | 59.8cm |
| 부스터 분사 | 52.1cm | 202.8cm |
| 커지기 연출 | 109.1cm | 158.2cm |
| 박격포 포구 / 비행 | 77.3 / 58.5cm | 202.0 / 90.7cm |
| 박격포 착탄 | 600.0cm | 1110.0cm |
| 지뢰 폭발 | 150.0cm | 397.5cm |
| 망치 타격 | 186.5cm | 483.9cm |

표의 효과 폭은 서버 창에서 관측한 최대 월드 횡축 바운드다. 망치 타격의 폭은 측정한 시퀀스 자세에도 영향을 받는다. 같은 맵에서 다른 장착 모델의 폭은 박격포 94.4cm, 물약 109.1cm, 지뢰 발사 장치 138.1cm, 망치 156.0cm다. 부스터 배기 시작점은 세 창에서 각 노즐과 0.0cm 차이였다. 박격포 포구 섬광의 서버와 클라이언트 좌표 차이는 최대 0.045cm였다. 망치와 박격포의 착탄 표시 시작점은 평지에서 각각 노면 위 6.0cm였다.

최종 빌드에서 착탄을 한 번 더 재현하고 세 창을 서로 다른 저각으로 배치해 확인했다. 약 0.5초 간격의 표본에서 섬광 뒤 노면 흔적이 유지됐다가 수명에 맞춰 사라졌다. 이 표본으로 프레임보다 짧은 깜빡임이나 요철·경사에서의 모든 상황까지 판정할 수는 없다. [착탄 직후](../../Saved/ItemNiagara/sizing-mortar-focus-02-client-2.png) · [서버 저각](../../Saved/ItemNiagara/sizing-mortar-focus-06-server-0.png) · [Client 1 저각](../../Saved/ItemNiagara/sizing-mortar-focus-06-client-1.png) · [Client 2 저각](../../Saved/ItemNiagara/sizing-mortar-focus-06-client-2.png)

대형화 전후 Client 1의 차체 충돌체는 65→195cm로 커졌다. 기존 카메라에서는 카메라 거리 781.60→2331.75cm, 뷰포트 투영 폭 34.19→34.44px였다. 새 카메라에서는 거리 781.52→1510.84cm, 투영 폭 34.19→54.37px였다. 효과가 끝나면 65cm, 777.28cm, 34.43px로 돌아왔다. [대형화 전](../../Saved/ItemNiagara/sizing-verified-growth-before-client-1.png) · [대형화 중](../../Saved/ItemNiagara/sizing-verified-impact-start-client-1.png) · [전체 좌표·크기 측정](../../Saved/ItemNiagara/sizing-metrics-summary.json)

`MWEditor Win64 Development` 빌드가 성공했다. 시퀀서 `GetBindings()` 경고 C4996이 남아 있다. `MW.Items.MountedPresentationCatalog`, `MW.Items.PickupAndUse`, `MW.Vehicle.ItemHitControl` 자동화 3개가 성공했다. MachineGun·Shotgun·StickyBlobLauncher·TeslaCoil은 이 브랜치가 실제 지급 가능한 아이템으로 연결한 5종과 별개다. [Editor 빌드](../../Saved/ItemNiagara/item-sizing-build.log) · [3인 PIE 로그](../../Saved/ItemNiagara/sizing-impact-and-growth-pie.log) · [자동화 로그](../../Saved/ItemNiagara/sizing-impact-and-growth-automation.log)

## UVCS 인계

`cs:99` «아이템 장착 크기와 효과 부착점 및 착탄 연출 조정»의 서버 원본 6개를 다시 내려받아 로컬 게시 후보와 비교했다. 팀원 Runtime은 `cs:98` 원본이며 `cs:99`에 포함되지 않았다. 두 변경 세트를 순서대로 받으면 최신 Runtime과 아이템 에셋을 얻는다.

| 에셋 | 서버 SHA256 |
| --- | --- |
| `DA_Item_Booster` | `7139409C433E4D2A6052AFBC0E56566C2BDA84CF730000FD3D1C7C4264513577` |
| `DA_Item_GrowPotion` | `285A03583954B4CEA39F60839D4EC6F25BDE8C7AA21102E4828EFC0F2A9A28CB` |
| `DA_Item_Hammer` | `05B1B7F0294757D70E25346D6A41465A70421A94D8137056C2DAD70BD7CB5C7A` |
| `DA_Item_MineLayer` | `1BA3F1730B6B8E4E4544CEDB70C4F86470AE7BA82304D673F8A59CF385FC1FB6` |
| `DA_Item_MortarLauncher` | `8FE834BAB3A82C950993CC6A65DEA34910CBCE7322A44C46E087682DB08896C4` |
| `BP_MWItemFeedbackShake` | `D9697105C79214828B7AF0CCC66556C898A98507C4663C2F51F6A4EBFA88B3AA` |

## 실제 경기의 아이템 슬롯

개발맵과 실제 경기 HUD 모두 `WBP_MatchPanels`의 유리 부품에서 동일한 `ItemSlotGlass.svg`를 읽는다. 로컬 파일이 빠진 에디터에서 실제 경기까지 진입했을 때 흰 사각형 위에 아이콘이 표시됐다. UVCS `cs:99`에서 받은 SVG는 기존 `cs:57` 원본과 SHA256 `38E78E7B97CD9D5BD60900DD44DC87610705E26FD6ABF0B8E4B4CA5881AE6726`가 같다. 디스크에 해당 파일을 복원하고 에디터를 새로 열었다. 기존 UVCS의 폴더 삭제 pending 표시는 별개로 남아 있다. [공통 유리 부품](../../Source/MW/UI/Gameplay/MWItemGlassWidget.cpp) · [누락 상태 화면](../../Saved/ItemNiagara/gameplay-hud/empty-server.png)

새 프로세스에서 `L_Title`로 시작해 차량 선택과 세 명의 트랙 배치를 마치고 설원 `L_Dev_Drive`의 실제 Racing 단계에 들어갔다. 세 창에서 유리 슬롯 판을 확인했다. 실제 주행으로 세 명 모두 상자를 획득했고, 서버 창은 망치, Client 1은 지뢰, Client 2는 부스터 아이콘을 표시했다. HUD 코드와 WBP는 이번 커밋 범위 밖이다. [획득 전 서버](../../Saved/ItemNiagara/gameplay-hud-fresh/before-pickup-server-0.png) · [획득 후 서버](../../Saved/ItemNiagara/gameplay-hud-fresh/after-pickup-server-0.png) · [획득 후 Client 1](../../Saved/ItemNiagara/gameplay-hud-fresh/after-pickup-client-1.png) · [획득 후 Client 2](../../Saved/ItemNiagara/gameplay-hud-fresh/after-pickup-client-2.png) · [주행·획득 로그](../../Saved/ItemNiagara/gameplay-hud-fresh/events.jsonl)

## 최종 피드백 반영 · UVCS cs:100

부스터 본체는 `BoosterMountWidthRatio`를 0.92에서 0.78로 줄였다. 같은 테스트에서 접힌 본체의 횡축 바운드는 59.8→48.0cm였다. 기존 5종에서 사용하는 7개 Niagara의 균일 배율은 아래 값으로 적용했다. 앞 단계에서 부스터 분사는 축소한 본체와 별도로 배기 크기를 보정했고, 망치·지뢰·박격포 착탄은 일반 시점에서 더 크게 읽히도록 올렸다. 이후 사용자 요청에 맞춰 그 상태의 각 Niagara 배율을 2배로 적용했다.

| 효과 | 2배 적용 직전 → 최종 배율 |
| --- | ---: |
| 부스터 분사 | 1.24 → 2.48 |
| 커지기 | 1.45 → 2.90 |
| 망치 타격 | 4.80 → 9.60 |
| 지뢰 폭발 | 5.00 → 10.00 |
| 박격포 포구 | 1.67 → 3.34 |
| 박격포 비행 | 1.55 → 3.10 |
| 박격포 착탄 | 4.45 → 8.90 |

차주 카메라의 사용 셰이크 강도 1.0→2.0, 피격 셰이크 강도 1.4→2.8, 사용 정지 16.7→33.3ms, 피격 정지 33.3→66.7ms를 아이템 정의에 저장했다. 카메라 추적만 정지하고 서버 물리와 경기 시간은 계속 진행된다. 리슨 서버와 두 클라이언트에서 다섯 아이템을 다시 사용했다. 확대된 섬광과 충격파를 캡처하는 실행에서만 관찰 카메라와 착탄 직후 슬로모션을 사용했다. 그 실행의 카메라 각도 표본에는 카메라 이동이 포함된다. [Niagara 배율 기록](../../Saved/ItemNiagara/sizing-double-bindings.json) · [카메라 설정 기록](../../Saved/ItemNiagara/sizing-double-feedback-bindings.json) · [최종 3인 로그](../../Saved/ItemNiagara/sizing-double-pie.log) · [최종 자동화](../../Saved/ItemNiagara/sizing-double-automation.log) · [부스터 분사](../../Saved/ItemNiagara/sizing-double-boosterplume-a-server-0.png) · [박격포 충격파](../../Saved/ItemNiagara/sizing-double-mortarblast-b-server-0.png)

기본 차량 카메라와 정상 시간으로 별도 3인 PIE를 실행했다. 5종 모두 통과했고 원격 차주의 망치 피격에서 최대 1.2697° 회전 변화와 추적 유지 3개 표본을 관측했다. 지뢰 피격에서도 추적 유지 3개 표본을 확인했다. 각도 최댓값은 프레임 간격과 셰이크 패턴에 따라 변한다. 대형화의 최종 투영 폭은 다시 54.37px이었다. [정상 시간 검증](../../Saved/ItemNiagara/sizing-double-normal-pie-results.json)

최종 5개 에셋을 UVCS `cs:100` «아이템 효과와 카메라 피드백 배율 상향 및 부스터 크기 조정»으로 체크인했다. 서버 원본을 다시 받아 게시 후보 SHA256과 모두 일치하는 것을 확인했다. 팀이 `cs:100`까지 받으면 `cs:98` Runtime과 `cs:99` 카메라 셰이크 BP도 함께 받는다.

| 에셋 | 서버 SHA256 |
| --- | --- |
| `DA_Item_Booster` | `B5231B31381BAE07D50897F3AC92CBD79E05851DEF8E2626F98ABF3157700E6B` |
| `DA_Item_GrowPotion` | `3B71626428D2DD0E234AF37D40184E34FFCBCFF3792DCEFD9F0573A4DB760028` |
| `DA_Item_Hammer` | `B462077AFA255191667DFA923F2B53016FEF6FC8A508CF5AC32570522A72AFD8` |
| `DA_Item_MineLayer` | `158EE5DE492DB46D9F2D9EF3ACDC6AA23CF60B1DCF505874D244A8F6A0AC2AF2` |
| `DA_Item_MortarLauncher` | `17EFD518D584D6B326328E27642881E2955C8A495776CC64E312807FBFFC8C53` |
