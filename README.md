# VaymStudio

VaymStudio is a Windows x64 multitrack audio editor with a Russian and English interface. Arrange a vocal take over backing tracks, draw volume changes on the timeline, then adjust the mix in a separate console. A command-line renderer can mix WAV stems without opening the editor.

This source preview is based on **0.9.1**. It uses a new waveform icon and supports VST3 effects only. It contains no recordings, installer or compiled plug-ins.

## Build on Windows

Use a C++20 compiler, CMake 3.20 or later and Windows development libraries. In an x64 Developer PowerShell with Visual Studio 2022 and the Desktop development with C++ workload, run the following from the repository root.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
.\build\Debug\VaymStudio.exe
```

For the LLVM-MinGW build used to check this preview, put LLVM-MinGW, CMake and Ninja on PATH. Use a separate build directory.

```powershell
cmake -S . -B build-llvm -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Debug
cmake --build build-llvm
ctest --test-dir build-llvm --output-on-failure
.\build-llvm\VaymStudio.exe
```

## Try a first mix

1. Work on copies of your recordings. With the default Vaym Original shortcuts, press **Ctrl+O** to import audio.
2. Press **Space** to play or pause. Drag the gold volume line on a clip to change its level over time.
3. Press **F2** for the mixer or **F3** for the equalizer. Save your edits as a separate project. Timeline undo is limited.

To mix two stems starting at the same time, place your own WAV files in the current directory and run the command below after the LLVM-MinGW build. The first path is the output. **An existing output file will be overwritten.**

```powershell
.\build-llvm\vaym_render.exe mix.wav vocal.wav backing.wav
```

The renderer applies automatic mixing and mastering, writes 48 kHz stereo PCM WAV and reports duration, sample peak and RMS. It does not align takes recorded at different start times.

## Implementation and limits

| Area | Source | Notes |
| --- | --- | --- |
| Audio processing | `src/audio.cpp`, `src/studio_fx.hpp` | Shared by the editor and the offline renderer |
| Playback | `src/playback.cpp` | Windows Core Audio and WASAPI |
| MP3 | `src/mp3.cpp` | Requires Windows Media Foundation |
| Effects | `src/plugin.cpp` | Offline rendering with compatible x64 stereo VST3 effects |
| Tests | `tests/` | CTest runs audio and MP3 round-trip checks |

Only load effects you trust. The effect worker runs with your account permissions. A separate process does not isolate it from your files. Compatibility with individual devices and commercial plug-ins varies.

## Для русскоязычных пользователей

Для сборки выполните один из двух вариантов команд выше. В стандартной раскладке **Ctrl+O** импортирует аудио, **Ctrl+L** открывает проект, **F2** открывает микшер. Сохраняйте исходные записи отдельно. При запуске из командной строки первым указывайте новое имя выходного WAV-файла.

Подробнее см. [горячие клавиши](Shortcuts.md) и [работу с микшером](MixConsole.md).

## Development

See the [verification results](VERIFICATION.md), [contribution guide](CONTRIBUTING.md) and [third-party notices](THIRD_PARTY_NOTICES.md). The original VaymStudio code is available under the [MIT License](LICENSE). The Steinberg interface headers retain their [separate copyright and license](vendor/pluginterfaces/LICENSE.txt).
