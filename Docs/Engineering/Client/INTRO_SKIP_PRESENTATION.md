# 타이틀 인트로 스킵 안내 수정과 검증

2026-12-01 · `fix/intro-skip-ui` · 기준 `origin/main@612fc95`와 UVCS `cs:107`.

## 수정 위치와 편집값

| 위치 | 역할 |
| --- | --- |
| [MWUCMTitleFlow.cpp](../../../Plugins/MWUCMFrontend/Source/MWUCMFrontend/Private/MWUCMTitleFlow.cpp)의 `UMWUCMTitleRootWidget::MakeIntroSkipButton` | 타이틀 WBP의 기존 방 생성 버튼에서 상태별 판면과 배경색을, 기존 라벨에서 글꼴과 텍스트 색을 가져온다. `T_MW_MenuSign` 판면과 `F_NotoSansKR_Bold_TitleDev_Font`의 편집값은 원래 사용 중인 WBP에 있다. 안내 문구는 `건너뛰기`와 `Space · 좌클릭` 두 줄로 표시한다. |
| 같은 파일의 `AMWUCMTitleFlow::ShowIntroSkip` | 안전 영역의 우하단에 정렬한다. 기존 `FitDesignCanvas`를 이용해 판면·글자·여백에 같은 비율을 적용한다. 48은 기준 캔버스의 여백 단위다. 버튼 바깥은 기존 게임 입력을 받는다. |
| 같은 파일의 `SkipIntro`, `Tick`, `HideIntroSkip` | 기존 Space·좌클릭과 안내판 클릭은 동일한 스킵 처리로 끝난다. 스킵에 사용한 입력을 버리고 타이틀을 연다. 자연 종료·월드 종료에서도 안내를 걷는다. |

기존 `WBP_Title_WorldDev`, 텍스처, 글꼴을 재사용했다. 해당 에셋의 저장본과 UVCS 변경 세트는 그대로다.

## 첫 표지판 버전의 Cua Driver 검증

UE 5.8 Win64 Development Editor 빌드 성공. 실제 `L_Title`을 별도 Standalone LocalIP로 실행했다. 전후 비교와 좌클릭 창 크기 변경에는 관찰 시간을 확보하기 위해 `slomo 0.15`를 사용했다. 자연 종료는 기본 속도에서 확인했다. 화면별 시네마틱 프레임은 다르다.

| 뷰포트 | 확인한 동작 | 캡처 |
| --- | --- | --- |
| 800×482 | 기존의 작은 기본 버튼을 프로젝트 판면으로 교체. Space로 스킵하면 안내가 사라지고 타이틀에 머물렀다. 이어서 한 번 더 Space를 눌러 메인 메뉴로 들어갔다. | [변경 전](../../../Saved/IntroSkipUI/before-small.png) · [변경 후](../../../Saved/IntroSkipUI/after-small.png) · [Space 이후 타이틀](../../../Saved/IntroSkipUI/after-space-title.png) |
| 1280×720 | 안내판이 화면 폭의 약 24%를 차지하고 오른쪽 여백 약 32px를 유지했다. | [1280×720](../../../Saved/IntroSkipUI/after-1280.png) |
| 640×480 | 같은 인트로 도중 4:3으로 줄인 뒤 우하단 여백 약 16px와 두 줄의 가독성을 확인했다. 안내판을 좌클릭하면 타이틀에 머물렀다. 이후 메인 메뉴에서 ‘방 생성’ 좌클릭으로 폼이 열렸다. | [작은 창](../../../Saved/IntroSkipUI/after-compact.png) · [좌클릭 이후 타이틀](../../../Saved/IntroSkipUI/after-click-title.png) · [경기 생성 폼](../../../Saved/IntroSkipUI/after-click-room-form.png) |
| 800×482 · 기본 속도 | 입력 없이 인트로가 17.85초에 끝난 뒤 안내가 사라졌다. 타이틀에서 Space로 메뉴 진입 후 ‘방 생성’ 좌클릭이 작동했다. | [자연 종료 후 타이틀](../../../Saved/IntroSkipUI/after-natural-title.png) · [경기 생성 폼](../../../Saved/IntroSkipUI/after-natural-room-form.png) |

각 스킵 로그에서 `INTRO_SKIPPED_BY_USER`와 `SEQUENCE_FINISHED_TITLE_SHOWN_INPUT_ALLOWED`가 같은 프레임에 한 번씩 기록됐다. [Space](../../../Saved/IntroSkipUI/after-space.log) · [좌클릭](../../../Saved/IntroSkipUI/after-click.log) · [자연 종료](../../../Saved/IntroSkipUI/after-natural.log) · [빌드](../../../Saved/IntroSkipUI/build.log).

## 추가 회귀 확인

- 라운드 진행 5건, 트랙 배치 4건, 커서 3건, 경기 HUD 상태 수명 1건 등 자동화 13건을 통과했다. [자동화 로그](../../../Saved/IntroSkipUI/regression.log)
- 800×482에서 Space로 스킵하고 Space를 한 번 더 눌러 메인 메뉴에 들어간 뒤 ‘방 생성’을 좌클릭하면 `mouse_press hit=None`이 기록됐다. 저속·기본 속도의 독립 실행 2회에서 재현했다. 저속 시험의 같은 창에서는 Space로 폼을 열 수 있었다. 640×480의 안내판 클릭 스킵 이후와 800×482의 자연 종료 이후에는 좌클릭이 동작했다. 후속 작업에서는 메뉴 진입 뒤의 마우스 좌표, 역투영 광선, 표지판 충돌체를 입력 경로별로 비교한다. 변경 전 실행은 타이틀 도달까지만 검증했으므로 같은 증상이 있었는지는 미확정이다. [기본 속도 재현 로그](../../../Saved/IntroSkipUI/after-space-normal.log) · [포인터 캡처](../../../Saved/IntroSkipUI/space-menu-click-miss.png)
- 검증 범위는 Standalone LocalIP의 인트로·타이틀·경기 생성 폼과 위 자동화다. 온라인 로그인과 3인 경기 전체를 이번 변경에서 다시 실행하지 않았다.

## 안내판 축소 재검증

`MakeIntroSkipButton`의 글꼴과 내부 여백에 같은 0.72 배율을 적용했다. 제목과 입력 안내의 상대 글자 크기, 기존 판면, 우하단 안전 영역의 정렬과 여백은 유지한다. WBP와 캐릭터/게임 입력에는 변경이 없다.

Win64 Development Editor를 다시 빌드했다. Cua Driver로 800×482에서 비교하고, 같은 시네마틱을 640×480으로 줄여 두 줄의 글자와 클릭 영역을 확인했다. 아래 값은 각 캡처에서 같은 노란색 판면의 픽셀 범위를 비교한 것이다. 시네마틱 배경 프레임은 서로 다르다.

| 뷰포트 | 축소 전 → 축소 후 | 기록 |
| --- | --- | --- |
| 800×482 | 193×82 → 145×62px. 판면 오른쪽·아래 끝 좌표 동일 | [전](../../../Saved/IntroSkipUI/after-small.png) · [후](../../../Saved/TitleMenuClick/compact-800.png) |
| 640×480 | 157×68 → 111×49px. 판면 오른쪽·아래 끝 좌표 동일 | [전](../../../Saved/IntroSkipUI/after-compact.png) · [후](../../../Saved/TitleMenuClick/compact-640.png) |

640×480에서 축소한 안내판 좌클릭으로 타이틀이 열렸고 안내판이 사라졌다. [스킵 이후](../../../Saved/TitleMenuClick/compact-click-title.png) · [실행 로그](../../../Saved/TitleMenuClick/compact-ui.log) · [빌드 로그](../../../Saved/TitleMenuClick/compact-build.log)

월드 메뉴의 첫 클릭은 후속으로 main의 진단 빌드에서 재현했다. 클릭이 들어온 프레임에 엔진 포인터 캐시가 비어 있던 원인과 세 경로의 수정 검증은 독립 브랜치 `fix/title-menu-click@10201f7`의 `TITLE_MENU_POINTER_VERIFICATION.md`에 있다. [재현 로그](../../../Saved/TitleMenuClick/diag-space.log) · [수정 뒤 첫 클릭 로그](../../../Saved/TitleMenuClick/fixed-space.log)

## 안내판 최종 크기 확인

글꼴·판 내부 여백의 공통 배율을 0.72에서 0.60으로 줄였다. Cua Driver로 같은 판면의 색을 비교한 결과 800×482에서 145×62 → 117×51px, 640×480에서 111×49 → 94×40px였다. 두 해상도 모두 판면의 오른쪽·아래 위치는 이전과 같고 두 줄이 잘리지 않았다.

640×480 안내판을 좌클릭하자 타이틀에서 안내가 사라졌다. [800×482 새 크기](../../../Saved/ProjectWideReview/skip-800.png) · [640×480 새 크기](../../../Saved/ProjectWideReview/skip-640.png) · [좌클릭 결과](../../../Saved/ProjectWideReview/skip-clicked.png) · [실행 로그](../../../Saved/TitleMenuClick/compact-v3.log) · [Editor 빌드](../../../Saved/ProjectWideReview/build-editor.log)
