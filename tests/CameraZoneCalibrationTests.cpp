#include "CameraZoneCalibration.hpp"
#include "CameraHeadTracker.hpp"

namespace
{
    void require(bool result, const char* message)
    {
        if (!result) throw std::runtime_error(message);
    }

    void testHeadTracking(const CameraZoneLayout& layout)
    {
        using namespace std::chrono_literals;
        const auto head = [](int x, int y) {
            HeadCandidate candidate{"brown", {}};
            candidate.marker.center = {static_cast<double>(x), static_cast<double>(y)};
            candidate.marker.bounds = {x - 10, y - 10, 20, 20};
            return candidate;
        };
        const auto start = CameraHeadTracker::Clock::time_point{};
        const auto inZone = [&](cv::Point2d center) { return layout.locate(center, layout.reference).has_value(); };
        CameraHeadTracker tracker;
        auto duplicate = head(251, 401);
        duplicate.color = "red";
        const std::array initial{head(250, 400), head(273, 400), head(250, 120), head(250, 260), duplicate};
        require(tracker.update(initial, start, inZone).size() == 3, "Rail and overlapping color masks do not add extra tracks");
        require(tracker.update({}, start + 1s, inZone).size() == 3, "Brief dropouts preserve every in-zone head");
        auto returning = head(254, 402);
        returning.color = "red";
        require(tracker.update(std::span{&returning, 1}, start + 1500ms, inZone).size() == 3,
            "A nearby re-detection refreshes one head without duplicating it");
        const auto& retained = tracker.update({}, start + 2s, inZone);
        require(retained.size() == 1 && retained.front().head.marker.center == returning.marker.center,
            "Unseen neighbors expire independently after two seconds");
        require(tracker.update({}, start + 3499ms, inZone).size() == 1 &&
            tracker.update({}, start + 3500ms, inZone).empty(), "The hold restarts from the last re-detection");

        const auto leftOfBoundary = [](cv::Point2d center) { return center.x < 200; };
        const std::array crossingStart{head(196, 100)};
        const std::array crossingEnd{head(202, 100)};
        require(tracker.update(crossingStart, start + 4s, leftOfBoundary).size() == 1 &&
            tracker.update(crossingEnd, start + 4100ms, leftOfBoundary).empty(),
            "A head observed moving outside a zone is removed without a hold");
    }
}

int main()
{
    try
    {
        const cv::Size frame{1000, 600};
        const std::array<cv::Point, 12> points{{{130, 350}, {350, 330}, {620, 310}, {890, 300},
            {140, 520}, {375, 510}, {652, 480}, {905, 470}, {70, 220}, {980, 195}, {30, 60}, {990, 50}}};
        const auto path = std::filesystem::path("camera-zone-calibration-test.yml");

        CameraZoneCalibration editor;
        editor.start(frame);
        cv::Mat canvas(frame, CV_8UC3, cv::Scalar::all(0));
        editor.draw(canvas);
        require(canvas.cols == frame.width && canvas.rows > frame.height,
            "Calibration instructions should appear below the live image");
        editor.click({10, frame.height});
        for (const auto point : points) editor.click(point);
        require(editor.preview().has_value(), "Valid calibration did not produce a preview");
        const auto first = editor.save(path);
        require(first.has_value() && !editor.active(), "Valid calibration did not save");
        require(first->carIndexAt(0) == 0 && first->carIndexAt(2) == 2, "Default numbering follows image order");

        const auto& divider = first->train[0][2] - first->train[0][1];
        const auto platformDivider = first->platform[0][2] - first->train[0][1];
        require(std::abs(divider.cross(platformDivider)) < 0.01, "Station boundary did not extend the train divider");
        require(first->platform[0][2] == first->platform[1][3], "Platform zones do not share their boundary");

        editor.start(frame, true, true);
        for (std::size_t i = 0; i + 1 < points.size(); ++i) editor.click(points[i]);
        editor.click({20, 55});
        require(!editor.preview() && !editor.save(path), "Reversed platform edge was accepted");
        require(CameraZoneLayout::load(path.string()).platform == first->platform, "Invalid calibration replaced saved zones");
        editor.undo();
        editor.click({985, 70});
        const auto second = editor.save(path);
        const auto reloaded = CameraZoneLayout::load(path.string());
        require(second.has_value() && reloaded.platform == second->platform && reloaded.platform != first->platform &&
            reloaded.train == first->train && reloaded.reference == frame, "Updated calibration did not persist");
        require(reloaded.reverseCarOrder && reloaded.reverseCarEnds && reloaded.carIndexAt(0) == 2 &&
            reloaded.carIndexAt(2) == 0, "Reversed numbering and cabin ends survive recalibration and reload");
        for (std::size_t position = 0; position < reloaded.train.size(); ++position)
        {
            const auto& region = reloaded.train[position];
            const auto left = (region[0] + region[3]) * .5f;
            const auto right = (region[1] + region[2]) * .5f;
            const cv::Point2d leftHalf = left + .25f * (right - left);
            const cv::Point2d rightHalf = left + .75f * (right - left);
            const auto rear = reloaded.locate(leftHalf, frame);
            const auto front = reloaded.locate(rightHalf, frame);
            const auto toggled = reloaded.locate(leftHalf, frame, true);
            require(rear && front && toggled && rear->car == reloaded.carIndexAt(position) && front->car == rear->car &&
                rear->section == CameraZoneLayout::Section::Rear && front->section == CameraZoneLayout::Section::Front &&
                toggled->section == CameraZoneLayout::Section::Front, "Every cabin reverses front and rear independently of its number");
        }
        std::vector<HeadCandidate> leftSide(2);
        leftSide[0].marker.center = {250, 400};
        leftSide[1].marker.center = {250, 120};
        const auto totals = reloaded.count(leftSide, frame, false);
        require(totals.front[2] + totals.rear[2] == 1 && totals.platform[2] == 1 &&
            totals.front[0] + totals.rear[0] == 0 && totals.platform[0] == 0,
            "The same image-side cabin and platform both count toward reversed CAR3");
        testHeadTracking(reloaded);
        std::filesystem::remove(path);
        std::cout << "Camera zone calibration passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
