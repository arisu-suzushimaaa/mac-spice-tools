# Mac spice Tools

Run a compatible Windows rhythm game on Apple silicon through CrossOver or Gcenx Wine. Graphics use Direct3D 9 → DXVK → MoltenVK → Metal.

- **`spice.command`** lets you choose a [game mode](#play) and a **60 or 120 FPS** cap. Press Return twice for CrossOver offline at 120 FPS.
- **`spicecfg.command`** opens controller and game settings in CrossOver. For standalone Wine, use the [Wine settings command](#6-configure-your-controller).

This repository contains the launchers, installer and audio helper source. Supply your own authorized game files. Keep all private files and settings outside Git.

## One-command setup

On an Apple silicon Mac, install [Rosetta](https://support.apple.com/en-us/102527) and Apple Command Line Tools (`xcode-select --install`) if needed. Place the downloaded **mac-spice-tools** folder beside your private **contents** folder. The installer needs `data`, `dev`, `modules` and `prop` inside `contents`. It also copies `patches` if present. Close the game and SpiceCFG first.

Open Terminal in **mac-spice-tools** and run this command for the free Wine setup.

```bash
/usr/bin/python3 install.py
```

To download the repository and install Wine in one step, run the following from the folder containing `contents`.

```bash
git clone https://github.com/arisu-suzushimaaa/mac-spice-tools.git mac-spice-tools && /usr/bin/python3 mac-spice-tools/install.py
```

The installer downloads and verifies [Wine Devel](https://github.com/Gcenx/macOS_Wine_builds/releases/tag/11.23), [Spice2x](https://github.com/spice2x/spice2x.github.io/releases/tag/26-11-20), [DXVK for Metal](https://github.com/alexhohn/DXVK-macOS/releases/tag/v1.10.3-metal-d3d9-1), [DirectX](https://www.microsoft.com/en-us/download/details.aspx?id=8109) and a [Zig compiler](https://pypi.org/project/ziglang/0.14.1/). It creates a private environment, links the large data folder, builds and registers the audio bridge, and derives the launcher settings from the installed module. Keep the drive connected while playing.

When SpiceCFG opens, map your controller and close the window to save. After the checks pass, open [`spice.command`](#play) and choose **3** for Wine offline or **1** for CrossOver offline. Configure any online service yourself in SpiceCFG. The installer never starts the game or signs in.

| Other setup options | Command |
| --- | --- |
| Use a licensed CrossOver installation in Applications | `/usr/bin/python3 install.py --crossover` |
| Use a different private folder | `/usr/bin/python3 install.py --contents "/path/to/contents"` |
| Check local paths without downloads or changes | `/usr/bin/python3 install.py --dry-run` |
| Clone a local bundle and set up Wine from the folder containing the bundle and `contents` | `git clone mac-spice-tools.bundle mac-spice-tools && /usr/bin/python3 mac-spice-tools/install.py` |

CrossOver setup creates the **WineTools** bottle if needed and installs its [decoder](BUILD.md#install-the-crossover-decoder). Both setups check pinned SHA-256 hashes before extracting packages. Verified downloads are cached in `~/Library/Caches/Mac Spice Tools`. The installer leaves the source folder intact and refuses to overwrite an unmanaged `C:\MWT` or conflicting `launch.conf`. Run the same command again to finish an interrupted configuration or check a completed setup.

The numbered instructions below are the **manual setup** alternative. Use them if you need a different loader version or want to supply your own dependencies. Optional audio helpers are described in [BUILD.md](BUILD.md).

## Apple silicon compatibility at 1080p

**At 1920 × 1080, 60 FPS looks achievable on the A18 Pro and likely on the M1 through M5.** For 120 FPS, the base M4 and M5 look promising. Only the M5 Pro has been tested here, at 120 FPS. All 60 FPS ratings are estimates.

The table rates sustained gameplay over a full stage. “Possible” means the target looks achievable under favorable conditions. “Borderline” means dips are expected.

| Chip | 60 FPS | 120 FPS | What to expect |
| --- | --- | --- | --- |
| A18 Pro (MacBook Neo) | **Possible** | **Unlikely** | Start with 60 FPS on the [60 Hz built-in screen](https://www.rtings.com/laptop/reviews/apple/macbook-neo-a18-pro-2026). The [five-core GPU](https://support.apple.com/en-us/126322) may struggle in demanding scenes. |
| M1 | **Likely** | **Unlikely** | Aim for 60 FPS. Lighter scenes may reach 120 FPS. |
| M1 Pro / Max | **Likely** | **Possible** | More GPU capacity than the base M1, though CPU time per frame may still limit consistency at 120 FPS. |
| M2 | **Likely** | **Borderline** | Expect steadier play at 60 FPS. Demanding stages may dip below 120 FPS. |
| M2 Pro / Max | **Likely** | **Possible** | Better odds of holding 120 FPS than the base M2, especially when graphics are the limiting factor. |
| M3 | **Likely** | **Possible** | Try 120 FPS on a compatible display and check for dips during a full stage. |
| M3 Pro / Max | **Likely** | **Likely** | The faster GPU should help sustain 120 FPS if the CPU keeps up. |
| M4 / M4 Pro / M4 Max | **Likely** | **Likely** | The base M4 looks promising for 120 FPS. Pro and Max have more GPU capacity. |
| M5 / M5 Max | **Likely** | **Likely** | Single-core performance is close to the tested M5 Pro. The base M5 has less GPU capacity. |
| M5 Pro | **Likely** | **Yes, measured** | CrossOver and Gcenx Wine both averaged close to 120 FPS. Occasional slow frames still occurred. |

**How to read the estimates.** These are rough judgments based on the M5 Pro runs below and relative [single-core CPU](https://browser.geekbench.com/mac-benchmarks) and [Metal GPU](https://browser.geekbench.com/metal-benchmarks) benchmarks. The 120 FPS cap hides how much faster the test Mac could run. Benchmark scores alone cannot predict frame times through Wine. Cooling, background apps and the number of GPU cores can change the result.

**Display support.** To see 120 distinct frames per second, use a display that supports at least 120 Hz. The 14-inch MacBook Pro offers ProMotion up to 120 Hz on [M1 Pro / Max](https://support.apple.com/en-ie/111902), [M2 Pro / Max](https://support.apple.com/en-gb/111340), [M3](https://support.apple.com/en-gb/117735), [M4](https://support.apple.com/en-us/121552) and [M5](https://support.apple.com/en-us/125405) models. If your built-in panel tops out at 60 Hz, check the available refresh rates on an external monitor.

**M5 Pro results.** On a 64 GB Mac with the supplied VSync settings, CrossOver averaged **119.97 FPS** over 40 seconds of gameplay. Of 4,800 frames, 4,799 came within 1 ms of the 8.33 ms target. One took 16.65 ms. Gcenx Wine averaged **119.96–120.00 FPS** across five separate 7,200-frame samples, one per stage. These figures measure frame presentation during play. Loading times, input latency and other chip variants are outside these tests.

**Check your Mac.** In [System Settings → Displays](https://support.apple.com/en-ca/102297), select your main display. For 60 FPS, choose **60 Hz** or **120 Hz**. For 120 FPS, choose **120 Hz** or **ProMotion** if available. For external monitors, the cable and adapter must support the selected mode. Check frame times over a full stage against **16.67 ms at 60 FPS** or **8.33 ms at 120 FPS**. An average can hide occasional slow frames.

## 1. Choose one runtime

| | CrossOver | Gcenx Wine |
| --- | --- | --- |
| Reference version | 26.3 | Wine Devel 11.23 |
| Cost | Paid | Free |
| First audio setup | Shared WASAPI | Build and register the Core Audio bridge |
| Video and audio decoding | Install the private decoder in step 4 | Uses the engine’s GStreamer framework |
| First offline launch | `bash spice.command 1` | `bash spice.command 3` |

The reference setup used macOS 27 and Intel components through [Rosetta](https://support.apple.com/en-us/102527). Accept the macOS installation prompt if it appears. macOS 28 and ARM64 Wine with FEX are unverified.

## 2. Get the tools and check the files

Open Terminal. If `xcode-select -p` reports no developer tools, run `xcode-select --install` and wait for installation to finish.

On GitHub, choose **Code → Download ZIP** and unzip it. Rename the extracted folder `mac-spice-tools`. Place it beside your private `contents` folder. If you received a Git bundle instead, run `git clone mac-spice-tools.bundle mac-spice-tools` from the folder containing the bundle.

```text
workspace/
├── mac-spice-tools/
│   ├── spice.command
│   ├── spicecfg.command
│   └── …
└── contents/
    ├── data/
    ├── dev/
    ├── modules/
    ├── patches/
    ├── prop/
    ├── stubs/
    ├── spice64.exe
    └── spicecfg.exe
```

Use a 64-bit Spice2x release compatible with your installation. Keep its source checkout handy if you plan to build the audio bridge. The examples assume the layout above. You can keep `contents` on an external drive.

Type `cd ` with a trailing space, drag the **mac-spice-tools** folder into Terminal and press Return. Run the following commands. The tests use synthetic inputs and do not start the game.

```bash
/usr/bin/python3 --version
bash tests/check.sh
```

Continue if the checks pass. Keep **one Terminal tab** open for the rest of setup. Each block uses variables from earlier steps. Stop if a command fails.

```bash
root="$HOME/Library/Application Support/Mac Wine Tools"
mkdir -p "$root"
content=$(cd ../contents && pwd -P)
ls "$content/data/graphic/0/title.ifs"
```

If `contents` is elsewhere, replace `../contents` above with its quoted absolute path and repeat the last two commands. Save that path in step 7.

## 3. Create the Windows environment

Follow **A or B**. A bottle or prefix is the folder where the runtime stores its Windows drive and registry.

### A. CrossOver

Install [CrossOver](https://support.codeweavers.com/en_US/crossover-mac-user-guide) in Applications. Open it, choose **Bottle → New Bottle**, name it exactly `WineTools` and select **Windows 10 64-bit**. Wait for creation to finish.

```bash
prefix="$HOME/Library/Application Support/CrossOver/Bottles/WineTools"
cx="/Applications/CrossOver.app/Contents/SharedSupport/CrossOver/bin/wine"
run_windows() { "$cx" --bottle WineTools --wait "$@"; }
ls -d "$cx" "$prefix/drive_c"
```

Continue at [step 4](#4-add-the-private-files).

### B. Gcenx Wine

Download [Gcenx Wine Devel](https://github.com/Gcenx/macOS_Wine_builds/releases) and extract it. Create the engine folder with `mkdir -p "$root/engine"` and open it with `open "$root/engine"`. Place **Wine Devel.app** directly inside that folder. Initialize the dedicated prefix below.

```bash
engine="$root/engine/Wine Devel.app/Contents/Resources/wine"
prefix="$root/prefix"
export WINEPREFIX="$prefix"
export PATH="$engine/bin:$PATH"
run_windows() { "$engine/bin/wine" "$@"; }
WINEDLLOVERRIDES="winemenubuilder.exe=d" run_windows wineboot -u
ls -d "$engine/bin/wine" "$prefix/drive_c"
```

## 4. Add the private files

Both runtimes expect the game in `C:\MWT`. This block creates a **new** directory and links the large data folder in place. If `MWT` already exists, inspect it against the [expected files](BUILD.md#local-environments) before continuing. Keep the drive mounted whenever you play.

```bash
game="$prefix/drive_c/MWT"
(
  set -eu
  test -n "$content"
  test -f "$content/data/graphic/0/title.ifs"
  mkdir "$game"
  for item in dev modules patches prop stubs spice64.exe spicecfg.exe
  do
    cp -R "$content/$item" "$game/"
  done
  ln -s "$content/data" "$game/data"
  cp mwt-vsync.conf "$game/"
  test "$game/data" -ef "$content/data"
)
open "$game"
```

Copy **`x64/d3d9.dll`** from a [DXVK build for macOS](https://github.com/Gcenx/DXVK-macOS/releases) with D3D9 and MoltenVK support into the folder that opened. The reference build used the 1.10.3 async Metal D3D9 fixes. Check that the archive actually contains the x64 D3D9 library.

Download [Microsoft DirectX End-User Runtimes (June 2010)](https://www.microsoft.com/en-us/download/details.aspx?id=8109) to Downloads. These commands extract the two additional 64-bit DLLs. The launchers set the Wine overrides automatically.

```bash
(
  set -eu
  dx=$(mktemp -d)
  tar -xf "$HOME/Downloads/directx_Jun2010_redist.exe" -C "$dx" \
    Jun2010_d3dx9_43_x64.cab Jun2010_D3DCompiler_43_x64.cab
  tar -xf "$dx/Jun2010_d3dx9_43_x64.cab" -C "$game" d3dx9_43.dll
  tar -xf "$dx/Jun2010_D3DCompiler_43_x64.cab" -C "$game" D3DCompiler_43.dll
  file "$game/d3d9.dll" "$game/d3dx9_43.dll" "$game/D3DCompiler_43.dll"
)
```

All three files should report `PE32+` and `x86-64`.

**CrossOver users** should [install the CrossOver decoder](BUILD.md#install-the-crossover-decoder) before continuing. The launcher checks for `codec/plugins/libgstlibav.dylib` on every start.

## 5. Set up audio

In **Audio MIDI Setup**, select your output device and choose stereo at **44,100 Hz** if available. Set your main display to 120 Hz if supported. You can choose the frame rate each time you launch the game.

**CrossOver** can skip to [step 6](#6-configure-your-controller) for a first run with shared WASAPI. **Gcenx Wine requires the following bridge.** CrossOver users can also install it for ASIO output and [optional adaptive sync](BUILD.md#optional-crossover-adaptive-sync).

The ASIO bridge plays at the original speed by default. It checks the queue more frequently after a late wake or missed buffer. During a short dropout it can fill up to 4 ms of missing audio without delaying the next sound. Longer gaps may still be audible. See [audio timing and recovery](BUILD.md#audio-timing-and-recovery) for diagnostics and overrides.

**Upgrading an existing bridge** — Close the game, update this checkout, set `game="$prefix/drive_c/MWT"` as in step 4, then rebuild and copy both files below. The one-command installer checks an existing installation and leaves its binaries in place. You can skip registration if the driver is already registered at the same path.

Download [Zig 0.14.1](https://ziglang.org/download/) for Apple silicon and extract it. Replace both example paths below. `ASIO_INCLUDE` must contain `iasiodrv.h`. `ZIG` must point to the executable.

```bash
export ASIO_INCLUDE="/path/to/spice2x/external/asio"
export ZIG="/path/to/zig"
(
  set -eu
  "$ZIG" version
  bash Audio/build.sh Audio/bin
  install -m 755 Audio/bin/mwt-output "$game/mwt-output"
  install -m 644 Audio/bin/MWTAudio.dll "$game/MWTAudio.dll"
)
```

With the game closed, register the driver in the environment selected in step 3. The last command should show `C:\MWT\MWTAudio.dll`.

```bash
asio='HKLM\SOFTWARE\ASIO\MWT Core Audio'
clsid='{94D1AA5F-679E-497D-AB40-C843A12F4567}'
server="HKLM\\SOFTWARE\\Classes\\CLSID\\$clsid\\InprocServer32"
run_windows reg.exe add "$asio" /v Description /d 'MWT Core Audio' /f /reg:64
run_windows reg.exe add "$asio" /v CLSID /d "$clsid" /f /reg:64
run_windows reg.exe add "$server" /ve /d 'C:\MWT\MWTAudio.dll' /f /reg:64
run_windows reg.exe query "$server" /ve /reg:64
```

## 6. Configure your controller

Connect your controller before opening SpiceCFG. Run the block for your runtime. Select the correct game profile, map your buttons, turntable and Start, test the inputs, then close SpiceCFG to save.

**CrossOver**

```bash
xml="$prefix/drive_c/users/crossover/AppData/Roaming/spicetools.xml"
bash spicecfg.command
```

**Gcenx Wine** — use this command whenever you need settings. In a new tab, first repeat the variable definitions in steps 2 and 3B and set `game="$prefix/drive_c/MWT"`.

```bash
xml="$prefix/drive_c/users/$USER/AppData/Roaming/spicetools.xml"
(cd "$game" && run_windows 'C:\MWT\spicecfg.exe' -runas user -forcesoftware)
```

List the saved profile names and available modules. Copy the exact profile name for step 7. Choose the main game DLL from the module list.

```bash
/usr/bin/python3 - "$xml" <<'PY'
import sys
import xml.etree.ElementTree as ET
for entry in ET.parse(sys.argv[1]).iter("game"):
    print(entry.get("name", ""))
PY
ls "$game/modules"
```

### Optional PHOENIXWAN recovery

If your DJDAO PHOENIXWAN+ LMT repeatedly disappears and reconnects in macOS, try this before mapping buttons. Skip it if the connection is stable. The normal installer leaves USB recovery off.

Run these commands from the repository with Apple Command Line Tools installed. This helper works independently of Wine, CrossOver and the game. It needs no game files or administrator privileges.

```bash
/usr/bin/python3 PHOENIXWAN/recovery.py install
/usr/bin/python3 PHOENIXWAN/recovery.py status
```

The installer compiles and tests the helper locally, then starts a per-user LaunchAgent at login and immediately. If macOS asks about background items, allow the helper to run. It matches `Controller INF&BMS` (USB `1ccf:8048`). On the third detection within three seconds on one port, it asks the joystick input endpoint (`0x81`) to clear a USB halt. It skips ambiguous matches and stops after eight attempts per loop. It does not replace a driver, change firmware or remap buttons.

- Run `/usr/bin/python3 PHOENIXWAN/recovery.py test` for a simulated reset loop without accessing USB.
- Run `/usr/bin/python3 PHOENIXWAN/recovery.py observe` to watch for seven seconds without sending recovery requests. Reconnect the controller during that window. An already installed agent stays active.
- Check `~/Library/Application Support/Mac Spice Tools/PHOENIXWAN/recovery.log` for detected resets. Verify the keys and platter in SpiceCFG after the connection stabilizes.
- Run `/usr/bin/python3 PHOENIXWAN/recovery.py uninstall` to stop the agent and remove its login entry and binary. Local logs remain. A pre-existing installation with a different configuration is left alone.

## 7. Save the launcher settings

Run `nano "$root/launch.conf"`. Paste these four lines and **replace every example**. Use plain text with no quotes or spaces around `=`. Spaces inside the profile name are fine. Press Control-O, Return, then Control-X.

```ini
MWT_PROFILE=Example Profile
MWT_MODULE=example.dll
MWT_FLAGS=example
MWT_CABINET=mode
```

- `MWT_PROFILE` must match exactly one name from step 6.
- `MWT_MODULE` is the main DLL filename, without its directory.
- Find the sound device and cabinet options in your loader’s option list or `launcher/options.cpp`. If the sound flag is `-examplesounddevice`, use `example` for `MWT_FLAGS`. If the cabinet flag is `-examplemode`, use only `mode` for `MWT_CABINET`. Both values omit the dash.

For a custom data location, add `MWT_CONTENTS=` followed by the full path to `contents`, as printed by `echo "$content"`. Omit this line for the default layout. Paths are literal, so `~` and `$HOME` will not expand. The only other optional key is `MWT_BANK_EXT` for an additional legacy bank extension without the dot. Set `MWT_CONFIG` in Terminal to select a different settings file. File values take priority over environment variables.

Verify the module, data link and profile together without starting the game. Look for `Setup checks passed`.

```bash
bash -eu -s -- "$game" "$xml" <<'CHECK'
source ./runtime.sh
test -f "$1/modules/$MWT_MODULE" || { echo "Check MWT_MODULE"; exit 1; }
test "$1/data" -ef "${MWT_CONTENTS:-$PWD/../contents}/data" || { echo "Check data link"; exit 1; }
/usr/bin/python3 session_profile.py "$2" /dev/null
echo "Setup checks passed"
CHECK
```

## Play

Close SpiceCFG. Open `spice.command` or run `bash spice.command` in the repository folder.

1. Choose a mode below. For a first test, select **1** or **3**. Return selects **1**.
2. Type **60** or **120** and press Return. An empty response selects **120 FPS**. Enter `q` at either prompt to quit.

| Mode | CrossOver | Gcenx Wine |
| --- | --- | --- |
| Offline play | `1` | `3` |
| Online play | `2` | `4` |

The cap applies to this launch only. It leaves your macOS refresh rate and saved graphics settings unchanged. Actual FPS depends on the display and hardware.

For a Terminal shortcut, pass the mode first and the FPS cap second. For example, `bash spice.command 1 60` starts CrossOver offline at 60 FPS and `bash spice.command 4 120` starts Wine online at 120 FPS. A mode alone skips both prompts and defaults to 120 FPS.

Allow up to two minutes for startup. On the reference setup, **5** adds a local credit in the game, **Start** begins play and **Page Up** toggles the subscreen. Verify controls and sound offline before going online. Run only one session at a time.

For online play, save your service and card settings in SpiceCFG and select **2** or **4**. Wine can use a separate `C:\MWT\wine-online.xml` for online sessions. The launchers create a temporary profile and leave your saved XML unchanged. Offline mode clears service and card settings in that copy. Both modes clear the optional DLL list, so choose a service that works without additional DLLs.

## Troubleshooting

| Symptom | What to check |
| --- | --- |
| Double-clicking does nothing | From the repository folder, run `bash spice.command` to see the error. Restore executable permissions with `chmod +x spice.command spicecfg.command` if needed. |
| Missing files or data link | Check the mounted drive, `MWT_CONTENTS` and `ls -l "$game/data"`. The link must resolve to your actual `contents/data`. |
| PHOENIXWAN repeatedly reconnects | See [optional PHOENIXWAN recovery](#optional-phoenixwan-recovery). |
| Missing or duplicate profile | Repeat step 6 in the same runtime. Check spelling, case and spaces. |
| No sound | Check `coreaudio.log` in `C:\MWT` for ASIO startup errors. On CrossOver, try `MWT_AUDIO=wasapi bash spice.command 1`. |
| Startup stops or graphics fail | Check `launch.log` in `C:\MWT`, the three x64 DLLs and the decoder from step 4. CrossOver settings errors go to `spicecfg-mac.log`. |

See [Build and setup](BUILD.md) for the full path list, optional audio helpers and diagnostics. Keep installation files, bottles, prefixes, profiles, logs and account details private. Review staged files before publishing changes.
