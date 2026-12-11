#include "HeadColorDetector.hpp"

#include <algorithm>
#include <span>
#include <stdexcept>
#include <utility>
#include <opencv2/imgproc.hpp>

namespace
{
    struct ColorBand
    {
        std::array<int, 3> lower;
        std::array<int, 3> upper;
    };

    constexpr ColorBand blue[]{ {{92, 75, 65}, {135, 255, 255}} };
    constexpr ColorBand yellow[]{ {{22, 75, 110}, {38, 255, 255}}, {{22, 50, 175}, {38, 74, 255}} };
    constexpr ColorBand green[]{ {{39, 75, 65}, {91, 255, 255}} };
    // Auto exposure on the USB camera lifts black foam into cool, muted gray.
    constexpr ColorBand black[]{ {{0, 0, 0}, {179, 255, 64}},
        {{0, 0, 65}, {179, 24, 150}}, {{80, 15, 65}, {150, 74, 210}} };
    // The USB camera can make brown foam look muted and bring its hue across the red wrap.
    constexpr ColorBand brown[]{ {{9, 75, 65}, {21, 255, 210}},
        {{0, 44, 65}, {21, 74, 204}}, {{166, 44, 65}, {179, 74, 204}} };
    constexpr ColorBand red[]{ {{166, 75, 65}, {179, 255, 255}}, {{0, 75, 65}, {8, 255, 255}} };

    struct HeadColor
    {
        std::string_view name;
        std::span<const ColorBand> bands;
        double minCircularity = 0.58;
    };

    constexpr HeadColor colors[]{
        {"blue", blue}, {"yellow", yellow}, {"green", green}, {"black", black},
        {"brown", brown, 0.52}, {"red", red},
    };
}

bool isHeadColor(std::string_view name)
{
    if (name == "all") return true;
    for (const auto& color : colors)
        if (color.name == name) return true;
    return false;
}

std::vector<HeadCandidate> detectHeadCandidates(const cv::Mat& frame, std::string_view color)
{
    if (!isHeadColor(color)) throw std::invalid_argument("unknown head color");
    if (frame.empty() || frame.dims != 2 || frame.type() != CV_8UC3)
        throw std::invalid_argument("head detector requires a nonempty CV_8UC3 BGR frame");
    cv::Mat hsv;
    cv::cvtColor(frame, hsv, cv::COLOR_BGR2HSV);
    // Keep the VGA minimum at higher resolutions so distant heads can benefit from the extra pixels.
    constexpr double vgaPixels = 640.0 * 480.0;
    const double minArea = std::min(static_cast<double>(frame.total()), vgaPixels) * 0.001;
    std::vector<HeadCandidate> heads;
    for (const auto& profile : colors)
    {
        if (color != "all" && color != profile.name) continue;
        cv::Mat mask;
        for (const auto& band : profile.bands)
        {
            cv::Mat shade;
            cv::inRange(hsv, cv::Scalar(band.lower[0], band.lower[1], band.lower[2]),
                cv::Scalar(band.upper[0], band.upper[1], band.upper[2]), shade);
            if (mask.empty()) mask = std::move(shade);
            else cv::bitwise_or(mask, shade, mask);
        }
        MarkerDetectorConfig config;
        config.minArea = minArea;
        config.maxArea = static_cast<double>(frame.total()) * 0.28;
        config.morphologyKernelSize = 5;
        config.minCircularity = profile.minCircularity;
        config.minAspectRatio = 0.5;
        config.rejectFrameEdge = true;
        const CameraPassengerDetector detector{config, CoordinateMapper{}};
        for (const auto& marker : detector.detectMask(std::move(mask)))
            heads.push_back({profile.name, marker});
    }
    return heads;
}
