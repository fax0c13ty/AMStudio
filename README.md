<p align="center">
  <img src="docs/banner.png" width="100%" alt="AMStudio. Sequence beats. Arrange tracks. Mix your music.">
</p>

<p align="center">
  <img src="assets/AMStudio.svg" width="88" height="88" alt="AMStudio app icon">
</p>

<p align="center">
  <strong>English</strong> &nbsp;|&nbsp; <a href="README.rus.md" lang="ru">Русский</a>
</p>

<p align="center">
  A desktop music workstation built with C++20 and Qt 6.
  <br>
  <a href="#screenshots">Screenshots</a> &nbsp;|&nbsp; <a href="#build">Build</a> &nbsp;|&nbsp; <a href="#ai-agents-and-mcp">MCP</a>
</p>

## Getting started

**Try Afterglow.** Open the demo from the Project Hub and press `Space` to hear eight bars at 112 BPM. Switch from Song to Pattern to audition the selected part on its own.

**Easy mode** shows one editor at a time. **Studio mode** lets you dock the playlist, piano roll, channel rack and mixer side by side. Switching layouts keeps your project and undo history intact.

![Afterglow in Studio mode with the channel rack, playlist and mixer open](docs/screenshots/studio.png)

| Task | Available in 0.4.0 |
| --- | --- |
| Compose | Sequence 16 or 32 steps, adjust swing, draw chords and edit note length and velocity |
| Shape sounds | Use the built-in drums and synth voices or preview and load your own samples |
| Arrange | Place pattern and audio clips on 16 tracks, record microphone takes and use CoreMIDI on macOS |
| Mix | Route 16 inserts to buses or the master, chain eight built-in effects and automate gain |
| Deliver | Save an editable `.ams` project or export a pattern or song as WAV, FLAC or MP3 |

### First track

Open the [example project](docs/FirstTrack.ams) or choose **Help → Open tutorial project**. The four-bar arrangement starts with drums, adds keys for two bars and returns to drums. Compare your mix with the [reference WAV](docs/FirstTrack.wav). The [illustrated walkthrough](docs/FirstTrack-RU.pdf) is in Russian.

### AI agents and MCP

The built-in Model Context Protocol server lets a local client inspect notes, write patterns, adjust instruments and effects, place clips and open the relevant editor. Your client supplies the model. AMStudio does not require a separate server or an HTTP port.

1. Open a project and choose **MCP → Enable MCP**.
2. Select **Copy JSON**, add `amstudio` to your client's server configuration and reconnect. The client runs the AMStudio executable with `--mcp` over `stdio`.
3. Ask the agent to read `amstudio://guide`, call `get_project` and use the returned revision for `apply_music`. The [agent guide in Russian](docs/MCP.md) includes a complete JSON example.

Each `apply_music` call is one undo step. The server rejects stale revisions. Only you can save the project to disk.

**Access is off by default.** While enabled, local processes running under your account can connect. Your client may send musical data to a remote model. Switching projects or quitting disconnects clients.

### Current limits

Projects support five instrument channels, up to 128 patterns and a 64-bar playlist. On macOS, the master accepts one external VST3 or AUv2 stereo effect. Reconnect it after reopening the project. Samples and recordings are referenced by path, not embedded in the `.ams` file.

## Screenshots

| Project Hub | Step sequencer |
| --- | --- |
| [![Project Hub](docs/screenshots/project-hub.png)](docs/screenshots/project-hub.png) | [![Step sequencer](docs/screenshots/sequencer.png)](docs/screenshots/sequencer.png) |
| **Piano roll** | **Mixer** |
| [![Piano roll](docs/screenshots/piano-roll.png)](docs/screenshots/piano-roll.png) | [![Mixer](docs/screenshots/mixer.png)](docs/screenshots/mixer.png) |

## Build

**Tested configuration:** macOS on Apple Silicon, Qt 6.12.1, CMake and Ninja. Put your Qt kit's `bin` directory and Ninja on `PATH`. The commands below build from source, run the tests and package a local `.app`.

| Component | Requirements |
| --- | --- |
| C++ | C++20 |
| CMake | 3.19+ |
| Qt | 6.5+ with Widgets, Svg, Network, Multimedia and Test |
| Generator | Ninja |

```sh
git clone https://github.com/fax0c13ty/AMStudio.git
cd AMStudio
qt-cmake -S . -B build/studio4 -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build/studio4 --parallel
ctest --test-dir build/studio4 --output-on-failure
cmake --install build/studio4 --prefix "$PWD/build/release-0.4"
open build/release-0.4/AMStudio.app
```

On macOS, the first configure step downloads the [VST3 headers](cmake/Plugins.cmake) and verifies their SHA-256 checksum. WAV export is native. FLAC and MP3 require `ffmpeg` on `PATH`, with `libmp3lame` for MP3.

## Architecture

| Module | Responsibility |
| --- | --- |
| [amcore](src/core/) | Qt-free project model, sequencing and DSP |
| [amapplication](src/application/) | Session state, undo history, project I/O, recording and export |
| [MCP](src/application/mcp/) | Local transport, tool schemas and validated edits |
| [amui](src/ui/) | Qt Widgets editors, docks and custom controls |
| [Tests](tests/) | UI, MCP, export and plug-in test suites |

## Third-party notices

[Inter](assets/fonts/Inter-OFL.txt) and [JetBrains Mono](assets/fonts/JetBrainsMono-OFL.txt) are distributed under the SIL Open Font License 1.1.
