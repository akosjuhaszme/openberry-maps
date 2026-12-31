#include "streetvoice.hpp"

#include <espeak-ng/speak_lib.h>

#include <cstdio>

namespace {

const int kWordsPerMinute = 115;    // eSpeak NG's own 175 is hard to follow in a car
const int kWordGap = 4;             // extra pause between the words, in 10 ms
const int kPeak = 29000;            // the recorded clips peak close to full scale
const int kMaxGain = 8;
const int kPauseMs = 200;
const int kMaxSeconds = 8;

std::vector<short> *g_out = 0;
int g_rate = 0;                     // 0 = not started yet, -1 = cannot start

int onSamples(short *wav, int count, espeak_EVENT *)
{
    if (!g_out) return 1;
    if (wav && count > 0) g_out->insert(g_out->end(), wav, wav + count);
    return g_out->size() > size_t(g_rate) * kMaxSeconds ? 1 : 0;
}

bool start(const std::string &dataDir)
{
    if (g_rate != 0) return g_rate > 0;
    g_rate = -1;
    // eSpeak NG reports missing data on stderr only; look first.
    std::FILE *f = std::fopen((dataDir + "/espeak-ng-data/phondata").c_str(), "rb");
    if (!f) return false;
    std::fclose(f);
    const int rate = espeak_Initialize(AUDIO_OUTPUT_SYNCHRONOUS, 0, dataDir.c_str(),
                                       espeakINITIALIZE_DONT_EXIT);
    if (rate <= 0) return false;
    g_rate = rate;
    espeak_SetSynthCallback(onSamples);
    return true;
}

} // namespace

namespace StreetVoice {

std::vector<short> resample(const std::vector<short> &in, int from, int to)
{
    if (from == to || from <= 0 || to <= 0 || in.empty()) return in;
    std::vector<short> out(size_t(double(in.size()) * to / from));
    for (size_t i = 0; i < out.size(); ++i) {
        const double at = double(i) * from / to;
        const size_t k = size_t(at);
        const double part = at - double(k);
        const double a = in[k], b = k + 1 < in.size() ? in[k + 1] : in[k];
        out[i] = short(a + (b - a) * part);
    }
    return out;
}

bool synthesize(const std::string &dataDir, const std::string &lang,
                const std::string &text, int rate, std::vector<short> *out)
{
    if (text.empty() || rate <= 0 || !start(dataDir)) return false;
    if (espeak_SetVoiceByName(lang == "hu" ? "hu" : "en-us") != EE_OK) return false;
    espeak_SetParameter(espeakRATE, kWordsPerMinute, 0);
    espeak_SetParameter(espeakWORDGAP, kWordGap, 0);

    std::vector<short> raw;
    g_out = &raw;
    const espeak_ERROR err = espeak_Synth(text.c_str(), text.size() + 1, 0, POS_CHARACTER, 0,
                                          espeakCHARS_UTF8, 0, 0);
    g_out = 0;
    if (err != EE_OK) return false;

    int peak = 0;
    for (size_t i = 0; i < raw.size(); ++i) {
        const int v = raw[i] < 0 ? -int(raw[i]) : int(raw[i]);
        if (v > peak) peak = v;
    }
    if (peak < 100) return false;   // silence
    double gain = double(kPeak) / peak;
    if (gain > kMaxGain) gain = kMaxGain;
    for (size_t i = 0; i < raw.size(); ++i) raw[i] = short(raw[i] * gain);

    const std::vector<short> samples = resample(raw, g_rate, rate);
    out->assign(size_t(rate) * kPauseMs / 1000, 0);
    out->insert(out->end(), samples.begin(), samples.end());
    return true;
}

} // namespace StreetVoice
