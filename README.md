<img src="art/cassette.png" alt="Shunsui Audio cassette" width="180" align="right">

# Shunsui Audio

**Turn a link into a WAV you can drag straight into your DAW.**

A VST3 plugin by **tpheremk** for Windows x64. Open it as an instrument in the Channel Rack or as an effect in the Mixer. macOS support is planned.

## Install and use

1. Run `Shunsui-Audio-Setup-1.0.0-Windows-x64.exe`. It installs both VST3 variants and downloads any missing audio tools.
2. In FL Studio, open **Options → Manage plugins → Find installed plugins**. Add **Shunsui Audio** to the Channel Rack or a Mixer slot.
3. Paste a link, click **Download**, then drag the WAV card into the Playlist. Click **Key & BPM** to estimate the key and tempo locally.

Exports are saved as **24-bit stereo WAV** files in `Documents\Shunsui Audio\WAV`. The interface is available in English, French, and Russian.

## Supported links

| Service | Audio source |
| --- | --- |
| YouTube | Audio from a public video or Short |
| SoundCloud | Audio from a public track |
| TikTok | Audio from a public video |
| Spotify and Apple Music | Audio from a matching YouTube video, selected using the track title, artist, and duration when available |

If the plugin can't find a reliable YouTube match for a Spotify or Apple Music track, it shows an error. Use media you have permission to download and reuse.

## Build from source

On Windows x64, install Git, CMake 3.22 or later, and Visual Studio 2022 with the C++ tools and Windows SDK. Run these commands from the repository root to build both VST3 variants and package the installer.

```powershell
git clone --depth 1 --branch 8.0.18-security https://github.com/juce-framework/JUCE.git .deps/JUCE
cmake -S . -B build -G 'Visual Studio 17 2022' -A x64
cmake --build build --config Release --target ShunsuiAudio_VST3 ShunsuiAudioFX_VST3 ShunsuiSetup
.\BuildSetup.ps1
```

The installer is written to `dist/`. If you're installing from the VST3 archive, put Node.js 22 or later and FFmpeg on `PATH`, then run `Installer.ps1` from the extracted folder.

## Third-party components

Shunsui Audio uses JUCE, Node.js, yt-dlp, and FFmpeg. Gaegu and Neucha are distributed under the SIL Open Font License. [Gaegu license](art/OFL.txt) · [Neucha license](art/Neucha-OFL.txt)
