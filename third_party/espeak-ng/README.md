# eSpeak NG 1.52.0

Speech synthesizer that reads the street names in guidance (`app/src/streetvoice.cpp`).
GPL-3.0-or-later (`COPYING`), with parts under the other `COPYING.*` files.

- Source: <https://github.com/espeak-ng/espeak-ng/archive/refs/tags/1.52.0.tar.gz>
  (SHA-256 `bb4338102ff3b49a81423da8a1a158b420124b055b60fa76cfb4b18677130a23`).
- `src/` is an unmodified subset: the library without sound output, MBROLA, Klatt,
  SpeechPlayer, sonic and the background thread.
- `config/` and `CMakeLists.txt` are ours. How to build it for QNX was learned from
  [Megler](https://github.com/Computershik73/megler-bb10) (GPL-3.0).
- `app/assets/espeak-ng-data/` holds the Hungarian and English data, compiled on a PC from
  the same source: `cmake -S . -B build && cmake --build build`, then the files listed there
  from `build/espeak-ng-data/`. To add a language, add its `*_dict` and `lang/` file.
