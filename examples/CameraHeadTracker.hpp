#pragma once

#include <algorithm>
#include <chrono>
#include <span>
#include "HeadColorDetector.hpp"

class CameraHeadTracker
{
public:
    using Clock = std::chrono::steady_clock;
    struct Track
    {
        HeadCandidate head;
        Clock::time_point lastSeen;
    };

    void clear() { tracks_.clear(); }

    template<typename InZone>
    const std::vector<Track>& update(std::span<const HeadCandidate> detections, Clock::time_point now, InZone inZone)
    {
        constexpr auto hold = std::chrono::seconds{2};
        std::erase_if(tracks_, [&](const Track& track) { return now - track.lastSeen >= hold; });

        struct Match { std::size_t track, detection; double distanceSquared; };
        std::vector<Match> matches;
        for (std::size_t i = 0; i < tracks_.size(); ++i)
        {
            const auto& old = tracks_[i].head.marker;
            for (std::size_t j = 0; j < detections.size(); ++j)
            {
                const auto& next = detections[j].marker;
                const auto delta = next.center - old.center;
                const auto distanceSquared = delta.dot(delta);
                const auto radius = std::max(6.0, 0.6 * std::min(
                    std::max(old.bounds.width, old.bounds.height), std::max(next.bounds.width, next.bounds.height)));
                if (distanceSquared <= radius * radius) matches.push_back({i, j, distanceSquared});
            }
        }
        std::ranges::sort(matches, {}, &Match::distanceSquared);

        std::vector<bool> seenTrack(tracks_.size()), seenDetection(detections.size());
        for (const auto& match : matches)
        {
            if (seenTrack[match.track] || seenDetection[match.detection]) continue;
            seenTrack[match.track] = seenDetection[match.detection] = true;
            tracks_[match.track] = {detections[match.detection], now};
        }
        // If the same head is observed across a boundary, stop counting it immediately.
        std::erase_if(tracks_, [&](const Track& track) { return !inZone(track.head.marker.center); });
        for (std::size_t j = 0; j < detections.size(); ++j)
        {
            const auto& detection = detections[j];
            if (seenDetection[j] || !inZone(detection.marker.center)) continue;
            const auto sameCenter = [&](const Track& track) {
                if (track.lastSeen != now) return false;
                const auto& first = track.head.marker;
                const auto& second = detection.marker;
                const auto delta = first.center - second.center;
                // A single head can produce two overlapping color masks in the same frame.
                const auto radius = 0.25 * std::min({first.bounds.width, first.bounds.height,
                    second.bounds.width, second.bounds.height});
                return (first.bounds & second.bounds).area() > 0 && delta.dot(delta) <= radius * radius;
            };
            if (!std::ranges::any_of(tracks_, sameCenter)) tracks_.push_back({detection, now});
        }
        return tracks_;
    }

private:
    std::vector<Track> tracks_;
};
