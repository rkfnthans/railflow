#include <Arduino.h>

constexpr uint8_t sensorPins[] = {A0, A1, A2};
constexpr uint8_t sampleCount = 4;
constexpr float plotScale = 0.1f;
constexpr uint16_t pressThresholdAdc = 300;
constexpr uint16_t releaseThresholdAdc = 220;
constexpr uint8_t pressSamples = 8;
constexpr uint16_t samplePeriodMs = 100;

struct SensorState
{
    uint16_t baseline{};
    uint16_t smoothed{};
    uint8_t consecutivePressSamples{};
    bool pressed{};
};

SensorState sensors[3];

uint16_t readSensor(uint8_t pin)
{
    // Discard the first conversion after switching analog inputs.
    (void)analogRead(pin);
    uint16_t sum = 0;
    for (uint8_t sample = 0; sample < sampleCount; ++sample)
        sum += analogRead(pin);
    return (sum + sampleCount / 2) / sampleCount;
}

uint16_t filteredLoad(uint16_t adc, SensorState& state)
{
    const uint16_t delta = adc > state.baseline ? adc - state.baseline : 0;
    if (!state.pressed)
    {
        if (delta < pressThresholdAdc)
        {
            state.consecutivePressSamples = 0;
            return 0;
        }
        if (++state.consecutivePressSamples < pressSamples) return 0;
        state.pressed = true;
        state.smoothed = delta;
    }
    else if (delta <= releaseThresholdAdc)
    {
        state.pressed = false;
        state.consecutivePressSamples = 0;
        state.smoothed = 0;
    }
    else
    {
        state.smoothed = (3 * state.smoothed + delta + 2) / 4;
    }
    return state.smoothed;
}

void setup()
{
    analogReference(DEFAULT);
    Serial.begin(115200);
    // Leave the sensors unloaded while the boot baseline is collected.
    uint16_t baselineSums[3]{};
    for (uint8_t sample = 0; sample < 16; ++sample)
    {
        for (uint8_t i = 0; i < 3; ++i)
            baselineSums[i] += readSensor(sensorPins[i]);
        delay(60);
    }
    for (uint8_t i = 0; i < 3; ++i)
        sensors[i].baseline = (baselineSums[i] + 8) / 16;
}

void loop()
{
    Serial.print(F("A0:"));
    Serial.print(filteredLoad(readSensor(sensorPins[0]), sensors[0]) * plotScale, 1);
    Serial.print(F("\tA1:"));
    Serial.print(filteredLoad(readSensor(sensorPins[1]), sensors[1]) * plotScale, 1);
    Serial.print(F("\tA2:"));
    Serial.println(filteredLoad(readSensor(sensorPins[2]), sensors[2]) * plotScale, 1);
    delay(samplePeriodMs);
}
