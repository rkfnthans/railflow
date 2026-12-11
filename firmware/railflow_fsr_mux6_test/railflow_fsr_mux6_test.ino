#include <Arduino.h>

// CD74HC4067: S0..S3 -> D2..D5, SIG/COM -> A0, EN/E -> GND.
constexpr uint8_t selectPins[] = {2, 3, 4, 5};
constexpr uint8_t signalPin = A0;
// CAR1: C0, C1 / CAR2: C3, C4 / CAR3: C6, C7.
constexpr uint8_t channels[] = {0, 1, 3, 4, 6, 7};
constexpr uint8_t samplesPerChannel = 4;

uint16_t readMuxChannel(uint8_t channel)
{
    for (uint8_t bit = 0; bit < sizeof(selectPins); ++bit)
        digitalWrite(selectPins[bit], (channel & (1U << bit)) ? HIGH : LOW);

    // Allow the newly selected input to settle, then discard the first conversion.
    delayMicroseconds(1000);
    (void)analogRead(signalPin);

    uint16_t sum = 0;
    for (uint8_t sample = 0; sample < samplesPerChannel; ++sample)
        sum += analogRead(signalPin);
    return (sum + samplesPerChannel / 2) / samplesPerChannel;
}

void setup()
{
    for (const uint8_t pin : selectPins)
    {
        pinMode(pin, OUTPUT);
        digitalWrite(pin, LOW);
    }
    analogReference(DEFAULT);
    Serial.begin(115200);
}

void loop()
{
    for (uint8_t i = 0; i < sizeof(channels); ++i)
    {
        const uint8_t channel = channels[i];
        if (i != 0) Serial.write('\t');
        Serial.write('C');
        Serial.print(channel);
        Serial.write(':');
        Serial.print(readMuxChannel(channel));
    }
    Serial.println();
    delay(100);
}
