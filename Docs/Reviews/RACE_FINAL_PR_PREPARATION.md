# 경기 변경 최종 PR 준비

대상은 PR #51의 `fix/race-playtest → main`이다. 비교한 Git `origin/main`은 `c45a8d7`이다. Draft 상태에서 검토한다. 빌드와 PIE에 사용한 코드 커밋은 `e672abf`다.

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

## cs:122 서버본 3인 PIE

- 제목 화면에서 로컬 방을 열고 세 명이 트랙을 선택·배치했다. 변경된 결승 구간을 포함한 설원 코스에서 세 창의 출발선과 주행 HUD를 확인했다.
- 첫 완주 후 세 창에 같은 서버 종료 시각을 받은 ‘완주 마감 10초’가 표시됐다. 7라운드째 목표 점수 4,000을 넘기며 최종 시상에 들어갔고 세 창 모두 순위와 점수 4,200·3,000·2,400을 동일하게 기록했다. Cua Driver로 클라이언트의 ‘방 나가기’와 호스트의 ‘방 종료’를 눌러 세 창이 타이틀로 돌아가는 것을 확인했다.
- 여섯 곡의 주행 음악이 각각 세 월드에서 재생됐다. 세 창의 차량은 새 배기음 에셋을 재생했고 움직일 때 피치가 변했다.
- 방 설정, 트랙 배치와 체크포인트·완주 도달에는 테스트 보조 스크립트를 사용했다. 마감과 순위는 실제 게임 로직이 처리했다. [출발·시상 세 창 캡처](Evidence/RacePlaytest/cs122-start-and-standings.jpg) · [PIE 이벤트 로그 발췌](Evidence/RacePlaytest/cs122-pie-events.json)

## UVCS 인계와 병합 조건

- 작업공간을 cs:116으로 업데이트해 팀원의 `BP_Track_WoodFinish`, `DA_TrackRuntime`을 받았다. 업데이트 전후 작업본 19개의 SHA-256이 일치했고, 19개 모두 서버 원본과 대조했다.
- 18개는 기능별로 cs:117~122에 체크인했다. 슬롯 SVG는 기존 cs:57과 동일해 그대로 인계한다. 팀원은 UVCS cs:122를 받아 파일별 서버 해시를 대조할 수 있다. [변경 세트와 팀원 해시 확인 절차](RACE_PLAYTEST_ITEMS_AND_AUDIO.md#에셋-인계)
- Git `origin/main` `c45a8d7`과 시험 병합에서 충돌이 없었다. 팀원 독립 리뷰와 병합 담당자 확인을 남겨 둔다.
