#include "VehicleLoadLed.hpp"
#include "HostLedCommand.hpp"

#include <iostream>

int main()
{
    using namespace VehicleLoadLed;
    int failures = 0;
    const auto check = [&failures](bool condition, const char* name) {
        if (condition) return;
        ++failures;
        std::cerr << "FAIL: " << name << '\n';
    };

    constexpr SensorCalibration sensorA{3, {{20, 0}, {120, 938}, {520, 5000}}};
    constexpr SensorCalibration sensorB{3, {{10, 0}, {110, 1000}, {410, 7000}}};
    constexpr SensorCalibration sensorC{2, {{30, 0}, {630, 6000}}};
    constexpr SensorCalibration saturated{2, {{0, 0}, {1023, 3000}}};
    constexpr SensorCalibration flat{3, {{0, 0}, {100, 500}, {100, 1000}}};
    constexpr SensorCalibration falling{3, {{0, 0}, {100, 500}, {200, 400}}};

    check(pixelCount == 60 && firstPixel(0) == 5 && endOfLitPixels(0) == 20 &&
        firstPixel(1) == 22 && endOfLitPixels(1) == 37 &&
        firstPixel(2) == 39 && endOfLitPixels(2) == 54, "only LEDs 6-20, 23-37, and 40-54 belong to car groups");
    check(!validCalibration({}) && !validCalibration(saturated) && !validCalibration(flat) &&
        !validCalibration(falling), "reject incomplete and unsuitable calibration points");
    check(estimateSensor(sensorA, 0).decigrams == 0 && estimateSensor(sensorA, 70).decigrams == 469 &&
        estimateSensor(sensorA, 120).decigrams == 938 && estimateSensor(sensorA, 320).decigrams == 2969,
        "use each interpolation interval and preserve fractional grams");
    const auto above = estimateSensor(sensorA, 521);
    check(above.valid && above.lowerBound && above.decigrams == 5000 &&
        !estimateSensor(sensorA, 1024).valid, "use a lower bound above the last measured point");

    // Fixtures are in ascending MUX channel order, as in an RF1 frame.
    constexpr SensorCalibration calibrated[channelCount]{
        sensorA, sensorC, sensorB, sensorC, sensorA, sensorC, sensorB, sensorB, sensorB
    };
    constexpr SensorCalibration incomplete[channelCount]{
        sensorA, {}, sensorB, sensorC, sensorA, sensorC, sensorB, sensorB, sensorB
    };
    constexpr uint16_t adc[channelCount]{120, 330, 410, 130, 20, 130, 260, 410, 10};
    const auto car1 = estimateCar(calibrated, adc, 0, 1000);
    const auto car2 = estimateCar(calibrated, adc, 1, 2000);
    const auto car3 = estimateCar(calibrated, adc, 2, 2000);
    check(car1.valid && !car1.lowerBound && car1.decigrams == 6938 &&
        car2.valid && car2.decigrams == 13000 && car3.valid && car3.decigrams == 0,
        "sum three sensor estimates per car, subtract tare once, and clamp negative load");
    check(!estimateCar(incomplete, adc, 0, 1000).valid &&
        estimateCar(incomplete, adc, 1, 2000).valid &&
        !estimateCar(calibrated, adc, 0, unsetTare).valid && !estimateCar(calibrated, adc, 3, 0).valid,
        "disable only the uncalibrated car or an invalid car index");

    constexpr Thresholds thresholds{10000, 50, 80, 3};
    check(classify(car1, thresholds, Level::Off) == Level::Orange &&
        classify(car2, thresholds, Level::Off) == Level::Red &&
        classify(car3, thresholds, Level::Off) == Level::Green,
        "vehicle totals feed their load levels");
    check(classify({4999, true, false}, thresholds, Level::Green) == Level::Green &&
        classify({5000, true, false}, thresholds, Level::Green) == Level::Orange &&
        classify({7999, true, false}, thresholds, Level::Orange) == Level::Orange &&
        classify({8000, true, false}, thresholds, Level::Orange) == Level::Red,
        "exact orange and red entry boundaries");
    check(classify({4700, true, false}, thresholds, Level::Orange) == Level::Orange &&
        classify({4699, true, false}, thresholds, Level::Orange) == Level::Green &&
        classify({7700, true, false}, thresholds, Level::Red) == Level::Red &&
        classify({7699, true, false}, thresholds, Level::Red) == Level::Orange,
        "hold bands prevent color chatter on falling weight");
    constexpr uint16_t clippedAdc[channelCount]{1023, 330, 0, 0, 0, 0, 260};
    const auto clippedCar = estimateCar(calibrated, clippedAdc, 0, 1000);
    check(clippedCar.valid && clippedCar.lowerBound && clippedCar.decigrams == 11000 &&
        classify(clippedCar, thresholds, Level::Orange) == Level::Red &&
        classify({7999, true, true}, thresholds, Level::Red) == Level::Off &&
        classify({}, thresholds, Level::Green) == Level::Off &&
        classify(car1, {0, 50, 80, 3}, Level::Off) == Level::Off,
        "out-of-range values can only show red when the measured lower bound reaches red");

    constexpr BenchThresholds benchThresholds{4706, 4500, 6861, 6750};
    check(classifyBenchLoad(4354, benchThresholds, Level::Off) == Level::Green &&
        classifyBenchLoad(5057, benchThresholds, Level::Green) == Level::Orange &&
        classifyBenchLoad(6695, benchThresholds, Level::Orange) == Level::Orange &&
        classifyBenchLoad(7026, benchThresholds, Level::Orange) == Level::Red &&
        classifyBenchLoad(8352, benchThresholds, Level::Off) == Level::Red,
        "measured seven, eight, eleven, twelve and fifteen weight ranges");
    check(classifyBenchLoad(4500, benchThresholds, Level::Orange) == Level::Orange &&
        classifyBenchLoad(4499, benchThresholds, Level::Orange) == Level::Green &&
        classifyBenchLoad(6750, benchThresholds, Level::Red) == Level::Red &&
        classifyBenchLoad(6749, benchThresholds, Level::Red) == Level::Orange,
        "bench fall thresholds provide hysteresis around the measured gaps");
    BenchLoadDisplay benchDisplay;
    constexpr uint16_t sevenWeights[channelCount]{955, 917, 1023, 1023, 1023, 1023, 976, 1023, 1023};
    constexpr uint16_t twelveWeights[channelCount]{983, 958, 0, 0, 0, 0, 992};
    constexpr uint16_t eightWeightsAfterUnloading[channelCount]{975, 873, 0, 0, 0, 0, 990};
    constexpr uint16_t benchClipped[channelCount]{1023, 0, 0};
    check(benchLoadIndex(sevenWeights) == 4345 && benchLoadIndex(benchClipped) == 102200 &&
        benchLoadIndex(eightWeightsAfterUnloading) == 5613 &&
        classifyBenchLoad(benchLoadIndex(eightWeightsAfterUnloading), benchThresholds, Level::Red) == Level::Orange,
        "conductance sum identifies the eight-weight run after unloading and handles clipping");
    Level benchLevel = Level::Off;
    for (int i = 0; i < 4; ++i)
        benchLevel = benchDisplay.update(sevenWeights, benchThresholds, benchLevel);
    check(benchLevel == Level::Off, "bench color waits for five consecutive samples");
    benchLevel = benchDisplay.update(sevenWeights, benchThresholds, benchLevel);
    check(benchLevel == Level::Green, "only CAR1 channels contribute to its bench level");
    benchLevel = benchDisplay.update(twelveWeights, benchThresholds, benchLevel);
    benchLevel = benchDisplay.update(sevenWeights, benchThresholds, benchLevel);
    check(benchLevel == Level::Green, "isolated bench spike does not change the display");
    for (int i = 0; i < 5; ++i)
        benchLevel = benchDisplay.update(twelveWeights, benchThresholds, benchLevel);
    check(benchLevel == Level::Red, "sustained bench load updates CAR1's color");

    constexpr uint16_t threeCarBench[channelCount]{955, 917, 975, 873, 983, 992, 976, 990, 958};
    check(benchLoadIndex(threeCarBench, 0) == 4345 && benchLoadIndex(threeCarBench, 1) == 5613 &&
        benchLoadIndex(threeCarBench, 2) >= benchThresholds.redOn,
        "each car sums only its own three channels");
    BenchLoadDisplay threeCarDisplay[carCount];
    Level threeCarLevels[carCount]{};
    for (int frame = 0; frame < 5; ++frame)
        for (uint8_t car = 0; car < carCount; ++car)
            threeCarLevels[car] = threeCarDisplay[car].update(threeCarBench, benchThresholds, threeCarLevels[car], car);
    check(threeCarLevels[0] == Level::Green && threeCarLevels[1] == Level::Orange && threeCarLevels[2] == Level::Red,
        "each car tracks its own stable color");

    HostLedCommand host;
    const auto send = [&host](const char* line, uint32_t now) {
        while (*line != '\0') host.receive(*line++, now);
    };
    check(host.level(0) == Level::Off, "host mode starts with LEDs off");
    send("RFL1,G", 100);
    check(host.level(0) == Level::Off, "partial host command does not change LEDs");
    send("AR\n", 120);
    check(host.level(0) == Level::Green && host.level(1) == Level::Orange && host.level(2) == Level::Red,
        "one host command updates all three colors in car order");
    send("RFL1,RGX\nRFL1,GGGGGG\n", 900);
    check(host.level(0) == Level::Green && host.level(2) == Level::Red,
        "invalid and overlong messages cannot change any car");
    host.expire(1120);
    check(host.level(0) == Level::Off && host.level(2) == Level::Off,
        "invalid commands do not extend the watchdog");
    send("RFL1,0RG\r\n", UINT32_MAX - 50);
    host.expire(50);
    check(host.level(0) == Level::Off && host.level(1) == Level::Red && host.level(2) == Level::Green,
        "CRLF command recovers the display and survives millis wrap");

    if (failures == 0) std::cout << "Vehicle load LED logic passed\n";
    return failures == 0 ? 0 : 1;
}
