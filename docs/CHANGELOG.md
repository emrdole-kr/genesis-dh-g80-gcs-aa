# 변경 이력 (Changelog)

## v1.1.0 (실차 콜드부팅 검증 완료 — 오픈소스 최초 공개)

- **DMCA-Safe 오픈소스 저장소 및 1-Click PC 빌더 공개**
  - 공식 `GENESIS_G80_2018_DIS_GCS` 펌웨어에서 키와 복호화 도구를 로컬 추출해 20/20 MD5 검증 SD 카드 패키지를 생성하는 `tools/build_sd_package.py` / `.sh` / `.bat` 추가
  - 13개 ELF 바이너리(총 2,219 바이트 변경) 선언형 패치 매니페스트(`patches/binary_patches.json`) 및 ALSA 패치 규칙(`patches/asound_patch.json`) 분리
- **영구 HUD/클러스터 TBT + iPod 미디어 브릿지 통합 (`v48`)**
  - `AppProjection` 영구 래퍼(`/app/bin/AppProjection` → `.real/AppProjection`) 및 `AppNavi` 영구 래퍼(`AppNavi.wrap` → `/navi/Bin/AppNavi`) 내장
  - **AA 화면 이탈 vs 세션 종료 분리 (`v48`)**: `CAndroidAutoInterface::stopProjection()` 후킹 제거, `deinitProjection()`, `CAndroidAutoMain::shutdown()`, `GalReceiver::shutdown()`만 후킹하여 홈/지도/후방카메라 이동 시 HUD·미디어·트랙이 지워지지 않도록 수정
  - **ACC-off 웜 스탠바이 고착 수정 (`v47`)**: `emit_idle_clear()` 스핀락 데드락 잠재 버그 수정, 동일 핸들 기반 D-Bus 재연결, `addDiscoveryInfo` 구 데이터 클리어, `onChannelOpened` `RECLEAR_ON_NAV_RECONNECT`, `0x8003 ACTIVE` `0→1` 시 `queue_boot_complete()` 무조건 호출
  - **클러스터 iPod 미디어 정밀화 (`v44`–`v48`)**: `×`, `♡`, `˚` 등 지원 기호 허용, 실측 글자폭 기반 마키 스크롤(`MARQUEE_FIT_WIDTH=214U`, `MARQUEE_END_WIDTH=186U`)로 `Chu♡Chu♡Chu (feat. task)` 등 애매한 길이 문자열이 스크롤 없이 깔끔하게 고정 표시됨
- **설치기 및 진단 개선 (`v1.1`)**
  - `install_gcs_v1.sh`: 콜드 재설치 시 기존 `/usr_data/dh_gcs_v1` 회수 가능 공간 계산 반영, 설치 완료 재부팅 전 `DISABLE_GCS` 자동 해제(`DISABLE_GCS.done`)
  - `post_boot.sh`: `AppProjection`, `AppNavi`, `Xorg`, `dhavn_wm`, `UIStateManagerDaemon` 균등 `-5` 우선순위, `GCS_DIAG` 브릿지/가드 로그 및 MD5 수집 추가
  - 실차 `v1_cold_boot_diag.txt` 검증: `BRIDGE_V48_LOADED`, `NAVI_GUARD_V48_LOADED`, `TX_VERSION_REQ 1.6`, `TX_BOOT_COMPLETE ok=1`, `Watchdog count: 0`, `FreezeFB=0` 활성 확인

## v1.0 (내부 검증 버전)

- `/usr_data/dh_gcs_v1` 격리 오버레이 및 `/etc/rc.d/rc.sysinit` 가역적 1줄 훅 구축
- 3중 안전장치(`UNINSTALL_GCS`, `DISABLE_GCS`, 3-Strike Watchdog) 도입
- G80 2018 GCS UI (`DHPE.KOR.SOP.03.057`), Android Auto 오디오/볼륨/자동재생/알림, G80 2018 전자매뉴얼 통합 (`v28`)
