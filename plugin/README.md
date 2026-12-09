# ![Shunsui Audio](art/shunsui-audio-logo.png)

**Turn a link into a WAV you can drag straight into FL Studio.**

A VST3 plugin by **tpheremk**. Open it as an instrument in the Channel Rack or as an effect in the Mixer.

## Install and use

Get the installers from [GitHub Releases](https://github.com/tpheremk/shunsui-audio/releases/latest).

1. On Windows x64, run `Shunsui-Audio-Setup-1.1.0-Windows-x64.exe`. On macOS, extract `Shunsui-Audio-Setup-1.1.0-macOS-universal.zip` and open **Shunsui Audio Setup.app**. The installer copies both VST3 variants and downloads missing audio tools.
2. In FL Studio, open **Options → Manage plugins → Find installed plugins**. Add **Shunsui Audio** to the Channel Rack or a Mixer slot.
3. Paste a link, click **Download**, then drag the WAV card into the Playlist. Click **Key & BPM** to estimate the key and tempo locally.

Shunsui Audio includes [BeatNet](https://github.com/mjhydri/BeatNet) for offline tempo analysis. The model runs with the bundled ONNX Runtime. If it cannot estimate a tempo, Shunsui Audio uses its built-in estimator.

Exports are saved as **24-bit stereo WAV** files in `Documents/Shunsui Audio/WAV`. The interface is available in English, French, and Russian.

Open **History** next to Settings to browse WAVs still in the export folder, newest first. Search by title or artist, filter by BPM and key, or show only favorites. Drag a row into your DAW to use its WAV. History estimates missing BPM and key values in the background while it is open.

## Supported links

| Service | Audio source |
| --- | --- |
| YouTube | Audio from a public video or Short |
| SoundCloud | Audio from a public track |
| TikTok | Audio from a public video |
| Spotify and Apple Music | Audio from a matching YouTube video, selected using the track title, artist, and duration when available |

If the plugin can't find a reliable YouTube match for a Spotify or Apple Music track, it shows an error. Use media you have permission to download and reuse.

## Build from source

### Windows

Install Git, CMake 3.22 or later, and Visual Studio 2022 with the C++ tools and Windows SDK. Run these commands from the repository root.

```powershell
git clone --depth 1 --branch 8.0.18-security https://github.com/juce-framework/JUCE.git .deps/JUCE
cmake -S . -B build -G 'Visual Studio 17 2022' -A x64
cmake --build build --config Release --target ShunsuiAudio_VST3 ShunsuiAudioFX_VST3 ShunsuiSetup
.\BuildSetup.ps1
```

The installer is written to `dist/`. If you're installing from the VST3 archive, put Node.js 22 or later and FFmpeg on `PATH`, then run `Installer.ps1` from the extracted folder.

### macOS

The macOS build targets macOS 14 or later and builds universal binaries for Apple Silicon and Intel. The installer and both VST3 variants passed automated tests on both architectures, including pluginval at strictness level 5. A test inside FL Studio on macOS is still pending.

On a Mac with Git, CMake 3.22 or later, and Xcode command-line tools, run these commands from the repository root.

```bash
git clone --depth 1 --branch 8.0.18-security https://github.com/juce-framework/JUCE.git .deps/JUCE
bash ./BuildMacSetup.sh
```

The script packages `dist/Shunsui-Audio-Setup-1.1.0-macOS-universal.zip`. You can also run the [macOS build workflow](.github/workflows/macos.yml) from GitHub Actions to build and test the installer on a Mac runner. The setup installs the plugins for the current user in `~/Library/Audio/Plug-Ins/VST3`.

For distribution, set `SHUNSUI_MAC_SIGN_IDENTITY` to a Developer ID Application identity and `SHUNSUI_MAC_NOTARY_PROFILE` to a configured notarization profile before building. Local builds use ad hoc signing by default.

## Third-party components

Shunsui Audio uses JUCE, Node.js, yt-dlp, and FFmpeg. Gaegu and Neucha are distributed under the SIL Open Font License. [Gaegu license](art/OFL.txt) · [Neucha license](art/Neucha-OFL.txt)
