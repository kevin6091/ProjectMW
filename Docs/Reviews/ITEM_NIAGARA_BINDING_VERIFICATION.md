# 아이템 Niagara 연동 검증 및 에셋 인계

2026-12-01 · `feature/item-niagara` · 기준 `origin/main` `9005afa` · UE 5.8

## 편집 위치와 발동 기준

| 기능 | 편집값 소유 위치 | 실제 재생 시점 |
| --- | --- | --- |
| 부스터 | `DA_Item_Booster.Presentation.UseEffect` → `FXS_MW_BoosterPlume` | 복제된 부스터 발사 상태가 시작될 때 기존 노즐에 붙인다. 사용 종료·차량 정리에서 기존 정리 경로로 제거한다. |
| 커지기 | `DA_Item_GrowPotion.Presentation.UseEffect` → `FXS_MW_MushroomGrowth` | 서버가 사용을 승인하고 장착 외형의 사용 시퀀스가 시작될 때 재생한다. |
| 망치 | `DA_Item_Hammer.Presentation.ImpactEffect` → `FXS_MW_HammerStrike` | 기존 타격 시각과 망치 머리 위치에서 소리와 함께 재생한다. |
| 박격포 | `DA_Item_MortarLauncher.Presentation`의 `UseEffect`, `FlightEffect`, `ImpactEffect` → `FXS_MW_MortarLaunch`, `FXS_MW_MortarTrail`, `FXS_MW_MortarBlast` | 기존 포구 위치, 복제 발사체, 서버가 확인한 착탄 위치에서 각각 재생한다. |
| 지뢰 | `DefaultGame.ini`의 `MWPlacedMine.ExplosionEffect` → `FXS_MW_MineBlast` | 기존 서버 기폭 이벤트를 받으면 설치 위치에서 재생한다. |
| 획득 상자 | `DefaultGame.ini`의 `MWCoursePickupSettings.CollectEffect` → `FXS_MW_PickupCollect` | 기존 소비 상태가 전환되면 현재 뚜껑 윗면에서 재생한다. |

부스터·장착 아이템·박격포·상자에서 기존 이벤트에 연결했다. 아이템 사용 승인, 피해 범위, 제어 제한과 커지기 판정은 기존 경로에서 처리된다. 기본 아이템 풀에 들어 있는 다섯 종류가 적용 범위다.

## 실행 결과

- `MWEditor Win64 Development` 빌드 성공. `MW.Items.MountedPresentationCatalog`, `MW.Items.PickupAndUse` 2개 통과.
- Cua Driver로 `L_Dev_Drive_ItemPickup` 리슨 서버와 두 클라이언트를 열었다. 테스트 차량을 상자의 실제 겹침 범위로 옮겨 아이템을 획득하고 해당 차주에게 `IA_UseItem`을 입력했다. 호스트가 부스터·지뢰, Client 1이 커지기·망치, Client 2가 박격포를 사용했다. 지뢰는 다른 차량을 감지 범위에 넣어 기폭했다.
- 일반 픽업 효과는 다섯 획득마다 각 창에 한 번씩 생성됐다. 부스터·커지기·망치·지뢰는 각각 3개 창에서 1회, 박격포의 발사·궤적·착탄도 각각 3개 창에서 1회 생성됐다. 테스트는 인스턴스 생성과 중복 여부를 확인했다. 무기 대비 표시 크기, 카메라 셰이크와 히트스톱은 후속 조정 항목이다.

## UVCS

`cs:97`에 아이템 정의 4개와 신규로 열리는 Niagara 7개, 직접·간접 의존 머티리얼 8개를 함께 체크인했다. 효과 `FXS_MW_BoosterPlume`과 머티리얼 `M_MW_ItemFX_Chip`, `M_MW_ItemFX_Jet`는 `cs:96`에 있던 동일한 서버본을 사용한다. 팀원이 받을 에셋 기준은 `cs:97`이다.

- [아이템 정의와 의존 에셋 경로](../../Saved/ItemNiagara/bindings.json) · [cs:97 서버 SHA-256](../../Saved/ItemNiagara/cs97-server-sha256.json)
- [3인 PIE 시도별 결과](../../Saved/ItemNiagara/pie-results.json) · [실행 로그](../../Saved/ItemNiagara/pie.log) · [자동화 로그](../../Saved/ItemNiagara/automation.log)
- [서버 창](../../Saved/ItemNiagara/p1.png) · [Client 1](../../Saved/ItemNiagara/p2.png) · [Client 2](../../Saved/ItemNiagara/p3.png)
