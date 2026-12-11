#pragma once

#include <string.h>
#include "VehicleLoadLed.hpp"

class HostLedCommand
{
public:
    void receive(char byte, uint32_t now)
    {
        if (byte == '\n')
        {
            if (!overlong_ && decodeLine())
            {
                lastCommand_ = now;
                active_ = true;
            }
            size_ = 0;
            overlong_ = false;
        }
        else if (size_ < sizeof(buffer_)) buffer_[size_++] = byte;
        else overlong_ = true;
    }

    void expire(uint32_t now)
    {
        if (active_ && now - lastCommand_ >= timeoutMs) active_ = false;
    }

    VehicleLoadLed::Level level(uint8_t car) const
    {
        return active_ && car < VehicleLoadLed::carCount ? levels_[car] : VehicleLoadLed::Level::Off;
    }

private:
    using Level = VehicleLoadLed::Level;
    static constexpr uint32_t timeoutMs = 1000;
    static constexpr uint8_t prefixLength = 5;
    static constexpr uint8_t lineLength = prefixLength + VehicleLoadLed::carCount;

    static bool decodeColor(char code, Level& level)
    {
        switch (code)
        {
            case '0': level = Level::Off; return true;
            case 'G': level = Level::Green; return true;
            case 'A': level = Level::Orange; return true;
            case 'R': level = Level::Red; return true;
            default: return false;
        }
    }

    bool decodeLine()
    {
        const bool complete = size_ == lineLength || (size_ == lineLength + 1 && buffer_[lineLength] == '\r');
        if (!complete || memcmp(buffer_, "RFL1,", prefixLength) != 0) return false;
        Level next[VehicleLoadLed::carCount]{};
        for (uint8_t car = 0; car < VehicleLoadLed::carCount; ++car)
            if (!decodeColor(buffer_[prefixLength + car], next[car])) return false;
        for (uint8_t car = 0; car < VehicleLoadLed::carCount; ++car)
            levels_[car] = next[car];
        return true;
    }

    char buffer_[lineLength + 1]{}; // Space for CRLF input before the LF.
    Level levels_[VehicleLoadLed::carCount]{};
    uint32_t lastCommand_ = 0;
    uint8_t size_ = 0;
    bool overlong_ = false;
    bool active_ = false;
};
