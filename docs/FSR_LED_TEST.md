# Uno 압력센서 2개 또는 3개와 LED 스트립 시험

최종 RailFlow 설계는 차량당 FSR 3개, 차량 LED 10개씩이다. 이 벤치 스케치는 센서 한 개에
LED 10개를 켜고 `LED2` 또는 `LED3` 진단 메시지를 보내므로 Arduino 시리얼 모니터에서 읽는다.
[최종 9채널 RF1와 차량별 LED](VEHICLE_LOAD_LED.md)의 펌웨어와 별개다.

## C0·C1 두 센서 빠른 시험

기존 CD74HC4067 배선에서 C0와 C1을 사용한다. C0는 스트립 1–10번, C1은 11–20번에 표시한다.
아래 배선대로 연결한 뒤 Uno용으로 빌드하고 업로드한다.

```sh
arduino-cli compile --fqbn arduino:avr:uno \
  --output-dir build/arduino-led-c0-c1-test \
  --build-property 'compiler.cpp.extra_flags=-DRAILFLOW_LED_TEST_USE_MUX=1 -DRAILFLOW_LED_TEST_SENSOR_COUNT=2' \
  firmware/railflow_fsr_led_test
arduino-cli upload --fqbn arduino:avr:uno -p /dev/cu.usbserial-XXXX \
  --input-dir build/arduino-led-c0-c1-test firmware/railflow_fsr_led_test
```

시리얼 모니터를 115200 baud, Newline으로 설정한다. `demo`로 두 구간의 초록·주황·빨강을 순환해
점등을 확인한다. 그다음 두 센서 위를 비운 상태에서 `quick`을 보내면 기준값을 잡는다. 누르기 전에는
초록, 기준값보다 ADC가 250 이상 올라가면 주황, 700 이상이면 빨강이다. 누르거나 뗄 때 해당 센서의
구간만 바뀌는지 확인한다. `quick`은 손누름에 따른 원시값 시험이며 실측 보정은 아래 `zero` 절차로 진행한다.

## 기본 3개 시험의 핀과 LED

| 시험용 센서 | Uno 기본 입력 | CD74HC4067 선택 구성 | 스트립의 표시 위치 |
| --- | --- | --- | --- |
| FSR 1 | A0 | C0 | 1–10번 LED |
| FSR 2 | A1 | C1 | 21–30번 LED |
| FSR 3 | A2 | C2 | 41–50번 LED |

## 배선

아래 결선은 **5V WS2812 계열, 800kHz RGB 60픽셀, 개별 주소 지정** 스트립을 기준으로 한다.
스트립 단자 라벨과 정격을 확인한다. `12V / R / G / B`처럼 표기된 일반 RGB 스트립은 다른 구동 회로가 필요하다.
1m·60픽셀 스트립을 자르지 않고 20픽셀씩 세 구간으로 나눈다. USB 시험용 펌웨어는 각 구간의
앞 10개만 밝기 12/255로 켠다. 1번은 `DIN`에 가장 가까운 LED다.

Uno의 USB와 외부 전원을 끄고 결선한다. 센서마다 아래 전압분배 회로를 하나씩 만든다.
두 다리 FSR 저항형 센서를 기준으로 10kΩ을 시험 시작값으로 사용한다. 모듈형 센서라면 핀 라벨과 사양을 먼저 확인한다.

```text
Uno 5V ── FSR ──●── 10kΩ ── Uno GND
                │
                └── Uno A0 / A1 / A2 (센서마다 별도 노드)
```

- **데이터**는 Uno `D6` → 330–470Ω 저항 → 스트립 `DIN` 순서로 연결한다. 저항은 스트립 입력 가까이에 둔다.
- **USB 전원으로 시험할 때**는 스트립 사양이 5V 주소 지정형인지 먼저 확인하고, 위 저밝기 시험용 펌웨어를
  업로드한 뒤 Uno `5V`를 스트립 `5V`, Uno `GND`를 스트립 `GND`에 연결한다. USB의 허용 전류에는
  Uno와 꺼진 픽셀의 대기전류도 포함된다. 가급적 USB 전류계로 `demo`의 소비전류를 확인한다. 보드가
  재시작하거나 USB 전원 경고가 나타나면 분리한다. [Adafruit NeoPixel 전원 및 결선 안내](https://learn.adafruit.com/adafruit-neopixel-uberguide/basic-connections)
- 별도 정전압 5V 전원을 사용하는 구성에서는 스트립을 그 전원에 연결하고, Uno·전원·스트립 GND를
  공통으로 연결한다. 스트립 외부 전원을 켠 뒤 USB를 연결한다.

CD74HC4067을 쓰면 위 센서 측정 노드를 A0~A2 대신 C0~C2에 연결한다. MUX `SIG/COM→A0`,
`S0/S1/S2/S3→D2/D3/D4/D5`, `EN→GND`, `VCC→5V`, `GND→공통 GND`를 사용한다.
이 모드에서는 펌웨어를 `RAILFLOW_LED_TEST_USE_MUX=1`로 빌드한다. 기본 업로드는 A0~A2 직결이다.
CLI에서는 `compile`에 `--build-property compiler.cpp.extra_flags=-DRAILFLOW_LED_TEST_USE_MUX=1`을 추가하고
그 결과물을 업로드한다.

## 업로드와 순서

Arduino IDE에서 **Arduino Uno**와 실제 USB 포트를 선택하고 [시험 스케치](../firmware/railflow_fsr_led_test/railflow_fsr_led_test.ino)를 연다.
라이브러리 관리자에서 [Adafruit NeoPixel](https://github.com/adafruit/Adafruit_NeoPixel)을 설치한다.
시리얼 모니터는 **115200 baud**와 **Newline**으로 설정한다.

```sh
arduino-cli lib install "Adafruit NeoPixel"
arduino-cli compile --fqbn arduino:avr:uno firmware/railflow_fsr_led_test
arduino-cli upload --fqbn arduino:avr:uno -p /dev/cu.usbserial-XXXX firmware/railflow_fsr_led_test
```

1. `demo`를 보낸다. 각 구간의 LED 10개가 초록·주황·빨강을 돌려가며 표시한 뒤 센서 모드로 돌아온다.
   진단 출력에는 `DEMO`로 표시되며 센서의 실측값을 뜻하지 않는다.
   점등 여부가 불분명하면 `pixel`을 보낸다. `DIN`에 가장 가까운 LED 하나만 밝기 48/255의
   빨강으로 6초 동안 켠다. 로그의 `PIXEL complete`는 펌웨어가 명령을 마쳤다는 뜻이며,
   실제 점등 여부는 스트립에서 확인한다.
2. 받침판만 올리고 세 센서에 시험 물체가 없는 상태에서 `zero`를 보낸다. 받침판을 포함한 기준값을 기록한다.
3. 센서 1에 주황이 켜질 하중을 안정적으로 올리고 `orange 1`을 보낸다.
   빨강이 켜질 더 큰 하중을 올리고 `red 1`을 보낸다. 센서 2와 3도 같은 방법으로 진행한다.
4. 하중을 올리고 내리면서 해당 구간의 **초록 → 주황 → 빨강**과 복귀를 확인한다.
   각 경계가 직전 보정점보다 적어도 8 ADC 커야 수락된다. 경계에서 흔들릴 때 깜빡임을 줄이도록
   내려오는 방향에는 4 ADC의 복귀 여유를 둔다.

```text
zero
orange 1
red 1
orange 2
red 2
orange 3
red 3
```

이 순서는 누르는 강도로 동작 시험을 할 때 사용한다. 무게를 함께 보려면 두 경계 모두 실제 잰 추의
그램 값을 입력한다. 예를 들어 **실제로 50g과 90g 추를 사용했을 때** `orange 1 50`과
`red 1 90`을 입력한다. 빨강 기준은 센서와 모형에 적용할 목표 하중에 맞춰 정한다.
기존 최종 설계의 1kg 기준은 차량 전체에 해당하므로 이 시험의 개별 센서에 적용하지 않는다.

보정된 범위의 `approx_g`는 무하중·주황·빨강 세 점 사이의 구간별 선형 근사값이다.
빨강 기준을 넘으면 `g_above_reference`와 사용한 기준추를 출력한다. 실제 무게값을 외삽하지 않는다.
그램을 생략하면 ADC와 색만 표시한다. 세 점이 모두 유효해지기 전에는 해당 LED 구간을 끈다.
`zero`로 센서 보정을 초기화한다. 센서의 `orange`를 다시 기록하면 그 센서의 `red`도 다시 기록한다.
USB 재연결, 리셋 또는 시리얼 모니터가 보드를 재시작하면 보정을 다시 수행한다.

## 2026-11-26 확인 범위

A0~A2 직결용과 C0~C2 MUX용을 Uno 대상으로 컴파일했다. 연결된 Uno에 올린 것은 직결용이다.
Uno만 연결한 상태에서 시리얼로 미보정 구간 OFF, 명령 검증, `demo` 세 구간의 색 순환과
센서 모드 복귀를 확인했다. 새 직결용 스케치의 부팅 메시지에서 구간당 10픽셀, 밝기 12/255를
확인했고 `demo`의 세 단계와 센서 모드 복귀를 다시 검사했다. 하중별 색과 추정값 경계 및
10픽셀 구간은 `PressureLedLogicTests`에서 확인했다.
LED 실물 점등과 FSR 실측 확인은 센서와 스트립을 연결한 뒤 진행한다.
