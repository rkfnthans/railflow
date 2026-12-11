#include <algorithm>
#include <array>
#include <chrono>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <limits>
#include <map>
#include <optional>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>
#include <opencv2/core/version.hpp>
#include <opencv2/highgui.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
#include "CameraFrameReader.hpp"
#include "CameraHeadTracker.hpp"
#include "CameraPreviewOptions.hpp"
#include "CameraZoneCalibration.hpp"
#include "CameraZoneLayout.hpp"
#include "ConsoleSupport.hpp"
#include "HeadColorDetector.hpp"
#include "TrainLayout.hpp"

#ifdef __APPLE__
void requestMacCameraAccess();
#endif

namespace
{
    using Clock = std::chrono::steady_clock;
    using ColorCounts = std::map<std::string_view, std::size_t>;
    using CarRegions = std::array<cv::Rect, TrainLayout::CAR_COUNT>;
    constexpr const char* windowName = "RailFlow Camera Preview";

    struct OpenedCamera
    {
        std::unique_ptr<CameraFrameReader> reader;
        cv::Mat firstFrame;
    };

    std::vector<int> backends(CameraBackend requested)
    {
#ifdef _WIN32
        if (requested == CameraBackend::DirectShow) return {cv::CAP_DSHOW};
        if (requested == CameraBackend::MediaFoundation) return {cv::CAP_MSMF};
        return {cv::CAP_DSHOW, cv::CAP_MSMF};
#else
        if (requested != CameraBackend::Automatic)
            throw std::invalid_argument("dshow and msmf backends require Windows");
        return {cv::CAP_ANY};
#endif
    }

    OpenedCamera openCamera(int index, const CameraPreviewOptions& options)
    {
        for (const int backend : backends(options.backend))
        {
            try
            {
                const CameraCaptureOptions capture{backend, options.width, options.height,
                    static_cast<double>(options.framesPerSecond)};
                auto reader = std::unique_ptr<CameraFrameReader>(
                    new CameraFrameReader(CameraFrameReader::camera(index, capture)));
                auto frame = reader->read();
                if (!frame) throw std::runtime_error("Camera returned no frame");
                std::cout << "camera=" << index << " backend=" << reader->backendName()
                          << " actual_size=" << frame->cols << 'x' << frame->rows
                          << " nominal_fps=" << reader->nominalFramesPerSecond() << '\n' << std::flush;
                return {std::move(reader), std::move(*frame)};
            }
            catch (const std::exception& error)
            {
                std::cerr << "camera=" << index << " backend_id=" << backend
                          << " failed: " << error.what() << '\n';
            }
        }
        throw std::runtime_error("Camera unavailable. Check index, USB connection, camera permissions and other camera apps.");
    }

    cv::Mat testPattern(cv::Size size, std::size_t index)
    {
        cv::Mat frame(size, CV_8UC3, cv::Scalar{30, 30, 30});
        const std::vector<cv::Scalar> colors{{220, 220, 220}, {0, 220, 220}, {220, 220, 0},
            {0, 220, 0}, {220, 0, 220}, {0, 0, 220}, {220, 0, 0}};
        for (std::size_t bar = 0; bar < colors.size(); ++bar)
        {
            const int left = static_cast<int>(bar) * size.width / static_cast<int>(colors.size());
            const int right = static_cast<int>(bar + 1) * size.width / static_cast<int>(colors.size());
            cv::rectangle(frame, {left, 0}, {right, size.height - 1}, colors[bar], cv::FILLED);
        }
        const int x = static_cast<int>((index * 5) % static_cast<std::size_t>(size.width));
        cv::line(frame, {x, 65}, {x, size.height - 1}, {255, 255, 255}, 3);
        return frame;
    }

    cv::Mat headTestPattern(cv::Size size)
    {
        cv::Mat frame(size, CV_8UC3, cv::Scalar::all(165));
        const cv::Scalar colors[]{ {230, 50, 20}, {0, 235, 255}, {30, 205, 30},
            {20, 20, 20}, {40, 72, 120}, {18, 20, 230}, {240, 240, 240} };
        for (int i = 0; i < 7; ++i)
        {
            const cv::Point center{(2 * (i % 4) + 1) * size.width / 8,
                (2 * (i / 4) + 1) * size.height / 4};
            cv::ellipse(frame, center, {size.width / 19, size.height / 9},
                0, 0, 360, colors[i], cv::FILLED);
        }
        return frame;
    }

    void drawHead(cv::Mat& frame, const HeadCandidate& head, bool held = false)
    {
        const auto bounds = head.marker.bounds;
        const std::string label = std::string(head.color) + (held ? " (hold)" : "");
        const auto color = held ? cv::Scalar{185, 185, 185} : cv::Scalar{30, 250, 255};
        cv::rectangle(frame, bounds, color, held ? 1 : 2);
        cv::circle(frame, head.marker.center, 3, color, cv::FILLED);
        const cv::Point labelOrigin{bounds.x, std::max(15, bounds.y - 4)};
        cv::putText(frame, label, labelOrigin, cv::FONT_HERSHEY_SIMPLEX,
            0.5, {10, 10, 10}, 3, cv::LINE_AA);
        cv::putText(frame, label, labelOrigin, cv::FONT_HERSHEY_SIMPLEX,
            0.5, {255, 255, 255}, 1, cv::LINE_AA);
    }

    bool containsCenter(const cv::Rect& rect, cv::Point2d center)
    {
        return center.x >= rect.x && center.x < rect.x + rect.width &&
            center.y >= rect.y && center.y < rect.y + rect.height;
    }

    bool allRegionsReady(const CarRegions& regions)
    {
        return std::ranges::none_of(regions, [](const cv::Rect& rect) { return rect.empty(); });
    }

    void publishFile(const std::filesystem::path& temporary, const std::filesystem::path& output)
    {
        // On Windows a reader may briefly block replacement. Retry on the next update.
        std::error_code error;
        std::filesystem::rename(temporary, output, error);
        if (error && error != std::errc::permission_denied)
            throw std::system_error(error, "Could not publish camera output");
    }

    void publishLiveFrame(const cv::Mat& frame, const std::filesystem::path& output)
    {
        constexpr int previewWidth = 1280;
        cv::Mat preview;
        if (frame.cols > previewWidth)
        {
            const auto scale = static_cast<double>(previewWidth) / frame.cols;
            cv::resize(frame, preview, {}, scale, scale, cv::INTER_AREA);
        }
        else preview = frame;
        std::vector<unsigned char> jpeg;
        if (!cv::imencode(".jpg", preview, jpeg, {cv::IMWRITE_JPEG_QUALITY, 82}))
            throw std::runtime_error("Could not encode live camera image");
        auto temporary = output;
        temporary += ".tmp";
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        file.write(reinterpret_cast<const char*>(jpeg.data()), static_cast<std::streamsize>(jpeg.size()));
        file.close();
        if (!file) throw std::runtime_error("Could not write live camera image: " + temporary.string());
        publishFile(temporary, output);
    }

    void publishHeadZones(const std::filesystem::path& output, const CarRegions& regions,
        const std::vector<HeadCandidate>& heads, bool reverseEnds, bool testPattern,
        const std::optional<CameraZoneLayout::Counts>& calibratedCounts)
    {
        auto temporary = output;
        temporary += ".tmp";
        std::ofstream file(temporary, std::ios::trunc);
        const bool ready = calibratedCounts.has_value() || allRegionsReady(regions);
        file << "{\"ready\":" << (ready ? "true" : "false")
             << ",\"source\":\"" << (testPattern ? "test-pattern" : "camera") << "\",\"cars\":[";
        if (ready)
        {
            for (std::size_t car = 0; car < regions.size(); ++car)
            {
                std::size_t front = 0, rear = 0;
                if (calibratedCounts)
                {
                    front = calibratedCounts->front[car];
                    rear = calibratedCounts->rear[car];
                }
                else
                {
                    const auto& rect = regions[car];
                    const bool horizontal = rect.width >= rect.height;
                    const double middle = horizontal ? rect.x + rect.width / 2.0 : rect.y + rect.height / 2.0;
                    for (const auto& head : heads)
                    {
                        const auto center = head.marker.center;
                        if (!containsCenter(rect, center)) continue;
                        const bool firstHalf = (horizontal ? center.x : center.y) < middle;
                        if (firstHalf != reverseEnds) ++front;
                        else ++rear;
                    }
                }
                if (car != 0) file << ',';
                file << "{\"front\":" << front << ",\"rear\":" << rear << '}';
            }
        }
        file << ']';
        if (calibratedCounts)
        {
            file << ",\"platform\":[";
            for (std::size_t car = 0; car < calibratedCounts->platform.size(); ++car)
            {
                if (car != 0) file << ',';
                file << calibratedCounts->platform[car];
            }
            file << ']';
        }
        file << "}\n";
        file.close();
        if (!file) throw std::runtime_error("Could not write head zone data: " + temporary.string());
        publishFile(temporary, output);
    }

    void drawCarRegions(cv::Mat& frame, const CarRegions& regions, bool reverseEnds)
    {
        const cv::Scalar outline{255, 207, 104};
        for (std::size_t car = 0; car < regions.size(); ++car)
        {
            const auto rect = regions[car];
            if (rect.empty()) continue;
            cv::rectangle(frame, rect, outline, 2);
            const bool horizontal = rect.width >= rect.height;
            const cv::Point middle = horizontal ? cv::Point{rect.x + rect.width / 2, rect.y} :
                cv::Point{rect.x, rect.y + rect.height / 2};
            cv::line(frame, middle, middle + (horizontal ? cv::Point{0, rect.height - 1} :
                cv::Point{rect.width - 1, 0}), outline);
            const auto label = "CAR" + std::to_string(car + 1) + (reverseEnds ? " REAR / FRONT" : " FRONT / REAR");
            cv::putText(frame, label, rect.tl() + cv::Point{3, 18}, cv::FONT_HERSHEY_SIMPLEX, .52, outline, 2, cv::LINE_AA);
        }
    }

    void drawCalibratedRegions(cv::Mat& frame, const CameraZoneLayout& layout,
        const std::optional<CameraZoneLayout::Counts>& counts = std::nullopt)
    {
        const auto pixel = [&](const cv::Point2f& point) {
            return cv::Point{cvRound(point.x * frame.cols / layout.reference.width),
                cvRound(point.y * frame.rows / layout.reference.height)};
        };
        const auto draw = [&](const CameraZoneLayout::Polygon& zone, const std::string& label, const cv::Scalar& color) {
            std::vector<cv::Point> corners;
            for (const auto& point : zone) corners.push_back(pixel(point));
            cv::polylines(frame, corners, true, {34, 30, 25}, 6, cv::LINE_AA);
            cv::polylines(frame, corners, true, color, 3, cv::LINE_AA);
            const auto origin = corners.front() + cv::Point{10, 31};
            cv::putText(frame, label, origin, cv::FONT_HERSHEY_SIMPLEX, .64, {25, 25, 25}, 4, cv::LINE_AA);
            cv::putText(frame, label, origin, cv::FONT_HERSHEY_SIMPLEX, .64, color, 1, cv::LINE_AA);
        };
        for (std::size_t position = 0; position < layout.train.size(); ++position)
        {
            const auto car = layout.carIndexAt(position);
            const auto number = std::to_string(car + 1);
            const auto trainCount = counts ? "  |  " + std::to_string(counts->front[car] + counts->rear[car]) : "";
            const auto platformCount = counts ? "  |  " + std::to_string(counts->platform[car]) : "";
            draw(layout.train[position], "CAR " + number + trainCount, {255, 224, 113});
            draw(layout.platform[position], "PLATFORM " + number + platformCount, {100, 211, 255});
            if (position + 1 == layout.train.size()) continue;
            const auto from = layout.platform[position][2];
            const auto delta = layout.train[position][1] - from;
            for (const float offset : {0.f, .4f, .8f})
                cv::line(frame, pixel(from + offset * delta), pixel(from + (offset + .18f) * delta), {40, 64, 83}, 4, cv::LINE_AA);
        }
    }

    std::string colorSummary(const ColorCounts& counts)
    {
        std::string summary;
        for (const auto& [color, count] : counts)
        {
            if (!summary.empty()) summary += "  ";
            summary += std::string(color) + '=' + std::to_string(count);
        }
        return summary;
    }

    void overlay(cv::Mat& frame, const std::string& source, double fps, bool detectingHeads, bool reportingZones, bool fixedLayout)
    {
        cv::rectangle(frame, {0, 0}, {frame.cols - 1, 56}, {25, 25, 25}, cv::FILLED);
        std::ostringstream status;
        status << source << " | " << frame.cols << 'x' << frame.rows << " | "
               << std::fixed << std::setprecision(1) << fps << " fps";
        cv::putText(frame, status.str(), {10, 22}, cv::FONT_HERSHEY_SIMPLEX, 0.55, {255, 255, 255}, 1, cv::LINE_AA);
        const auto keys = fixedLayout ? "K: calibrate zones | F: flip ends | Q: close" :
            reportingZones ? "1/2/3: mark car | F: flip ends | C: clear | Q: close" :
            detectingHeads ? "R: select area | C: clear | Q / Esc: close" : "Q / Esc: close";
        cv::putText(frame, keys, {10, 45}, cv::FONT_HERSHEY_SIMPLEX, 0.5, {220, 220, 220}, 1, cv::LINE_AA);
    }

    void usage()
    {
        std::cout << "Usage: railflow_camera_preview [--camera 0] [--backend auto|dshow|msmf]\n"
                     "       [--width 640 --height 480 --fps 30] [--frames N] [--no-preview]\n"
                     "       [--detect-heads " << headColorNames << "] [--save-frame image.png] [--head-zones path.json]\n"
                     "       [--live-frame path.jpg] publish an annotated JPEG ten times per second\n"
                     "       [--zone-layout path.yml] [--calibrate-zones]\n"
                     "       railflow_camera_preview --probe [--backend auto|dshow|msmf]\n"
                     "       railflow_camera_preview --test-pattern [--frames N] [--no-preview]\n"
                     "Default: camera 0, 640x480 at requested 30 fps, continuous preview.\n"
                     "Windows auto tries DirectShow, then Media Foundation. Probe checks 0..3.\n"
                     "With a live preview and --zone-layout, press K to recalibrate the train and platform zones.\n"
                     "Q, Esc or window close stops the preview. Ctrl+C works in the console.\n"
                     "0 frames means continuous.\n";
    }
}

int main(int argc, char* argv[])
{
    try
    {
        const std::vector<std::string_view> arguments(argv + 1, argv + argc);
        const auto options = parseCameraPreviewOptions(arguments);
        if (options.help) { usage(); return 0; }
        installConsoleStopHandler();
#ifdef __APPLE__
        if (!options.testPattern) requestMacCameraAccess();
#endif
        std::cout << "RailFlow camera preview | OpenCV " << CV_VERSION << '\n'
                  << "requested_size=" << options.width << 'x' << options.height
                  << " requested_fps=" << options.framesPerSecond << '\n' << std::flush;
        if (options.probe)
        {
            int available{};
            for (int index = 0; index < 4 && !consoleStopRequested(); ++index)
            {
                try { const auto camera = openCamera(index, options); ++available; }
                catch (const std::exception& error) { std::cerr << "camera=" << index << ' ' << error.what() << '\n'; }
            }
            std::cout << "available_cameras=" << available << '\n';
            return available > 0 || consoleStopRequested() ? 0 : 1;
        }

        OpenedCamera camera;
        std::string source = "TEST PATTERN";
        if (!options.testPattern)
        {
            camera = openCamera(options.cameraIndex, options);
            source = "Camera " + std::to_string(options.cameraIndex) + " / " + camera.reader->backendName();
        }
        std::cout << "source=" << (options.testPattern ? "TEST_PATTERN" : "LIVE_CAMERA") << '\n' << std::flush;
        CameraZoneCalibration calibration;
        if (options.preview)
        {
            cv::namedWindow(windowName, cv::WINDOW_NORMAL);
            cv::resizeWindow(windowName, std::min(options.width, 1280), std::min(options.height, 720));
            if (!options.zoneLayoutFile.empty() && !options.testPattern)
                cv::setMouseCallback(windowName, [](int event, int x, int y, int, void* state) {
                    if (event == cv::EVENT_LBUTTONDOWN)
                        static_cast<CameraZoneCalibration*>(state)->click({x, y});
                }, &calibration);
        }

        std::size_t frames{};
        const auto start = Clock::now();
        auto fpsStart = start;
        std::size_t fpsFrames{};
        double measuredFps{};
        std::size_t minHeads{std::numeric_limits<std::size_t>::max()};
        std::size_t maxHeads{};
        std::size_t positiveFrames{};
        ColorCounts maxByColor;
        cv::Mat lastFrame;
        cv::Rect headArea;
        CarRegions carRegions{};
        CameraHeadTracker headTracker;
        cv::Size trackedFrameSize;
        bool reverseEnds = false;
        const std::filesystem::path zonesFile{options.headZonesFile};
        const std::filesystem::path liveFrameFile{options.liveFrame};
        const bool reportingZones = !zonesFile.empty();
        std::optional<CameraZoneLayout> fixedLayout;
        if (!options.zoneLayoutFile.empty()) fixedLayout = CameraZoneLayout::load(options.zoneLayoutFile);
        if (reportingZones && zonesFile.has_parent_path())
            std::filesystem::create_directories(zonesFile.parent_path());
        if (liveFrameFile.has_parent_path()) std::filesystem::create_directories(liveFrameFile.parent_path());
        auto nextZoneReport = Clock::now();
        auto nextLiveFrame = nextZoneReport;
        const auto startCalibration = [&](cv::Size frame) {
            calibration.start(frame, fixedLayout->reverseCarOrder, fixedLayout->reverseCarEnds);
            headTracker.clear();
            publishHeadZones(zonesFile, {}, {}, reverseEnds, false, std::nullopt);
            nextZoneReport = Clock::now();
        };
        if (options.calibrateZones) startCalibration(camera.firstFrame.size());
        if (!options.headColor.empty())
            std::cout << "head_detection=" << options.headColor << " method=COLOR_AND_SHAPE\n";
        while (!consoleStopRequested() && (options.maxFrames == 0 || frames < options.maxFrames))
        {
            cv::Mat frame;
            if (options.testPattern)
            {
                const cv::Size size{options.width, options.height};
                frame = options.headColor.empty() ? testPattern(size, frames) : headTestPattern(size);
            }
            else if (!camera.firstFrame.empty()) frame = std::move(camera.firstFrame);
            else
            {
                auto next = camera.reader->read();
                if (!next) throw std::runtime_error("Camera stream ended");
                frame = std::move(*next);
            }
            ++frames;
            ++fpsFrames;
            const auto frameTime = Clock::now();
            const bool publishFrame = !liveFrameFile.empty() && frameTime >= nextLiveFrame;
            const bool drawFrame = options.preview || !options.saveFrame.empty() || publishFrame;
            const double interval = std::chrono::duration<double>(frameTime - fpsStart).count();
            if (interval >= 1.0)
            {
                measuredFps = static_cast<double>(fpsFrames) / interval;
                fpsStart = Clock::now();
                fpsFrames = 0;
            }
            std::string status = source;
            if (calibration.active())
            {
                if (calibration.reference() != frame.size()) startCalibration(frame.size());
                if (const auto& candidate = calibration.preview()) drawCalibratedRegions(frame, *candidate);
                calibration.draw(frame);
            }
            else if (!options.headColor.empty())
            {
                const cv::Rect fullFrame{0, 0, frame.cols, frame.rows};
                if (!headArea.empty() && (headArea & fullFrame) != headArea) headArea = {};
                const auto area = headArea.empty() ? fullFrame : headArea;
                auto heads = detectHeadCandidates(frame(area), options.headColor);
                for (auto& head : heads)
                {
                    head.marker.center += cv::Point2d(area.tl());
                    head.marker.bounds += area.tl();
                }
                const auto now = Clock::now();
                std::span<const CameraHeadTracker::Track> tracks;
                std::optional<CameraZoneLayout::Counts> calibratedCounts;
                if (reportingZones)
                {
                    if (trackedFrameSize != frame.size())
                    {
                        headTracker.clear();
                        trackedFrameSize = frame.size();
                    }
                    if (options.testPattern && !fixedLayout)
                    {
                        const int width = fullFrame.width / static_cast<int>(carRegions.size());
                        for (std::size_t car = 0; car < carRegions.size(); ++car)
                            carRegions[car] = {static_cast<int>(car) * width, 0, width, fullFrame.height};
                    }
                    for (auto& rect : carRegions)
                        if ((rect & fullFrame) != rect) rect = {};
                    const bool layoutFits = fixedLayout && fixedLayout->fits(frame.size());
                    tracks = headTracker.update(heads, now, [&](cv::Point2d center) {
                        if (fixedLayout) return layoutFits && fixedLayout->locate(center, frame.size()).has_value();
                        return std::ranges::any_of(carRegions, [&](const cv::Rect& rect) { return containsCenter(rect, center); });
                    });
                    heads.clear();
                    for (const auto& track : tracks) heads.push_back(track.head);
                    if (layoutFits) calibratedCounts = fixedLayout->count(heads, frame.size(), reverseEnds);
                    if (fixedLayout) status += calibratedCounts ? " | Train and platform zones" : " | Layout aspect ratio mismatch";
                    else status += allRegionsReady(carRegions) ? " | Car zones ready" : " | Mark 3 cars";
                    if (now >= nextZoneReport)
                    {
                        publishHeadZones(zonesFile, carRegions, heads, reverseEnds, options.testPattern, calibratedCounts);
                        nextZoneReport = now + std::chrono::milliseconds{300};
                    }
                }
                minHeads = std::min(minHeads, heads.size());
                maxHeads = std::max(maxHeads, heads.size());
                positiveFrames += !heads.empty();
                status += " | Heads: " + std::to_string(heads.size());
                ColorCounts counts;
                for (const auto& head : heads) ++counts[head.color];
                for (const auto& [color, count] : counts)
                    maxByColor[color] = std::max(maxByColor[color], count);
                if (drawFrame)
                {
                    if (!headArea.empty()) cv::rectangle(frame, headArea, {235, 220, 40}, 1);
                    if (reportingZones)
                    {
                        for (const auto& track : tracks) drawHead(frame, track.head, track.lastSeen != now);
                    }
                    else for (const auto& head : heads) drawHead(frame, head);
                    if (calibratedCounts) drawCalibratedRegions(frame, *fixedLayout, calibratedCounts);
                    else if (reportingZones && !fixedLayout) drawCarRegions(frame, carRegions, reverseEnds);
                    if (!counts.empty())
                    {
                        cv::rectangle(frame, {0, frame.rows - 25}, {frame.cols - 1, frame.rows - 1},
                            {25, 25, 25}, cv::FILLED);
                        cv::putText(frame, colorSummary(counts), {8, frame.rows - 7},
                            cv::FONT_HERSHEY_SIMPLEX, 0.48, {255, 255, 255}, 1, cv::LINE_AA);
                    }
                }
            }
            if (!calibration.active() && drawFrame)
                overlay(frame, status, measuredFps, !options.headColor.empty(), reportingZones, fixedLayout.has_value());
            if (!calibration.active() && !options.saveFrame.empty()) lastFrame = frame;
            if (publishFrame)
            {
                publishLiveFrame(frame, liveFrameFile);
                nextLiveFrame = frameTime + std::chrono::milliseconds{100};
            }
            if (options.preview)
            {
                cv::imshow(windowName, frame);
                const int key = cv::waitKey(1) & 0xff;
                if (key == 'q' || key == 'Q' || (key == 27 && !calibration.active())
                    || cv::getWindowProperty(windowName, cv::WND_PROP_VISIBLE) < 1.0) break;
                if (calibration.active())
                {
                    if (key == 27) calibration.cancel();
                    else if (key == 8 || key == 127) calibration.undo();
                    else if (key == 'r' || key == 'R') startCalibration(calibration.reference());
                    else if (key == 13 || key == 10)
                    {
                        if (auto saved = calibration.save(options.zoneLayoutFile))
                        {
                            fixedLayout = std::move(saved);
                            std::cout << "saved_zone_layout=" << options.zoneLayoutFile << '\n' << std::flush;
                        }
                    }
                }
                else if (fixedLayout && !options.testPattern && (key == 'k' || key == 'K'))
                {
                    startCalibration(frame.size());
                }
                else if (reportingZones)
                {
                    if (!fixedLayout && key >= '1' && key <= '3')
                    {
                        const auto car = static_cast<std::size_t>(key - '1');
                        const auto selected = cv::selectROI(windowName, frame, true, false);
                        bool overlaps = false;
                        for (std::size_t other = 0; other < carRegions.size(); ++other)
                            overlaps |= other != car && !(selected & carRegions[other]).empty();
                        if (selected.width >= 16 && selected.height >= 16 && !overlaps)
                        {
                            carRegions[car] = selected;
                            headTracker.clear();
                        }
                        if (overlaps) std::cerr << "Car regions must not overlap. Draw the car again.\n";
                    }
                    if (key == 'f' || key == 'F') reverseEnds = !reverseEnds;
                    if (!fixedLayout && (key == 'c' || key == 'C'))
                    {
                        carRegions = {};
                        headTracker.clear();
                    }
                }
                else if (!options.headColor.empty())
                {
                    if (key == 'r' || key == 'R')
                    {
                        const auto selected = cv::selectROI(windowName, frame, true, false);
                        if (selected.width >= 16 && selected.height >= 16) headArea = selected;
                    }
                    if (key == 'c' || key == 'C') headArea = {};
                }
            }
            if (options.testPattern)
                std::this_thread::sleep_until(start + std::chrono::microseconds{
                    static_cast<long long>(frames) * 1000000 / options.framesPerSecond});
        }
        if (options.preview) cv::destroyAllWindows();
        camera.reader.reset();
        if (!options.headColor.empty() && frames > 0)
            std::cout << "head_count_min=" << minHeads << " head_count_max=" << maxHeads
                      << " frames_with_heads=" << positiveFrames << '\n'
                      << "head_color_max=" << colorSummary(maxByColor) << '\n';
        if (!options.saveFrame.empty() && !lastFrame.empty())
        {
            if (!cv::imwrite(options.saveFrame, lastFrame))
                throw std::runtime_error("Could not save frame to " + options.saveFrame);
            std::cout << "saved_frame=" << options.saveFrame << '\n';
        }
        const double seconds = std::chrono::duration<double>(Clock::now() - start).count();
        std::cout << "frames=" << frames << " elapsed_sec=" << seconds
                  << " average_fps=" << (seconds > 0 ? static_cast<double>(frames) / seconds : 0.0)
                  << " stopped=" << (consoleStopRequested() ? "yes" : "no") << '\n';
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Camera preview: " << error.what() << '\n';
        printCommandLineDiagnostics(argc, argv);
        return 1;
    }
}
