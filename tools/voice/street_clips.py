#!/usr/bin/env python3
"""Record street names with the voice of the prompts, all into one file.

Usage: street_clips.py hu|en NAMES SPOKEN OUT.pack [--models DIR]
NAMES and SPOKEN are line by line the name the app looks up and the text to
say (tools/voice/spoken.cpp). File format: app/src/streetclips.hpp.
Needs: piper-tts 1.3.0, ffmpeg with libopus.
"""
import argparse
import concurrent.futures
import io
import json
import os
import subprocess
import sys
import wave

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from generate_clips import HF, ROOT, fetch  # noqa: E402

TRIM = ("silenceremove=start_periods=1:start_threshold=-50dB,areverse,"
        "silenceremove=start_periods=1:start_threshold=-50dB,areverse,apad=pad_dur=0.12")


def encode(wav):
    return subprocess.run(["ffmpeg", "-loglevel", "error", "-i", "pipe:0", "-af", TRIM, "-ac", "1",
                           "-ar", "48000", "-c:a", "libopus", "-b:a", "16k", "-application", "voip",
                           "-map_metadata", "-1", "-f", "opus", "pipe:1"],
                          input=wav, stdout=subprocess.PIPE, check=True).stdout


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("lang")
    ap.add_argument("names")
    ap.add_argument("spoken")
    ap.add_argument("out")
    ap.add_argument("--models", default=os.path.join(ROOT, ".voice-models"))
    args = ap.parse_args()

    from piper import PiperVoice
    with open(os.path.join(ROOT, "tools", "voice", "phrases.json"), encoding="utf-8") as f:
        base = json.load(f)["voices"][args.lang]["model"]
    os.makedirs(args.models, exist_ok=True)
    model = os.path.join(args.models, os.path.basename(base) + ".onnx")
    fetch(HF + base + ".onnx", model)
    fetch(HF + base + ".onnx.json", model + ".json")
    voice = PiperVoice.load(model)

    names = open(args.names, encoding="utf-8").read().splitlines()
    spoken = open(args.spoken, encoding="utf-8").read().splitlines()
    assert len(names) == len(spoken)

    def wavs():
        for text in spoken:
            buf = io.BytesIO()
            with wave.open(buf, "wb") as w:
                voice.synthesize_wav(text + ".", w)
            yield buf.getvalue()

    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        clips = list(pool.map(encode, wavs()))
    index, at = [], 0
    for name, clip in zip(names, clips):
        assert len(clip) > 300, name
        index.append("%s\t%d\t%d\n" % (name, at, len(clip)))
        at += len(clip)
    with open(args.out, "wb") as f:
        f.write(("OBMSTREETS1\n" + "".join(index) + "\n").encode("utf-8"))
        f.write(b"".join(clips))
    print(args.out, len(clips), "clips,", os.path.getsize(args.out), "bytes")


if __name__ == "__main__":
    main()
