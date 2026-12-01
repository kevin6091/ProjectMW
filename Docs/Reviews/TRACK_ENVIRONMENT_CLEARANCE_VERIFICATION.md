# 트랙 설치 중 환경 가림과 아이템 상자 조사

2026-11-30 · `fix/track-environment-clearance` · UE 5.8 Win64 · Client/Server 연동.

최신 main 위의 독립 검토 브랜치는 `fix/environment-track-clearance`다. 아래 설원 3인 PIE와 기존 시험 병합 수치는 최초 통합 계열의 검증 기록이다. 독립 이식에서는 현재 main의 배치 입력·지면 재판정과 환경 수명을 기준으로, 확정 대기 좌표와 장식 가림만 연결했다. 시상 전경의 가림 결합은 시상 검토 브랜치의 책임이다.

## 변경 위치

- `MWTrackPlacementViewComponent`와 `MWGameplayPlayerController`는 해당 세션의 화면 고스트와 설치 요청 자세를 제공한다. 확정 응답과 코스 목록의 복제 순서가 달라도 동일한 자세의 근접 가림을 이어간다. 거절 및 세션 교체는 기존 설치 상태를 따른다. [배치 뷰](../../Source/MW/Gameplay/Construction/MWTrackPlacementViewComponent.cpp) · [컨트롤러](../../Source/MW/Player/MWGameplayPlayerController.cpp)
- `MWTrackEnvironment.cpp`는 현재 확인 가능한 고스트와 시점의 사이를 미리보기 범위로, 서버가 확정한 `PlacedTracks`의 충돌 형상 바운드를 코스 가림 범위로 사용한다. 코스 리비전 변경, 재선택으로 인한 되돌림, 늦게 도착하는 트랙 액터를 기존 상태 갱신에서 처리한다. 근접 여유는 `TrackEnvironmentClearanceMargin`에 있으며 코스의 `LayoutScale`을 따른다. [환경 브리지](../../Plugins/MWEnvironmentGameplay/Source/MWEnvironmentGameplay/Private/MWTrackEnvironment.cpp) · [여유 거리·블렌딩 설정](../../Plugins/MWEnvironmentGameplay/Source/MWEnvironmentGameplay/Public/MWEnvironmentGameplay.h)
- 환경 생성기는 배치된 프리팹별로 메시 인스턴스 인덱스를 보관한다. 구성 부품 중 하나가 닿거나 가리면 뿌리 위치를 중심으로 같은 배치의 부품을 함께 0.18초에 축소한다. 고스트가 이동하거나 빠지면 현재 진행률에서 반대로 커진다. 코스 가림과 미리보기 가림은 개별 플래그로 관리하며, 두 조건이 모두 해제된 장식만 원래 변환을 회복한다. 렌더러 배치 변경은 바뀐 컴포넌트에만 적용한다. [인스턴스 그룹과 캐시](../../Plugins/MWEnvironmentRestore/Source/MWEnvironmentRestore/Private/MWEnvironmentRestore.cpp) · [가림 판정과 전환](../../Plugins/MWEnvironmentRestore/Source/MWEnvironmentRestore/Private/MWEnvironmentTrackClearance.cpp)

테마 생성기는 기존처럼 창마다 실행된다. 건설 서버가 승인한 트랙 클래스와 월드 자세가 공유 기준이다. 장식 메시의 회전된 바운드와 도로 형상별 바운드를 사용하며, 곡선 메시의 빈 공간에는 바운드 근사가 남는다. 바닥은 별개 렌더러로 관리한다. 지도와 테마 원본 에셋의 저장 상태는 유지했다.

## 설원 3인 PIE

Cua Driver로 리슨 호스트와 두 클라이언트의 배치·레이싱 화면을 캡처했다. 복합 장식 표본은 실제 환경 인스턴스로 생성했다. 재현 도구는 일정한 월드 포인터를 기존 배치 판정에 공급했고, 재선택은 실제 서버 경로를 호출했다. 재선택 후 첫 설치는 호스트 창에서 입력했고 나머지 두 조각은 검증 도구가 일반 배치 요청으로 확정했다. [세 창 캡처](../../Saved/TrackEnvironmentClearance/final/three-windows.jpg) · [PIE 로그](../../Saved/TrackEnvironmentClearance/final/pie.log) · [표본 전체 상태](../../Saved/TrackEnvironmentClearance/final/instance-states.csv)

| 상태 | 호스트·클라이언트 1·클라이언트 2 |
|---|---|
| 고스트 접근 | 2,630cm 떨어져 배치된 본체와 상단 조각의 진행률이 동시에 `1 → 0.637908 → 0.475788 → 0.330492 → 0`으로 내려갔다. 최종 메시 배율은 둘 다 0이었다. |
| 고스트 이동 | 이동 뒤 세 창에서 본체와 상단이 함께 원래 변환으로 돌아왔다. 첫 이동에서 각 창의 진행률이 `0.195785`, `0.406361`, `0.567511`, `0.754008`을 거쳐 1에 도착했다. |
| 재선택 취소 | 서버 로그에서 세션 `1 → 2`, 배치 조각 `2 → 1`, 코스 리비전 3을 확인했다. 복원이 끝난 뒤 세 창에서 네 표본 모두 진행률 1이었다. |
| 설치 확정 | 세 창에서 본체·상단의 가림 이유가 설치 확정으로 전환됐고 배율 0을 유지했다. 시점에 따라 시야 표본에는 아직 미리보기 가림이 남아 있었다. |
| 실제 경기 진입 | 세 참가자의 배치를 마친 뒤 코스 리비전 7, 조각 5개로 출발선에서 `Racing`에 진입했다. 본체와 상단은 숨은 채였고 시야 표본과 인접 표본은 세 창 모두 복원됐다. |

`0.18초`는 설정한 월드 시간이다. 로그는 중간 배율과 부품 간 동기화를 보여준다. 보간의 실제 렌더 프레임 간격은 따로 계측하지 않았다. 주변 나무와 눈 지형은 화면에 유지됐다. 인접 시험 표본 하나는 초기 시점에서 시야 볼륨에 들어가 일시적으로 함께 숨었지만 확정 코스에 포함되지 않았다. 검증용 장식 생성·포인터·설치 자동화는 제품 코드에서 제거했다.

검증 빌드와 도구 제거 후 최종 `MWEditor Win64 Development` 빌드가 성공했다. 최종 빌드 첫 시도는 검증 에디터의 DLL 잠금으로 링크가 실패했으며, 창 종료를 확인한 뒤 다시 빌드했다. [PIE용 빌드](../../Saved/TrackEnvironmentClearance/build-blend-pie.log) · [최종 빌드](../../Saved/TrackEnvironmentClearance/build-final.log)

## 아이템 상자 실물 비교

설원 일반 코스로 배치 완료 후 들어간 세 창에서 호스트 18개, 클라이언트 각각 14개를 관측한 시점의 액터를 기록했다. 한 시점의 스냅샷이라 개수와 고유 네트워크 액터 이름은 창 사이에 일치하지 않는다. 별도로 `L_Dev_Drive_ItemPickup`의 에디터 배치본 및 3인 PIE에서 개발용 상자 세 개씩을 읽었다. [코스 PIE 액터·부품 로그](../../Saved/TrackEnvironmentClearance/pickup-course.json) · [개발맵 PIE 액터·부품 로그](../../Saved/TrackEnvironmentClearance/pickup-dev-pie.json) · [개발맵 저장값](../../Saved/TrackEnvironmentClearance/pickup-dev-editor.json)

| 항목 | 개발맵에 배치된 상자 | 일반 경기에서 생성한 상자 |
|---|---|---|
| 액터 클래스와 크기 | `AMWPickupBox`, `(1,1,1)` | `AMWPickupBox`, `(1,1,1)` |
| 배치 | `ItemPickupTest_Left/Center/Right` 레벨 원본 | `UMWCoursePickupComponent`가 실제 노면 위에 생성 |
| 외형 | 같은 본체·뚜껑·손잡이 메시, 각 부품 월드 배율 0.28696 | 같은 세 메시, 각 부품 월드 배율 0.37305 |
| 본체 원거리 회전 제외 치수 | 약 79.93 × 87.58 × 54.77cm | 약 103.91 × 113.86 × 71.20cm |
| 충돌 트리거 반크기 | 55 × 55 × 70cm | 55 × 55 × 70cm |

`684463d`가 이 통합 계열의 `MWCoursePickupSettings` 외형을 30% 키웠다. `ApplyDefaultPresentation()`은 레벨에서 지정된 세 부품을 우선하고 런타임 기본 상자의 세 오프셋과 균일 스케일을 설정에서 채운다. 그래서 개발맵 상자와 일반 경기 상자의 크기가 다르다. [설정](../../Config/DefaultGame.ini) · [외형 선택](../../Source/MW/Gameplay/Items/MWPickupBox.cpp) · [코스 생성](../../Source/MW/Gameplay/Items/MWCoursePickupComponent.cpp)

이후 동일한 설원 경기의 출발선 한 화면에서 일반 상자와 과대 외형을 함께 캡처했다. 일반 상자는 세 창에 각각 9개였고 세 부품 모두 월드 배율 0.37305였다. 과대 외형은 `BP_Track_WoodStraight_PowerUps_C_0`에 붙은 세 세트의 `Model_Bottom_*`, `Model_Top_*`, `Model_Handle_*` 정적 메시였다. 각 부품의 월드 배율은 1.5로 활성 상자의 약 4.02배다. 본체는 약 417.8 × 457.8 × 286.3cm이며 같은 트랙의 와이어프레임 부품 여섯 개는 경기 단계에서 숨겨져 있었다. UVCS의 트랙 BP 원본은 cs:55 리비전이다. [한 화면 비교](../../Saved/TrackEnvironmentClearance/final/cua/pickup-course/p1.png) · [최종 일반 상자 3인 덤프](../../Saved/TrackEnvironmentClearance/final/pickup-course.json) · [트랙 부품 포함 덤프](../../Saved/TrackEnvironmentClearance/final/pickup-runtime-all.json)

## 최신 main과의 시험 병합

2026-11-30에 원격 `main`과 로컬 `origin/main`이 모두 `37f759d9`인 것을 확인했다. 실제 병합 없이 `git merge-tree`를 실행했다. 전체 통합 계열과 환경 변경을 함께 시험했을 때 텍스트 충돌은 0개였다. 공통 조상은 `e480a79`다. `cb6d7ec`의 통합 변경을 빼고 환경 변경만 대입하면 기존 환경 수명·시상 전경·배치 입력 구현 차이 때문에 `MWEnvironmentGameplay`, `MWEnvironmentRestore`, `MWTrackPlacementViewComponent`의 헤더·구현 총 6개에서 충돌한다. 환경 커밋 하나를 main에 바로 옮기려면 이 6개 위치를 현행 구현 기준으로 다시 연결해야 한다. 시험 병합 결과 트리의 빌드와 PIE는 실행 범위 밖이다. [원격 SHA와 시험 병합 출력](../../Saved/TrackEnvironmentClearance/final/trial-merge.txt)
