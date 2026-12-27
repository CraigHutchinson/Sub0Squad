#!/usr/bin/env bash
# Start a new squad iteration from a prompt file, taken verbatim (docs/requests/ holds the owner's). Windows (Git Bash) and Linux.
#   scripts/new-request.sh NAME PROMPT-FILE [--wait SECONDS] [--process NAME] [--dry-run]
# Example:  scripts/new-request.sh browser-os-1 docs/requests/browser-os.txt
# NAME is new each time (state: out/runs/NAME). Starts that state's daemon if needed; the engine's slots and context are read from the engine (squad-env.sh).
# Without --wait the run is left going and the script prints how to follow, cancel and stop it. --dry-run only prints what would be run.
set -u
USAGE="usage: new-request.sh NAME PROMPT-FILE [--wait SECONDS] [--process NAME] [--dry-run]"
NAME="${1:?$USAGE}"; PROMPT_FILE="${2:?$USAGE}"; shift 2
WAIT=""; PROCESS=planned; DRY=0
while [ $# -gt 0 ]; do
  case "$1" in
    --wait) WAIT="${2:?$USAGE}"; shift 2 ;;
    --process) PROCESS="${2:?$USAGE}"; shift 2 ;;
    --dry-run) DRY=1; shift ;;
    *) echo "$USAGE"; exit 64 ;;
  esac
done
. "$(dirname "$0")/squad-env.sh"
if [ -f "$PROMPT_FILE" ]; then
  :
elif [ -f "$REPO/$PROMPT_FILE" ]; then
  PROMPT_FILE="$REPO/$PROMPT_FILE"
elif [ -f "$REPO/docs/requests/$PROMPT_FILE" ]; then
  PROMPT_FILE="$REPO/docs/requests/$PROMPT_FILE"
elif [ -f "$REPO/docs/requests/$PROMPT_FILE.txt" ]; then
  PROMPT_FILE="$REPO/docs/requests/$PROMPT_FILE.txt"
fi
[ -f "$PROMPT_FILE" ] || { echo "prompt '$PROMPT_FILE' was not found. Give a file path or a request name from docs/requests." >&2; exit 1; }
REQUEST="$(cat -- "$PROMPT_FILE")" || exit 1
while [[ "$REQUEST" == *$'\r' || "$REQUEST" == *$'\n' ]]; do REQUEST="${REQUEST%?}"; done
[ -n "$REQUEST" ] || { echo "no prompt in $PROMPT_FILE" >&2; exit 1; }
detect_engine
echo "engine: $ENGINE"
echo "reply limit: $MAX_TOKENS  process: $PROCESS  state: $HOME_DIR"
if [ "$DRY" = 1 ]; then echo "dry run: nothing started; the request is ${#REQUEST} characters from $PROMPT_FILE"; exit 0; fi
ls "$HOME_DIR"/state/workflows/* > /dev/null 2>&1 && { echo "out/runs/$NAME already holds a run: choose a new name"; exit 1; }
cmake -DBUILD_DIR="$REPO/out/build/latest" -P "$REPO/cmake/CheckBuildCurrent.cmake" || { echo "the build is not current: build it first"; exit 1; }
STARTED_DAEMON=0
"$X" ping < /dev/null > /dev/null 2>&1 || STARTED_DAEMON=1
"$(dirname "$0")/start-daemon.sh" "$NAME" || exit 1
stop_if_started() { [ "$STARTED_DAEMON" = 1 ] && "$X" down < /dev/null > /dev/null 2>&1 || true; }
cd "$HOME_DIR" || { stop_if_started; exit 1; }
# preflight: this build's daemon, nothing running here, an idle engine slot
"$X" preflight --engine "$ENGINE" < /dev/null || { echo "preflight refused: see above; no run was started"; stop_if_started; exit 1; }
"$X" do "$REQUEST" --agent llm --engine "$ENGINE" --executor fork --process "$PROCESS" --max-tokens "$MAX_TOKENS" --repair-turns 2 < /dev/null || { echo "do failed: no run was started"; stop_if_started; exit 1; }
RC=0
if [ -n "$WAIT" ]; then
  "$X" project wait w-000001 --timeout "$WAIT" < /dev/null; RC=$?
fi
echo "follow:  SUB0SQUAD_HOME=\"$HOME_DIR\" \"$X\" project wait w-000001"
echo "cancel:  SUB0SQUAD_HOME=\"$HOME_DIR\" \"$X\" project cancel w-000001"
echo "stop the daemon when done:  scripts/start-daemon.sh $NAME stop"
exit "$RC"
