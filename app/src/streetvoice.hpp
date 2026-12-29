#ifndef STREETVOICE_HPP_
#define STREETVOICE_HPP_

#include <string>
#include <vector>

// Reads street names aloud offline with eSpeak NG (third_party/espeak-ng):
// there are far too many names to record, unlike the prompts themselves.
// Plain C++98 without Qt (host tests). Main thread only: eSpeak NG has one
// global state.
namespace StreetVoice
{
    // 16-bit mono samples of text (UTF-8) at `rate`, as loud as the recorded
    // clips, with a short pause before it. lang is "hu" or "en". dataDir is
    // the folder that contains espeak-ng-data. False = nothing to play.
    bool synthesize(const std::string &dataDir, const std::string &lang,
                    const std::string &text, int rate, std::vector<short> *out);

    // Linear resampling, public for the tests.
    std::vector<short> resample(const std::vector<short> &in, int from, int to);
}

#endif /* STREETVOICE_HPP_ */
