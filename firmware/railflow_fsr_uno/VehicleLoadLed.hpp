#pragma once

#include <stdint.h>
#include "FsrChannelLayout.hpp"

namespace VehicleLoadLed
{
    using FsrChannelLayout::carCount;
    using FsrChannelLayout::channelCount;
    constexpr uint8_t pixelCount = 60;
    constexpr uint8_t litPixelsPerCar = 15;
    constexpr uint8_t firstLitPixelNumbers[carCount]{6, 23, 40}; // Physical numbering starts at DIN with 1.
    constexpr uint8_t maxCalibrationPoints = 6;
    constexpr uint16_t maxAdc = 1023;
    constexpr uint16_t unsetTare = UINT16_MAX;

    enum class Level : uint8_t { Off, Green, Orange, Red };

    struct CalibrationPoint
    {
        uint16_t adc;
        uint16_t decigrams;
    };

    struct SensorCalibration
    {
        uint8_t pointCount;
        CalibrationPoint points[maxCalibrationPoints];
    };

    struct LoadEstimate
    {
        uint32_t decigrams;
        bool valid;
        bool lowerBound;
    };

    struct Thresholds
    {
        uint16_t fullLoadDecigrams;
        uint8_t orangePercent;
        uint8_t redPercent;
        uint8_t hysteresisPercent;
    };

    struct BenchThresholds
    {
        uint16_t orangeOn;
        uint16_t orangeOff;
        uint16_t redOn;
        uint16_t redOff;
    };

    inline uint32_t benchLoadIndex(const uint16_t (&adc)[channelCount], uint8_t car = 0)
    {
        // With the same divider resistor on every channel, ADC / (full scale - ADC)
        // is proportional to FSR conductance. Use the last finite value at clipping.
        if (car >= carCount) return 0;
        uint32_t index = 0;
        for (uint8_t channel : FsrChannelLayout::channelsByCar[car])
        {
            const uint16_t reading = adc[channel] < maxAdc ? adc[channel] : maxAdc - 1;
            index += static_cast<uint32_t>(reading) * 100 / (maxAdc - reading);
        }
        return index;
    }

    inline Level classifyBenchLoad(uint32_t index, const BenchThresholds& thresholds, Level previous)
    {
        if (index >= thresholds.redOn || (previous == Level::Red && index >= thresholds.redOff)) return Level::Red;
        if (index >= thresholds.orangeOn ||
            ((previous == Level::Orange || previous == Level::Red) && index >= thresholds.orangeOff)) return Level::Orange;
        return Level::Green;
    }

    class BenchLoadDisplay
    {
    public:
        Level update(const uint16_t (&adc)[channelCount], const BenchThresholds& thresholds, Level displayed,
                     uint8_t car = 0)
        {
            const auto candidate = classifyBenchLoad(benchLoadIndex(adc, car), thresholds, displayed);
            if (candidate != pending)
            {
                pending = candidate;
                frames = 0;
            }
            if (frames < stableFrames) ++frames;
            return frames == stableFrames ? pending : displayed;
        }

    private:
        static constexpr uint8_t stableFrames = 5;
        Level pending = Level::Off;
        uint8_t frames = 0;
    };

    constexpr uint8_t firstPixel(uint8_t car) { return firstLitPixelNumbers[car] - 1; }
    constexpr uint8_t endOfLitPixels(uint8_t car) { return firstPixel(car) + litPixelsPerCar; }
    static_assert(endOfLitPixels(0) <= firstPixel(1) && endOfLitPixels(1) <= firstPixel(2) &&
                  endOfLitPixels(2) <= pixelCount, "Lit LED ranges must be disjoint and fit the strip");

    inline bool validCalibration(const SensorCalibration& calibration)
    {
        if (calibration.pointCount < 2 || calibration.pointCount > maxCalibrationPoints ||
            calibration.points[0].decigrams != 0) return false;

        for (uint8_t point = 1; point < calibration.pointCount; ++point)
        {
            const auto& lower = calibration.points[point - 1];
            const auto& upper = calibration.points[point];
            if (upper.adc <= lower.adc || upper.adc >= maxAdc ||
                upper.decigrams <= lower.decigrams) return false;
        }
        return true;
    }

    inline LoadEstimate estimateSensor(const SensorCalibration& calibration, uint16_t adc)
    {
        if (adc > maxAdc || !validCalibration(calibration)) return {};
        if (adc <= calibration.points[0].adc) return {0, true, false};

        for (uint8_t point = 1; point < calibration.pointCount; ++point)
        {
            const auto& upper = calibration.points[point];
            if (adc > upper.adc) continue;
            const auto& lower = calibration.points[point - 1];
            const uint32_t span = upper.adc - lower.adc;
            const uint32_t gain = static_cast<uint32_t>(adc - lower.adc) * (upper.decigrams - lower.decigrams);
            return {lower.decigrams + (gain + span / 2) / span, true, false};
        }

        return {calibration.points[calibration.pointCount - 1].decigrams, true, true};
    }

    inline LoadEstimate estimateCar(const SensorCalibration (&calibration)[channelCount],
                                   const uint16_t (&adc)[channelCount], uint8_t car, uint16_t tareDecigrams)
    {
        if (car >= carCount || tareDecigrams == unsetTare) return {};

        uint32_t total = 0;
        bool lowerBound = false;
        for (uint8_t channel : FsrChannelLayout::channelsByCar[car])
        {
            const auto sensor = estimateSensor(calibration[channel], adc[channel]);
            if (!sensor.valid) return {};
            total += sensor.decigrams;
            lowerBound = lowerBound || sensor.lowerBound;
        }
        return {total > tareDecigrams ? total - tareDecigrams : 0, true, lowerBound};
    }

    inline Level classify(const LoadEstimate& load, const Thresholds& thresholds, Level previous)
    {
        if (!load.valid || thresholds.fullLoadDecigrams == 0 || thresholds.redPercent > 100 ||
            thresholds.orangePercent >= thresholds.redPercent ||
            thresholds.hysteresisPercent >= thresholds.orangePercent) return Level::Off;

        const uint32_t scaledLoad = load.decigrams * 100;
        const uint32_t fullLoad = thresholds.fullLoadDecigrams;
        if (scaledLoad >= fullLoad * thresholds.redPercent) return Level::Red;
        if (load.lowerBound) return Level::Off;
        if (previous == Level::Red &&
            scaledLoad >= fullLoad * (thresholds.redPercent - thresholds.hysteresisPercent)) return Level::Red;
        if (scaledLoad >= fullLoad * thresholds.orangePercent ||
            ((previous == Level::Orange || previous == Level::Red) &&
                scaledLoad >= fullLoad * (thresholds.orangePercent - thresholds.hysteresisPercent))) return Level::Orange;
        return Level::Green;
    }
}
