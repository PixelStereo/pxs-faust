# pxs-faust

The 13 built-in Faust effects from NyxMap in a Qt-free C++20 library. The library provides an effects chain with independent stereo pairs and mono folding for an odd output, control metadata and frequency responses for the resonant filters and the three-band EQ. Applications own the audio device, the interface and project storage.

Add this repository at a commit of `main` whose CI passed, then link `pxs::faust` and include `<pxs/faust/Effects.h>`. Built-in effects use checked-in generated code. They run without a Faust installation. Prepare the chain with the output channel count off the audio callback, publish changes from the UI thread, and process from one audio reader.

The programs in `src/programs` and generated headers in `src/generated` come from [NyxMap at 7d79ad7](https://github.com/PixelStereo/NyxMap/tree/7d79ad7/audio/fx). The Faust 2.88.0 architecture headers follow NyxMap's pinned Faust revision `384f648988c05640a42637cb89e7191e9ad7d6eb`. Regenerate the programs with NyxMap's `scripts/generate_audio_dsp.sh` before updating the source and generated headers together.

## Test

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

[AGPL-3.0](LICENSE) · [Faust notices](FAUST-LICENSE.txt) · [STK 4.3 notice](STK-LICENSE.md)
