# Build and setup

Run commands from the repository root. These tools assume a working, separately provisioned game installation. Building the helpers does not install Wine, configure a server or populate a bottle.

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

### Optional CrossOver adaptive sync

Use native FFmpeg development libraries (tested with Homebrew FFmpeg 9). Set `FFMPEG_PREFIX` if the prefix differs from `/opt/homebrew/opt/ffmpeg`.

```bash
bash Audio/build-tracker.sh
./Audio/bin/mwt-sync --check
```

This builds the native helper and runs synthetic timing and stream tests. Leave the resulting binary in `Audio/bin`. In automatic mode the launcher uses the helper when its startup check succeeds. It enables local file-open logging to identify song changes. The tracker reads private chart and audio files locally. Its log reports alignment, timing estimates and rate changes. Keep the log private. Use `MWT_SYNC=0` to compare the original helper or `MWT_RATE=1` to force normal speed.

### WMA decoding

The CrossOver launcher expects a working private `codec/plugins/libgstlibav.dylib` setup. The optional WMA2 plugin uses x86-64 GStreamer and FFmpeg 6.1 APIs. This is separate from the native FFmpeg libraries used by the tracker.

```bash
GST_SDK="/path/to/gstreamer-sdk" \
FFMPEG_HEADERS="/path/to/ffmpeg-6.1/include" \
MWT_CODEC="/path/to/MWT/codec" \
bash Audio/build-wma.sh Audio/bin/wma
```

The script links against CrossOver's bundled GStreamer libraries and the private codec directory's `libavcodec.60.dylib` and `libavutil.58.dylib`. Put the output in `MWT/codec/wma`. Gcenx Wine needs its own matching GStreamer runtime paths. The CrossOver WMA build script does not set those up.
