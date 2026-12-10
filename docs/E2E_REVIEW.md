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
