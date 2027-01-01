# Reproducing a problem

Include the Windows version, build command, interface language and shortcut profile. Describe the smallest sequence of actions that triggers the problem, what you expected and what happened. For audio issues, include the sample rate, channel count and file format.

Use generated test signals or a short recording you can share. Remove personal paths, private project names and device identifiers from logs. Never attach customer recordings or third-party plug-ins.

## Checking a change

1. Build a Debug configuration using the [README](README.md).
2. Add a focused regression test in `tests/test_audio.cpp` or `tests/test_mp3.cpp` where appropriate. Keep device capture out of automated tests.
3. Run CTest and record the results. For UI changes, list the actions tested in both languages and identify anything you could not verify.

The optional `vaym_fixture` target builds a test effect that halves each sample. It is excluded from the normal build. Build it with `cmake --build build-llvm --target vaym_fixture`.
