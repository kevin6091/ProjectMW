# 출발 신호등과 코스 아이템 상자 발광

2026년 12월 2일 `cs:107` 작업 공간에서 실제 출발 트랙과 일반 경기 아이템 상자의 재질을 확인했다.

## 출발 신호등

`BP_Track_WoodStartCapped`의 위·가운데 행은 빨강 MI, 아래 행은 초록 MI를 쓴다. 두 MI의 `EmissiveColor`에서 켜질 채널의 기존 값은 선형 `0.00392157`이었다. 원본 `StartLights` 데이터에서 빨강은 `(7.999999, 0, 0)`, 초록은 `(0, 7.999999, 0)`, 꺼짐은 `(0, 0, 0)`이다. 해당 두 재질의 발광색을 각각 `(8, 0, 0)`, `(0, 8, 0)`으로 맞췄다. 켜진 렌즈의 표면색과 꺼진 렌즈의 어두운 표면은 기존 `BaseColor`를 쓴다.

`UMWTrackRuntimeComponent::BindStartSignals`가 각 행에서 동적 재질을 만들고, `UpdateStartSignals`가 경기 단계와 서버 잔여 시간에 맞춰 `EmissiveIntensity`를 0과 1 사이에서 전환한다. 이 두 함수에는 이번 재질 변경을 위한 별도의 타이머가 필요하지 않았다. [신호등 제어](../../Source/MW/Gameplay/Track/MWTrackRuntimeComponent.cpp)

## 상자 표면과 무지개

실제 `MWPickupBox`의 몸통·뚜껑·손잡이는 `M_PowerBlock_84e35e05`을 함께 쓴다. 기존 그래프는 표면 전체의 색을 바꿨고 발광 출력은 비어 있었다. 원작의 `S_powerupBlocks` 픽셀 셰이더는 베이스 텍스처와 틴트를 곱한 뒤 `T_powerBlockMask`의 R 채널로 전역 색을 혼합한다. 이번 그래프도 원본 텍스처와 R 마스크를 쓴다. 마스크 바깥은 원래 표면색을 유지하며 발광값은 0이다.

`GlobalShaderControllerResources`의 직렬화된 그라데이션 키는 정규화 시간 `0`, `21627/65535`, `43253/65535`, `1`에서 빨강·초록·파랑·빨강이다. `GlobalShaderController.LateUpdate`의 시간 배율 `0.75`를 적용해 약 1.33초마다 한 바퀴를 돈다. 같은 색을 마스크 안의 표면과 발광 양쪽에 전달하므로 무늬가 남는다. UE에서 자체 발광을 보이게 하는 `EmissiveIntensity`의 초기값은 1이다. 이 값은 원본에서 추출한 HDR 발광 강도가 아니며 상자 공용 재질에서 조정할 수 있다.

## 3인 PIE에서 측정한 발광

`L_Dev_Drive`의 수동 배치 경기에서 서버와 두 클라이언트의 실제 출발 트랙 동적 재질을 읽었다. 세 창 모두 위 빨강 → 위·가운데 빨강 → 아래 초록 순서였다. 켜진 채널은 선형 8, 꺼진 채널은 0이다. 서버 첫 출발의 월드 시각은 각각 43.030초, 44.028초, 45.063초였다. 두 클라이언트는 각각 42.530초, 43.528초, 44.501초였다. 각 시각은 해당 월드 기준이다. [원시 표본](Evidence/RaceFinal/signal-pickup-three-worlds.json)

Racing에서 처음 관측한 상자는 서버 11개, 두 클라이언트 각 9개였다. 각 월드에서 첫 상자의 몸통·뚜껑·손잡이 모두 같은 공용 재질을 사용했다. 그 재질을 해당 월드의 64×64 선형 부동소수점 렌더 타깃에 그려 여섯 시점에 읽었다. 세 창의 18표본 전부에서 마스크 안의 두 픽셀은 시간에 따라 색이 변했고, 마스크 밖 두 픽셀은 항상 RGB (0, 0, 0)이었다. 이 수치는 공용 재질 발광 출력이다. 각 화면에서 톤 매핑을 거친 렌즈의 픽셀 광도나 모든 상자의 복제 수렴 시간은 측정하지 않았다. [월드별 부품·GPU 출력](Evidence/RaceFinal/signal-pickup-three-worlds.json)

## 에셋 인계

별도의 UE 프로세스로 출발 BP의 세 슬롯과 상자 메시 세 개의 슬롯을 다시 로드해 연결을 확인했다. UVCS 체크인 전 작업본의 SHA-256은 다음과 같다.

| `Content/Shared/Materials` 아래 에셋 | SHA-256 |
| --- | --- |
| `Instances/MI_mstartLineRedLightsd826ded28ff2_a0b36c3a.uasset` | `5EBE8A92682FCBED3AC9CBEE69C94C89E653B34242E490E4974CC823850450D6` |
| `Instances/MI_mstartLineGreenLights76f7e73f4673_e9f4f5d1.uasset` | `226783CE2D8FAB65107A711D5910335F381A7A97E7B4CFFDFADD6C3730D4DB60` |
| `M_PowerBlock_84e35e05.uasset` | `58B14A63C4B2AC19ADCBFC5332B1A635570244B3E7DCA1B997FE3DAC3929425E` |
