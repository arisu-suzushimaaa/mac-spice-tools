#!/bin/bash
# Standalone Gcenx Wine. Offline unless launched with --online.
set -euo pipefail
umask 077
cd "$(dirname "$0")/.."
source ./runtime.sh
# The game stays outside this checkout. Accept an explicit contents directory.
data_dir="${MWT_CONTENTS:-$PWD/../contents}/data"
root="$PWD"
home="$HOME/Library/Application Support/Mac Wine Tools"
engine="$home/engine/Wine Devel.app/Contents/Resources/wine"
export WINEPREFIX="$home/prefix"
game="$WINEPREFIX/drive_c/MWT"
cfg="$WINEPREFIX/drive_c/users/$USER/AppData/Roaming/spicetools.xml"
online=0
if [[ "${1:-}" == --online ]]; then
    online=1
    if [[ -f "$game/wine-online.xml" ]]; then cfg="$game/wine-online.xml"; fi
    set --
else
    set -- -ea
fi
if [[ ! -x "$engine/bin/wine" || ! -f "$game/modules/$MWT_MODULE" || ! -f "$cfg" ]]; then
    echo "This launcher requires the separate Gcenx installation in $home."
    exit 1
fi
if [[ ! "$game/data" -ef "$data_dir" || ! -f "$data_dir/graphic/0/title.ifs" ]]; then
    echo "Check MWT_CONTENTS and the data link in the Wine prefix."
    exit 1
fi
export PATH="$engine/bin:$PATH" WINEDEBUG="${WINEDEBUG:--all,err+all}"
export WINEDLLOVERRIDES="winemenubuilder.exe=d;d3d9,d3dx9_43,d3dcompiler_43=n"
export GST_PLUGIN_SYSTEM_PATH_1_0="$engine/lib/GStreamer.framework/Versions/1.0/lib/gstreamer-1.0"
export GST_PLUGIN_PATH_1_0="$game/codec/wma" GST_REGISTRY_1_0="$game/wine-registry.bin" GST_REGISTRY_FORK=no MWT_WMA_LOG=1
export DXVK_CONFIG_FILE=mwt-vsync.conf DXVK_LOG_LEVEL=error
export MVK_CONFIG_PERFORMANCE_TRACKING=1 MVK_CONFIG_PERFORMANCE_LOGGING_FRAME_COUNT=120 MVK_CONFIG_LOG_LEVEL=3
export MVK_CONFIG_PREALLOCATE_DESCRIPTORS=0
export MVK_CONFIG_FAST_MATH_ENABLED=0 MVK_CONFIG_USE_METAL_ARGUMENT_BUFFERS=1 MVK_CONFIG_SYNCHRONOUS_QUEUE_SUBMITS=1
cd "$game"
profile=$(mktemp mwt-session-XXXXXXXX)
cleanup() {
    if [[ -n "${pid:-}" ]]; then
        kill -TERM "$pid" 2>/dev/null || true
        wait "$pid" 2>/dev/null || true
    fi
    rm -f -- "$profile"
}
trap cleanup EXIT
MWT_ONLINE="$online" /usr/bin/python3 "$root/session_profile.py" "$cfg" "$profile"
if [[ "$online" == 1 ]]; then
    echo "Starting Gcenx Wine online. Page Up toggles the subscreen."
else
    echo "Starting Gcenx Wine offline. Press 5 for a local credit and Page Up for the subscreen."
fi
MWT_RATE="${MWT_RATE:-1}" MWT_CHECK_STARTUP=1 ./mwt-output "$game/coreaudio.pcm" > "audio.$$.log" 2>&1 &
pid=$!
for attempt in {1..60}; do
    if ! kill -0 "$pid" 2>/dev/null || grep -q '^READY ' "audio.$$.log"; then break; fi
    sleep .05
done
if ! grep -q '^READY ' "audio.$$.log"; then
    cat "audio.$$.log"
    exit 1
fi
mv "audio.$$.log" coreaudio.log
status=0
"$engine/bin/wine" 'C:\MWT\spice64.exe' -runas user -icmphook "-${MWT_FLAGS}${MWT_CABINET}" "-${MWT_FLAGS}nosub" -processpriority high \
    "$@" "-${MWT_FLAGS}norec" -sp2x-autosubscreen "-sp2x-${MWT_FLAGS}${MWT_CABINET}subsize" medium \
    -cfgpath "C:\MWT\\$profile" "-${MWT_FLAGS}sounddevice" asio "-${MWT_FLAGS}asio" "MWT Core Audio" \
    -w -windowborder 1 -windowsize 1920,1080 -windowpos 0,0 "-${MWT_FLAGS}cabcams" off \
    2>&1 | LC_ALL=C /usr/bin/grep --line-buffered -avF "VK_ERROR_OUT_OF_POOL_MEMORY: VkDescriptorPool exhausted pool" > launch.log || status=$?
if [[ "$status" != 0 ]] || grep -q 'exception raised:' launch.log; then
    echo "Wine test stopped. See $game/launch.log"
    exit 1
fi
