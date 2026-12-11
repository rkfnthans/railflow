#pragma once

#include <algorithm>
#include <iostream>
#include <optional>
#include <string_view>
#include <utility>
#include "CameraZoneLayout.hpp"

class CameraZoneCalibration
{
public:
    bool active() const { return active_; }
    cv::Size reference() const { return reference_; }

    void start(cv::Size frame, bool reverseCarOrder = false, bool reverseCarEnds = false)
    {
        reference_ = frame;
        reverseCarOrder_ = reverseCarOrder;
        reverseCarEnds_ = reverseCarEnds;
        points_.clear();
        preview_.reset();
        error_.clear();
        active_ = true;
    }

    void cancel() { active_ = false; }

    void click(cv::Point point)
    {
        if (!active_ || points_.size() == pointCount || !cv::Rect(cv::Point{}, reference_).contains(point)) return;
        points_.emplace_back(point);
        error_.clear();
        if (points_.size() == pointCount)
        {
            try { preview_ = makeLayout(); }
            catch (const std::exception& error) { error_ = error.what(); }
        }
    }

    void undo()
    {
        if (!points_.empty()) points_.pop_back();
        preview_.reset();
        error_.clear();
    }

    const std::optional<CameraZoneLayout>& preview() const { return preview_; }

    std::optional<CameraZoneLayout> save(const std::filesystem::path& path)
    {
        if (!preview_) return std::nullopt;
        try { preview_->save(path); }
        catch (const std::exception& error)
        {
            error_ = "Save failed. Check the layout file permissions and retry.";
            std::cerr << error.what() << '\n';
            return std::nullopt;
        }
        active_ = false;
        return preview_;
    }

    void draw(cv::Mat& frame) const
    {
        for (std::size_t row = 0; row < edgeStarts.size(); ++row)
        {
            const cv::Scalar color = row < 2 ? cv::Scalar{255, 224, 113} : cv::Scalar{100, 211, 255};
            const auto first = edgeStarts[row];
            for (auto index = first; index < edgeStarts[row] + edgeLengths[row] && index < points_.size(); ++index)
            {
                if (index > first) cv::line(frame, points_[index - 1], points_[index], color, 2, cv::LINE_AA);
                cv::circle(frame, points_[index], 6, {25, 25, 25}, cv::FILLED, cv::LINE_AA);
                cv::circle(frame, points_[index], 4, color, cv::FILLED, cv::LINE_AA);
            }
        }
        cv::Mat canvas;
        const double font = std::clamp(frame.cols / 1800.0, .55, 1.25);
        const int lineHeight = cvRound(27 * font);
        cv::copyMakeBorder(frame, canvas, 0, 3 * lineHeight + 8, 0, 0, cv::BORDER_CONSTANT, {25, 25, 25});
        const auto instruction = nextInstruction();
        const auto drawLine = [&](std::string_view line, int row, cv::Scalar color) {
            const auto width = cv::getTextSize(std::string(line), cv::FONT_HERSHEY_SIMPLEX, font, 1, nullptr).width;
            const auto scale = std::min(font, font * (canvas.cols - 20) / std::max(1, width));
            cv::putText(canvas, std::string(line), {10, frame.rows + row * lineHeight},
                cv::FONT_HERSHEY_SIMPLEX, scale, color, 1, cv::LINE_AA);
        };
        drawLine(instruction, 1, {255, 255, 255});
        if (!error_.empty()) drawLine(error_, 2, {100, 145, 255});
        drawLine("Backspace: undo  |  R: restart  |  Esc: cancel", 3, {225, 225, 225});
        frame = std::move(canvas);
    }

private:
    static constexpr std::size_t pointCount = 12;
    static constexpr std::array<std::size_t, 4> edgeStarts{0, 4, 8, 10};
    static constexpr std::array<std::size_t, 4> edgeLengths{4, 4, 2, 2};

    CameraZoneLayout makeLayout() const
    {
        const CameraZoneLayout::Edge door{points_[0], points_[1], points_[2], points_[3]};
        const CameraZoneLayout::Edge wall{points_[4], points_[5], points_[6], points_[7]};
        const auto extendDividers = [&](std::size_t left) {
            const auto start = points_[left];
            const auto delta = points_[left + 1] - start;
            CameraZoneLayout::Edge edge{start, {}, {}, points_[left + 1]};
            for (std::size_t i = 1; i + 1 < edge.size(); ++i)
            {
                const auto divider = wall[i] - door[i];
                const auto cross = delta.cross(divider);
                if (std::abs(cross) < 1e-3)
                    throw std::runtime_error("A train divider does not cross the platform edge");
                edge[i] = start + static_cast<float>((door[i] - start).cross(divider) / cross) * delta;
            }
            return edge;
        };
        return CameraZoneLayout::fromEdges(reference_, extendDividers(10), extendDividers(8), door, wall,
            reverseCarOrder_, reverseCarEnds_);
    }

    std::string nextInstruction() const
    {
        if (preview_) return "Check the six zones. Press Enter to save and resume counting.";
        const auto next = points_.size();
        if (next == pointCount) return "Invalid zone geometry. Undo points or press R to restart.";
        constexpr std::array<std::string_view, 4> names{
            "Train edge facing platform", "Opposite train edge", "Platform edge facing train", "Far platform edge"};
        constexpr std::array<std::string_view, 4> positions{"left end", "1st divider", "2nd divider", "right end"};
        std::size_t row = 0;
        while (next >= edgeStarts[row] + edgeLengths[row]) ++row;
        const auto position = next - edgeStarts[row];
        const auto label = row >= 2 && position == 1 ? positions.back() : positions[position];
        return std::to_string(next + 1) + "/12   " + std::string(names[row]) + " - click " + std::string(label);
    }

    bool active_ = false;
    bool reverseCarOrder_ = false;
    bool reverseCarEnds_ = false;
    cv::Size reference_;
    std::vector<cv::Point2f> points_;
    std::optional<CameraZoneLayout> preview_;
    std::string error_;
};
