# Raspberry Pi 5 설치

64비트 Raspberry Pi OS(Bookworm 이상), Raspberry Pi 5, AX1672(USB 0e8d:7961)가 필요합니다. 공식 5V/5A 전원과 능동 냉각을 권장합니다. USB 3 포트에 수신기를 연결하고 제어용 네트워크는 내장 Wi-Fi 또는 Ethernet을 사용하세요. 3A 전원에서는 Pi 5의 USB 전류 예산이 600mA로 제한됩니다([공식 전원 문서](https://www.raspberrypi.com/documentation/computers/raspberry-pi.html)).

```bash
sudo apt-get update
sudo apt-get install -y git
git clone https://github.com/jsky2530/ax1672-vrx.git
cd ax1672-vrx
scripts/setup-pi5.sh
sudo scripts/setup-pi5-usb.sh "$(id -un)"
```

로그아웃 후 다시 로그인하세요(SSH도 다시 접속). AX1672를 3초 이상 분리한 뒤 USB 3 포트에 다시 연결하고 실행합니다.

```bash
scripts/run-pi5.sh
```

터미널에 표시되는 토큰 포함 URL/QR로 접속하세요. HDMI 화면에서는 Pi의 Chromium을, 원격에서는 같은 LAN의 노트북/휴대폰 브라우저를 사용합니다. 기본 포트는 8167입니다. 토큰은 접속 권한이므로 공유 범위를 제한하고 인터넷에 포트를 공개하지 마세요.

채널을 선택하고 수신을 시작하세요. Best 다이버시티와 40 MS/s부터 확인하고 처리 속도가 부족하면 단일 경로/20 MS/s를 비교하세요. 20 MS/s 설정은 호스트 처리량을 줄이지만 AX1672 USB 전송량이 절반이 되는 것은 아닙니다. 냉각, USB 연결, CPU 사용률, 실제 수신 FPS를 함께 확인하세요.

## 기능과 한계

- 공용 Linux 수신기: 아날로그 영상, Best/RSSI/MRC 선택, 채널 제어, 브라우저 표시, 로그, MP4 녹화.
- 데스크톱 MP4 녹화는 현재 영상 전용이며 시스템 FFmpeg를 사용합니다. Android의 수신 오디오 포함 녹화와 다릅니다.
- 브라우저 MJPEG 표시와 네트워크 전송은 추가 지연이 있습니다. Android의 프런트 버퍼 표시 및 120Hz/G2G 실측치는 Pi의 성능을 보장하지 않습니다.
- HDZero 및 라인 선택 합성은 Pi 지원 검증 대상에 포함하지 않습니다.
- GitHub ARM64 CI는 빌드와 소프트웨어 테스트입니다. 실제 Pi 5 USB/RF 수신·열·전원·프레임률·지연 검증은 별도로 필요합니다.
- CI 산출물은 Ubuntu runner용입니다. Raspberry Pi OS에서는 설치 스크립트로 직접 빌드하세요.

로그는 `logs/`, 녹화는 `recordings/`에 저장됩니다. 종료는 터미널에서 Ctrl+C입니다. USB 접근 오류는 `id`에서 ax1672 그룹과 재로그인을 확인하고, `lsusb`에서 장치를 확인하세요. 드라이버 설정은 mt7921u 계열 USB Wi-Fi에 영향을 줍니다. Wi-Fi 용도로 복원하려면 아래 명령 후 장치를 다시 연결하세요.

```bash
sudo scripts/setup-device.sh --restore
```

업데이트:

```bash
git pull --ff-only
scripts/setup-pi5.sh
```

## 실기 점검 및 성능 설정 (2026-12-21)

Pi 5에서 AX1672 단일 경로 5805 MHz / 40 MS/s 수신을 약 60 fps, USB recovery 0회로 확인했습니다(짧은 테스트). Combine은 기본 USB burst 0에서 약 27 MS/s와 초당 수백 회의 recovery로 영상이 나오지 않았습니다. burst 15 + cacheable USB 버퍼에서는 영상이 나오지만 GUI/복조 부하가 겹치면 recovery와 프레임 저하가 남습니다. **Combine의 안정적인 60 fps 동작을 보장하지 않습니다.**

Pi 5에서 두 경로 수신을 시작하면 서버가 정확히 일치하는 AX1672 USB 설명자만 확인해 burst 15를 적용합니다. 실제 읽은 설명자와 RAM이 다르면 쓰지 않고 중단합니다. 다른 동글이 함께 있거나 다른 프로그램이 장치를 사용 중이면 중단합니다. 재인식 중 USB 주소가 바뀔 수 있습니다. 전원 제거 시 원복되며, 펌웨어 플래시를 변경하지 않습니다. 이 동작을 끄려면 `VRX_PI_USB_BURST=0 scripts/run-pi5.sh`로 실행합니다.

수신을 멈춘 상태에서 수동 적용/복원:

```bash
scripts/setup-pi5-burst.py
scripts/setup-pi5-burst.py --restore
```

설치 스크립트는 수신 스레드 우선순위 권한을 설정합니다. 수동으로 다시 빌드한 경우에는 **빌드 후** 다음 명령으로 복구하세요. 이 권한은 수신 실행 파일에만 적용되며 root 실행은 필요 없습니다. 바이너리를 다시 빌드하면 다시 부여해야 합니다.

```bash
sudo /usr/sbin/setcap cap_sys_nice=ep "$PWD/build/app/ax1672_rx"
# 권한 제거: sudo /usr/sbin/setcap -r "$PWD/build/app/ax1672_rx"
```

`직접 영상 표시`가 기본입니다. MJPEG를 캔버스에 재복사하는 단계를 생략합니다. 기존 30/60/120Hz 캔버스 표시를 비교하려면 체크를 끄세요. JPEG는 빠른 정수 DCT를 사용하고, 데스크톱 IQ 대기는 8ms 기준으로 오래된 작업을 버려 CPU 과부하 때 지연 누적을 제한합니다. 버린 샘플은 연속 데이터로 위장하지 않고 디코더에 유실로 전달됩니다. 이 값은 USB 이전 버퍼링이나 카메라·모니터 지연을 포함하지 않습니다. G2G 개선량은 외부 실측이 필요합니다.

### 추가 부하 검증

USB 수신 완료 버퍼를 다시 복사하지 않고 소유권을 교환하도록 ARM Linux 경로를 변경했습니다. 복사 원본과 소비 중인 버퍼가 겹치지 않도록 기존 큐 점유·대여·취소 규칙을 유지하며, USB 소유권/할당 실패/취소 테스트 및 ASan/UBSan 검사를 통과했습니다. 원본 서브모듈은 수정하지 않고 빌드 폴더에 검증된 변형 소스를 생성합니다.

`run-pi5.sh`는 `VRX_USB_RT=1`을 기본으로 설정합니다. 권한이 있으면 USB 이벤트 스레드만 SCHED_RR 우선순위 1로 실행하며 복조/JPEG는 일반 스케줄링을 유지합니다. 권한이 없으면 일반 스케줄링으로 계속하고 로그에 표시합니다. 비교/해제는 `VRX_USB_RT=0 scripts/run-pi5.sh`입니다. 단순한 CPU 고정 배치는 기본 설정에 넣지 않았습니다.

VTX를 끈 상태에서 실제 두 경로 USB 수신과 합성 MRC 복조를 동시에 실행한 짧은 부하 시험에서 USB recovery 0회를 확인했습니다. 합성 영상은 약 60fps로 복조되었지만 부하 중 일부 IQ/복조 샘플 유실도 확인되어, 완전한 무손실 동작이나 실제 RF 화질을 보장하지 않습니다. 이전 실제 RF 테스트 이후 송신기가 꺼졌으므로, 최종 버전의 VTX 수신 화질과 G2G 지연은 다시 확인해야 합니다.

### 두 경로 복조의 캐시 사용 개선

두 경로의 IQ 분리 → 합성 → FM 복조를 4,096샘플 단위로 처리합니다. 복조기의 기존 DC 추적 단위와 합성기의 블록 경계를 유지하면서, 큰 부동소수점 버퍼를 여러 번 읽는 비용을 줄입니다. 전력/클리핑 측정은 기존 16샘플 간격과 임계값을 유지하고 정수 누적을 사용하며 ARM64에서는 NEON으로 처리합니다.

카메라 없이 PAL OSD만 송신한 짧은 실기 비교에서 MRC의 알려진 샘플 유실 비율은 약 26%에서 약 10%로 줄었고, IQ 큐 대기 중앙값은 약 3.9ms에서 1.7ms로 줄었습니다. 복조 약 50fps, JPEG 약 49fps, USB recovery 0회였습니다. 이는 동일 환경의 순차 측정이며 장시간 안정성이나 실제 카메라 화질/G2G 측정 결과가 아닙니다. RSSI/Best/MRC 합성 신호 재생과 반복 시작/중지, 스펙트럼 요청도 별도로 확인합니다.

실제 송신기를 짧게 켜서 비교하려면 서비스가 실행 중인 Pi에서 주파수를 맞춘 후 실행하세요:

```bash
python3 scripts/check-pi-short.py
```

Single / Best / MRC를 각각 약 10초씩 측정하고 상태 기록·스냅샷을 `artifacts/short-check-날짜-시간/`에 저장한 뒤 수신을 중지합니다. 모드 전환 시간은 추가될 수 있습니다. **송신기 전원은 끄지 못하므로 발열을 확인하고 직접 꺼야 합니다.** 기록에는 호스트 내부 큐 시간만 포함되며 G2G는 외부에서 측정해야 합니다.

## HDMI 모니터용 네이티브 프로그램

`ax1672_viewer`는 기존 수신/복조를 재사용하고 SDL2 OpenGL ES 텍스처로 직접 표시합니다. JPEG 압축·HTTP·브라우저 캔버스를 거치지 않습니다. 최신 영상 상태 하나만 유지하며 기본적으로 복조가 끝난 줄부터 부분 갱신합니다. 대기 중인 변경 영역은 합쳐 처리합니다. 웹 수신과 동시에 동글을 사용할 수 없으므로 실행 스크립트가 웹 수신만 먼저 중지합니다.

```bash
sudo apt-get install libsdl2-dev libsdl2-ttf-dev
scripts/build-native.sh
python3 scripts/install-native-desktop.py
# 관리자 설치 없이 기존 OS 라이브러리와 사용자 폴더 패키지를 사용하려면:
# scripts/build-native.sh --user-deps
```

라파 데스크톱의 **AX1672 Native Monitor**를 실행하거나, 라파 GUI 터미널에서:

```bash
scripts/run-native.sh
# 기본값: 5805 MHz(A4), Best, 40 MS/s, gain 4, 전체화면, 4:3
scripts/run-native.sh --frequency 5805000000 --diversity 3 --windowed
```

| 키 | 동작 |
|---|---|
| F | 전체화면/창 |
| A | 4:3 비율 유지/화면에 늘리기 |
| D | Single → RSSI → Best → MRC (수신 재시작) |
| C | 콤 필터 전환 (수신 재시작) |
| V | VSync 전환 |
| H | 상태/조작 안내 숨기기 |
| L | 부분 출력 STRIPS / 완성 프레임 FULL 비교 |
| ← / → | 주파수 1 MHz 변경 |
| [ / ] | 이득 감소/증가 |
| Esc / Q | 종료 |

`decode`는 복조 FPS, `update`는 새 영상/부분 영상을 렌더러에 제출한 횟수입니다. 원본 FPS 또는 물리 화면 표시 횟수와 같지 않습니다. `CPU wait`는 최신 줄의 복조 완료 후 제출까지이며 GPU/컴포지터/모니터 표시 지연과 카메라/RF 지연을 포함하지 않습니다. 기본 VSync 요청은 꺼져 있으나 Wayland 컴포지터의 동기화 정책까지 우회하지는 않습니다. 실제 HDMI 주사율은 데스크톱 화면 설정 또는 `wlr-randr`에서 확인합니다. 이 프로그램은 첫 버전으로 녹화/오디오 출력 UI는 포함하지 않습니다.

수신 우선순위 권한 및 CPU 기본 최대 클럭 유지(오버클럭 아님):

```bash
sudo scripts/setup-native-performance.sh
# CPU governor만 원복; 재부팅해도 CPU governor 변경은 사라짐
sudo scripts/setup-native-performance.sh --restore
# 수신 우선순위 권한도 제거하려면
sudo /usr/sbin/setcap -r build/app/ax1672_viewer
```

바이너리를 다시 빌드하면 권한 부여를 다시 실행해야 합니다. CPU governor 변경은 시스템 전체에 적용되며 소비전력과 발열이 늘 수 있습니다. 클럭 상한·전압·부팅 설정은 수정하지 않습니다.

2026-12-22 Pi 5 가상 출력에서 MRC 합성 영상 재생 약 60fps 제출과 화면을 확인했습니다. 실제 HDMI 모니터와 카메라 신호의 G2G는 별도 측정이 필요합니다.

### 부분 출력 및 마우스 조작

마우스를 움직이거나 클릭하면 아래쪽 조작 버튼이 나타납니다. 버튼이 숨겨져 있을 때 첫 클릭은 버튼만 표시하고 설정을 변경하지 않습니다. 주파수/이득, 다이버시티, 콤 필터, VSync, STRIPS/FULL, 비율, 전체화면, 상태 표시, 종료를 클릭으로 조작할 수 있습니다. 4초 동안 조작하지 않으면 버튼이 숨겨집니다.

부분 출력은 먼저 복조한 줄을 먼저 표시하므로 위아래가 서로 다른 촬영 시점일 수 있습니다. 비교용 완성 프레임 방식은 `--full-frames` 또는 `Strips / Full` 버튼입니다. 출력 갱신 상한은 현재 모니터 주사율에 맞춰 최대 240Hz로 선택하며 `--max-updates 120`처럼 지정할 수도 있습니다. 이는 하드웨어 프런트 버퍼 직접 쓰기나 Wayland 컴포지터 우회 기능은 아닙니다.

실행 스크립트는 Wayland에서 활성 모니터가 하나일 때, 현재 해상도에서 모니터가 광고하는 최대 240Hz 이하 모드를 선택합니다. 사용자 지정 타이밍이나 오버클럭은 사용하지 않습니다. `VRX_HIGH_REFRESH=0 scripts/run-native.sh`로 자동 선택을 끌 수 있습니다. 원래 주사율은 데스크톱 화면 설정에서 선택합니다.

2026-12-22 연결 모니터가 1080p 60Hz로 작동 중인 것을 확인하고 지원 목록의 240Hz 모드로 전환했습니다. 부분 출력의 최종 프레임 재구성 결과가 기존 완성 프레임과 같음을 테스트했고, 합성 신호에서 약 60fps 복조 / 약 180Hz 부분 갱신 제출을 확인했습니다. 실제 G2G 개선량은 변경 후 외부 재측정이 필요합니다.

## Direct HDMI: 데스크톱 합성 우회 및 처리 시간 계측

바탕화면의 **AX1672 Direct HDMI** 또는 `scripts/run-direct.sh`는 SDL2의 KMSDRM 출력으로 실행합니다. 일반 **AX1672 Native Monitor**는 기존 Wayland 경로로 남아 있습니다. 직접 출력은 현재 데스크톱을 종료하지 않고 임시 Linux VT로 전환하며, 종료하면 기존 VT와 확인 가능한 디스플레이 모드를 복원합니다. 하나의 모니터가 연결된 구성을 지원합니다.

관리자 인증은 VT 전환과 세션 감독에만 사용합니다. 수신/렌더러는 원래 일반 사용자로 실행하며 root로 실행하지 않습니다. 영구 sudo 권한 예외는 만들지 않습니다. 비밀번호가 필요하면 실행 터미널과 기존 Squeekboard 화상키보드로 입력할 수 있습니다. 클릭 조작과 `Quit`는 그대로 사용할 수 있습니다.

```bash
scripts/run-direct.sh
# 현재 해상도의 지원 모드 중 120Hz 이하로 비교
scripts/run-direct.sh --refresh 120
# 외부에서 중지하고 데스크톱으로 복귀
sudo python3 scripts/direct-kms-session.py --stop
```

매 실행 로그는 `logs/direct-kms-날짜-시간.log`에 저장합니다. 영상 신호가 없어도 상태 로그가 갱신되며, 약 20초 이상 갱신이 멈추면 수신 프로세스를 종료하고 데스크톱으로 복귀합니다. 종료에 응답하지 않으면 약 5초 뒤 해당 사용자의 수신 프로세스를 강제 종료합니다. 로그 저장 실패도 복구 조건이 될 수 있습니다. 장치 자체의 전원 문제까지 복구하는 기능은 아닙니다.

### 외부 구현에서 확인한 내용

- [fpvDROID front_buffer.cpp](https://github.com/Auburn/fpvDROID/blob/96a5739442faa0f6a9e19c493af472d155a7101e/native/render/front_buffer.cpp): 부분 영상 출력에 더해 EGL 단일 버퍼/자동 갱신 확장을 사용할 수 있는지 확인합니다. 현재 Pi 5의 V3D EGL에서는 `EGL_KHR_mutable_render_buffer`와 `EGL_ANDROID_front_buffer_auto_refresh`가 없음을 실기로 확인했습니다. 따라서 Android 전용 프런트 버퍼 코드를 지원된다고 가정해 적용하지 않았습니다.
- [SDL2 KMSDRM 출력 구현](https://github.com/libsdl-org/SDL/blob/SDL2/src/video/kmsdrm/SDL_kmsdrmopengles.c): GBM/EGL 버퍼를 DRM에 전달하고 페이지 전환 완료 후 이전 버퍼를 반환합니다. VSync가 꺼져 있고 드라이버가 지원할 때 비동기 페이지 전환을 요청합니다. 이 기존 백엔드를 사용해 데스크톱 컴포지터를 우회합니다. 프런트 버퍼에 직접 덮어쓰는 방식은 아닙니다.
- [SDL2 double-buffer 힌트](https://wiki.libsdl.org/SDL2/SDL_HINT_VIDEO_DOUBLE_BUFFER): 지원 백엔드에 이중 버퍼 사용을 요청합니다. 힌트와 VSync 옵션만으로 실제 모니터 표시 시점을 알 수는 없습니다.

### 로그의 시간 값

`render_timing` JSON은 1초 단위 표본 수와 p50/p95/최댓값을 기록합니다.

| 값 | 의미 |
|---|---|
| `event_wait_ms` | SDL 입력 대기 호출 시간 |
| `mailbox_copy_ms` | 최신 변경 영역을 표시 버퍼로 복사하는 시간 |
| `upload_ms` | 텍스처 업데이트 호출 시간 |
| `draw_submit_ms` | 렌더 명령 구성과 SDL 명령 제출 시간 |
| `present_call_ms` | 버퍼 교환 함수가 반환될 때까지의 시간; 실제 표시 완료가 아님 |
| `latest_row_age_ms` | 가장 최근 부분 영상 콜백부터 렌더 제출까지 |
| `pending_batch_age_ms` | 합쳐 처리한 변경 영역 중 최초 대기 시작부터 제출까지 |
| `gpu_finish_wait_ms` | `--gpu-probe` 진단 옵션에서만 GPU 완료를 기다린 시간 |
| `scanout_ms`, `g2g_ms` | 측정하지 못하므로 `null` |

`--gpu-probe`는 `glFinish`로 GPU를 기다리므로 실행 동작을 바꿉니다. 진단 비교용이며 평상시에는 사용하지 않습니다. 내부 타이머를 G2G 개선량으로 해석하면 안 됩니다.

## 실험적 프런트 버퍼 출력

```sh
scripts/build-native.sh --front-buffer --user-deps
sudo /usr/sbin/setcap cap_sys_nice=ep build/front-buffer/ax1672_viewer
python3 scripts/install-native-desktop.py
scripts/run-direct.sh --front-buffer
```

별도 `build/front-buffer/`에 빌드하며, 기존 Direct HDMI 실행 파일은 유지합니다.
바탕화면의 **AX1672 Front Buffer HDMI**로 실행할 수 있습니다. 종료하면
감독 프로세스가 데스크톱으로 복귀시킵니다. 초기화 실패 시에도 종료·복원하며,
기존 **AX1672 Direct HDMI**로 다시 실행할 수 있습니다.

SDL은 최초 HDMI 모드 설정, 입력, 커서에만 사용합니다. 이후 영상은 CPU에서
매핑한 XBGR8888 DRM 프레임버퍼에 변경된 줄만 쓰며, VC4가 확대합니다.
버퍼는 화면에 계속 연결돼 있고 줄마다 페이지 플립이나 GPU 그리기를 하지 않습니다.
버튼·상태 표시는 별도 ARGB 화면 레이어입니다. 영상 크기·화면 비율 변경 시에만
레이어 구성을 다시 커밋합니다. 한 개의 활성 디스플레이와 호환 primary/overlay
레이어가 필요합니다. 전체 화면 전용이며 VSync·GPU probe는 사용할 수 없습니다.

이 모드에서는 `--max-updates` 제한 없이 도착한 줄을 바로 반영합니다.
표시되는 update Hz는 메모리 갱신 횟수이며 모니터 주사율이나 새 카메라 프레임 수가
아닙니다. `render_timing`의 backend는 `DRM_FRONT_BUFFER`, `upload_ms`는 직접 줄 복사,
`latest_row_age_ms`는 최신 디코더 콜백부터 복사 완료까지의 시간입니다.
`present_call_ms`, scanout, G2G는 측정하지 않아 null입니다.

표시 중인 메모리를 수정하므로 티어링 또는 줄 경계가 생길 수 있습니다. CPU 쓰기
완료가 실제 픽셀 표시 완료를 뜻하지 않습니다. G2G 개선은 외부 카메라로 같은 화면
위치와 조건에서 확인해야 합니다. `--usb-latency`를 함께 주면 USB 완료 큐 계측도
활성화됩니다. 해당 값 역시 장치 내부·패널 지연을 포함하지 않습니다.

### 2026-12-22 검증 상태

- Pi 5 / V3D 7.1 / 1080p 240Hz에서 persistent scanout 활성화 확인.
- 합성 영상으로 비율 변경, 부분/전체 출력, 다이버시티 전환, 마우스 종료 및
  데스크톱 VT 복원을 검증했습니다. USB 소유권·실패 처리 테스트도 통과했습니다.
- UI를 DMA 메모리에 직접 그릴 때 발생한 약 16ms 처리 구간을 일반 메모리에서
  그린 뒤 복사하도록 변경했습니다. 줄 출력 합성 시험에서 영상 복사 약 0.054ms,
  최신 복조 콜백부터 복사 완료 약 0.65ms였습니다(각 1초 창 p50의 중앙값).
- 사용자는 실제 G2G가 30ms대로 내려갔다고 보고했습니다. 이는 해당 카메라·모니터
  구성의 외부 측정 보고이며, 모든 구성의 보장값이나 위 내부 타이머와 같은 지표가 아닙니다.
- 기존 Direct HDMI와 새 Front Buffer HDMI를 모두 유지합니다. DSI 출력은 미검증입니다.

동일한 합성 MRC 신호/1080p 240Hz의 짧은 순차 비교에서 최신 줄의 제출 대기는 Wayland와 KMS 모두 약 2.5ms였습니다. KMS의 교환 호출 대기는 약 1.9ms였고, GPU 완료 대기를 별도로 켜면 GPU 대기 약 1.9ms / 교환 호출 약 0.05ms로 나뉘었습니다. 직접 출력은 별도의 컴포지터 경로를 없애지만, 이 수치만으로 외부 실측 45~50ms가 얼마나 줄어드는지는 알 수 없습니다. 실제 VTX/카메라를 사용한 외부 재측정이 필요합니다.
