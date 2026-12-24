# Speech models

The model files are too large for git (440 MB) and are not in it. Before building, put them in
`frontend/data/models/`. The app only offers the languages whose file is there.

| File | Source | SHA-256 |
| --- | --- | --- |
| `ggml-base.en-q5_1.bin` | huggingface.co/ggerganov/whisper.cpp (MIT) | `4baf70dd0d7c4247ba2b81fafd9c01005ac77c2f9ef064e00dcf195d0e2fdd2f` |
| `ggml-small.en-q5_1.bin` | huggingface.co/ggerganov/whisper.cpp (MIT) | `bfdff4894dcb76bbf647d56263ea2a96645423f1669176f4844a1bf8e478ad30` |
| `ggml-nigeria-small-q5_1.bin` | made from huggingface.co/yusasif/whisper-small-multilingual (Apache-2.0) | `502c7878c1d137ce48bba50173d044871a53e33ceecb511716fcac73845c5a53` |

To make the last one again, download that model's folder, then:

    node convert.mjs MODEL_FOLDER ANY_80_BAND_GGML_MODEL f16.bin

and run whisper.cpp's quantize tool on `f16.bin` with type `q5_1`. Keep a copy of the finished file: it cannot be
downloaded anywhere.
