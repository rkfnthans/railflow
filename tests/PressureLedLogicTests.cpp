#include "PressureLedLogic.hpp"

#include <iostream>

int main()
{
    using namespace PressureLed;
    constexpr Calibration calibration{20, 200, 500, 50, 90};
    const auto quick = quickCalibration(12);
    uint16_t grams{};
    const bool pixelsMatch = sensorCount == 2
        ? firstPixel(1) == 10 && endOfLitPixels(1) == 20
        : firstPixel(1) == 20 && endOfLitPixels(1) == 30 && firstPixel(2) == 40 && endOfLitPixels(2) == 50;
    const bool passed = pixelCount == 60 && pixelsMatch && firstPixel(0) == 0 && endOfLitPixels(0) == 10
        && ready(quick) && quick.zero == 12 && quick.orange == 262 && quick.red == 712
        && classify(quick, 261, Level::Off) == Level::Green
        && classify(quick, 262, Level::Green) == Level::Orange
        && classify(quick, 712, Level::Orange) == Level::Red
        && !estimateGrams(quick, 400, grams) && !ready(quickCalibration(324))
        && classify(Calibration{}, 1023, Level::Off) == Level::Off
        && !aboveByGap(200, 207) && aboveByGap(200, 208) && !aboveByGap(1000, 1024)
        && classify(calibration, 199, Level::Green) == Level::Green
        && classify(calibration, 200, Level::Green) == Level::Orange
        && classify(calibration, 499, Level::Orange) == Level::Orange
        && classify(calibration, 500, Level::Orange) == Level::Red
        && classify(calibration, 1023, Level::Green) == Level::Red
        && classify(calibration, 498, Level::Red) == Level::Red
        && classify(calibration, 495, Level::Red) == Level::Orange
        && classify(calibration, 197, Level::Orange) == Level::Orange
        && classify(calibration, 195, Level::Orange) == Level::Green
        && classify(calibration, 100, Level::Red) == Level::Green
        && estimateGrams(calibration, 0, grams) && grams == 0
        && estimateGrams(calibration, 110, grams) && grams == 25
        && estimateGrams(calibration, 350, grams) && grams == 70
        && estimateGrams(calibration, 500, grams) && grams == 90
        && !estimateGrams(calibration, 501, grams)
        && !estimateGrams(Calibration{20, 200, 500, 0, 0}, 350, grams);
    std::cout << (passed ? "Pressure LED logic passed\n" : "Pressure LED logic failed\n");
    return passed ? 0 : 1;
}
