#pragma once

#include <stdint.h>

#ifndef RAILFLOW_LED_TEST_SENSOR_COUNT
#define RAILFLOW_LED_TEST_SENSOR_COUNT 3
#endif

namespace PressureLed
{
    static_assert(RAILFLOW_LED_TEST_SENSOR_COUNT == 2 || RAILFLOW_LED_TEST_SENSOR_COUNT == 3,
                  "Bench test supports two or three sensors");
    constexpr uint8_t sensorCount = RAILFLOW_LED_TEST_SENSOR_COUNT;
    constexpr uint8_t pixelsPerSensor = sensorCount == 2 ? 10 : 20;
    constexpr uint8_t litPixelsPerSensor = 10;
    constexpr uint8_t pixelCount = 60;
    static_assert(litPixelsPerSensor <= pixelsPerSensor && sensorCount * pixelsPerSensor <= pixelCount,
                  "LEDs must stay inside the strip");
    constexpr uint16_t unset = 0xffff;
    constexpr uint16_t adcMax = 1023;
    constexpr uint16_t minGap = 8;
    constexpr uint16_t hysteresis = 4;
    constexpr uint16_t quickOrangeDelta = 250;
    constexpr uint16_t quickRedDelta = 700;

    enum class Level : uint8_t { Off, Green, Orange, Red };

    struct Calibration
    {
        uint16_t zero = unset;
        uint16_t orange = unset;
        uint16_t red = unset;
        uint16_t orangeGrams = 0;
        uint16_t redGrams = 0;
    };

    inline Calibration quickCalibration(uint16_t zero)
    {
        Calibration calibration;
        if (zero > adcMax - quickRedDelta) return calibration;
        calibration.zero = zero;
        calibration.orange = zero + quickOrangeDelta;
        calibration.red = zero + quickRedDelta;
        return calibration;
    }

    constexpr uint8_t firstPixel(uint8_t sensor) { return sensor * pixelsPerSensor; }
    constexpr uint8_t endOfLitPixels(uint8_t sensor) { return firstPixel(sensor) + litPixelsPerSensor; }

    inline bool aboveByGap(uint16_t reference, uint16_t sample)
    {
        return reference <= adcMax && sample <= adcMax && sample >= reference + minGap;
    }

    inline bool ready(const Calibration& calibration)
    {
        return aboveByGap(calibration.zero, calibration.orange)
            && aboveByGap(calibration.orange, calibration.red);
    }

    inline Level classify(const Calibration& calibration, uint16_t adc, Level previous)
    {
        if (!ready(calibration) || adc > adcMax) return Level::Off;
        if (adc >= calibration.red ||
            (previous == Level::Red && adc >= calibration.red - hysteresis)) return Level::Red;
        if (adc >= calibration.orange ||
            ((previous == Level::Red || previous == Level::Orange) && adc >= calibration.orange - hysteresis))
            return Level::Orange;
        return Level::Green;
    }

    // Only interpolate within the measured range. Above it, show a lower bound.
    inline bool estimateGrams(const Calibration& calibration, uint16_t adc, uint16_t& grams)
    {
        if (!ready(calibration) || !calibration.orangeGrams ||
            calibration.redGrams <= calibration.orangeGrams || adc > calibration.red) return false;
        if (adc <= calibration.zero)
        {
            grams = 0;
            return true;
        }
        if (adc <= calibration.orange)
        {
            grams = static_cast<uint32_t>(adc - calibration.zero) * calibration.orangeGrams
                / (calibration.orange - calibration.zero);
        }
        else
        {
            grams = calibration.orangeGrams
                + static_cast<uint32_t>(adc - calibration.orange) * (calibration.redGrams - calibration.orangeGrams)
                    / (calibration.red - calibration.orange);
        }
        return true;
    }
}
