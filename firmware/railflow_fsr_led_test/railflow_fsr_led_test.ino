#include <Arduino.h>
#include <Adafruit_NeoPixel.h>
#include <stdlib.h>
#include <string.h>
#include "PressureLedLogic.hpp"

// Select CD74HC4067 input with RAILFLOW_LED_TEST_USE_MUX=1.
// RAILFLOW_LED_TEST_SENSOR_COUNT=2 tests C0 and C1 with two adjacent 10-pixel groups.
#ifndef RAILFLOW_LED_TEST_USE_MUX
#define RAILFLOW_LED_TEST_USE_MUX 0
#endif

using PressureLed::Calibration;
using PressureLed::Level;
using PressureLed::sensorCount;
constexpr uint8_t dataPin = 6;
constexpr uint8_t brightness = 12;
constexpr uint8_t diagnosticBrightness = 48;
constexpr uint32_t diagnosticHoldMs = 6000;
constexpr uint32_t samplePeriodMs = 50;
constexpr uint32_t reportPeriodMs = 500;
constexpr uint32_t demoStepMs = 900;
constexpr Level demoColors[]{Level::Green, Level::Orange, Level::Red};
constexpr uint8_t demoColorCount = sizeof(demoColors) / sizeof(demoColors[0]);
constexpr uint8_t directPins[]{A0, A1, A2};
constexpr uint8_t muxPins[]{2, 3, 4, 5};
Adafruit_NeoPixel strip(PressureLed::pixelCount, dataPin, NEO_GRB + NEO_KHZ800);
Calibration calibration[sensorCount];
uint16_t adc[sensorCount]{};
Level sensed[sensorCount]{};
Level displayed[sensorCount]{};
uint32_t lastSample{};
uint32_t lastReport{};
uint32_t demoStart{};
int8_t demoStep = -1;
char inputLine[48]{};
uint8_t inputSize{};
bool inputOverflow{};

uint16_t readChannel(uint8_t sensor)
{
    uint8_t pin = directPins[sensor];
    if (RAILFLOW_LED_TEST_USE_MUX)
    {
        for (uint8_t bit = 0; bit < 4; ++bit)
            digitalWrite(muxPins[bit], sensor & (1U << bit) ? HIGH : LOW);
        pin = A0;
    }
    delayMicroseconds(RAILFLOW_LED_TEST_USE_MUX ? 1000 : 100);
    (void)analogRead(pin);
    uint16_t sum = 0;
    for (uint8_t i = 0; i < 4; ++i) sum += analogRead(pin);
    return (sum + 2) / 4;
}

const __FlashStringHelper* levelName(Level level)
{
    switch (level)
    {
        case Level::Green: return F("GREEN");
        case Level::Orange: return F("ORANGE");
        case Level::Red: return F("RED");
        default: return F("OFF");
    }
}

uint32_t ledColor(Level level)
{
    switch (level)
    {
        case Level::Green: return strip.Color(0, 255, 0);
        case Level::Orange: return strip.Color(255, 80, 0);
        case Level::Red: return strip.Color(255, 0, 0);
        default: return 0;
    }
}

void showLevels(const Level levels[])
{
    bool changed = false;
    for (uint8_t sensor = 0; sensor < sensorCount; ++sensor)
    {
        if (levels[sensor] == displayed[sensor]) continue;
        displayed[sensor] = levels[sensor];
        changed = true;
        for (uint8_t pixel = PressureLed::firstPixel(sensor);
             pixel < PressureLed::endOfLitPixels(sensor); ++pixel)
            strip.setPixelColor(pixel, ledColor(levels[sensor]));
    }
    if (changed) strip.show();
}

void report()
{
    Serial.print(F("LED"));
    Serial.print(sensorCount);
    Serial.print(F(" mode="));
    Serial.print(demoStep < 0 ? F("LIVE") : F("DEMO"));
    for (uint8_t i = 0; i < sensorCount; ++i)
    {
        Serial.print(F(" | FSR"));
        Serial.print(i + 1);
        Serial.print(F(" adc="));
        Serial.print(adc[i]);
        if (demoStep >= 0)
        {
            Serial.print(F(" test_led="));
            Serial.print(levelName(displayed[i]));
            continue;
        }
        Serial.print(F(" led="));
        Serial.print(levelName(displayed[i]));
        if (!PressureLed::ready(calibration[i]))
        {
            Serial.print(F(" uncalibrated"));
            continue;
        }
        uint16_t estimate{};
        if (PressureLed::estimateGrams(calibration[i], adc[i], estimate))
        {
            Serial.print(F(" approx_g="));
            Serial.print(estimate);
        }
        else if (calibration[i].redGrams && adc[i] > calibration[i].red)
        {
            Serial.print(F(" g_above_reference="));
            Serial.print(calibration[i].redGrams);
        }
    }
    Serial.println();
}

uint16_t capture(uint8_t sensor)
{
    uint16_t sum = 0;
    for (uint8_t i = 0; i < 16; ++i)
    {
        sum += readChannel(sensor);
        delay(20);
    }
    return (sum + 8) / 16;
}

bool number(const char* token, uint16_t maximum, uint16_t& value)
{
    if (!token || !*token) return false;
    uint32_t result = 0;
    for (; *token; ++token)
    {
        if (*token < '0' || *token > '9') return false;
        result = result * 10 + (*token - '0');
        if (result > maximum) return false;
    }
    value = static_cast<uint16_t>(result);
    return true;
}

void help()
{
    Serial.println(F("Commands: pixel | demo | status | quick | zero | orange <sensor> [grams] | red <sensor> [grams] | help"));
    Serial.println(F("Quick: capture unloaded sensors and test colors from raw ADC changes. No gram estimates."));
    Serial.println(F("Calibration clears on reset. Use grams for both boundaries or omit both."));
}

void handleCommand(char* line)
{
    const char* command = strtok(line, " \t");
    if (!command) return;
    const char* channel = strtok(nullptr, " \t");
    const char* mass = strtok(nullptr, " \t");
    if (!channel && strcmp(command, "pixel") == 0)
    {
        demoStep = -1;
        Serial.println(F("PIXEL start: LED 1 red for 6 seconds"));
        strip.clear();
        strip.setBrightness(diagnosticBrightness);
        strip.setPixelColor(0, strip.Color(255, 0, 0));
        strip.show();
        delay(diagnosticHoldMs);
        strip.clear();
        strip.setBrightness(brightness);
        strip.show();
        for (Level& previous : displayed) previous = Level::Off;
        Serial.println(F("PIXEL complete; returning to sensor mode"));
        return;
    }
    if (!channel && strcmp(command, "demo") == 0)
    {
        demoStart = millis();
        Serial.println(F("DEMO start: synthetic colors only"));
        demoStep = 0;
        showLevels(demoColors);
        report();
        return;
    }
    if (!channel && strcmp(command, "status") == 0) { report(); return; }
    if (!channel && strcmp(command, "help") == 0) { help(); return; }
    const bool quick = strcmp(command, "quick") == 0;
    if (!channel && (quick || strcmp(command, "zero") == 0))
    {
        demoStep = -1;
        const Level off[sensorCount]{};
        showLevels(off);
        Serial.print(quick ? F("QUICK baseline_adc=") : F("ZERO adc="));
        for (uint8_t sensor = 0; sensor < sensorCount; ++sensor)
        {
            const uint16_t baseline = capture(sensor);
            calibration[sensor] = quick ? PressureLed::quickCalibration(baseline) : Calibration{};
            if (!quick) calibration[sensor].zero = baseline;
            sensed[sensor] = Level::Off;
            if (sensor) Serial.write(',');
            Serial.print(baseline);
        }
        Serial.println();
        if (quick)
        {
            Serial.print(F("QUICK raw ADC above baseline: orange="));
            Serial.print(PressureLed::quickOrangeDelta);
            Serial.print(F(", red="));
            Serial.println(PressureLed::quickRedDelta);
            for (uint8_t sensor = 0; sensor < sensorCount; ++sensor)
            {
                if (PressureLed::ready(calibration[sensor])) continue;
                Serial.print(F("ERR quick baseline too high for unloaded FSR"));
                Serial.println(sensor + 1);
            }
        }
        return;
    }

    const bool orange = strcmp(command, "orange") == 0 || strcmp(command, "yellow") == 0;
    if (!orange && strcmp(command, "red") != 0) { Serial.println(F("ERR unknown command; enter help")); return; }
    uint16_t index{};
    uint16_t grams{};
    if (!number(channel, sensorCount, index) || index == 0 ||
        (mass && (!number(mass, 10000, grams) || grams == 0)) || strtok(nullptr, " \t"))
    {
        Serial.print(F("ERR use orange/red <1-"));
        Serial.print(sensorCount);
        Serial.println(F("> [grams from 1 to 10000]"));
        return;
    }
    --index;
    auto& item = calibration[index];
    const uint16_t lower = orange ? item.zero : item.orange;
    if (lower == PressureLed::unset)
    {
        Serial.println(orange ? F("ERR run zero with all sensors unloaded first") : F("ERR capture orange for this sensor first"));
        return;
    }
    if (!orange && ((item.orangeGrams == 0) != (grams == 0) || (grams && grams <= item.orangeGrams)))
    {
        Serial.println(F("ERR red grams must exceed orange grams, or omit grams at both boundaries"));
        return;
    }
    const uint16_t reading = capture(index);
    if (!PressureLed::aboveByGap(lower, reading))
    {
        Serial.print(F("ERR need at least 8 ADC counts above previous point; read="));
        Serial.println(reading);
        return;
    }
    if (orange)
    {
        item.orange = reading;
        item.orangeGrams = grams;
        item.red = PressureLed::unset;
        item.redGrams = 0;
    }
    else
    {
        item.red = reading;
        item.redGrams = grams;
    }
    sensed[index] = Level::Off;
    Serial.print(orange ? F("ORANGE saved FSR") : F("RED saved FSR"));
    Serial.print(index + 1);
    Serial.print(F(" adc="));
    Serial.println(reading);
}

void setup()
{
    if (RAILFLOW_LED_TEST_USE_MUX)
    {
        for (uint8_t pin : muxPins) pinMode(pin, OUTPUT);
    }
    strip.begin();
    strip.setBrightness(brightness);
    strip.clear();
    strip.show();
    Serial.begin(115200);
    Serial.print(F("RailFlow FSR LED TEST: "));
    Serial.print(sensorCount);
    Serial.print(F(" sensors, 60 pixels, lit_per_sensor="));
    Serial.print(PressureLed::litPixelsPerSensor);
    Serial.print(F(", brightness="));
    Serial.print(brightness);
    Serial.print(F("/255, input="));
    Serial.print(RAILFLOW_LED_TEST_USE_MUX ? F("MUX C0-C") : F("A0-A"));
    Serial.println(sensorCount - 1);
    help();
}

void loop()
{
    while (Serial.available())
    {
        const char c = Serial.read();
        if (c == '\r') continue;
        if (c == '\n')
        {
            inputLine[inputSize] = '\0';
            if (inputOverflow) Serial.println(F("ERR command too long"));
            else handleCommand(inputLine);
            inputSize = 0;
            inputOverflow = false;
        }
        else if (inputSize < sizeof(inputLine) - 1) inputLine[inputSize++] = c;
        else inputOverflow = true;
    }
    const uint32_t now = millis();
    if (static_cast<uint32_t>(now - lastSample) >= samplePeriodMs)
    {
        lastSample = now;
        for (uint8_t i = 0; i < sensorCount; ++i)
        {
            adc[i] = readChannel(i);
            sensed[i] = PressureLed::classify(calibration[i], adc[i], sensed[i]);
        }
        if (demoStep >= 0)
        {
            const uint32_t step = static_cast<uint32_t>(now - demoStart) / demoStepMs;
            if (step >= demoColorCount)
            {
                demoStep = -1;
                Serial.println(F("DEMO complete; returning to sensor mode"));
            }
            else if (step != static_cast<uint8_t>(demoStep))
            {
                demoStep = step;
                Level levels[sensorCount];
                for (uint8_t i = 0; i < sensorCount; ++i) levels[i] = demoColors[(i + step) % demoColorCount];
                showLevels(levels);
            }
        }
        if (demoStep < 0) showLevels(sensed);
    }
    if (static_cast<uint32_t>(now - lastReport) >= reportPeriodMs)
    {
        lastReport = now;
        report();
    }
}
