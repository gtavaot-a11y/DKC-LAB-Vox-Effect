# DKC LAB: Vox Effect

Paint vocal effects onto single words, then drag them into the FL Studio Playlist as separate, lined-up files.

## Install (Windows, 64-bit)

1. Run `DKC-LAB-Vox-Effect-Setup.exe`. Windows may warn that the publisher is unknown, because the installer isn't code-signed.
2. In FL Studio: **Options > Manage plugins > Find installed plugins**, then search for *DKC LAB Vox Effect*.

## Updates

When a newer version is released, an **Update** button appears at the top right of the plugin. Click it, follow the installer, then restart FL Studio. To check, the plugin contacts GitHub when its window opens, at most twice a day. Nothing is installed unless you click.

## Use

1. **Capture.** Load it on the vocal's mixer track. Press **Capture**, then play the song in Song mode. It stops when the song stops, or after 3 minutes.
2. **Paint.** Pick an effect. Click a word, or drag across several. Paint a second effect on the same word to stack them.
3. **Drag out.** Drag **Drag out all**, or one effect at a time, into the Playlist. Drop it at the bar shown at the top right.

- If you exported **Vocal** too, mute the original: that file has gaps where a word was replaced.
- **Live in song** plays the paint in time with the song without exporting. Turn it off after dragging files in, or you will hear the effects twice.
- Drag a selected word's edges to change its length. Right-click removes. Mouse wheel zooms, Shift + wheel scrolls.
- Exports are saved in `Documents\DKC LAB\Vox Effect`. Keep them: your project uses them.
- If you change the vocal or the tempo, capture again.

| Effect | What it does |
|---|---|
| Swell | Reverse reverb rising into the word |
| Stutter | Repeats before the word, on the grid |
| Throw | Ping-pong echoes off the end |
| Deep | Lower, darker voice (replaces the word) |
| High | A layer 1 to 12 semitones up |
| Tape stop | The word slows to a stop (replaces the word) |
| Doubler | Two loose takes, left and right |

## Publish a new version (for DKC)

1. Upload your changed files to this repository.
2. Open **Releases > Draft a new release**, create a tag with a higher number, such as `v1.2.0`, and publish it.
3. GitHub builds the installer and attaches it to the release. Installed copies then show the Update button.

The repository must be public, or the plugin can't see the releases. If you rename it, change `VOX_REPO` in `CMakeLists.txt` before users install.

## Build

Pushing to GitHub builds Windows and macOS versions (see the Actions tab). Locally:

    cmake -B build
    cmake --build build --config Release --target DKCVox_VST3

Built with [JUCE](https://juce.com) 7 (GPLv3 or commercial licence).
