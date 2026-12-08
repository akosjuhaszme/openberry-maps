#!/usr/bin/env python3
"""Generate the offline voice-guidance clips (issue #41).

Runs Piper (https://github.com/OHF-Voice/piper1-gpl, piper-tts on PyPI) with
the free voices named in phrases.json and encodes every phrase to a mono
Ogg/Opus clip in app/assets/voice/<lang>/<id>.opus. Runs in CI
(.github/workflows/voice-clips.yml) or on a dev machine, never on the phone.

Usage: generate_clips.py [--models DIR] [--out DIR]
Needs: piper (pip install piper-tts), ffmpeg with libopus, network access to
huggingface.co for the voice models (cached in --models).
"""
import argparse
import json
import os
import subprocess
import sys
import tempfile
import urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
HF = "https://huggingface.co/rhasspy/piper-voices/resolve/main/"


def fetch(url, path):
    if os.path.exists(path) and os.path.getsize(path) > 0:
        return
    print("download", url, flush=True)
    req = urllib.request.Request(url, headers={"User-Agent": "OpenBerryMaps voice clip generator"})
    with urllib.request.urlopen(req) as r, open(path + ".part", "wb") as f:
        f.write(r.read())
    os.replace(path + ".part", path)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--models", default=os.path.join(ROOT, ".voice-models"))
    ap.add_argument("--out", default=os.path.join(ROOT, "app", "assets", "voice"))
    args = ap.parse_args()

    with open(os.path.join(ROOT, "tools", "voice", "phrases.json"), encoding="utf-8") as f:
        spec = json.load(f)
    os.makedirs(args.models, exist_ok=True)

    for lang, voice in sorted(spec["voices"].items()):
        base = voice["model"]
        model = os.path.join(args.models, os.path.basename(base) + ".onnx")
        fetch(HF + base + ".onnx", model)
        fetch(HF + base + ".onnx.json", model + ".json")
        outdir = os.path.join(args.out, lang)
        os.makedirs(outdir, exist_ok=True)
        with tempfile.TemporaryDirectory() as tmp:
            for clip, texts in sorted(spec["phrases"].items()):
                text = texts[lang]
                wav = os.path.join(tmp, clip + ".wav")
                subprocess.run(["piper", "-m", model, "-c", model + ".json", "-f", wav],
                               input=text.encode("utf-8"), check=True,
                               stdout=subprocess.DEVNULL)
                opus = os.path.join(outdir, clip + ".opus")
                # Trim Piper's leading/trailing silence a little so chained
                # clips sound like one sentence; 48 kHz mono, speech bitrate.
                subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-i", wav,
                                "-af", "silenceremove=start_periods=1:start_threshold=-50dB,"
                                       "areverse,silenceremove=start_periods=1:start_threshold=-50dB,"
                                       "areverse,apad=pad_dur=0.12",
                                "-ac", "1", "-ar", "48000", "-c:a", "libopus",
                                "-b:a", "24k", "-application", "voip", opus], check=True)
                print(lang, clip, os.path.getsize(opus), "bytes", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
