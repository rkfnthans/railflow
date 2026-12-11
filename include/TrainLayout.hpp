#pragma once

#include <cstddef>
#include "../firmware/railflow_fsr_uno/FsrChannelLayout.hpp"

// Capstone mock-up geometry and wiring order. Values here describe the physical
// model; they are not the camera's 1200x600 canonical coordinate system.
namespace TrainLayout
{
    inline constexpr std::size_t CAR_COUNT = FsrChannelLayout::carCount;
    inline constexpr std::size_t FSR_PER_CAR = FsrChannelLayout::sensorsPerCar;
    inline constexpr std::size_t TOTAL_FSR_COUNT = FsrChannelLayout::channelCount;

    inline constexpr double CAR_LENGTH_CM = 25.0; // train length direction
    inline constexpr double CAR_WIDTH_CM = 15.0;
    inline constexpr double CAR_HEIGHT_CM = 15.0; // approximate target height
    inline constexpr double TOTAL_BODY_LENGTH_CM = CAR_COUNT * CAR_LENGTH_CM;

    // Each car has three FSR402 sensors arranged in a triangle.
    // Mounting coordinates and sensor spacing are to be set during assembly.
    // Zero-based indices: (car, sensor) -> RF1 adc field / CD74HC4067 C channel.
    constexpr std::size_t channelIndex(std::size_t car, std::size_t sensor)
    {
        return FsrChannelLayout::channelsByCar[car][sensor];
    }

    constexpr std::size_t sensorPosition(std::size_t channel)
    {
        for (std::size_t position = 0; position < TOTAL_FSR_COUNT; ++position)
            if (channelIndex(position / FSR_PER_CAR, position % FSR_PER_CAR) == channel)
                return position;
        return TOTAL_FSR_COUNT;
    }
    constexpr std::size_t carIndex(std::size_t channel)
    {
        return sensorPosition(channel) / FSR_PER_CAR;
    }
    constexpr std::size_t sensorIndex(std::size_t channel)
    {
        return sensorPosition(channel) % FSR_PER_CAR;
    }

    static_assert(CAR_COUNT == 3 && FSR_PER_CAR == 3 && TOTAL_FSR_COUNT == 9);
}
