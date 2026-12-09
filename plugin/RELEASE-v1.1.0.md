## What’s new

- **Download history.** Browse saved WAVs from newest to oldest, search by title or artist, and filter by BPM, key, or favorites. Drag any WAV from the list into your DAW.
- **BeatNet tempo detection.** BeatNet now runs offline inside Shunsui Audio. The detector measures tempo across steady runs of beats to reduce the effect of irregular accents.
- **Alternate tempos.** Estimates below 90 BPM also show double tempo. Estimates at 180 BPM or above also show half tempo. Both values work in the history filter.
- **History interface.** The history uses the plug-in’s animations, a custom key menu, and centered input text.

## Downloads

- **Windows x64.** Run `Shunsui-Audio-Setup-1.1.0-Windows-x64.exe`.
- **macOS 14+ (Apple Silicon and Intel).** Extract `Shunsui-Audio-Setup-1.1.0-macOS-universal.zip` and open **Shunsui Audio Setup.app**. The app uses ad hoc signing and has not been notarized.

The installer includes the instrument and mixer effect. In FL Studio, open **Options → Manage plugins → Find installed plugins**. When you open History after updating, existing BPM estimates are refreshed in the background.

The macOS build passed automated installation, plug-in validation, and BeatNet checks on Apple Silicon and Intel.
