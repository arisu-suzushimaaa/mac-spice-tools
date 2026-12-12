# Read literal key=value lines from a private file. Never evaluate their contents.
settings="${MWT_CONFIG:-$HOME/Library/Application Support/Mac Wine Tools/launch.conf}"
if [[ -f "$settings" ]]; then
    while IFS= read -r line || [[ -n "$line" ]]; do
        case "$line" in
            ''|'#'*) continue ;;
            MWT_PROFILE=*|MWT_FLAGS=*|MWT_CABINET=*|MWT_MODULE=*|MWT_BANK_EXT=*|MWT_CONTENTS=*)
                export "$line" ;;
            *) echo "Unknown setting in launch.conf" >&2; exit 2 ;;
        esac
    done < "$settings"
fi
: "${MWT_PROFILE:?Set MWT_PROFILE in launch.conf as described in README.md}"
: "${MWT_FLAGS:?Set MWT_FLAGS in launch.conf}"
: "${MWT_CABINET:?Set MWT_CABINET in launch.conf}"
: "${MWT_MODULE:?Set MWT_MODULE in launch.conf}"
export MWT_PROFILE MWT_FLAGS MWT_CABINET MWT_MODULE
for flag in "$MWT_FLAGS" "$MWT_CABINET"; do
    [[ "$flag" =~ ^[a-zA-Z0-9_]+$ ]] || { echo "Invalid option name" >&2; exit 2; }
done
if [[ ! "$MWT_MODULE" =~ ^[a-zA-Z0-9_.-]+\.[dD][lL][lL]$ ]]; then
    echo "Expected a DLL basename for the application module" >&2
    exit 2
fi
