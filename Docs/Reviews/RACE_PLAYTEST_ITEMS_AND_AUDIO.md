# 경기 아이템·완주 UI·오디오 통합 검증

기준은 Git `main`의 `c45a8d7`과 UVCS `/main`의 cs:115다. 수정 브랜치는 `fix/race-playtest`다. Win64 Development Editor 최종 빌드가 성공했다.

## 기능과 편집 위치

| 기능 | 반영한 내용 | 편집 위치 |
|---|---|---|
| 박격포·망치·지뢰 | 직전 저장본에서 박격포 착탄 반경을 450→1,350cm로 늘렸다. 착탄 Niagara는 서버 판정 지름 900→2,700cm를 따라 세 축이 3배가 된다. 망치는 수평 반경을 330→990cm로 늘리고 타격 중심을 차체 앞면에서 330cm에 고정했다. 수직 반높이는 70cm이며, 머리 메시 폭에 적용하는 타격 효과 배율은 14.4→43.2다. 지뢰는 감지 반경 75cm에서 폭발 효과 배율만 1→3으로 바꿨다. | `DA_Item_MortarLauncher`, `DA_Item_Hammer`, `DA_Item_MineLayer`, `FMWItemAreaHitData.CenterOffsetFromFront`, `MWItemBallisticProjectile.cpp`, `MWItemComponentHammer.cpp`, `MWPlacedMine.cpp` |
| 아이템 연출 | `feature/item-niagara`의 `ed3d5fa`와 `fix/item-vfx-integration`의 `dc5dbaa`를 현재 장착·교통 충격 처리와 대조해 이식했다. 사용 시 5종에 셰이크 강도 2.0과 카메라 추적 정지 33.3ms, 피격 시 박격포·지뢰·망치의 차주에게 강도 2.8과 66.7ms를 적용한다. 차량 물리와 서버 시간은 계속 흐른다. 부스터, 대형화, 망치, 박격포, 지뢰의 기존 음향도 보존했다. | `FMWItemPresentationData`, `MWItemComponentVisual.cpp`, `MWVehicleSpringArmComponent.cpp`, 해당 아이템 정의 5개 |
| 아이템 상자·장착 | 상자 중앙과 외곽에서 설치된 트랙의 주행면·경사와 윗공간을 확인한다. 위층 도로와 실제로 간섭하는 상자는 제외한다. 사용 중 새 상자를 먹으면 이전 장착물의 사용이 끝난 뒤 다음 모델을 표시한다. | `MWCoursePickupComponent.cpp`, `MWMountedItemPresentation.cpp`, `MWItemComponent.cpp` |
| 가속 패드·후진 | 기존 패드 강도를 전진 가속과 제한속도에 반영해 전속 입력 중에도 작동한다. 패드 구름은 2×2 아틀라스를 사용한다. 가드레일에서 멀어지는 후진과 근접 탈출도 복구했다. | `MWVehicleMovementComponent.cpp`, `FXS_MW_Speed_Boost_d1206123` |
| 마감·최종 순위 | `6759350`의 출발 대기·완주 마감 마름모를 복구했다. 두 HUD WBP의 해시는 기존 cs:105 인계와 일치한다. 시상 차량 꼬리는 짧게 좁아져 정착 시 알파가 0이 된다. 최종 순위 정착 후 참가자는 ‘방 나가기’, 호스트는 ‘방 종료’ 버튼으로 기존 세션 정리 동작을 실행한다. | `MWGameplayHUDSubsystem.cpp`, `MWRaceHUDWidget.cpp`, `MWMatchResultsWidget.cpp`, `WBP_MatchResults.WinnerVehicleShot` |
| 음악·배기음 | 제공받은 전곡 여섯 곡을 순차 재생한다. 주행 BGM 게인은 0.26, 운전자 배기음 게인은 0.32~0.85다. 엔진 피치는 정차 0.82, 전속 2.00이며 기존 전속 1.70보다 2.81반음 높다. 관전·다른 차량은 기존 공간 감쇠를 사용한다. | `DefaultGame.ini`의 `MWUCMWorldMusic`·`MWVehicleEngineAudioSettings`, `MWVehicleEngineAudio.cpp` |

## 재현과 측정

UE 5.8 자동화에서 `MW.Items`, `MW.Vehicle.TrackBoostAtFullThrottle`, `MW.Vehicle.SeparatingWallContact`, `MW.Vehicle.NearContactEscape`, `MW.Vehicle.ItemHitControl`, `MW.Gameplay.RoundLoop.FinishDeadline`, `MW.UI.RaceHUD.StateLifetime`를 함께 실행했다. 9건 성공, 실패·미실행 0건이다. `MW.Items.CoursePickupSupportedFloor`는 위층 도로와 아래 도로를 각각 검사하고, 상자와 겹치는 낮은 구조물과 노면 가장자리를 거절하는지 검사한다. `MW.Items.PickupAndUse`는 발사 후 착탄 범위로 들어온 차량의 충격과 조작 제한도 검사한다.

3인 리슨 서버 PIE의 아이템 테스트 맵에서 실제 입력으로 상자를 획득하고 박격포를 두 번 발사했다. 두 발 모두 세 창에서 발사·비행·착탄 Niagara가 각각 한 번씩 생성됐다. 같은 시스템의 착탄 바운드가 세 축 모두 900→2,700cm로 늘었다. 두 번째 발은 착탄점 주변에 시험 차량을 두고 쐈다. 반경 안의 원격 차주는 수평 속도 1,192.6cm/s, 카메라 각변화 1.2904°, 추적 정지 2표본을 기록했다. 범위 밖의 호스트는 속도와 카메라 변화가 모두 0이었다.

지뢰와 망치도 세 창에서 각각 한 번씩 발동했고 같은 효과 스케일을 기록했다. 지뢰 폭발의 바운드는 세 축 각각 450cm, 망치 타격은 6,971.4cm였다. 이 수치는 Niagara 바운드이며 개별 입자의 화면 외곽과는 차이가 있다. 망치는 차체 앞면 기준 타격 중심을 유지하면서 반경을 넓히므로 차체 옆이나 뒤까지 타격 원이 닿을 수 있다.

### 스프라이트 실측과 슬롯 복구

UE 5.8의 Niagara 스프라이트 렌더러는 컴포넌트의 로컬 트랜스폼을 입자 위치에 적용하고, 사각형의 크기는 `Particles.SpriteSize`에서 읽는다. 앞선 측정은 컴포넌트 바운드여서 입자 자체의 확대를 검증하지 못했다. 기존 Niagara 시스템 3개에서 `Initialize Particle`의 스프라이트 크기만 수정했다. 저장 전후 같은 시간 표본에서 Sim Cache가 실제로 내보낸 총 22개 레이어의 가로·세로가 각각 3배였다.

| 시스템 | 레이어 수 | 섬광 가로·세로 | 충격파 링 가로·세로 |
|---|---:|---:|---:|
| `FXS_MW_MortarBlast` | 9 | 125 → 375cm | 270 → 810cm |
| `FXS_MW_HammerStrike` | 6 | 54 → 162cm | 160 → 480cm |
| `FXS_MW_MineBlast` | 7 | 104 → 312cm | 215 → 645cm |

셰이크와 히트스톱은 `feature/item-niagara`의 `ed3d5fa`와 `fix/item-vfx-integration`의 `dc5dbaa`에서 `afe4b1d`로 이미 이식했다. 장착 아이템 사용 5종과 박격포·망치·지뢰에 맞은 차주의 카메라에 연결된다. 히트스톱은 차주 카메라 추적의 짧은 정지다. 박격포와 망치 피격은 세 창에서 타격 효과를 관측했고 대상 차주에서 카메라 정지 표본을 확인했다.

흰 사각형은 빈 슬롯의 SVG가 UVCS 작업본에 없는 상황에서 유리 브러시가 그려지며 재현됐다. `cacae54`의 절대 경로 처리를 이식하고, 기존 `ItemSlotGlass.svg`를 보존본에서 원래 경로로 복구했다. `MWItemGlassWidget`은 WBP에서 지정한 재질, 읽을 수 있는 SVG, 반투명 기본 슬롯 순서로 선택한다. 슬롯 크기와 아이콘 호스트는 기존 `WBP_MatchPanels`가 소유한다. 설원 일반 경기에서 원격 차주가 코스의 박격포 상자를 주행 중 획득하고 복원한 유리판에 아이콘이 표시되는 것을 Cua Driver로 확인했다. [입자 실측](Evidence/RacePlaytest/niagara-sprite-size.json) · [개발맵의 수정 전 흰 슬롯](Evidence/RacePlaytest/item-slot-missing-before.png) · [SVG 누락 시 복구 화면](../../Saved/RacePlaytest20261202/item-slot-after-P2.png) · [일반 경기에서 복원한 슬롯과 박격포 아이콘](Evidence/RacePlaytest/item-slot-restored-with-mortar.png)

부스터 사용 중 지뢰를 획득한 호스트와 박격포 사용 중 부스터를 획득한 원격 차주 모두 교체까지 확인했다. 획득 후 각각 약 2.69초, 0.86초 동안 기존 장착물이 표시됐다. 세 창 모두 프레임당 장착물이 최대 한 개였고 다음 모델도 해당 차량의 실제 충돌 루트에 붙었다. 최초 시험은 과거 루트 이름을 기대해 실패했으며 재시험은 각 월드에서 실제 루트 객체를 조회했다. [장착물 교체 측정](../../Saved/RacePlaytest20261202/mount-handoff-verified.json)

### 일반 경기와 방 종료

`L_Title`에서 로컬 리슨 서버 3인으로 시작했다. 경기 단계는 제품 코드로 전환하고 차량 선택, 트랙 배치 요청, 체크포인트·결승선 접촉은 시험 스크립트로 재현했다. 첫 완주 직후 세 창 모두 같은 10초 마감 표지판을 표시했고 서버 타이머가 끝나자 집계로 이동했다. 일곱 라운드 뒤 세 창의 최종 순위와 점수가 4,200·3,000·2,400점으로 일치했다. Cua Driver로 원격 창에서 ‘방 나가기’를 눌러 그 창만 타이틀로 돌아오는 것을 확인했다. 이어 호스트의 ‘방 종료’를 눌러 호스트와 남은 창도 타이틀로 돌아왔다.

세 경기 월드에서 Racing 진입 직후 `SW_Race_SpaceBoy` 재생이 시작됐고 차주 3명의 `SW_MW_EngineExhaustDrive` 루프가 재생됐다. 이 경기에서 기록한 최고 차량 속도는 약 74.1km/h였으며 엔진 피치는 최고 약 1.34까지 올랐다. 전속 피치 2.00은 설정과 오디오 표본에서 확인했다. 이번 경기에서 플레이리스트 둘째 곡으로 넘어갈 때까지 주행하지는 않았다.

[경기 전환과 오디오 로그](../../Saved/RacePlaytest20261202/normal-race-events.jsonl) · [호스트 최종 순위](../../Saved/RacePlaytest20261202/x3-standings-Host-1.png) · [원격 1 최종 순위](../../Saved/RacePlaytest20261202/x3-standings-P2-1.png) · [원격 2 최종 순위](../../Saved/RacePlaytest20261202/x3-standings-P3-1.png)

### 주행맵 테스트 벽

`/Game/Levels/L_Dev_Drive`에서 중심 높이 120cm, 길이 100m인 기본 큐브 벽 `Cube`, `Cube2`, `Cube3`, `Cube4` 네 개를 제거했다. 각 액터의 충돌도 함께 사라진다. 저장 전후 다른 정적 메시 액터 목록을 대조했다. 변경본을 읽은 새 3인 PIE에서는 세 창 모두 이 네 액터가 없는 경기 월드에서 Racing에 진입했고 차량이 실제 출발선 높이인 Z 6,049~6,094cm에 있었다. [제거한 액터와 치수](../../Saved/RacePlaytest20261202/drive-arena-removed.json) · [세 창의 주행 좌표와 벽 조회](Evidence/RacePlaytest/racing-without-test-walls.json)

음악 여섯 곡은 각각 스테레오 48kHz, −16 LUFS이며 총 26분 15.968초다. 엔진은 2초 모노 반복음이다. 최종 피치로 합성한 여섯 곡의 고부하 표본에서 엔진이 음악보다 7.3~8.5 LU 컸고 혼합 최대치는 −8.3 dBTP였다. 이 수치는 3인 게임 출력 녹음과 구별한다.

## 에셋 인계

UVCS cs:116을 받은 직후 작업본 19개의 SHA-256이 동기화 전과 일치했다. 실제 변경이 있는 18개는 cs:117~122에 기능별로 체크인했다. 슬롯 SVG는 이미 cs:57 서버 원본과 동일한 바이트였다. 팀원은 UVCS `/main`의 cs:122 이상을 받으면 두 팀원 파일과 19개 인계 파일을 모두 받을 수 있다. [경로별 리비전과 서버 SHA-256](Evidence/RacePlaytest/uvcs-cs122-sha256.json)

| 변경 세트 | 파일 |
|---|---|
| cs:116 | 팀원 변경 `BP_Track_WoodFinish`, `DA_TrackRuntime` |
| cs:117 | 아이템 정의 5개와 망치·지뢰·박격포 Niagara 3개 |
| cs:118 | `WBP_MatchResults` |
| cs:119 | `L_Dev_Drive` |
| cs:120 | 가속 패드 Niagara |
| cs:121 | 차량 배기음 SoundWave |
| cs:122 | 주행 음악 SoundWave 6개 |
| cs:57 | 기존 `ItemSlotGlass.svg` |

서버 리비전을 별도 위치에 받아 작업본 19개 및 팀원 변경 2개의 SHA-256이 각각 작업공간 파일과 일치하는 것을 확인했다. 로컬 재현 시 저장소 루트에서 아래 명령으로 파일 경로별 해시를 대조할 수 있다.

```powershell
$assets = Get-Content Docs/Reviews/Evidence/RacePlaytest/uvcs-cs122-sha256.json -Raw | ConvertFrom-Json
$differences = foreach ($asset in $assets) {
    if (!(Test-Path -LiteralPath $asset.path -PathType Leaf) -or
        (Get-FileHash -LiteralPath $asset.path -Algorithm SHA256).Hash -ne $asset.sha256) {
        $asset.path
    }
}
if ($differences) { throw "SHA-256 불일치: $($differences -join ', ')" }
"일치한 파일: $($assets.Count)"
```

새 엔진음의 루프와 PlayWhenSilent, 음악의 유한 재생과 원본 파일 MD5는 임포트 직후 확인했다. 초기 로컬 측정 기록은 아래와 같다.

| 에셋 | SHA-256 |
|---|---|
| `DA_Item_Hammer.uasset` | `a8c5efc1099c0b1e6734ce5df9afa2983c68f93206800d855fe1dae2baccf1c1` |
| `DA_Item_MineLayer.uasset` | `bd5cb56b18afaca207e2eb03ad2aedf29e7133492e692ec7bd5cad62e363a319` |
| `DA_Item_MortarLauncher.uasset` | `7de50a3376dabe44b7f60dfade5b04da16536ac714446704d601f4b8192e59a7` |
| `FXS_MW_HammerStrike.uasset` | `54de088a2fd576cc3c4f35eb1a081ebea793f7dd6e8e7de1ee4d87e3ffb77c3a` |
| `FXS_MW_MineBlast.uasset` | `7d48b81066b9a3389ec5aa3801d210721ced86da1f941d9dcccfb7c7396aff37` |
| `FXS_MW_MortarBlast.uasset` | `9aab9df2349df7671830163e259e46fd18d8c0b1b1cef42bb55c11c4e8b33bd3` |
| `L_Dev_Drive.umap` | `1bb5abac5ccc39c3403870a24c486d9c0e98f2af31cbe9295966def1a06d6278` |
| `ItemSlotGlass.svg` | `38e78e7b97cd9d5bd60900dd44dc87610705e26fd6abf0b8e4b4ca5881ae6726` |

로컬 원시 기록은 `Saved/RacePlaytest20261202`에 있다. 3배 조정 후 Win64 Development Editor 빌드는 `TripledBuild.log`에서 47.89초 만에 성공했다. 초기 에셋 작성 기록은 `AssetEdits.log`, 세 아이템의 저장 로그는 `ImpactX3.log`다. `impact-x3-before.json`, `impact-x3-apply.json`, `impact-x3-after.json`에 조정 전 값, 저장한 에셋 3개, 저장 후 읽은 값이 각각 남아 있다. 최신 자동화 상세는 `x3-automation/index.json`, PIE 피격과 바운드는 `x3-mortar-results.json`, `x3-mine-hammer-results.json`, `x3-observed-scales.json`에서 확인할 수 있다. 음원 해시와 길이는 `audio-verified.json`에 있다.

슬롯 복구 후 Editor 빌드는 `SpriteBuild.log`에서 성공했다. 같은 9건을 최종 코드에서 재실행해 모두 통과했다. 자세한 결과는 `final-item-wall-automation/index.json`이다. 후속 3인 PIE의 로그는 `FinalItemWallPIE.log`, 원격 차주의 실제 상자 획득은 `restored-slot-run/events.jsonl`에 있다. 새 시스템으로 다시 실행한 박격포·망치·지뢰의 세 월드 기록은 `final-mortar-network.json`과 `final-hammer-mine-network.json`이다.
