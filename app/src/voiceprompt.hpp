#ifndef VOICEPROMPT_HPP_
#define VOICEPROMPT_HPP_

#include <string>
#include <vector>

// Offline spoken prompts built from pre-recorded clips (issue #41).
//
// Plain C++98 without Qt, so the host unit tests can check that every prompt
// the navigator can build maps to clips that exist in tools/voice/phrases.json
// (and so in app/assets/voice/<lang>/<id>.ogg).
namespace VoicePrompt
{
    // Distance bucket clip ("dist_300", "dist_1_5km"), or "" when the
    // distance is outside 30 m .. 7 km.
    std::string distanceClip(double metres);

    // Action clip for a RouteStep maneuver name ("TURN_LEFT", "ROUNDABOUT",
    // ...). roundaboutExit is 1-based (0 = unknown). "" = nothing to say
    // (plain "continue" steps, leaving a roundabout).
    std::string actionClip(const std::string &maneuver, int roundaboutExit);

    // A whole manoeuvre prompt: [distance] action [street] [then action2].
    // distanceM < 0 means "now" (no distance clip). thenManeuver may be "".
    // street is the name to read out, "" for none: it goes in as an id that
    // starts with streetPrefix() and has no clip, the synthesizer says it.
    // Returns no clips when there is nothing to say.
    std::vector<std::string> manoeuvre(const std::string &maneuver, int roundaboutExit,
                                       double distanceM,
                                       const std::string &thenManeuver, int thenExit,
                                       const std::string &street = std::string());

    const char *streetPrefix();     // "street:"

    // Every clip id the code above (and the status prompts) can use.
    std::vector<std::string> allClipIds();
}

#endif /* VOICEPROMPT_HPP_ */
