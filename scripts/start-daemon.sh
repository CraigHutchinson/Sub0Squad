#!/usr/bin/env bash
# Start the squad daemon and its portal for run NAME (state: out/runs/NAME). The engine is not touched. Windows (Git Bash) and Linux.
#   scripts/start-daemon.sh [NAME] [stop]
# SUB0SQUAD_PORTAL_PORT (default 8791; 0: any free port).
set -u
NAME="${1:-default}"
. "$(dirname "$0")/squad-env.sh"
if [ "${2:-}" = stop ]; then exec "$X" down < /dev/null; fi
mkdir -p "$HOME_DIR" && cd "$HOME_DIR" || exit 1
"$X" up --frontier off --portal-port "${SUB0SQUAD_PORTAL_PORT:-8791}" < /dev/null || exit 1
echo "state: $HOME_DIR"
