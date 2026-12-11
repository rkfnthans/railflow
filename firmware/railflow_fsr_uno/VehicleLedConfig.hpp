#pragma once

// 0: RF1 only. 1: calibrated LEDs. 2: startup color check. 3: CAR1 bench. 4: host-controlled LEDs.
#ifndef RAILFLOW_VEHICLE_LED_MODE
#define RAILFLOW_VEHICLE_LED_MODE 4 // Default for Arduino IDE uploads of the assembled train.
#endif

#if RAILFLOW_VEHICLE_LED_MODE < 0 || RAILFLOW_VEHICLE_LED_MODE > 4
#error "RAILFLOW_VEHICLE_LED_MODE must be between 0 and 4"
#endif

#if RAILFLOW_VEHICLE_LED_MODE != 0
#include "VehicleLoadLed.hpp"

// In a single-car installation, enable only CAR1's LED segment.
#ifndef RAILFLOW_VEHICLE_LED_CAR_COUNT
#if RAILFLOW_VEHICLE_LED_MODE == 3
#define RAILFLOW_VEHICLE_LED_CAR_COUNT 1
#else
#define RAILFLOW_VEHICLE_LED_CAR_COUNT 3
#endif
#endif

namespace VehicleLedConfig
{
    static_assert(RAILFLOW_VEHICLE_LED_CAR_COUNT >= 1 && RAILFLOW_VEHICLE_LED_CAR_COUNT <= VehicleLoadLed::carCount,
                  "The number of enabled cars must be between 1 and 3");
    constexpr uint8_t activeCarCount = RAILFLOW_VEHICLE_LED_CAR_COUNT;
    constexpr uint8_t dataPin = 6;
    constexpr uint8_t brightness = 6; // Keep the USB test dim with 45 pixels lit at once.
#if RAILFLOW_VEHICLE_LED_MODE == 3
    static_assert(activeCarCount == 1, "Single-car bench mode requires CAR1 only");
    constexpr VehicleLoadLed::BenchThresholds benchThresholds[activeCarCount]{
        {210, 200, 6861, 6750}
    };
#endif
#if RAILFLOW_VEHICLE_LED_MODE == 1
    // 1000 g nominal vehicle load, orange at 50%, red at 80%, 3% release margin.
    constexpr VehicleLoadLed::Thresholds thresholds{10000, 50, 80, 3};

    // Mass values are in tenths of a gram: 93.8 g = 938.
    constexpr uint16_t tareDecigrams[VehicleLoadLed::carCount]{
        VehicleLoadLed::unsetTare, VehicleLoadLed::unsetTare, VehicleLoadLed::unsetTare
    };

    // Entries are in MUX channel order, matching RF1. Fill the measured entry for each FSR.
    constexpr VehicleLoadLed::SensorCalibration calibrations[VehicleLoadLed::channelCount]{
        {}, {}, {}, // C0, C1, C2
        {}, {}, {}, // C3, C4, C5
        {}, {}, {}  // C6, C7, C8
    };
#endif
}
#endif
