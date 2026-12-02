# 경기 변경 최종 PR 준비

대상은 PR #51의 `fix/race-playtest → main`이다. 비교한 Git `origin/main`은 `c45a8d7`이다. 원격 PR은 Draft이며 마지막 게시 커밋은 `574dcc7`이다.

## 이번 변경

- 순위는 `1st`, `2nd`, `3rd`, `4th` 형식이다. `MWRaceHUDWidget`은 기존 `MWGameplaySignWidget`의 공통 마름모·테두리·폰트를 사용하고 `Panel_Speed`의 캔버스 앵커에 붙인다. `WBP_RaceHUD`에서 `LiveRankSign`을 제공하면 Designer 설정을 사용한다.
- `MWGameplayHUDSubsystem`은 차체의 화면 투영 범위와 `MWRemoteCursorOverlay`가 적용한 실제 보간 위치를 비교한다. 겹치는 표식은 28%까지 부드럽게 흐려진다. 분리되면 원래 밝기로 돌아간다. 투명도와 응답 속도는 HUD 설정에서 조정한다.
- `MWItemComponentEffects`는 지뢰 사용 요청 때 노면을 확인한 뒤 배출 지연이 끝나면 현재 차량의 후방에서 다시 확인한다. 내려놓을 노면이 사라진 경우에는 처음 승인한 위치를 사용한다. 지뢰는 배출점 아래의 노면을 찾고, 차량 후면과 지뢰의 감지 경계 사이에 설정된 여유를 둔다. 설치 외형 0.85배와 노면에 닿는 피벗 보정은 `MWPlacedMine` 및 `DefaultGame.ini`에서 편집한다.

## 검증

- UE 5.8 Win64 Development Editor 빌드 성공. `MW.Items`와 `MW.UI.RaceHUD.StateLifetime` 자동화 4건 통과. 지뢰를 누른 후 차량을 400cm 이동시켜 배출 순간의 위치를 검사했고, 위층 도로가 있는 조건에서도 아래 노면에 놓이는 것을 확인했다. 정차 중 무장과 설치자 재접촉에 의한 기폭도 검사했다.
- Cua Driver 설원 3인 PIE에서 호스트 `2nd`, 클라이언트 1 `3rd`, 클라이언트 2 `1st`가 마름모에 표시됐다. 클라이언트 2의 차 위에 걸친 빨간 표식은 0.28, 분리된 파란 표식은 1.00이었다. 차량 위치를 바꿔 두 조건을 같은 프레임에 배치했다. [대표 캡처](Evidence/RacePlaytest/rank-and-rival-indicator.png) · [로컬 PIE 로그](../../Saved/FinalRaceReview/PIE.log) · [로컬 자동화 상세](../../Saved/FinalRaceReview/Automation/index.json)

## 이전 작업 대조

| 변경 | 현재 상태 |
|---|---|
| 코스 아이템 상자, 픽업 회전·획득, 차량 배기음, 낙사 복귀, 출발 그리드, 시상 | 해당 브랜치의 베이스 기능이 `main`에 포함돼 있다. 현 브랜치는 해당 코드를 기반으로 조정했다. |
| 일반 배기와 부스터 중복 방지 | `feature/vehicle-exhaust-vfx`와 `origin/main`의 `MWVehicleExhaust.cpp`가 동일하다. |
| 픽업 상자 30% 확대 | `355c2f8`의 최종 몸체·뚜껑·손잡이 설정과 현재 Config 값이 동일하다. |
| 가드레일 후진, 장착물 교체, 아이템 카메라 효과, 완주·출발 표지, 슬롯 유리 | `e7405c8`, `59934c7`, `afe4b1d`, `b470ae1`, `fac2c95`와 후속 수정으로 반영했다. |
| 장착물의 표시 차체 보간 연결 | 과거 `dc2c7ed`는 장착물 부모를 `DrivePresentation`으로 옮긴다. 현재 장착물 교체 검증은 기존 `CollisionRoot` 기준이다. 이 변경을 포함하려면 장착 시퀀스와 원격 보간을 함께 재검증해야 한다. |
| 투명 차량 전용 부스터·스키드마크 | `fix/item-ui-polish`의 `b201e1a`, `415c1af`는 현재 범위에 없다. 전용 차량 BP의 UVCS 인계도 이번 목록 밖이다. |

## UVCS 인계와 병합 조건

- 최초 PIE의 콘텐츠 기준은 cs:115다. 서버 최신은 cs:116이며 변경 경로는 `Content/Gameplay/Tracks/BP_Track_WoodFinish.uasset`와 `Content/Gameplay/Tracks/Data/DA_TrackRuntime.uasset` 두 개다. PR #51의 로컬 변경 19개와 같은 파일이 없다.
- 로컬 변경에는 원본 슬롯 SVG, 주행맵, 아이템 정의와 Niagara, 결과 위젯, 오디오가 포함된다. 프로젝트의 Content 관리 기준에 따라 UVCS 변경 세트와 서버 원본 수신 후 실제 경기 재현이 필요하다. [에셋 목록과 해시](RACE_PLAYTEST_ITEMS_AND_AUDIO.md#에셋-인계)
- cs:116의 결승선과 변경된 후보 풀이 적용된 경기에서 출발·주행·완주를 확인하고, 그 기준으로 독립 리뷰 후 병합한다.
