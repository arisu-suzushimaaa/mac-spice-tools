#!/bin/bash
set -eu
cd "$(dirname "$0")"
mode="${1:-}"
if [[ -z "$mode" ]]; then
    printf '%s\n' '1. CrossOver Offline' '2. CrossOver Online' '3. Wine Offline' '4. Wine Online'
    printf 'Choose a mode [1] or q to quit > '
    IFS= read -r mode || exit 0
fi
case "${mode:-1}" in
    1|offline) export MWT_ONLINE=0 ;;
    2|online) export MWT_ONLINE=1 ;;
    3|wine) exec /bin/bash ./launch/wine.sh ;;
    4|wine-online) exec /bin/bash ./launch/wine.sh --online ;;
    q|Q) exit 0 ;;
    *) echo "Unknown mode. Open spice.command to see the choices." >&2; exit 2 ;;
esac
exec /bin/bash ./launch/crossover.sh
