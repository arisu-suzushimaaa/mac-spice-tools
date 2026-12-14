#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
source ./runtime.sh
# The game stays outside this checkout. Accept an explicit contents directory.
data_dir="${MWT_CONTENTS:-$PWD/../contents}/data"
launcher="$PWD"
umask 077
wine="/Applications/CrossOver.app/Contents/SharedSupport/CrossOver/bin/wine"
game="$HOME/Library/Application Support/CrossOver/Bottles/WineTools/drive_c/MWT"
pcm="$game/coreaudio.pcm"
folder="${game##*/}"
if [[ ! -x "$wine" || ! -f "$game/spice64.exe" || ! -f "$game/modules/$MWT_MODULE" ]]; then
    echo "This launcher requires CrossOver and the WineTools bottle on this Mac."
    exit 1
fi
if [[ ! "$game/data" -ef "$data_dir" || ! -f "$game/data/graphic/0/title.ifs" ]]; then
    echo "Check MWT_CONTENTS and the data link in the bottle."
    exit 1
fi
cd "$game"
if [[ ! -r codec/plugins/libgstlibav.dylib ]]; then
    echo "The WineTools bottle is missing the local WMA audio decoder."
    exit 1
fi
echo "Launching the application in CrossOver. Allow about two minutes for startup."
echo "Press 5 for a credit and use Start on your controller. Page Up toggles the subscreen."
set -- -sp2x-autosubscreen "-sp2x-${MWT_FLAGS}${MWT_CABINET}subsize" medium
if [[ "${MWT_ONLINE:-0}" == 1 ]]; then
    echo "Using your SpiceCFG service settings."
    set -- "$@" "-${MWT_FLAGS}norec"
else
    set -- "$@" -ea
fi
cfg="$game/../users/crossover/AppData/Roaming/spicetools.xml"
if [[ ! -f "$cfg" ]]; then
    echo "Configure a local profile in SpiceCFG first." >&2
    exit 1
else
    profile=$(mktemp mwt-session-XXXXXXXX)
    trap 'rm -f -- "$profile"' EXIT
    /usr/bin/python3 "$launcher/session_profile.py" "$cfg" "$profile"
    set -- "$@" -cfgpath "C:\\$folder\\$profile"
fi
if [[ "${MWT_AUDIO:-coreaudio}" == coreaudio && -x ./mwt-output && -r MWTAudio.dll ]]; then
    echo "Starting MWT Core Audio at 44.1 kHz."
    export MVK_CONFIG_PERFORMANCE_TRACKING=1 MVK_CONFIG_PERFORMANCE_LOGGING_FRAME_COUNT="${MWT_MVK_FRAMES:-120}" MVK_CONFIG_LOG_LEVEL=3
    output=./mwt-output
    if [[ "${MWT_RATE:-1}" == auto && "${MWT_SYNC:-1}" == 1 ]]; then
        if [[ -x "$launcher/Audio/bin/mwt-sync" ]] && "$launcher/Audio/bin/mwt-sync" --check; then
            output="$launcher/Audio/bin/mwt-sync"
            set -- "$@" -avsverbose
            echo "CrossOver adaptive chart sync enabled."
        else
            echo "Adaptive helper unavailable. Using the original Core Audio output."
        fi
    fi
    MWT_RATE="${MWT_RATE:-1}" MWT_CHECK_STARTUP=1 "$output" "$pcm" > "coreaudio.$$.log" 2>&1 &
    output_pid=$!
    stop_output() {
        kill -TERM "$output_pid" 2>/dev/null || true
        wait "$output_pid" 2>/dev/null || true
        if [[ -n "${profile:-}" ]]; then rm -f -- "$profile"; fi
    }
    trap stop_output EXIT
    for attempt in {1..60}; do
        if ! kill -0 "$output_pid" 2>/dev/null || grep -q '^READY ' "coreaudio.$$.log"; then break; fi
        sleep 0.05
    done
    if ! kill -0 "$output_pid" 2>/dev/null || ! grep -q '^READY ' "coreaudio.$$.log"; then
        cat "coreaudio.$$.log"
        echo "Core Audio could not start. Check for an existing game session or use MWT_AUDIO=wasapi."
        exit 1
    fi
    mv "coreaudio.$$.log" coreaudio.log
    set -- "$@" "-${MWT_FLAGS}sounddevice" asio "-${MWT_FLAGS}asio" "MWT Core Audio"
else
    echo "Using shared WASAPI."
    set -- "$@" "-${MWT_FLAGS}sounddevice" wasapi -wasapishared
fi
export WINEDLLOVERRIDES="d3d9,d3dx9_43,d3dcompiler_43=n"
export GST_PLUGIN_PATH_1_0="$game/codec/plugins" GST_REGISTRY_1_0="$game/mwt-registry.bin" GST_REGISTRY_FORK=no
if [[ "${MWT_WMA:-mwt}" == mwt && -r "$game/codec/wma/libgstmwtwma.dylib" ]]; then
    export GST_PLUGIN_PATH_1_0="$game/codec/wma:$GST_PLUGIN_PATH_1_0" GST_REGISTRY_1_0="$game/mwt-wma-registry.bin" MWT_WMA_LOG=1
fi
export DXVK_LOG_LEVEL=error MVK_CONFIG_FAST_MATH_ENABLED=0 MVK_CONFIG_USE_METAL_ARGUMENT_BUFFERS=0
if [[ -r mwt-vsync.conf ]]; then
    export DXVK_CONFIG_FILE="${DXVK_CONFIG_FILE:-mwt-vsync.conf}"
fi
export MVK_CONFIG_SYNCHRONOUS_QUEUE_SUBMITS=0
status=0
"$wine" --bottle WineTools --dll "$WINEDLLOVERRIDES" --workdir "$game" --wait "C:\\$folder\\spice64.exe" \
    -runas user -icmphook "-${MWT_FLAGS}${MWT_CABINET}" "-${MWT_FLAGS}nosub" -processpriority high "$@" \
    -w -windowborder 1 -windowsize 1920,1080 -windowpos 0,0 \
    "-${MWT_FLAGS}cabcams" off \
    > launch.log 2>&1 || status=$?
if [[ "$status" != 0 ]] || grep -q 'exception raised:' launch.log; then
    echo "Application exited unexpectedly. See $game/launch.log"
    exit 1
fi
