#pragma once

#include <stdint.h>

namespace FsrChannelLayout
{
    constexpr uint8_t carCount = 3;
    constexpr uint8_t sensorsPerCar = 3;
    constexpr uint8_t channelCount = carCount * sensorsPerCar;

    // Car order, then physical FSR order. RF1 fields stay in ascending MUX channel order.
    constexpr uint8_t channelsByCar[carCount][sensorsPerCar]{
        {0, 6, 1},
        {2, 7, 3},
        {4, 5, 8}
    };
}
