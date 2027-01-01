# VaymStudio 0.9.1 preview verification

Tested on Windows x64 with LLVM-MinGW Clang 23.1.8, Ninja and CMake in Debug mode. The source tree includes only the Steinberg interface headers used by this build and their license.

| Check | Result |
| --- | --- |
| Editor, command-line renderer and test effect | All three built successfully |
| CTest audio suite | Passed |
| CTest MP3 round trip | Passed |
| Two-track render | One second of stereo audio at 48 kHz, −16 dBFS RMS |
| VST3 test effect | All 96,000 output samples matched half the input amplitude |

## Reproduce the effect check

Use the LLVM-MinGW instructions in the [README](README.md) and build the optional fixture as described in [CONTRIBUTING.md](CONTRIBUTING.md). Use an empty working directory for test audio.

1. Generate two one-second stereo PCM16 WAV files at 48 kHz. Use identical left and right channels. For frame index n starting at zero, use `round(6000 * sin(2 * pi * f * n / 48000))` with frequencies of 300 and 500 Hz respectively.
2. Run `vaym_render.exe mix.wav 300.wav 500.wav` using the built renderer.
3. Copy the locally built `libvaym_fixture.dll` to `test.vst3`. Run `VaymStudio.exe --render-plugin FULL_PATH_TO_TEST.vst3 mix.wav processed.wav` using the absolute path to the test effect. Wait for the process to exit with code zero.
4. Compare each float sample of the processed WAV with the corresponding signed 16-bit mix sample divided by 65536. The maximum absolute difference in the local run was zero.

These checks cover the supplied test effect. They do not establish compatibility with external effects, microphones, audio drivers or other compilers.
