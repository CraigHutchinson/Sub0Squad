# Sourced by start-daemon.sh and new-request.sh (squad-env.ps1 is the PowerShell twin: change both). Sets REPO, X, HOME_DIR for run NAME, and `detect_engine`.
REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
HOME_DIR="$REPO/out/runs/$NAME"
X="$REPO/out/build/latest/sub0squad.exe"
[ -x "$X" ] || X="$REPO/out/build/latest/sub0squad"
[ -x "$X" ] || { echo "no sub0squad in out/build/latest: build first"; exit 1; }
export SUB0SQUAD_HOME="$HOME_DIR"

# ENGINE and MAX_TOKENS from what the server at ENGINE_URL serves (/props: slots and per-slot context). SUB0SQUAD_ENGINE and SUB0SQUAD_MAX_TOKENS override.
# The server is only queried, never started.
detect_engine() {
  ENGINE_URL="${SUB0SQUAD_ENGINE_URL:-http://127.0.0.1:8092/v1}"
  ENGINE_URL="${ENGINE_URL%/}"
  if [ -n "${SUB0SQUAD_ENGINE:-}" ]; then
    ENGINE="$SUB0SQUAD_ENGINE"
    CTX="$(printf '%s' "$ENGINE" | sed -n 's/.*,ctx=\([0-9]*\).*/\1/p')"
  else
    local props slots model
    props="$(curl -sf --max-time 10 "${ENGINE_URL%/v1}/props" < /dev/null)" || { echo "no answer from ${ENGINE_URL%/v1}/props: start the engine (docs/dev/dev-setup.md) or set SUB0SQUAD_ENGINE"; exit 1; }
    CTX="$(printf '%s' "$props" | grep -o '"n_ctx": *[0-9]*' | head -1 | grep -o '[0-9]*$')"
    slots="$(printf '%s' "$props" | grep -o '"total_slots": *[0-9]*' | head -1 | grep -o '[0-9]*$')"
    model="$(printf '%s' "$props" | sed -n 's/.*"model_alias": *"\([^"]*\)".*/\1/p' | head -1)"
    [ -n "$CTX" ] && [ -n "$slots" ] && [ -n "$model" ] || { echo "the engine's /props lacks n_ctx, total_slots or model_alias: set SUB0SQUAD_ENGINE"; exit 1; }
    ENGINE="local=$ENGINE_URL,model=$model,ctx=$CTX,slots=$slots"
  fi
  # a reply's limit (reasoning included): 24000, or three quarters of a smaller context
  local cap=$(( ${CTX:-32768} * 3 / 4 ))
  MAX_TOKENS="${SUB0SQUAD_MAX_TOKENS:-$(( cap < 24000 ? cap : 24000 ))}"
}
