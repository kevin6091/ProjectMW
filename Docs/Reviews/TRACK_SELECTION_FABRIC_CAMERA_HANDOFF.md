# 트랙 선택판 천과 설치 카메라 검증

2026-11-29 · UE 5.8 · `fix/track-course-overlap`

## 수정 위치

- `MWTrackSelectionBoard.cpp`의 `InitializeSelectionFabric()`은 기존 레벨의 선택판 너비와 윗면 높이를 읽어 새 ProjectMW 제도판에 적용한다. 앞쪽 두 천에 서로 다른 고정 피벗을 두었다. 기존 판이 없는 맵이나 전용 서버에서는 생성하지 않는다. 선택 중에만 보이고 배치 진입 때 판과 천을 함께 숨긴다.
- `MWTrackPresentationSettings.h`와 `DefaultGame.ini`에서 메시, 한 바퀴 주기 11.37초, 좌우 위치, 길이·폭, 각도·위상·수직 이동량을 편집한다. 천의 주기와 위치만 조절하면 되므로 코스와 출발선을 편집할 필요가 없다.
- `CalcCamera()`는 현재 배치 세션에 속하고 유효한 포인터를 모은다. `ClosestPlacementPathPoint()`는 설치된 포트에서 중심선을 근사하고 코스 리비전이 바뀔 때 갱신한다. 화면 중심에서 바깥으로 갈수록 팬의 반응을 높이고, 열린 포트 주변으로 이동 범위를 한정한다. 로컬 포인터가 끝점을 잡은 순간에는 카메라를 고정해 클릭의 월드 좌표를 보존한다.
- 포트 접촉과 설치 확정은 선행 커밋 `83eeb70`에 있다. [포트 스냅 검증](TRACK_PORT_SNAP_VERIFICATION.md)

## 3인 PIE에서 확인한 카메라

호스트 뷰포트는 1280×722, 클라이언트는 각각 800×484였다. 첫 연결부에서 호스트가 조각을 움직였을 때 두 원격 뷰의 정규화된 끝점 좌표가 화면 중앙 (0.500, 0.500)에서 (0.516, 0.507)로 이동했다. 같은 두 뷰에서 카메라와 포트 거리가 132.20m에서 134.38m로 바뀌었다. 해당 표본에는 두 원격 창이 받은 호스트 커서가 기록돼 있다. 유효 배치 영역을 벗어난 가장자리 표본에서는 원격 커서가 만료됐고 카메라는 열린 포트 방향으로 수렴했다.

세 번째 포트에서 곡선 설치를 준비할 때 끝점은 세 창 모두 (0.500, 0.500)이었고 거리는 초기 값인 호스트 139.60m, 클라이언트 132.20m로 돌아왔다. 이 표본의 코스는 첫 끝점보다 X 방향으로 100m 길었다. 동일 높이 교차 거절과 850cm 고도 차 통과, 세 명의 Cua 확정과 Racing 진입도 같은 실행에서 확인했다.

두 클라이언트가 동시에 각각 다른 장치에서 포인터를 움직이는 경우와 다른 테마는 이번 표본에서 확인하지 못했다.

- [카메라 거리·정규화 좌표 CSV](../../Saved/FinalPresentationHandoff/tracks/verified/camera-samples.csv), [배치·출발선 비교 캡처](../../Saved/FinalPresentationHandoff/tracks/verified/placement-three-cases.jpg), [배치 PIE 로그](../../Saved/FinalPresentationHandoff/tracks/pie.log)
- 검증용 프로브 소스를 제거한 뒤 UE Editor 빌드를 재실행해 성공했다. [최종 빌드 로그](../../Saved/FinalPresentationHandoff/tracks/build-final.log)

## 선택판 첫 화면과 천의 이동

PC 참고 영상 1:17.600과 이전 ProjectMW 캡처, 이번 ProjectMW를 비교했다. 새 선택판은 자체 격자·모서리·앞 천 형태를 사용한다. 최종 설정에서 화면 왼쪽의 큰 천과 오른쪽의 작은 천이 서로 다른 위상으로 움직였고, 본체는 제자리에 있었다.

호스트의 1280×722 렌더에서 파란 아랫변을 고정 열로 비교한 75개 표본의 변위는 큰 천 5px, 작은 천 2px, 본체 0px였다. 1080p 높이로 환산하면 약 7.5px, 3.0px, 0px이다. 참고 영상은 약 2.1초 구간에서 8px, 2px, 0px였다. 관측 시간과 외형이 다르므로 화면상 이동 폭을 비교하는 수치다.

첫 PIE에서 새 격자 머티리얼의 HLSL 변수 이름이 예약어와 겹쳐 컴파일에 실패했다. 변수를 바꿔 셰이더를 다시 컴파일했고, 새 에디터 실행에서 세 창 모두 `phase=4`인 트랙 선택 단계에서 첫 장면이 열렸다. 트랙 배치로 넘어가면 세 창에서 파란 판과 두 천이 사라졌다. 선택 장면 녹화는 창당 373·373·374장, 표본 간격 중앙값 30ms였으며 중복 CRC와 큐 누락은 0개였다. 스냅 진입·유지·이탈 녹화는 창당 460장, 중앙값 33ms였다.

- [참고 영상과 전후 비교](../../Saved/FinalPresentationHandoff/tracks/final-art/cloth-reference.jpg), [세 창의 시간별 프레임](../../Saved/FinalPresentationHandoff/tracks/final-art/cloth-3-views.jpg), [프레임 번호](../../Saved/FinalPresentationHandoff/tracks/final-art/cloth-frame-times.csv)
- [천의 화면 경계 측정](../../Saved/FinalPresentationHandoff/tracks/final-art/cloth-visible-edge.csv), [두 천의 자세와 가시성](../../Saved/FinalPresentationHandoff/tracks/final-art/cloth-pose.csv), [최종 선택·배치 PIE 로그](../../Saved/FinalPresentationHandoff/tracks/final-art/pie.log)
- 선택판 녹화 [호스트](../../Saved/FinalPresentationHandoff/tracks/final-art/recordings/cloth-p1.mp4), [클라이언트 1](../../Saved/FinalPresentationHandoff/tracks/final-art/recordings/cloth-p2.mp4), [클라이언트 2](../../Saved/FinalPresentationHandoff/tracks/final-art/recordings/cloth-p3.mp4)
- 스냅 녹화 [호스트](../../Saved/FinalPresentationHandoff/tracks/verified/recordings/snap-p1.mp4), [클라이언트 1](../../Saved/FinalPresentationHandoff/tracks/verified/recordings/snap-p2.mp4), [클라이언트 2](../../Saved/FinalPresentationHandoff/tracks/verified/recordings/snap-p3.mp4)

## UVCS 인계

이 문서를 담은 Git 브랜치와 **UVCS cs:88**을 함께 사용한다. 아래 네 에셋은 `Content/Gameplay/Tracks/Art/SelectionBoard/` 아래에 있다. 기존 에셋 잠금과 무관한 보류 항목을 확인한 뒤 네 파일만 체크인했다. 서버에서 해당 변경 세트를 다시 내려받아 검증본과 SHA-256이 일치함을 확인했다. [SHA-256 대조표](../../Saved/FinalPresentationHandoff/tracks/uvcs-handoff.csv)

| 에셋 | 서버 SHA-256 |
| --- | --- |
| `M_MW_TrackDraftPlinth.uasset` | `6ABA066B7D11F479F79E80F358A44A9C75AE12BA236FFFAF64D77DE00DD99703` |
| `SM_MW_TrackDraftPlinth.uasset` | `403E81A4062AD36FA16F737C45A85878100E3018159EC715306E7491CAA6B890` |
| `M_MW_TrackDraftFabric.uasset` | `26AE1CD40C517612D8603345F54BDDCF21DE2D2940D3A2B6FA0FFBBF6EA77EBF` |
| `SM_MW_TrackDraftFabric.uasset` | `0EB5E13B422D6FEEC30F57A939F4E445BC5B7CEB0AAF6FC7E61293565F7B7B4F` |
