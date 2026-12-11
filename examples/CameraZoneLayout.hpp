#pragma once

#include <array>
#include <cmath>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>
#include <opencv2/imgproc.hpp>
#include "HeadColorDetector.hpp"
#include "TrainLayout.hpp"

struct CameraZoneLayout
{
    using Edge = std::array<cv::Point2f, TrainLayout::CAR_COUNT + 1>;
    using Polygon = std::vector<cv::Point2f>;
    using Zones = std::array<Polygon, TrainLayout::CAR_COUNT>;
    struct Counts
    {
        std::array<std::size_t, TrainLayout::CAR_COUNT> front{}, rear{}, platform{};
    };
    enum class Section { Front, Rear, Platform };
    struct Zone { std::size_t car; Section section; };

    cv::Size reference;
    Zones train;
    Zones platform;
    bool reverseCarOrder = false;
    bool reverseCarEnds = false;

    std::size_t carIndexAt(std::size_t position) const
    {
        return reverseCarOrder ? train.size() - 1 - position : position;
    }

    static CameraZoneLayout load(const std::string& path)
    {
        cv::FileStorage file(path, cv::FileStorage::READ);
        if (!file.isOpened()) throw std::runtime_error("Cannot open camera zone layout: " + path);
        cv::Size reference;
        file["width"] >> reference.width;
        file["height"] >> reference.height;
        const auto readFlag = [&](const char* name) {
            const auto node = file[name];
            if (node.empty()) return false;
            if (!node.isInt() || (int(node) != 0 && int(node) != 1))
                throw std::runtime_error(std::string(name) + " must be 0 or 1");
            return int(node) == 1;
        };
        const auto readEdge = [&](const char* name) {
            Edge edge{};
            const auto node = file[name];
            if (!node.isSeq() || node.size() != edge.size())
                throw std::runtime_error(std::string(name) + " must contain four [x, y] points");
            for (std::size_t i = 0; i < edge.size(); ++i)
            {
                const auto point = node[static_cast<int>(i)];
                if (!point.isSeq() || point.size() != 2 || !(point[0].isReal() || point[0].isInt()) ||
                    !(point[1].isReal() || point[1].isInt()))
                    throw std::runtime_error(std::string(name) + " has an invalid point");
                edge[i] = {static_cast<float>(point[0]), static_cast<float>(point[1])};
            }
            return edge;
        };
        return fromEdges(reference, readEdge("platform_back"), readEdge("platform_edge"),
            readEdge("train_door"), readEdge("train_wall"), readFlag("reverse_car_order"), readFlag("reverse_car_ends"));
    }

    static CameraZoneLayout fromEdges(cv::Size reference, const Edge& back, const Edge& edge,
        const Edge& door, const Edge& wall, bool reverseCarOrder = false, bool reverseCarEnds = false)
    {
        if (reference.width <= 0 || reference.height <= 0)
            throw std::runtime_error("Camera zone layout requires a positive reference size");
        for (const auto* points : {&back, &edge, &door, &wall})
        {
            float previousX = -1.f;
            for (const auto& point : *points)
            {
                if (!(point.x >= 0 && point.x < reference.width && point.y >= 0 &&
                    point.y < reference.height && point.x > previousX))
                    throw std::runtime_error("Each edge must run left to right inside the image");
                previousX = point.x;
            }
        }
        CameraZoneLayout layout{reference, {}, {}, reverseCarOrder, reverseCarEnds};
        for (std::size_t i = 0; i < back.size(); ++i)
            if (!(back[i].y < edge[i].y && edge[i].y <= door[i].y && door[i].y < wall[i].y))
                throw std::runtime_error("Camera zone edges must run from platform back to train wall");
        for (std::size_t car = 0; car < layout.train.size(); ++car)
        {
            layout.train[car] = {door[car], door[car + 1], wall[car + 1], wall[car]};
            layout.platform[car] = {back[car], back[car + 1], edge[car + 1], edge[car]};
            if (!cv::isContourConvex(layout.train[car]) || !cv::isContourConvex(layout.platform[car]))
                throw std::runtime_error("Camera zones must be convex four-sided regions");
        }
        return layout;
    }

    void save(const std::filesystem::path& path) const
    {
        auto temporary = path;
        temporary += ".tmp";
        cv::FileStorage file(temporary.string(), cv::FileStorage::WRITE | cv::FileStorage::FORMAT_YAML);
        if (!file.isOpened()) throw std::runtime_error("Cannot write camera zone layout");
        file << "width" << reference.width << "height" << reference.height;
        file << "reverse_car_order" << static_cast<int>(reverseCarOrder);
        file << "reverse_car_ends" << static_cast<int>(reverseCarEnds);
        const auto writeEdge = [&](const char* name, const Zones& zones, std::size_t left, std::size_t right) {
            file << name << "[";
            for (const auto& zone : zones) file << zone[left];
            file << zones.back()[right] << "]";
        };
        writeEdge("platform_back", platform, 0, 1);
        writeEdge("platform_edge", platform, 3, 2);
        writeEdge("train_door", train, 0, 1);
        writeEdge("train_wall", train, 3, 2);
        file.release();
        // Check the complete temporary file before replacing the last usable calibration.
        load(temporary.string());
        std::filesystem::rename(temporary, path);
    }

    bool fits(cv::Size frame) const
    {
        return std::abs(static_cast<double>(frame.width) / frame.height -
            static_cast<double>(reference.width) / reference.height) < .01;
    }

    std::optional<Zone> locate(cv::Point2d center, cv::Size frame, bool reverseEnds = false) const
    {
        const cv::Point2f point{static_cast<float>(center.x * reference.width / frame.width),
            static_cast<float>(center.y * reference.height / frame.height)};
        // A head on a shared border is assigned once, starting with the leftmost zone.
        for (std::size_t car = 0; car < train.size(); ++car)
        {
            if (cv::pointPolygonTest(train[car], point, false) >= 0)
            {
                const auto& region = train[car];
                const auto top = (region[0] + region[1]) * .5f;
                const auto bottom = (region[3] + region[2]) * .5f;
                const bool imageLeft = (bottom - top).cross(point - top) > 0;
                const bool flipEnds = reverseCarEnds != reverseEnds;
                return Zone{carIndexAt(car), imageLeft != flipEnds ? Section::Front : Section::Rear};
            }
            if (cv::pointPolygonTest(platform[car], point, false) >= 0) return Zone{carIndexAt(car), Section::Platform};
        }
        return std::nullopt;
    }

    Counts count(const std::vector<HeadCandidate>& heads, cv::Size frame, bool reverseEnds) const
    {
        Counts totals;
        for (const auto& head : heads)
        {
            const auto zone = locate(head.marker.center, frame, reverseEnds);
            if (!zone) continue;
            switch (zone->section)
            {
                case Section::Front: ++totals.front[zone->car]; break;
                case Section::Rear: ++totals.rear[zone->car]; break;
                case Section::Platform: ++totals.platform[zone->car]; break;
            }
        }
        return totals;
    }
};
