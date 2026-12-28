# Third-party notices

`obs-subtitles-plugin` is licensed under the GNU General Public License v3.0 or
later (GPL-3.0-or-later). See [LICENSE](LICENSE) for the full license text.

## TinyASR

- Source: https://github.com/dkaraush/tinyasr — Copyright (c) Telegram Messenger / TinyASR authors.
- License: GNU General Public License v3.0 or later (GPL-3.0-or-later), including the
  model files in `models/`.
- The plugin links the TinyASR C API static library and loads the TinyASR model files
  (`en-ru-uk.tzf` and the models under `models/other/`). If you distribute an
  application with TinyASR or its models, either for non-commercial or commercial use,
  the combined work must be released under the GPL and its source code made available.
- Attribution requirements from the TinyASR README are reproduced here:
  - Models were trained primarily on [YODAS v3](https://huggingface.co/datasets/espnet/yodas3)
    (ESPnet, [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/)), a corpus of
    Creative Commons-licensed YouTube audio; see the dataset card for per-source attribution.
  - Voice activity detection uses [Silero VAD](https://github.com/snakers4/silero-vad) (MIT).
  - The Uzbek model was trained in collaboration with [kotib.ai](https://kotib.ai/),
    which contributed to dataset collection and benchmarking.

## nlohmann/json

- Source: https://github.com/nlohmann/json (vendored in `src/libs/json.hpp`).
- License: MIT.

## stb_truetype

- Source: https://github.com/nothings/stb (vendored in `src/libs/stb_truetype.h`).
- License: MIT / public domain (dual-licensed, choose either).

## OBS Studio

- Source: https://github.com/obsproject/obs-studio (headers and generated SDK).
- License: GPL-2.0-or-later.
