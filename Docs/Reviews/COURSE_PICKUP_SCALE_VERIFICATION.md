# 일반 경기 아이템 상자 크기 검증

2026-11-29 · Client · `fix/course-pickup-scale` · `origin/main` `5a4006d` · UE 5.8 · UVCS cs:86.

## 변경 위치

`Config/DefaultGame.ini`의 `MWCoursePickupSettings`에서 본체·뚜껑·손잡이의 메시 스케일을 `0.286958`에서 `0.3730454`로 30% 높였다. 본체 피벗 기준 경첩 상대 위치도 같은 비율로 늘렸고, 커진 메시가 노면으로 내려오는 부분을 상쇄하도록 세 부품을 10.5cm 올렸다. 이 설정은 일반 경기 코스에 생성하는 상자의 외형에 적용된다. 서버 픽업 트리거 반경, 공급 규칙, 랜덤 아이템 지급, 테스트맵에서 직접 둔 상자 에셋은 기존값을 사용한다.

노면 Z=6000cm에서 대기 중인 상자 본체의 실제 바운드 하단은 Z=6031.58cm였다. 본체 로컬 치수는 약 `79.93×87.58×54.77` → `103.91×113.86×71.20cm`다. 첫 열의 상자 중심 간격은 525cm이고 런타임 트리거 반크기는 55×55×70cm로 유지됐다. [런타임 계측](../../Saved/PresentationFollowup/pickup/events.jsonl)

## 영상 비교

| 표본 | 상자 화면 폭 | 비교 차량 화면 폭 | 폭 비율 |
| --- | ---: | ---: | ---: |
| Switch 원본 `11:08.45` F40107, 오른쪽 아래 녹색 상자와 청록 차량 | 약 96px | 약 108px | 0.89 |
| 변경 전 P1 R39, 가운데 흰색 상자와 FRED | 약 72px | 약 115px | 0.63 |
| 변경 후 P1 R39, 왼쪽 흰색 상자와 FRED | 약 99px | 약 109px | 0.91 |

그림자와 이름표를 빼고 각 물체의 외곽 X 범위를 눈금으로 읽었다. 카메라와 물체 깊이가 서로 달라 세 비율은 화면에서 읽히는 상대 크기다. 정확한 30% 증가는 동일 모델의 로컬 치수에서 검증했다. 원본 영상은 `C:/Users/user/Videos/4K Video Downloader+/Make Way - Nintendo Switch Gameplay.mp4`다. [원본 표본](../../Saved/PresentationFollowup/reference-pickup-f40107.png) · [변경 전 R39](../../Saved/Screenshots/RaceRendered/20261129-075806-P1/frame-000039.jpg) · [변경 후 R39](../../Saved/Screenshots/RaceRendered/20261129-080726-P1/frame-000039.jpg)

## Cua Driver 3인 PIE

설원에서 호스트 한 창과 클라이언트 두 창으로 차량 선택과 트랙 배치를 완료했다. Racing 진입 뒤 각 실제 Pawn에 스로틀·조향 입력을 보내 서로 다른 상자로 주행했다. 검사 중 차를 상자에 강제로 옮기지 않았다. 서버가 매번 픽업을 기록했고 세 로컬 슬롯에서 부스터 수령을 확인했다.

| 창·차량 | 서버 수령 속도 | 주행 시작 → 로컬 수령 | 실제 렌더 프레임 접근 / 접촉 전 / 수령 후 |
| --- | ---: | ---: | --- |
| 호스트 FRED `256` | 1,586cm/s | 2.03초 | R24 / R34 / R50 |
| 클라이언트 1 DOUG `257` | 1,604cm/s | 2.50초 | R36 / R45 / R62 |
| 클라이언트 2 MAMMOTH `258` | 1,757cm/s | 2.64초 | R38 / R49 / R65 |

렌더 표본 간격 중앙값은 39~40ms로, 세 창의 실제 프레임을 시간대로 묶었다. 캡처 중 GPU 메모리 경고와 일부 셰이더 준비 표시가 떴다. 60fps 연출 타이밍 일치는 이 자료로 판단하지 않았다.

[세 창 접근·획득 비교](../../Saved/PresentationFollowup/pickup/three-views.jpg) · [호스트 녹화](../../Saved/PresentationFollowup/pickup/recordings/pickup-p1.mp4) · [클라이언트 1 녹화](../../Saved/PresentationFollowup/pickup/recordings/pickup-p2.mp4) · [클라이언트 2 녹화](../../Saved/PresentationFollowup/pickup/recordings/pickup-p3.mp4) · [원본 구간](../../Saved/PresentationFollowup/pickup/recordings/reference-668.2.mp4) · [실행 로그](../../Saved/PresentationFollowup/pickup/pie.log)
