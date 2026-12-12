#!/bin/bash
set -eu
cd "$(dirname "$0")"
if (( $# > 2 )); then
    echo "Usage: bash spice.command [mode [60|120]]" >&2
    exit 2
fi
mode="${1:-}"
if [[ -z "$mode" ]]; then
    printf '%s\n' '1. CrossOver Offline' '2. CrossOver Online' '3. Wine Offline' '4. Wine Online'
    printf 'Choose a mode [1] or q to quit > '
    IFS= read -r mode || exit 0
fi
case "${mode:-1}" in
    1|offline) export MWT_ONLINE=0; launch=(./launch/crossover.sh) ;;
    2|online) export MWT_ONLINE=1; launch=(./launch/crossover.sh) ;;
    3|wine) launch=(./launch/wine.sh) ;;
    4|wine-online) launch=(./launch/wine.sh --online) ;;
    q|Q) exit 0 ;;
    *) echo "Unknown mode. Open spice.command to see the choices." >&2; exit 2 ;;
esac

# Keep existing mode-only shortcuts noninteractive.
fps="${2:-120}"
while true; do
    if (( $# == 0 )); then
        printf 'FPS cap (60 or 120) [120] or q to quit > '
        IFS= read -r fps || exit 0
        fps="${fps:-120}"
    fi
    case "$fps" in
        60|120) break ;;
        q|Q) exit 0 ;;
        *) echo "Enter 60 or 120." >&2
           if (( $# > 0 )); then exit 2; fi ;;
    esac
done
export DXVK_FRAME_RATE="$fps"
printf 'Frame rate capped at %s FPS for this launch.\n' "$fps"
exec /bin/bash "${launch[@]}"
