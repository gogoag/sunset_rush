# Sunset Rush 3D

Cardputer-Adv의 ESP32-S3용 1인 레이싱 게임입니다. 해질녘 해안 도로, 두 개의 현수교와 네온 터널로 이어지는 1.28km 코스를 세 바퀴 달립니다. 여섯 대 중 마지막 자리에서 출발해 앞차 다섯 대를 추월하세요.

![게임 코드에서 직접 생성한 PC 미리보기](build/SunsetRush.gif)

## PC에서 플레이하기

[Windows 실행 파일](build/SunsetRush-PC.exe)을 열고 **Enter**를 누릅니다. 설치나 USB 연결은 필요 없습니다. PC판은 같은 게임 로직과 그래픽을 쓰며 렌더링은 C++로 실행됩니다. 소리는 기기판에서 재생됩니다.

위 GIF는 PC 렌더러에서 찍은 15초짜리 자동 주행 영상입니다. 240×135 화면을 3배로 확대했고 출발 카운트다운을 줄였습니다. 터널을 빠져나오면 두 번째 다리로 장면이 한 번 건너뜁니다.

| 동작 | Cardputer-Adv | Windows |
| --- | --- | --- |
| 출발, 완주 후 재도전 | Enter | Enter |
| 가속 | W 또는 `;` | W 또는 ↑ |
| 브레이크 | S 또는 `.` | S 또는 ↓ |
| 왼쪽, 오른쪽 | A, D 또는 `,`, `/` | A, D 또는 ←, → |
| 부스트 | 가속 중 Space | 가속 중 Space |
| 정지, 계속 | P | P |
| 즉시 재시작 | R | R |
| 음소거 | M | 기본 무음 |
| 창 닫기 | 해당 없음 | Esc |

- 출발 신호 전에 가속을 눌러 둬도 됩니다. 코너에서는 짧게 여러 번 조향하고 급커브가 보이면 가속을 늦추세요.
- 속도계 아래의 청록색 막대가 부스트 잔량입니다. 도로 위에서 Space를 놓으면 회복합니다. 갓길에 나가거나 앞차를 뒤에서 들이받으면 속도가 떨어집니다.
- 미니맵에서 빨간 점이 내 차입니다. 결승 화면은 순위와 각 랩 시간, 총 시간, 실행 중 최고 기록을 보여줍니다. 종료하면 기록이 초기화됩니다.

## 기기판

[SunsetRush-Cardputer-Adv-SD.bin](build/SunsetRush-Cardputer-Adv-SD.bin)은 ESP32-S3용 앱 이미지입니다. 부트로더와 파티션 테이블은 포함하지 않습니다. 게임은 기존 소프트폰과 별개의 펌웨어입니다.

**기기에 설치하면 현재 실행 중인 앱이 교체될 수 있습니다.** M5Launcher를 쓰는 Cardputer-Adv에서는 위 앱 이미지를 FAT32 microSD에 복사하고 런처에서 SD → 파일 이름 → Install을 선택합니다. 앱 이미지를 플래시 0번지에 쓰지 마세요. 이 프로젝트의 빌드 스크립트는 USB 업로드를 수행하지 않습니다.

이번 빌드는 기기에 올리지 않았습니다. 새 그래픽의 실기 프레임 속도와 오디오는 확인 전입니다.

## 렌더러

- [transform_s3.S](src/transform_s3.S)에서 Xtensa LX7의 단정밀도 FPU와 하드웨어 루프로 도로 중심점과 횡방향 벡터를 카메라 좌표로 변환합니다. 코스의 연결 지점은 연속된 두 묶음으로 처리합니다.
- [scene.cpp](src/scene.cpp)는 도로의 종단 경사와 코너 안쪽으로 기울어지는 횡단 경사를 계산합니다. 카메라는 조향, 속도와 전방 곡률에 맞춰 차 뒤에서 회전합니다. 코스, 주탑, 케이블, 터널과 야자수가 차량과 같은 좌표계에서 움직입니다.
- [car.cpp](src/car.cpp)는 단면을 연결한 차체와 팔각형 타이어, 유리창, 스포일러, 후미등을 원근 투영합니다. 19m 밖의 경쟁차는 단순화한 모델로 그립니다. 터널에 들어가면 차체의 색과 반사광도 바뀝니다.
- [view.cpp](src/view.cpp)는 카메라 가까이 다가온 다각형을 투영 전에 자릅니다. 도로는 먼 구간부터 그려 별도 깊이 버퍼를 쓰지 않습니다. [horizon.cpp](src/horizon.cpp)에서는 하늘, 산맥, 해안과 수면의 움직임에 시차를 줍니다.
- [raster.cpp](src/raster.cpp)가 삼각형을 정렬하고 변의 기울기를 계산합니다. [raster_s3.S](src/raster_s3.S)는 16.16 고정소수점으로 양쪽 변을 따라가며 가로 범위를 자르고 픽셀을 채웁니다. 16바이트 경계 안쪽은 `ee.vst.128.ip`로 RGB565 여덟 픽셀씩 씁니다. 가장자리는 16비트 단위로 씁니다.
- [sunset_rush.ino](sunset_rush.ino)는 64,800바이트의 내부 DMA 프레임 버퍼를 할당합니다. 여유가 있으면 두 장을 번갈아 사용합니다. PSRAM을 요구하지 않습니다. 렌더링 목표는 30 FPS이며 주행 계산은 10ms 간격입니다.
- 부팅 시 두 ASM 함수의 출력을 각각 C++ 기준값과 비교합니다. 불일치한 함수만 C++로 전환됩니다. USB 직렬 모니터를 115200으로 열고 `?`를 보내면 약 3초 이내에 두 렌더링 경로와 메모리, 최근 FPS의 10배 값, 평균 그리기 시간(μs)을 출력합니다. 평균 그리기 시간에는 LCD 전송 대기가 포함되지 않습니다.

## 소스 빌드

Arduino ESP32 3.3.8, M5Cardputer 1.1.1, M5Unified 0.3.0, M5GFX 0.3.0을 사용했습니다. 보드는 M5Cardputer, Flash 8MB, 파티션 default_8MB, USB CDC On Boot Enabled입니다. PowerShell에서 이 폴더를 열어 실행합니다.

```powershell
# 의존성이 준비된 경우
.\tools\build.ps1
# 라이브러리가 별도 디렉터리에 있는 경우
.\tools\build.ps1 -Libraries 'C:\path\to\libraries'
```

스크립트는 속도 최적화 `-O2`로 컴파일한 뒤 맵 파일에 두 ASM 함수가 링크됐는지 검사해 SD용 앱을 만듭니다. 직접 설치할 라이브러리가 필요하면 Arduino CLI에서 다음 명령을 사용할 수 있습니다.

```powershell
$index = 'https://espressif.github.io/arduino-esp32/package_esp32_index.json'
arduino-cli core update-index --additional-urls $index
arduino-cli core install esp32:esp32@3.3.8 --additional-urls $index
arduino-cli lib install --no-deps M5Cardputer@1.1.1 M5Unified@0.3.0 M5GFX@0.3.0
```

### Windows 빌드와 테스트

MinGW-w64 g++ 13.3, C++17 기준입니다. `play.ps1`은 `-BuildOnly`를 생략하면 빌드 후 게임 창을 엽니다.

```powershell
.\tools\play.ps1 -BuildOnly
g++ -std=c++17 -O2 -Wall -Wextra -Werror -ftrapv tools/check.cpp src/*.cpp -o build/check.exe
.\build\check.exe
g++ -std=c++17 -O2 tools/preview.cpp src/*.cpp -o build/preview.exe
.\build\preview.exe build/SunsetRush.gif
```

자동 테스트는 키 입력으로 가속, 조향, 제동, 부스트, 정지, 충돌, 음소거, 재시작과 세 차례의 완주를 확인합니다. 256개 구간의 도로 양 끝, 근접 추월, 랩 경계에서 시점을 바꿨다가 되돌려 같은 화면이 재현되는지도 검사합니다. 각 프레임을 그린 뒤 버퍼 앞뒤의 보호 영역과 미갱신 픽셀을 확인합니다. 테스트 기록은 시뮬레이션 시간이며 보드 성능을 나타내지 않습니다.
