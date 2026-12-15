# Build and setup

For a fresh setup, start with the [README](README.md). Run the commands here from the repository root.

## Local environments

Choose one runtime. Paths below are launcher defaults. Use the macOS home directory of the current user.

| Component | Expected location |
| --- | --- |
| CrossOver | `/Applications/CrossOver.app` |
| CrossOver bottle | `~/Library/Application Support/CrossOver/Bottles/WineTools` |
| Gcenx Wine engine | `~/Library/Application Support/Mac Wine Tools/engine/Wine Devel.app` |
| Gcenx Wine prefix | `~/Library/Application Support/Mac Wine Tools/prefix` |

In the selected bottle or prefix, `drive_c/MWT` is the private game directory. The launchers expect the following components there.

- A working Spice2x installation including `spice64.exe`, the game's `modules`, `dev`, `prop`, `stubs` and `patches` directories, plus `spicecfg.exe` for configuration.
- A macOS symbolic link named `data` pointing to the private `contents/data` directory. The launcher checks file identity. Recreate broken links after moving a drive. Never replace a real game data folder.
- Compatible local `d3d9.dll`, `d3dx9_43.dll` and `D3DCompiler_43.dll` files. The tested DXVK build supports D3D9 with MoltenVK. Copy the supplied `mwt-vsync.conf` into this directory if you want the sample pacing settings.
- Audio helpers and codecs as described below. Keep all registry and user configuration inside the private environment.

CrossOver reads `drive_c/users/crossover/AppData/Roaming/spicetools.xml`. The Wine offline launcher reads `drive_c/users/$USER/AppData/Roaming/spicetools.xml`. Wine online uses the same profile unless you supply a separate `drive_c/MWT/wine-online.xml`. Configure these privately. The launchers use `/usr/bin/python3`.

Set the main display to 120 Hz if available and choose a stereo output at 44.1 kHz. Connect the controller before opening SpiceCFG. Both runtimes enable the subscreen. Page Up toggles it on the reference setup.

## Install the CrossOver decoder

CrossOver checks for this plugin even when using shared WASAPI. Skip this section for standalone Wine, which uses its own GStreamer framework.

Download the **runtime** `gstreamer-1.0-1.24.13-universal.pkg` from [GStreamer’s macOS archive](https://gstreamer.freedesktop.org/data/pkg/osx/1.24.13/) to Downloads. Verify it against the published SHA-256 checksum. The commands below unpack only the required libraries into a new private codec directory. They use the Intel slices to match CrossOver 26.3 and adjust the library paths on the copies. They leave the app and system libraries alone.

Use the same Terminal tab as the README, with `game` set to the new bottle’s `drive_c/MWT`. If you already have a working `codec` folder, skip this step.

```bash
(
  set -eu
  cd "${game:?Set game first}"
  work=$(mktemp -d)
  pkgutil --expand "$HOME/Downloads/gstreamer-1.0-1.24.13-universal.pkg" "$work/pkg"
  tar -xf "$work/pkg/gstreamer-1.0-libav-1.24.13-universal.pkg/Payload" -C "$work" './lib/*'
  mkdir codec
  mkdir codec/plugins
  plugin=codec/plugins/libgstlibav.dylib
  lipo "$work/lib/gstreamer-1.0/libgstlibav.dylib" -thin x86_64 -output "$plugin"
  for lib in libavcodec.60 libavfilter.9 libavformat.60 libavutil.58 libswresample.4
  do
    lipo "$work/lib/$lib.dylib" -thin x86_64 -output "codec/$lib.dylib"
  done
  for file in codec/*.dylib "$plugin"
  do
    base=@loader_path
    if [ "$file" = "$plugin" ]; then base=@loader_path/..; fi
    for dep in libavcodec.60 libavfilter.9 libavformat.60 libavutil.58 libswresample.4
    do
      install_name_tool -change "@rpath/$dep.dylib" "$base/$dep.dylib" "$file"
    done
    install_name_tool -change @rpath/libz.1.dylib /usr/lib/libz.1.dylib \
      -change @rpath/libbz2.1.dylib /usr/lib/libbz2.1.0.dylib "$file"
    codesign -f -s - "$file"
  done
  file "$plugin"
)
```

Check that the last line reports `x86_64`. Continue with [audio setup](README.md#5-set-up-audio).

## Core Audio and ASIO

Use Apple Clang and Zig (tested with 0.14.1). Supply the matching ASIO headers from your own Spice2x source checkout. No SDK or source archive is extracted from the game directory.

```bash
export ASIO_INCLUDE="/path/to/spice2x/external/asio"
export ZIG="/path/to/zig"
bash Audio/build.sh Audio/bin
```

With the game closed, put `mwt-output` and `MWTAudio.dll` in the private `drive_c/MWT` directory. The Mac helper needs execute permission. Inside the selected Windows environment, the driver expects the following 64-bit registry entries.

| Key | Value | String data |
| --- | --- | --- |
| `HKLM\SOFTWARE\ASIO\MWT Core Audio` | Description | `MWT Core Audio` |
| Same key | CLSID | `{94D1AA5F-679E-497D-AB40-C843A12F4567}` |
| `HKLM\SOFTWARE\Classes\CLSID\{94D1AA5F-679E-497D-AB40-C843A12F4567}\InprocServer32` | Default | `C:\MWT\MWTAudio.dll` |

The driver and helper share the fixed path `C:\MWT\coreaudio.pcm`. Run one instance per environment. CrossOver can also select shared WASAPI with `MWT_AUDIO=wasapi`.

### Audio timing and recovery

The ASIO thread normally requests a 0.8 ms wait. When a wake takes at least 2 ms but less than 5 ms, it yields between queue checks for up to 12 ms. A missed buffer or a wake lasting at least 5 ms can trigger up to 64 ms of more frequent checks. The thread has an 80 ms budget for this extra work, replenished at 80 ms per second. Core Audio consumption still determines when the driver requests another block. If the thread wait is unavailable or fails, the driver falls back to the previous 1 ms sleep loop.

Both launchers default to fixed 1:1 playback. When the device alternates between 117 and 118 frames the bridge requests a stable 128-frame ASIO block and returns exactly the requested frame count. After an underrun it counts the missing frames and discards the corresponding late samples as the queue refills. A sound inside a dropout can be lost. A backlog longer than 250 ms restarts the stream. This does not change the game's offset or judgement settings.

In fixed-speed mode, the helper compares the last 64 real stereo frames with earlier audio in a 512-frame history. If it finds a close match, it continues that waveform and fades to silence over at most 176 frames (about 4 ms). Otherwise it fades the last sample over 24 frames (about 0.54 ms). This affects only missing frames. The helper never waits for future samples, moves a valid frame or writes synthesized audio back to the shared buffer.

In `coreaudio.log`, `missing` counts all unavailable frames. `concealed` counts the subset processed by the short fade or waveform continuation. After a brief shortage, `skipped` should catch up with `missing` and `pending` should return to zero. `resets` counts long interruptions. These counters cannot measure the physical latency between a key press and playback.

| Environment setting | Effect on the next launch |
| --- | --- |
| `MWT_ASIO_TIMER=0` | Use the previous 1 ms sleep loop. |
| `MWT_CONCEAL=0` | Use silence for missing frames while keeping fixed-speed recovery. |
| `MWT_RECOVER=0` | Disable fixed-speed recovery and keep the device's original block request. |
| `MWT_RATE=auto` | Use the previous startup rate check or the optional adaptive helper if installed and enabled. |

Run `bash tests/check.sh` to exercise the audio callback with synthetic stereo samples, stalls, cursor rollover and device restarts. The tests do not launch the game.

### Optional CrossOver adaptive sync

The optional helper compares the backing track with scheduled sounds. It can speed up playback by up to 1.1% to compensate for sustained drift. This can raise pitch slightly. It takes time to converge and supports only certain chart and sound bank formats.

Use native FFmpeg development libraries (tested with Homebrew FFmpeg 9). Set `FFMPEG_PREFIX` if the prefix differs from `/opt/homebrew/opt/ffmpeg`.

```bash
bash Audio/build-tracker.sh
./Audio/bin/mwt-sync --check
```

This builds the native helper and runs synthetic timing and stream tests. Leave the resulting binary in `Audio/bin`. Set `MWT_RATE=auto` to use the helper when its startup check succeeds. It enables local file-open logging to identify song changes. The tracker reads private chart and audio files locally. Its log reports alignment, timing estimates and rate changes. Keep the log private. Use `MWT_SYNC=0` to compare the original helper or `MWT_RATE=1` to force normal speed.

### WMA decoding

The CrossOver launcher expects a working private `codec/plugins/libgstlibav.dylib` setup. The optional WMA2 plugin uses x86-64 GStreamer and FFmpeg 6.1 APIs. This is separate from the native FFmpeg libraries used by the tracker.

```bash
GST_SDK="/path/to/gstreamer-sdk" \
FFMPEG_HEADERS="/path/to/ffmpeg-6.1/include" \
MWT_CODEC="/path/to/MWT/codec" \
bash Audio/build-wma.sh Audio/bin/wma
```

The script links against CrossOver's bundled GStreamer libraries and the private codec directory's `libavcodec.60.dylib` and `libavutil.58.dylib`. Put the output in `MWT/codec/wma`. Gcenx Wine needs its own matching GStreamer runtime paths. The CrossOver WMA build script does not set those up.
