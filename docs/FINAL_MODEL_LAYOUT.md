# RailFlow 캡스톤 최종 모형 사양 (2026-11-26)

## 사용자 확정 사양

| 항목 | 내용 |
| --- | --- |
| 편성 | 3량 (CAR1~CAR3) |
| 한 차량 길이 | 25 cm |
| 한 차량 폭 | 15 cm |
| 한 차량 높이 | 약 15 cm (제작 목표) |
| 차체 길이 합계 | 75 cm (연결기·차량 간 틈 제외) |
| FSR 모델 | FSR402 |
| FSR 배치 | 차량마다 **삼각형의 세 꼭짓점에 1개씩** |
| FSR 총수 | 3량 × 3개 = **9개** |
| FSR 간격 | **미확정**. 임의의 고정 간격/좌표를 사용하지 않음 |

### 상면 배치 (개념도, 축척 아님)

```text
           <------------- 차량 길이 25 cm ------------->
           +-------------------------------------------+
CAR1       | FSR1(C0)                       FSR2(C6)   | 폭 15 cm
           |               FSR3(C1)                    |
           +-------------------------------------------+
           +-------------------------------------------+
CAR2       | FSR1(C2)                       FSR2(C7)   | 폭 15 cm
           |               FSR3(C3)                    |
           +-------------------------------------------+
           +-------------------------------------------+
CAR3       | FSR1(C4)                       FSR2(C5)   | 폭 15 cm
           |               FSR3(C8)                    |
           +-------------------------------------------+
```

그림의 삼각형 방향과 간격은 설명용이다. 실제 장착 좌표, 센서 번호의 꼭짓점 대응,
하중 전달 구조는 제작 단계에서 정한다.

## 코드/배선 채널 계약

PC의 `TrainLayout.hpp`와 Uno 스케치는 [공통 채널 표](../firmware/railflow_fsr_uno/FsrChannelLayout.hpp)를 사용한다.
`channelIndex(car, sensor)`는 0부터 시작하는 호차와 센서 번호를 실제 MUX 채널로 바꾼다.

| 차량 | 센서 번호 | MUX | RF1 ADC |
| --- | --- | --- | --- |
| CAR1 | FSR1, FSR2, FSR3 | C0, C6, C1 | adc0, adc6, adc1 |
| CAR2 | FSR1, FSR2, FSR3 | C2, C7, C3 | adc2, adc7, adc3 |
| CAR3 | FSR1, FSR2, FSR3 | C4, C5, C8 | adc4, adc5, adc8 |

RF1 전송과 원시 CSV는 `adc0`부터 `adc8`까지 MUX 번호 순서로 기록한다. 호차별 표시와 합산에는 위 표를 사용한다.
Uno + CD74HC4067 1개와 FSR402 9개로 구성하며, 9개 독립 전압분배회로가 필요하다.

## 차량별 하중 추정 계획

최종 바닥판의 하중이 세 센서를 통해 전달되도록 조립한다. 센서별 ADC 값을 실측 보정표로
하중(g)으로 환산한 뒤, 차량 안의 세 값을 더하고 빈 바닥판의 하중을 뺀다. 같은 기준추를
앞·중앙·뒤로 옮겨도 총 추정 하중이 비슷한지 확인한다. Arduino의 차량별 LED 동작과 설정은
[차량별 하중과 LED](VEHICLE_LOAD_LED.md)에 정리한다.

## 실행 방법

```sh
cmake -S . -B build -DRAILFLOW_ENABLE_OPENCV=OFF -DBUILD_TESTING=ON
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/railflow --layout
./build/railflow --demo --frames 3 --period-ms 100 --no-log
# 장비를 연결했을 때, 포트 이름은 예시
./build/railflow_serial_monitor /dev/ttyACM0 --baud 115200
```

`--layout`은 센서/차량 사양 및 채널 대응을 출력하고 종료한다.
`--demo`는 **가상의 차량 하중과 승객 위치**를 사용하므로 9개의 실제 FSR값을
반영한 결과가 아니다. `railflow_serial_monitor`는 **raw ADC**를 차량별로 표시한다.

## 현재 구현과 남은 범위

- 구현: Arduino 9채널 스캔, RF1 시리얼, 채널 분류, raw 모니터/CSV, 보정 실험 데이터 수집,
  센서별 보정표를 이용한 Arduino 차량 하중 합산과 LED 제어, 기존 mock 기반 혼잡도 및 추천 계산.
- 남은 작업: 최종 조립 상태의 센서별 실측 보정과 LED 점등 검증, 실제 RF1 데이터를 차량 하중(g)으로
  환산해 `InputFrame`에 넣는 연동, Camera/FSR 실시간 데이터 합성.
- 이유: FSR ADC값과 하중(g)은 동등하지 않으며 보정 없이 `ADC=그램`으로
  대체하면 혼잡도와 추천 위치가 허위 수치가 된다.

기준 하중과 위치별 측정은 [FSR_CALIBRATION.md](FSR_CALIBRATION.md)를 참고한다.
