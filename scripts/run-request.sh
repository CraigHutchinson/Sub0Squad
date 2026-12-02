#!/usr/bin/env bash
# Run one request through the squad on the local engine and wait for it (GW7e).
#
#   scripts/run-request.sh NAME REQUEST-FILE [TIMEOUT-SECONDS] [PROCESS]
#
# NAME           the run's name: its state is out/runs/NAME (a name already used is refused, so a run is never mixed with an earlier one)
# REQUEST-FILE   the request, verbatim, from a file (docs/requests/ holds the owner's)
# TIMEOUT        how long to wait before reporting (default 1800); a run that is still going when the wait ends KEEPS RUNNING and the script says so
# PROCESS        the process (default planned)
#
# What it does not do: start, stop or retune the engine (the shared server on port 8092 is queried only), push anything, or stop a run at the end of its
# wait. The engine and the portal port come from the environment (SUB0SQUAD_ENGINE, SUB0SQUAD_ENGINE_URL, SUB0SQUAD_PORTAL_PORT); the defaults are the local
# engine of docs/RESUME.md section 5. Standard input is closed for every command so nothing waits on it.
set -u
NAME="${1:?usage: run-request.sh NAME REQUEST-FILE [TIMEOUT-SECONDS] [PROCESS]}"
REQUEST_FILE="${2:?usage: run-request.sh NAME REQUEST-FILE [TIMEOUT-SECONDS] [PROCESS]}"
TIMEOUT="${3:-1800}"
PROCESS="${4:-planned}"
ENGINE="${SUB0SQUAD_ENGINE:-inkling=http://127.0.0.1:8092/v1,model=Inkling 2 Mini,ctx=94208,slots=1}"
ENGINE_URL="${SUB0SQUAD_ENGINE_URL:-http://127.0.0.1:8092/v1}"
PORTAL_PORT="${SUB0SQUAD_PORTAL_PORT:-8791}"
MAX_TOKENS="${SUB0SQUAD_MAX_TOKENS:-24000}"   # the model's reasoning counts against a reply's limit

REPO="$(cd "$(dirname "$0")/.." && pwd)"
cd "$REPO" || exit 1
[ -f "$REQUEST_FILE" ] || { echo "no request file: $REQUEST_FILE"; exit 1; }
cmake -DBUILD_DIR=out/build/latest -P cmake/CheckBuildCurrent.cmake || { echo "the build is not current: build it first"; exit 1; }
curl -sf --max-time 10 "$ENGINE_URL/models" > /dev/null < /dev/null || { echo "the engine at $ENGINE_URL does not answer"; exit 1; }

HOME_DIR="$REPO/out/runs/$NAME"
[ -e "$HOME_DIR" ] && { echo "out/runs/$NAME exists: choose a new name (a run is never mixed with an earlier one)"; exit 1; }
export SUB0SQUAD_HOME="$HOME_DIR"
X="$REPO/out/build/latest/sub0squad.exe"
[ -x "$X" ] || X="$REPO/out/build/latest/sub0squad"
mkdir -p "$HOME_DIR" && cd "$HOME_DIR" || exit 1

REQUEST="$(cat "$REPO/$REQUEST_FILE" 2>/dev/null || cat "$REQUEST_FILE")" || exit 1
# preflight (GW7d): the machine is free for this run (this state directory empty, the engine with an idle slot) or the script names what holds it and stops
"$X" preflight --engine "$ENGINE" < /dev/null || { echo "preflight refused: see above; no run was started"; exit 1; }
"$X" up --frontier off --portal-port "$PORTAL_PORT" < /dev/null > /dev/null || { echo "up failed"; exit 1; }
if ! "$X" do "$REQUEST" --agent llm --engine "$ENGINE" --executor fork --process "$PROCESS" --max-tokens "$MAX_TOKENS" --repair-turns 2 < /dev/null; then
  echo "do failed: no run was started"
  "$X" down < /dev/null
  exit 1
fi
"$X" project wait w-000001 --timeout "$TIMEOUT" < /dev/null
RC=$?
if [ "$RC" -eq 124 ]; then
  echo "the wait ended and the run is STILL GOING (state: $HOME_DIR); stop it with: SUB0SQUAD_HOME=\"$HOME_DIR\" \"$X\" project cancel w-000001"
else
  "$X" down < /dev/null
fi
echo "rc=$RC"
exit "$RC"
