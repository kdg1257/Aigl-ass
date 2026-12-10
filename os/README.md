> **보관됨 (v0, 2026-12-10)**: 명세 v1.0부터 플랫폼이 ESP32-S3로 바뀌어 이 Raspberry Pi용 OS는 더 개발하지 않습니다. 현재 펌웨어는 `../firmware/`를 보세요.

# AiGlass OS (WS3)

AI 안경용 전용 OS 이미지입니다. Raspberry Pi OS Lite(Debian **trixie**, 64-bit)를 pi-gen으로 다시 빌드하고 `stage-aiglass` 단계를 더해서, **SD카드에 굽고 켜면 바로 HUD 앱이 뜨는** `aiglass-os-<날짜>.img.xz`를 만듭니다. 기준 명세는 `docs/ARCHITECTURE.md` v0.4의 §4, §7.1~7.3, §9입니다.

## 폴더 구성

| 경로 | 내용 |
|---|---|
| `build.sh` | Docker로 pi-gen을 돌려서 `deploy/aiglass-os-YYYY-MM-DD.img.xz`(+ `.sha256`)를 만듦 |
| `install.sh` | 이미지 없이 이미 설치된 Pi OS Lite에 같은 설정을 적용하는 대안 |
| `config.aiglass` | pi-gen 설정 (호스트명 `aiglass`, 사용자 `aiglass`, SSH 켜짐, cloud-init 꺼짐, KR, Asia/Seoul) |
| `packages.txt` | apt 패키지 목록 (이미지와 install.sh가 함께 사용) |
| `pi-gen/stage-aiglass/` | pi-gen 커스텀 스테이지 |
| `scripts/aiglass-setup.sh` | 실제 설정 로직: config.txt, 사용자·그룹, 폴더, 폰트, 앱+venv, 서비스 (이미지 빌드와 install.sh가 공유) |
| `rootfs/` | 이미지에 그대로 복사되는 파일들 (아래 표) |
| `tests/` | 첫부팅 Wi-Fi 변환기 테스트(pytest), config.txt 패치 테스트 |

`rootfs/` 안의 파일:

| 파일 | 역할 |
|---|---|
| `/boot/firmware/aiglass.toml` | 사용자 설정 템플릿 (명세 §7.1 그대로, 한국어 주석). 이미 있으면 덮어쓰지 않음 |
| `/etc/systemd/system/aiglass.service` | 앱 실행: `/opt/aiglass/venv/bin/python -m aiglass`, `User=aiglass`, `Restart=always` |
| `/etc/systemd/system/aiglass-firstboot.service` + `/usr/local/sbin/aiglass-firstboot` | NetworkManager가 뜨기 **전에** `aiglass.toml`의 `[wifi]`를 NM 연결로 바꿈 |
| `/usr/local/sbin/aiglass-install-app` | 앱 설치·업데이트 (`/opt/aiglass/app` 복사, venv, `pip install -r requirements.txt`, 서비스 재시작) |
| `/usr/local/sbin/aiglass-readonly` | 읽기전용 루트(overlayfs) 켜기/끄기 |
| `/etc/asound.conf` | I2S 오디오 기본 장치 + 볼륨 컨트롤 `Master` (명세 §7.3) |
| `/etc/polkit-1/rules.d/50-aiglass-power.rules` | `aiglass` 사용자가 sudo 없이 `systemctl poweroff`/`reboot` 가능 (저전압 자동 종료용) |
| `/etc/systemd/journald.conf.d/aiglass.conf` | 로그 크기 제한 (SD카드 쓰기 줄이기) |

## 이미지에 들어가는 것

- **config.txt** (명세 §4): `spi`, `i2c_arm` 켜짐, 내장 오디오 끔, `googlevoicehat-soundcard`, `camera_auto_detect=1`, `gpu_mem=64`, 스플래시 끔, `boot_delay=0`, 블루투스 끔. `# >>> aiglass >>>` 블록으로 관리되고, 기존 `dtparam=audio=on`은 주석 처리됩니다. 여러 번 돌려도 결과가 같습니다.
- **사용자**: 로그인 사용자와 서비스 사용자가 둘 다 `aiglass`이고, 그룹은 `video gpio spi i2c audio render`입니다. `pi` 사용자는 없습니다. 초기 비밀번호는 `aiglass`이고 **첫 로그인 때 바로 바꾸게** 강제됩니다(`chage -d 0`).
- **SSH** 켜짐: `ssh aiglass@aiglass.local`. 빌드할 때 `PUBKEY_SSH_FIRST_USER`를 주면 키 로그인도 됩니다.
- **앱**: 빌드할 때 `../app/`이 `/opt/aiglass/app`으로 복사되고, `/opt/aiglass/venv`(`--system-site-packages`)에 `requirements.txt`가 설치됩니다. picamera2, libcamera, lgpio, gpiozero, spidev, Pillow는 apt에서 옵니다. requirements에 `picamera2`가 있어도 자동으로 건너뜁니다.
- **폰트** `/usr/share/fonts/truetype/aiglass/`: `NanumGothic.ttf`(fonts-nanum 링크)와 `Galmuri11.ttf`, `Galmuri9.ttf`(픽셀 폰트, v2.40.4, SIL OFL, sha256 검증 후 다운로드)가 들어갑니다. 다운로드에 실패하면 경고만 하고 넘어갑니다.
- **TTS/STT**: `espeak-ng` + `espeak-ng-data`(한국어 `ko` 포함)로 오프라인 TTS를 씁니다. 클라우드 STT와 Claude API를 위해 `ca-certificates`와 `fake-hwclock`(RTC가 없어도 TLS가 되게 시계 유지), `systemd-timesyncd`가 들어갑니다.
- **부팅 최적화** (목표 ≤ 25초): 블루투스, hciuart, triggerhappy, ModemManager, apt-daily, man-db, e2scrub 타이머, `NetworkManager-wait-online`, rpi-connect를 끕니다. 앱은 네트워크를 기다리지 않고 바로 뜹니다.
- `/var/lib/aiglass/`는 `aiglass:aiglass` 0750 (사진·로그용).

### 앱(WS4)과의 계약 요약
- 환경변수: `AIGLASS_CONFIG=/boot/firmware/aiglass.toml`, `AIGLASS_DATA=/var/lib/aiglass`, `AIGLASS_FONT_DIR=/usr/share/fonts/truetype/aiglass`, `PYTHONPATH=/opt/aiglass/app`, 작업 폴더 `/opt/aiglass/app`
- 오디오: `arecord -D default -r 16000 -c 1 -f S16_LE`, `aplay -D default`, 볼륨 `amixer -q sset Master 60%`. 하드웨어는 48 kHz/2ch/S32만 되지만 기본 장치가 변환해 줍니다.
- **GPIO16(앰프 SD)은 커널 드라이버가 재생할 때 자동으로 켜고 끕니다. 앱에서 건드리면 안 됩니다.**
- 종료: `systemctl poweroff` (polkit으로 허용)

## 1. 이미지 빌드

준비물: Linux PC(또는 Windows의 WSL2, macOS의 Docker Desktop), Docker, git, 빈 공간 약 20 GB, 인터넷. 시간은 1~2시간 걸립니다(ARM 에뮬레이션).

```bash
cd ai-glasses/os
./build.sh
# 결과: deploy/aiglass-os-2026-12-10.img.xz  (+ .sha256)
```

옵션(환경변수):

```bash
FIRST_USER_PASS='초기비번' \
PUBKEY_SSH_FIRST_USER="$(cat ~/.ssh/id_ed25519.pub)" \
APP_DIR=../app \
./build.sh
```

- `PIGEN_REF`: pi-gen 브랜치. 기본값은 `arm64`입니다(현재 trixie arm64, 2026-11-30 커밋 확인).
- 빌드가 중간에 실패하면 고친 뒤 `CONTINUE=1 ./build.sh`로 이어서 하세요. 처음부터 다시 하려면 `docker rm -v pigen_work`.
- `../app/aiglass`가 없으면 앱 없이 이미지를 만들고 경고를 띄웁니다(나중에 `aiglass-install-app`으로 설치).

## 2. SD카드에 굽기

**Raspberry Pi Imager**(권장)
1. "운영체제 선택" → 맨 아래 "사용자 정의 이미지 사용(Use custom)" → `aiglass-os-*.img.xz`
2. 저장소 선택 → microSD (16 GB 이상)
3. "OS 사용자 지정(customisation)" 질문이 나오면 **"아니요"**를 누르세요. 이 이미지는 cloud-init을 쓰지 않아서 Imager 설정이 적용되지 않습니다. Wi-Fi는 아래 `aiglass.toml`로 넣습니다.

**dd** (Linux/macOS, 장치 이름을 꼭 확인하세요. 잘못 고르면 디스크가 지워집니다)
```bash
xz -dc aiglass-os-2026-12-10.img.xz | sudo dd of=/dev/sdX bs=4M conv=fsync status=progress
```

## 3. 첫 설정

1. 구운 SD카드를 PC에 다시 꽂으면 `bootfs` 드라이브가 보입니다.
2. `aiglass.toml`을 메모장으로 열어서 최소한 다음을 고칩니다.
   - `[wifi]`의 `ssid`, `password` (휴대폰 핫스팟이나 집 공유기, 2.4 GHz)
   - `[ai]`의 `anthropic_api_key`
   - `[stt]`의 `api_key` (기본 openai)
3. 안경에 꽂고 켭니다. 첫 부팅은 파티션 확장 때문에 한 번 재부팅되어 1~2분 걸리고, 그다음부터는 빠릅니다.
4. (선택) SSH: `ssh aiglass@aiglass.local`, 비밀번호 `aiglass` → 새 비밀번호를 정하라고 나옵니다.

- Wi-Fi를 바꾸고 싶으면 `aiglass.toml`만 고치고 다시 켜면 됩니다. `[wifi]`가 바뀐 경우에만 적용되고, `[[wifi.networks]]`로 여러 개를 넣을 수 있습니다(위에 있을수록 우선). 메모장의 BOM이나 CRLF도 괜찮습니다.
- 템플릿 그대로(`MyPhoneHotspot` / `********`)인 항목은 무시됩니다.
- 설정 오류가 있어도 부팅은 계속되고, 원인은 `journalctl -u aiglass-firstboot`에서 볼 수 있습니다.
- `aiglass.toml`에 API 키가 평문으로 저장됩니다. SD카드 관리에 주의하세요.

## 4. 운영

```bash
journalctl -u aiglass -f                 # 앱 로그
sudo systemctl restart aiglass           # 앱 재시작
sudo aiglass-install-app ~/app           # 새 앱 버전 설치 (PC에서 scp -r app aiglass@aiglass.local: 후)
sudo /usr/bin/python3 -I /usr/local/sbin/aiglass-firstboot   # Wi-Fi 설정 즉시 다시 적용
aplay -l                                 # 'sndrpigooglevoi' 카드가 보이면 I2S 정상
speaker-test -D default -c 2 -t wav -l 1
arecord -D default -r 16000 -c 1 -f S16_LE -d 3 /tmp/t.wav && aplay /tmp/t.wav
espeak-ng -v ko "안녕하세요" --stdout | aplay -D default
rpicam-hello --list-cameras              # 카메라 인식 확인
```

### 읽기전용 모드 (선택)
갑자기 전원이 끊겨도 SD카드가 망가지지 않게 루트를 RAM 오버레이로 바꿉니다.

```bash
sudo aiglass-readonly enable && sudo reboot
aiglass-readonly status
sudo aiglass-readonly disable && sudo reboot   # 업데이트·설정 변경 전에
```

- 켜져 있는 동안 `/var/lib/aiglass`(사진, 대화 로그)는 FAT 부트 파티션의 `aiglass-data/` 폴더에 저장돼서 유지됩니다. 나머지 변경은 재부팅하면 사라집니다.
- `aiglass.toml`은 그대로 PC에서 편집할 수 있습니다.
- 앱 업데이트(`aiglass-install-app`)와 apt 작업은 **끈 상태에서** 하세요.

## 5. 대안: 기존 Pi OS Lite에 설치 (`install.sh`)

이미지를 빌드할 환경이 없으면 이 방법을 쓰세요.

1. Raspberry Pi Imager로 **Raspberry Pi OS Lite (64-bit)**를 굽습니다. 이때 OS 사용자 지정에서 Wi-Fi, SSH, 사용자를 설정하세요.
2. PC에서 `scp -r ai-glasses/os ai-glasses/app <사용자>@<호스트>.local:`
3. Pi에서 `sudo ./os/install.sh --app ./app` 를 실행합니다(호스트명도 `aiglass`로 바꾸려면 `--hostname` 추가).
4. `sudo nano /boot/firmware/aiglass.toml` 로 API 키를 넣고 `sudo reboot`

기존 로그인 사용자와 Wi-Fi는 그대로 두고, 서비스용 `aiglass` 사용자(로그인 잠김)를 따로 만듭니다.

## 검증 상태

| 항목 | 결과 |
|---|---|
| pi-gen 브랜치 | `arm64` = trixie arm64 확인 (`RELEASE=trixie`), 옵션 이름은 pi-gen README 기준 |
| googlevoicehat 드라이버 | 커널 소스(rpi-6.12.y)에서 GPIO16 자동 제어, 48 kHz/2ch/S32_LE 고정 확인 → asound.conf 설계 |
| `aiglass-firstboot` | pytest 5개 통과 (템플릿 무시, 다중 네트워크, 한글 SSID, BOM/CRLF, 특수문자 비밀번호, 잘못된 설정, 변경 감지) |
| config.txt 패치 | 실제 Pi OS 기본 config.txt로 테스트, 중복 없이 반복 적용 OK |
| 셸 스크립트 | shellcheck 통과 |
| systemd 유닛 / polkit 규칙 | `systemd-analyze verify` 통과 / JS 규칙 실행 확인 |
| **실제 이미지 빌드** | **아직 못 함**: 작업 환경에서 Debian/Raspberry Pi apt 저장소 접속이 막혀 있습니다. PC에서 `./build.sh`를 처음 돌릴 때 apt 패키지 이름 오류가 나면 알려 주세요. |
| 실기기 부팅 시간 | 하드웨어 조립 후 측정 필요 |

## 문제 해결

- **Wi-Fi가 안 붙음**: 2.4 GHz인지, `country = "KR"`인지 확인 → `journalctl -u aiglass-firstboot`, `nmcli dev wifi list`
- **소리가 안 남**: `aplay -l`에 카드가 없으면 배선(BCLK=GPIO18, LRC=GPIO19, DIN=GPIO21)이나 config.txt를 확인. 볼륨은 `amixer sset Master 70%` (Master는 첫 재생 후 생김)
- **앱이 계속 재시작됨**: `journalctl -u aiglass -b`. 키가 없으면 HUD에 "설정 필요: aiglass.toml"이 뜨는 게 정상입니다.
- **시간이 이상해서 TLS 오류**: 인터넷 연결 후 `timedatectl`로 동기화 확인
