# Mac Wine Tools

**Spice - Play** starts the game in the mode shown in the filename. **SpiceCFG - Settings** opens the configuration utility for controls and other settings. Close one before starting the other.

Launch scripts and a Core Audio bridge for running an existing Windows rhythm game setup on Apple silicon. The launchers target CrossOver or Gcenx Wine. The reference graphics setup uses Direct3D 9 → DXVK → MoltenVK → Metal.

**Source only.** Bring your own authorized installation, Wine environment, third-party dependencies and local settings. This repository contains no game data, music, charts, artwork, proprietary executables, account profiles, server configuration or bundled DLLs.

## Start here

- **To work on the code**, run the checks below. They use generated inputs and need no game or bottle.
- **To play**, use a configured environment and fill in [private settings](#private-settings). See [Build and setup](BUILD.md) for the expected files, ASIO registration and optional audio correction.
- **To move to a second Mac**, transfer the configured bottle or Wine prefix privately. Cloning this repository transfers only the tools. Recheck absolute links to the drive and home directory, and verify controller mappings before signing in.

With Apple Command Line Tools and Python 3 installed on macOS, run this check from the repository root.

```bash
bash tests/check.sh
```

The launchers look for a private `contents` directory **beside** this checkout. The bottle's `C:\MWT\data` link must resolve to the same `contents/data` directory. For a different location, set `MWT_CONTENTS` to an absolute path for that launch.

```text
workspace/
├── contents/          private installation, outside Git
│   └── data/
└── mac-wine-tools/      this repository
```

```bash
MWT_CONTENTS="/path/to/contents" bash "./Spice - Play - CrossOver Offline.command"
```

## Private settings

Create `~/Library/Application Support/Mac Wine Tools/launch.conf` outside the repository. Replace the example values with those from your installed loader, matching the exact profile name in your XML. Values are literal, one per line. Omit quotation marks. An alternate file can be selected with `MWT_CONFIG`.

```ini
MWT_PROFILE=Example
MWT_MODULE=example.dll
MWT_FLAGS=example
MWT_CABINET=mode
```

- `MWT_FLAGS` is the loader's option prefix without a leading dash. For a sound option named `-examplesounddevice`, use `example`. The cabinet flag combines the prefix and `MWT_CABINET`.
- `MWT_MODULE` is the main application DLL in the private `modules` directory. Online play requires no additional server DLL.
- For an additional legacy sound bank format, specify `MWT_BANK_EXT` without a leading dot. The adaptive tracker supports a specific set of chart layouts and cannot synchronize arbitrary programs.
- You can set `MWT_CONTENTS` in the private file. File settings take precedence over environment variables.

## Launchers

Start with a manual offline session. Close the game and configuration utility before switching launchers.

| Mode | CrossOver | Gcenx Wine |
| --- | --- | --- |
| Offline, manual | `Spice - Play - CrossOver Offline.command` | `Spice - Play - Wine Offline.command` |
| Online | `Spice - Play - CrossOver Online.command` | `Spice - Play - Wine Online.command` |
| Controller and settings utility | `SpiceCFG - Settings.command` | — |

## Online play

Configure your preferred server in your local SpiceCFG profile. Use the online launcher for your runtime. Wine can optionally use a separate `drive_c/MWT/wine-online.xml` profile. Both launchers keep the configured service and card settings for online play.

The launchers clear the optional DLL list (`k`) in the temporary session profile for both modes. Your saved profile stays unchanged. Servers that require a separate add-on are outside the scope of these launchers.

## What the tools do

- **Audio** bridges an eight-channel Windows ASIO stream to stereo Core Audio at 44.1 kHz. The optional CrossOver helper compares the backing track and scheduled sounds in memory. It can increase playback speed by up to 1.1% when a sustained timing error appears. This may raise pitch slightly. It takes time to converge, and some banks cannot be matched.
- **Session profiles** derive a temporary profile from the local settings. Offline sessions also clear service and card settings.
- **Graphics** includes a 120 Hz DXVK configuration. A 120 Hz display and consistent frame times are needed for smooth 120 FPS.

The reference setup used Apple silicon, macOS 27, CrossOver 26.3 or Wine Devel 11.23, and Intel Mac components running under Rosetta. macOS 28 and ARM64 Wine with FEX have not been verified. This project is independent of the game publisher and the compatibility tool vendors.

## Keep local files private

The Git ignore rules allow only reviewed paths. Update the list when adding new source files. Keep bottles, prefixes, game folders, captures, logs, patches, crash dumps, login details and local profiles outside this checkout. Review staged changes before pushing and avoid force-adding ignored files.
