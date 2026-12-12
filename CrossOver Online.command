#!/bin/bash
set -eu
cd "$(dirname "$0")"
export MWT_ONLINE=1
exec /bin/bash "./CrossOver Manual.command"
