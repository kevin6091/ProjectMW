# 타이틀 메뉴 첫 좌클릭 복구

2026-12-01 · `fix/title-menu-click` · 기준 `origin/main@612fc95`와 UVCS `cs:107`.

## 재현과 원인

최신 main에서 Win64 Development Editor를 빌드하고 800×482의 LocalIP Standalone `L_Title`을 Cua Driver로 실행했다. Space로 인트로를 넘기고 다시 Space로 메뉴에 들어간 첫 일반 시험에서는 ‘방 생성’ 좌클릭이 성공했다.

같은 main 코드에서 클릭 시점의 좌표·표지판 상태만 기록하는 진단 빌드로 재시험했다. 커서를 타이틀바에 둔 채 Space로 스킵하고, Space로 메뉴에 진입한 뒤 완전히 정착한 ‘방 생성’ 표지판을 첫 클릭으로 눌렀다. 좌클릭 이벤트는 도착했지만 `GetMousePosition()`이 실패했다. Slate의 실제 포인터는 뷰포트 안 `(585, 78)`이었고 표지판도 보이는 상태에서 쿼리 충돌체가 생성돼 있었다. 기존 코드는 마우스 좌표가 없으면 역투영을 생략해 `mouse_press hit=None`으로 끝났다.

- [원본 main 첫 시험 로그](../../../Saved/TitleMenuClick/main-space.log) · [정상 경기 생성 폼](../../../Saved/TitleMenuClick/main-room-form.png)
- [진단 로그](../../../Saved/TitleMenuClick/diag-space.log) · [실패 캡처](../../../Saved/TitleMenuClick/diag-space-first-click.png)

## 수정 위치

[UCMTitlePreview.cpp](../../../Plugins/UCMTitlePreview/Source/UCMTitlePreview/Private/UCMTitlePreview.cpp)의 `SampleSourceMenuPointer`가 로컬 플레이어의 활성 뷰포트와 유효한 픽셀 범위를 확인한다. 엔진이 이미 유효한 포인터를 반환하면 그 값을 사용한다. 캐시가 비어 있는 첫 입력은 Slate의 현재 위치를 해당 뷰포트의 Slate 지오메트리에서 렌더 픽셀로 변환한다. 기존 월드 광선과 표지판 충돌 검사, 눌렀다 뗀 위치가 같은 표지판이어야 하는 조건, 카메라와 스킵 입력 처리를 그대로 사용한다. 다른 창이나 뷰포트 밖 좌표는 메뉴 입력으로 쓰지 않는다.

임시 진단만 빌드에서 제거했다. WBP와 UVCS 에셋은 기존 버전을 사용한다.

## 수정본 재검증

Win64 Development Editor 빌드가 성공했다. Cua Driver로 800×482 창에서 진입 경로별로 새 프로세스를 열었다. 메인 메뉴에 들어갈 때 포인터를 타이틀바에 두고, 카메라 정착 뒤 ‘방 생성’을 첫 좌클릭으로 눌렀다. 세 경우 모두 눌림과 뗌이 동일한 `SourceMenu_Online_Mode`에 기록됐고, 후속 월드 전환으로 ‘경기 생성’ 폼이 열렸다.

| 인트로 경로 | 결과 | 기록 |
| --- | --- | --- |
| Space 스킵 | 스킵 입력 한 번에 타이틀 진입, 다음 Space로 메뉴 진입, 첫 좌클릭으로 폼 표시 | [타이틀](../../../Saved/TitleMenuClick/fixed-space-title.png) · [폼](../../../Saved/TitleMenuClick/fixed-space-form.png) · [로그](../../../Saved/TitleMenuClick/fixed-space.log) |
| 안내판 좌클릭 스킵 | 스킵 입력 한 번에 타이틀 진입, 다음 Space로 메뉴 진입, 첫 좌클릭으로 폼 표시 | [타이틀](../../../Saved/TitleMenuClick/fixed-click-title.png) · [폼](../../../Saved/TitleMenuClick/fixed-click-form.png) · [로그](../../../Saved/TitleMenuClick/fixed-click.log) |
| 자연 종료 | 기본 재생 속도 약 17.85초에 타이틀 진입, 다음 Space로 메뉴 진입, 첫 좌클릭으로 폼 표시 | [타이틀](../../../Saved/TitleMenuClick/fixed-natural-title.png) · [폼](../../../Saved/TitleMenuClick/fixed-natural-form.png) · [로그](../../../Saved/TitleMenuClick/fixed-natural.log) |

스킵 시험 2건은 입력과 화면을 기록하기 위해 `slomo 0.15`를 사용했다. [빌드 로그](../../../Saved/TitleMenuClick/fix-build.log)
