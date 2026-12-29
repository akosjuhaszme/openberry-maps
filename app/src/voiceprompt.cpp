#include "voiceprompt.hpp"

#include <cmath>
#include <cstdio>

namespace {

struct Bucket { int metres; const char *id; };

const Bucket kBuckets[] = {
    { 50, "dist_50" }, { 100, "dist_100" }, { 150, "dist_150" }, { 200, "dist_200" },
    { 300, "dist_300" }, { 400, "dist_400" }, { 500, "dist_500" }, { 800, "dist_800" },
    { 1000, "dist_1km" }, { 1500, "dist_1_5km" }, { 2000, "dist_2km" },
    { 3000, "dist_3km" }, { 5000, "dist_5km" }
};
const int kBucketCount = sizeof(kBuckets) / sizeof(kBuckets[0]);
const int kMaxRoundaboutExit = 6;

// Status prompts spoken by the navigator directly.
const char *const kStatusClips[] = {
    "route_started", "transit_started", "recalculating", "gps_weak", "gps_back", "arrived", "then",
    "camera"
};

const char *const kActionClips[] = {
    "turn_left", "turn_right", "slight_left", "slight_right", "sharp_left", "sharp_right",
    "uturn", "keep_left", "keep_right", "ramp_left", "ramp_right", "exit_left", "exit_right",
    "merge", "roundabout", "destination", "destination_left", "destination_right"
};

} // namespace

namespace VoicePrompt {

std::string distanceClip(double metres)
{
    if (!(metres >= 30) || metres > 7000) return std::string();
    int best = 0;
    double bestDiff = 1e12;
    for (int i = 0; i < kBucketCount; ++i) {
        // Relative error, so 1.2 km rounds to 1 km rather than to 1.5 km.
        double diff = std::fabs(std::log(metres / kBuckets[i].metres));
        if (diff < bestDiff) { bestDiff = diff; best = i; }
    }
    return kBuckets[best].id;
}

std::string actionClip(const std::string &m, int roundaboutExit)
{
    if (m == "TURN_LEFT") return "turn_left";
    if (m == "TURN_RIGHT") return "turn_right";
    if (m == "SLIGHT_LEFT") return "slight_left";
    if (m == "SLIGHT_RIGHT") return "slight_right";
    if (m == "SHARP_LEFT") return "sharp_left";
    if (m == "SHARP_RIGHT") return "sharp_right";
    if (m == "UTURN") return "uturn";
    if (m == "KEEP_LEFT") return "keep_left";
    if (m == "KEEP_RIGHT") return "keep_right";
    if (m == "RAMP_LEFT") return "ramp_left";
    if (m == "RAMP_RIGHT") return "ramp_right";
    if (m == "EXIT_LEFT") return "exit_left";
    if (m == "EXIT_RIGHT") return "exit_right";
    if (m == "MERGE") return "merge";
    if (m == "DESTINATION") return "destination";
    if (m == "DESTINATION_LEFT") return "destination_left";
    if (m == "DESTINATION_RIGHT") return "destination_right";
    if (m == "ROUNDABOUT") {
        if (roundaboutExit >= 1 && roundaboutExit <= kMaxRoundaboutExit) {
            char id[32];
            std::sprintf(id, "roundabout_exit_%d", roundaboutExit);
            return id;
        }
        return "roundabout";
    }
    // STRAIGHT, ROUNDABOUT_EXIT and anything unknown: stay silent.
    return std::string();
}

std::vector<std::string> manoeuvre(const std::string &maneuver, int roundaboutExit,
                                   double distanceM,
                                   const std::string &thenManeuver, int thenExit,
                                   const std::string &street)
{
    std::vector<std::string> clips;
    std::string action = actionClip(maneuver, roundaboutExit);
    if (action.empty()) return clips;
    if (distanceM >= 0) {
        std::string d = distanceClip(distanceM);
        if (!d.empty()) clips.push_back(d);
    }
    clips.push_back(action);
    if (!street.empty()) clips.push_back(streetPrefix() + street);
    if (!thenManeuver.empty()) {
        std::string then = actionClip(thenManeuver, thenExit);
        if (!then.empty()) {
            clips.push_back("then");
            clips.push_back(then);
        }
    }
    return clips;
}

const char *streetPrefix() { return "street:"; }

std::vector<std::string> allClipIds()
{
    std::vector<std::string> ids;
    for (int i = 0; i < kBucketCount; ++i) ids.push_back(kBuckets[i].id);
    for (size_t i = 0; i < sizeof(kActionClips) / sizeof(kActionClips[0]); ++i) ids.push_back(kActionClips[i]);
    for (int i = 1; i <= kMaxRoundaboutExit; ++i) {
        char id[32];
        std::sprintf(id, "roundabout_exit_%d", i);
        ids.push_back(id);
    }
    for (size_t i = 0; i < sizeof(kStatusClips) / sizeof(kStatusClips[0]); ++i) ids.push_back(kStatusClips[i]);
    return ids;
}

} // namespace VoicePrompt
