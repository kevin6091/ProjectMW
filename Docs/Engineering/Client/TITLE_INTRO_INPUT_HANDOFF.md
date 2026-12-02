# 타이틀 인트로 스킵과 방 생성 첫 클릭 검증

2026-12-02 · `fix/title-intro-input` · 검증한 코드 `ad6889a` · 기준 main `077a2e9`

## 검증 조건

Win64 Development Editor를 빌드하고 각 경로마다 `L_Title`을 `-game -windowed -ResX=800 -ResY=482 -MWConnectionLocal`로 새로 실행했다. Cua Driver로 인트로를 통과한 뒤 큰 타이틀 로고에서 Space를 다시 눌러 메인 메뉴에 들어갔다. 메뉴 입력 허용 뒤 ‘방 생성’을 한 번 눌러 같은 표지판에서 뗐는지 로그를 확인하고, ‘경기 생성’ 제목과 방 이름·최대 인원·맵 테마 필드가 표시되는지 캡처로 대조했다. 스킵 입력을 적시에 넣기 위해 Space 시험에는 `slomo 0.35`, 좌클릭 시험에는 `slomo 0.25`를 사용했다. 자연 종료는 기본 재생 속도다. 아래 시각은 인트로가 시작된 뒤의 게임 시간이다.

## 판정 근거

| 인트로 경로 | 스킵 처리와 타이틀 표시 | 메뉴에서 처음 누름·뗌 | 화면 결과 |
| --- | --- | --- | --- |
| Space | 7.122초, 두 이벤트 모두 949프레임 | 78·79프레임, 같은 방 생성 표지판 | 경기 생성 폼 표시 |
| 좌클릭 | 15.215초, 두 이벤트 모두 380프레임 | 455·456프레임, 같은 방 생성 표지판 | 경기 생성 폼 표시 |
| 자연 종료 | 17.853초, 스킵 이벤트 0회 | 371·372프레임, 같은 방 생성 표지판 | 경기 생성 폼 표시 |

프레임은 각 프로세스의 UE 로그에 표시된 번호다. 세 경우 모두 메뉴 활성화 뒤 첫 `mouse_press`가 `SourceMenu_Online_Mode`에 들어갔고 첫 `mouse_release`가 같은 표지판에서 `same=1`로 끝났다. [세 경로 경기 생성 폼 비교](../../Reviews/Evidence/TitleIntroInput/three-routes.jpg) · [원본 줄 번호와 실행 옵션을 포함한 발췌 로그](../../Reviews/Evidence/TitleIntroInput/three-routes.log.txt)

최초 탐색에서는 Space 입력 전에 17.855초로 인트로가 자연 종료됐다. 메뉴에 보낸 백그라운드 클릭의 첫 로그는 `mouse_press hit=None`이었고, 이후 실제 포인터로 방 생성 폼을 열었다. 이 실행은 별도로 표시했다. 최종 세 경로는 각각 새 프로세스에서 검증했다.

## 수정 위치

- 타이틀 루트 위젯이 기존 방 생성 버튼에서 판면·폰트를 읽어 스킵 안내를 만든다. 우하단 안전 영역에 배치하고 글자와 판의 여백에는 같은 0.60 배율을 적용한다. [안내 구성](../../../Plugins/MWUCMFrontend/Source/MWUCMFrontend/Private/MWUCMTitleFlow.cpp)
- 월드 메뉴는 현재 게임 창과 뷰포트를 확인한다. 엔진이 첫 클릭의 좌표를 반환하지 못하면 Slate 커서 위치를 게임 뷰포트의 렌더 픽셀로 변환한다. 눌렀다 뗀 표지판이 일치해야 경기 생성 폼을 연다. [표지판 입력 처리](../../../Plugins/UCMTitlePreview/Source/UCMTitlePreview/Private/UCMTitlePreview.cpp)

이전 문서에 있는 `Saved/IntroSkipUI`, `Saved/TitleMenuClick`, `Saved/ProjectWideReview` 링크는 작업 PC에 보관한 당시 자료다. 팀원이 내려받아 확인할 수 있는 이번 검증 자료는 이 문서의 비교 캡처와 발췌 로그다. [이전 안내판 크기 비교](INTRO_SKIP_PRESENTATION.md) · [첫 클릭 누락 원인](TITLE_MENU_POINTER_VERIFICATION.md)
