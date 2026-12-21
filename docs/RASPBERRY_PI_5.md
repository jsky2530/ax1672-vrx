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
