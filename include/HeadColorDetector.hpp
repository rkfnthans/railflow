#pragma once

#include <string_view>
#include "CameraPassengerDetector.hpp"

inline constexpr std::string_view headColorNames = "all|blue|yellow|green|black|brown|red";
bool isHeadColor(std::string_view name);

struct HeadCandidate
{
    std::string_view color;
    MarkerDetection marker;
};

// Prototype for solid-colored foam heads under controlled lighting.
std::vector<HeadCandidate> detectHeadCandidates(const cv::Mat& frame, std::string_view color);
