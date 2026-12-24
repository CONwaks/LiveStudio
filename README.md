# Speech models for LiveStudio

These files are used for live listening. They are in parts, because GitHub takes no files over 100 MB. Join and check them:

    cat ggml-small.en-q5_1.bin.* > ggml-small.en-q5_1.bin
    cat ggml-nigeria-small-q5_1.bin.* > ggml-nigeria-small-q5_1.bin
    sha256sum -c SHA256SUMS

- `ggml-small.en-q5_1.bin`: Whisper small.en, copyright (c) 2022 OpenAI, MIT licence. Converted by the whisper.cpp project.
- `ggml-nigeria-small-q5_1.bin`: whisper-small-multilingual by yusasif, https://huggingface.co/yusasif/whisper-small-multilingual,
  Apache License 2.0. Based on Whisper small by OpenAI, MIT licence. Changed by ConsoftRix Ltd: converted to the ggml format and
  quantized to 5 bits.

The texts of the licences are in `THIRD-PARTY.txt`.
