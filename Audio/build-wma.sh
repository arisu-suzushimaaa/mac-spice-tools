#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
: "${1:?Specify an output directory}"
: "${GST_SDK:?Specify the GStreamer development prefix}"
: "${FFMPEG_HEADERS:?Specify the FFmpeg 6.1 include path}"
CX=/Applications/CrossOver.app/Contents/SharedSupport/CrossOver
libs="${MWT_CODEC:-$HOME/Library/Application Support/CrossOver/Bottles/WineTools/drive_c/MWT/codec}"
mkdir -p "$1"
f="$1/libgstmwtwma.dylib"
clang -arch x86_64 -O2 -Wall -dynamiclib -Wl,-rpath,"$CX/lib64" \
    -Wl,-install_name,@rpath/libgstmwtwma.dylib -Wl,-headerpad_max_install_names \
    -I"$GST_SDK/include/gstreamer-1.0" -I"$GST_SDK/include/glib-2.0" \
    -I"$GST_SDK/lib/glib-2.0/include" -I"$FFMPEG_HEADERS" Audio/wma.c -o "$f" \
    "$libs/libavcodec.60.dylib" "$libs/libavutil.58.dylib" \
    -L"$CX/lib64" -lgstreamer-1.0 -lgobject-2.0 -lglib-2.0
for lib in libavcodec.60 libavutil.58; do
    install_name_tool -change "@rpath/$lib.dylib" "@loader_path/../$lib.dylib" "$f"
done
for lib in libgstreamer-1.0.0 libglib-2.0.0 libgobject-2.0.0; do
    install_name_tool -change "/opt/cxoffice/lib64/$lib.dylib" "@rpath/$lib.dylib" "$f"
done
codesign -s - -f "$f"
