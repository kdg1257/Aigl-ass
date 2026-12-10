# e2e 재검증 기록 (설계 총괄)

## 1차 (2026-12-10)

| 영역 | 검사 | 결과 |
|---|---|---|
| 펌웨어 빌드 | 공유 폴더 사본을 ESP-IDF v5.5.6 네이티브로 독립 클린 빌드(`NO_DOCKER=1 tools/build.sh`), 두 보드 | ✅ 성공, 경고 0. 앱 1.77 MB (aiglass_v1 4 MB 파티션, devkit 3 MB 파티션), 부트로더 38% 여유 |
| 펌웨어 설정 | 빌드된 sdkconfig 확인: PM·tickless idle, SPIRAM malloc, 인증서 번들, HTTPD WebSocket | ✅ 모두 켜짐 |
| 플랫폼 호스트 테스트 | `host_tests/platform` (ASan/UBSan) | ✅ 91개 통과 |
| 앱·AI 호스트 테스트 | `sim` ctest | ✅ AI 610개 + 상태머신 212개 통과 |
| 시뮬레이터 | 데모 시나리오 화면 27장 생성·육안 검토 | ✅ 한글 가독성 양호. 경미 2건(정렬 화면 글자-테두리 겹침, 설정모드 PIN 줄 잘림) → WS4 수정, 재확인 완료 |
| 기구 STL | trimesh로 11개 검사 | ✅ 재검사: 11개 모두 watertight (1차의 `ear_L/R` 문제는 WS2 수정), 총 부피 40.3 cm³ |
| 기구 문서 | README(주문·조립) | ✅ 추가됨: JLC3DP 주문표, 출력비 US$15~30, 조립 9단계, 2색 컬러웨이(토터스/그래파이트) |
| 회로 | KiCad 회로도·PDF만 있음 | ⏳ PCB 배치·배선, BOM, 거버 대기 |
| SDK | aiglass_sdk 포함 펌웨어 재빌드(두 보드, 경고 0, 앱 1.80 MB), pytest, JS 테스트, 펌웨어 코어(ASan/UBSan), C↔Python 픽셀 일치 | ✅ pytest 10 (jsonschema 설치 시), JS 4, 코어 53메시지, 픽셀 일치 OK. 경미: dev extras에 jsonschema 누락 → WS5 수정 요청 |

Docker Hub가 이 환경에서 429(요청 제한)를 반환해 Docker 재현 빌드는 WS3 결과를 신뢰하고, 대신 네이티브 설치로 독립 빌드함.

## 추가 (WS3/WS4)
- WS3: QEMU 에뮬레이터 보드 프로필 추가(`firmware/EMULATOR.md`), 실제 펌웨어 UI 흐름 부팅 확인. 여기서 첫 부팅 설정 이벤트 경합 발견 → WS4 수정(`app_ctrl.c`)
- 에뮬레이터 2종: 브라우저(`firmware/sim/web`, Python만, 가벼운 베타) / QEMU(실제 펌웨어 전체, Docker 필요)

## 최종 소프트웨어 재검증 (2026-12-10 17:10 UTC, 명세 v1.9)

공유 폴더의 최신 `firmware/`, `sdk/`를 새로 복사해(빌드 폴더 제외) 처음부터 다시 실행.

| 영역 | 검사 | 결과 |
|---|---|---|
| 펌웨어 빌드 | `NO_DOCKER=1 tools/build.sh`, ESP-IDF v5.5.6, aiglass_v1 + devkit_xiao (WS4 마지막 수정과 aiglass_sdk 포함) | ✅ 성공, 컴파일 경고 0. aiglass_v1 앱 1,807,424 B(4 MB OTA 파티션의 43%), 부트로더 38% 여유 |
| 배포 이미지 | `dist/` 4개 파일 + `SHA256SUMS-1.0.0.txt` 재생성(이전 dist는 WS4 수정 전 소스) | ✅ 공유 폴더 `firmware/dist/`에 반영, `sha256sum -c` 통과 |
| 설정 | 최종 sdkconfig: PM, tickless idle, SPIRAM malloc, 인증서 번들, HTTPD WS | ✅ 켜짐 (빌드 로그의 tickless "not visible" NOTE는 부트로더 하위 프로젝트용이라 무관) |
| 플랫폼 호스트 테스트 | `make -C host_tests/platform` (ASan/UBSan) | ✅ 102개 통과 |
| 앱·AI 호스트 테스트 | `sim` ctest | ✅ AI 610 + 앱 216 통과 |
| SDK | pytest / `npm test` / 펌웨어 코어(ASan/UBSan) / C↔Python 픽셀 일치 | ✅ 10 / 4 / 53메시지 / 일치 |
| 문서 정합성 | 명세 v1.9(예산 US$180, 개발 키트 생략)와 README·WORKSTREAMS 문구 | ✅ 최상위 README·명세 §1.1·§2.1·§9·WORKSTREAMS를 v1.9에 맞춤, `docs/BUILD_GUIDE.md` 작성(회로 산출물 나오면 주문 절차 확정) |
| 비밀값 | 저장소에 올릴 트리에서 API 키·개인키 패턴 검색 | ✅ 실제 키 없음 (v0 테스트의 가짜 문자열 `sk-ant-api03-real`만 있음) |
- 18:31 UTC: 터치 패드 이동(v1.10, x = 27.5 / 47 / 60.5 mm) 반영된 `temple_R.stl` 재검사 → watertight·법선 일관성 통과, 부피 5.87 cm³, 외형 132.0 × 14.2 × 14.0 mm(변화 없음)

## 하드웨어 검증 (2026-12-10 21:00 UTC, WS1 완료 보고 후)

공유 폴더 `hardware/aiglass_v1/`를 복사해 이 환경에 KiCad 7.0.11을 따로 설치하고 확인.

| 영역 | 검사 | 결과 |
|---|---|---|
| DRC | pcbnew로 존 다시 채운 뒤 `WriteDRCReport` 독립 실행 | ✅ 간격·구멍·외곽 위반 0, 미배선 신호 0. 남은 것: 어댑터 GND 미연결 2건(별도 기판, 하네스로 연결, 의도됨), L1–U6 코트야드 겹침 1건(몸체 간 약 0.5 mm, 허용), 실크 경고 10건, 라이브러리 경고 199건(외부 라이브러리 미등록, 무해) |
| 기판 규격 | 층수·두께·최소 트랙/간격/비아 | ✅ 4층 1.0 mm, 94.1 × 38.6 mm 패널, 트랙 0.09 / 간격 0.10 / 비아 0.35·0.15 mm (JLC 4층 규격 내, 소형 비아 옵션 필요 — README 반영) |
| 거버 | zip 내용 | ✅ 13개(동박 4, 마스크·실크·페이스트 앞뒤, 외곽, PTH/NPTH) |
| BOM ↔ CPL | 참조번호 1:1, 수량, LCSC 번호 | ✅ 66 = 66, 수량 일치, 누락 0. C10·C11은 안테나 정합 빈자리(의도) |
| 기구 정합 | PCB 좌표 ↔ `dimensions.md` ↔ scad | ✅ USB-C 37.0, 터치 27.5/47/60.5(바깥면 B.Cu), 테스트 패드 바깥면, 힌지 패드 x 1.1, 마이크 바닥 포트 + Ø0.5 NPTH. ❌ **scad `mic_x = 30` ≠ PCB 23.4** → WS2 반려 |
| CPL 좌표계 | CPL ↔ 거버 원점 | ⚠️ CPL은 X+0.05, Y = 38.55 − y, 거버는 Y = −y → 거버 원점으로 재생성 요청(WS1 반려) |
| 부품 표기 | MK1 | ⚠️ 값 "SPH0641LU4H-1" ≠ LCSC C497724(SPH0641LM4H-1, JLC 부품 페이지 확인) → 표기 통일 요청 |
| README | 총괄 요청 4건(핀맵 절, 선 달린 LED, 데이지 체인, PCB 추가금) | ✅ 모두 반영. ⚠️ 표면처리: 총액은 HASL, 3절은 ENIG 권장 → 통일 요청 |
| 총액 | README 1절 | ✅ 약 US$178.5 ≤ 180 (PCB 12 + PCBA 87 + MJF 25 + 묶음 배송 16 + AliExpress 38, 추정. JLC 업로드 견적으로 확정) |
- 21:00 UTC: WS2 수정 확인 — scad `mic_x = 23.4`, `mic_y = 2.0`(PCB 아래 변 기준, 이전 높이도 1.5 mm 어긋나 있던 것 함께 수정). `temple_R.stl` watertight·법선 일관성 통과, 5.87 cm³. TP1 오목과 가장자리 간격 약 2.9 mm ✅
- 21:05 UTC: WS1 반려 3건 수정 확인 — CPL을 거버 원점으로 재생성(보드 좌표와 66개 전부 차이 0.0 mm), MK1 표기 SPH0641LM4H-1로 통일(LU4H 잔존 0), README 표면처리 "HASL 기본, ENIG 선택"으로 통일. 동박 변경 없음: DRC 재실행 결과 동일(위반 0) ✅

## 최종 평가 (2026-12-10)

전 영역 승인. 펌웨어(두 보드 빌드, 테스트 102 + 610 + 216), SDK(10 + 4 + 53, 픽셀 일치), 프레임(STL 11개 watertight, MJF 규칙), PCB(DRC 위반 0, JLC 파일 정합, 기구 정합), 문서(명세 v1.10, 조립 가이드, 하드웨어 README, 안전 수칙)가 서로 맞물리는 것을 확인. 총액 약 US$178.5(추정)로 예산 US$180 이하.

실물로만 확인할 수 있는 남은 위험: JLC 실제 견적(특히 Extended 부품 수수료·배송비), 부품 방향(JLC 미리보기에서 1번 핀 확인), 렌즈 초점 공차(심으로 ±1 mm 보정), 터치 감도(벽 두께), 하프미러 겹상(아크릴 → 유리 빔스플리터로 개선 가능), 무선 성능(칩 안테나 정합 C10·C11은 실측 후 조정).
