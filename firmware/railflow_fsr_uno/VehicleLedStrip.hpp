#pragma once

#include <Adafruit_NeoPixel.h>
#include "VehicleLedConfig.hpp"
#if RAILFLOW_VEHICLE_LED_MODE == 4
#include "HostLedCommand.hpp"
#endif

namespace VehicleLedStrip
{
    using VehicleLoadLed::Level;
    Adafruit_NeoPixel strip(VehicleLoadLed::pixelCount, VehicleLedConfig::dataPin, NEO_GRB + NEO_KHZ800);
    Level displayed[VehicleLedConfig::activeCarCount]{};
    constexpr uint32_t refreshPeriodMs = 500;
    uint32_t lastSentAt = 0;
#if RAILFLOW_VEHICLE_LED_MODE == 2
    constexpr Level demoColors[]{Level::Green, Level::Orange, Level::Red};
    constexpr uint8_t demoColorCount = sizeof(demoColors) / sizeof(demoColors[0]);
    uint8_t demoStep = 0;
    uint32_t demoChangedAt = 0;
#elif RAILFLOW_VEHICLE_LED_MODE == 3
    VehicleLoadLed::BenchLoadDisplay benchLoad[VehicleLedConfig::activeCarCount];
#elif RAILFLOW_VEHICLE_LED_MODE == 4
    HostLedCommand hostCommand;
#endif

    inline void begin()
    {
        strip.begin();
        strip.setBrightness(VehicleLedConfig::brightness);
        strip.clear();
        strip.show();
        lastSentAt = millis();
#if RAILFLOW_VEHICLE_LED_MODE == 2
        demoChangedAt = lastSentAt;
#endif
    }

    inline uint32_t color(Level level)
    {
        switch (level)
        {
            case Level::Green: return strip.Color(0, 255, 0);
            case Level::Orange: return strip.Color(255, 80, 0);
            case Level::Red: return strip.Color(255, 0, 0);
            default: return 0;
        }
    }

    inline bool setCarLevel(uint8_t car, Level level)
    {
        if (displayed[car] == level) return false;
        displayed[car] = level;
        const auto rgb = color(level);
        for (uint8_t pixel = VehicleLoadLed::firstPixel(car); pixel < VehicleLoadLed::endOfLitPixels(car); ++pixel)
            strip.setPixelColor(pixel, rgb);
        return true;
    }

    inline void showIfNeeded(bool changed, uint32_t now)
    {
        // A transient strip reset can lose the displayed frame while the Uno keeps running.
        if (changed || now - lastSentAt >= refreshPeriodMs)
        {
            strip.show();
            lastSentAt = now;
        }
    }

#if RAILFLOW_VEHICLE_LED_MODE == 4
    inline void updateFromHost(uint32_t now)
    {
        for (uint8_t count = 0; count < 64 && Serial.available() > 0; ++count)
            hostCommand.receive(static_cast<char>(Serial.read()), now);
        hostCommand.expire(now);
        bool changed = false;
        for (uint8_t car = 0; car < VehicleLedConfig::activeCarCount; ++car)
            changed |= setCarLevel(car, hostCommand.level(car));
        showIfNeeded(changed, now);
    }
#else
    inline void update(const uint16_t (&adc)[VehicleLoadLed::channelCount], uint32_t now)
    {
#if RAILFLOW_VEHICLE_LED_MODE == 2
        (void)adc;
        constexpr uint32_t demoPeriodMs = 2000;
        // Stop after one rotation. The final state also remains off across millis() wrap.
        if (demoStep < demoColorCount && now - demoChangedAt >= demoPeriodMs)
        {
            ++demoStep;
            demoChangedAt = now;
        }
#endif
        bool changed = false;
        for (uint8_t car = 0; car < VehicleLedConfig::activeCarCount; ++car)
        {
#if RAILFLOW_VEHICLE_LED_MODE == 1
            const auto load = VehicleLoadLed::estimateCar(
                VehicleLedConfig::calibrations, adc, car, VehicleLedConfig::tareDecigrams[car]);
            const auto level = VehicleLoadLed::classify(load, VehicleLedConfig::thresholds, displayed[car]);
#elif RAILFLOW_VEHICLE_LED_MODE == 2
            const auto level = demoStep < demoColorCount
                ? demoColors[(car + demoStep) % demoColorCount] : Level::Off;
#else
            const auto level = benchLoad[car].update(adc, VehicleLedConfig::benchThresholds[car], displayed[car], car);
#endif
            changed |= setCarLevel(car, level);
        }
        showIfNeeded(changed, now);
    }
#endif
}
