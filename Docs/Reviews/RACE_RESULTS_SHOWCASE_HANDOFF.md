# 경기 결과 화면 인계

검증 기준은 원격 `main` `72575be`와 철골 `5f0b82c`를 포함한 통합 커밋 `5939f9b`다. 시상 브랜치는 철골 브랜치 위에서 검토한다. `MWMatchResultsWidget`이 집계와 순위판을 갱신하고 `MWWinnerVehicleShowcase`가 1위 차량을 표시한다. 환경물 복구와 시상 카메라 수명 연결은 `MWEnvironmentRestore`와 `MWGameplayGameMode`에 있다.

UVCS `/main`에서 cs:93의 시상 머티리얼과 cs:94의 WBP를 함께 받는다. 아래 SHA-256은 서버에서 변경 세트별 파일을 다시 읽어 확인했다.

| UVCS | `Content/UI/Results/` 아래 파일 | SHA-256 |
| --- | --- | --- |
| cs:93 | `M_UI_WinnerForeground.uasset` | `1EC17A675E1DF9BCBE55130B5E675C50C7FAF42F0FB2174B7637479EC23D11E2` |
| cs:93 | `M_UI_PodiumPlate.uasset` | `37A13C3744ACD891A380E38AF08BF1218C958A1F5BDC2E6B197938B7E81C895F` |
| cs:94 | `WBP_MatchPodiumCard.uasset` | `D7E2B668C12EDFCFB770E1366011BDAC64F2CCFC365ADE03EB13387D2BA83741` |
| cs:94 | `WBP_MatchResults.uasset` | `E07134A82A19E0C0BF692D209CB7278F9D220F5ECFAF1EF509EFFD590569A75D` |

호스트와 클라이언트 두 창에서 점수 집계와 최종 순위 `4200 / 3150 / 2450`, 금·은·동 카드와 1위 차량 표시를 확인했다. 빠르게 종료 단계까지 들어가기 위해 테스트 도구가 점수·결승선 조건을 준비했다. Cua Driver 최종 화면은 `Saved/FeatureHandoff/combined/cua/final-p1.png`부터 `final-p3.png`, 단계 로그는 `Saved/FeatureHandoff/combined/events.jsonl`에 있다.
