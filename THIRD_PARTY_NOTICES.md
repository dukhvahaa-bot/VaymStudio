# Third-party components

## Steinberg VST3 interfaces

The source snapshot in `vendor/pluginterfaces` comes from [Steinberg Media Technologies GmbH](https://github.com/steinbergmedia/vst3_pluginterfaces/tree/4f547e8e102b47de4a8b8aaf343c73b700786372), revision `4f547e8e102b47de4a8b8aaf343c73b700786372` according to the original project notes. Retain the [copyright and MIT license](vendor/pluginterfaces/LICENSE.txt) with the interface files.

## Windows and build tools

The editor calls Windows APIs including WASAPI, GDI and Media Foundation. The source archive includes no Windows SDK, compiler, C++ runtime, third-party effect binaries or external audio editor. Review the runtime and toolchain notices separately before distributing compiled binaries.

## Changes in this source preview

The legacy VST2 adapter and its test entry point were removed. The included waveform icon replaces the original project artwork. The optional external editor command requires a separate installation of Melodyne.
