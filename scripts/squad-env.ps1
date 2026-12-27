# Dot-sourced by start-daemon.ps1 and new-request.ps1 (squad-env.sh is the bash twin: change both).
$Repo = Split-Path $PSScriptRoot -Parent
$HomeDir = Join-Path $Repo "out/runs/$Name"
$Exe = @('out/build/latest/sub0squad.exe', 'out/build/latest/sub0squad') | ForEach-Object { Join-Path $Repo $_ } | Where-Object { Test-Path $_ -PathType Leaf } | Select-Object -First 1
if (-not $Exe) { throw 'no sub0squad in out/build/latest: build first' }
$env:SUB0SQUAD_HOME = $HomeDir

# Engine and reply limit from what the server serves (/props: slots and per-slot context). SUB0SQUAD_ENGINE and SUB0SQUAD_MAX_TOKENS override.
# The server is only queried, never started.
function Get-SquadEngine {
    $url = (if ($env:SUB0SQUAD_ENGINE_URL) { $env:SUB0SQUAD_ENGINE_URL } else { 'http://127.0.0.1:8092/v1' }).TrimEnd('/')
    $context = 32768
    if ($env:SUB0SQUAD_ENGINE) {
        $spec = $env:SUB0SQUAD_ENGINE
        if ($spec -match ',ctx=(\d+)') { $context = [int]$Matches[1] }
    } else {
        $root = $url -replace '/v1$', ''
        try { $props = Invoke-RestMethod "$root/props" -TimeoutSec 10 } catch { throw "no answer from $root/props: start the engine (docs/dev/dev-setup.md) or set SUB0SQUAD_ENGINE" }
        $context = [int]$props.default_generation_settings.n_ctx
        if (-not ($context -and $props.total_slots -and $props.model_alias)) { throw "the engine's /props lacks n_ctx, total_slots or model_alias: set SUB0SQUAD_ENGINE" }
        $spec = "local=$url,model=$($props.model_alias),ctx=$context,slots=$($props.total_slots)"
    }
    # a reply's limit (reasoning included): 24000, or three quarters of a smaller context
    $limit = if ($env:SUB0SQUAD_MAX_TOKENS) { [int]$env:SUB0SQUAD_MAX_TOKENS } else { [Math]::Min(24000, [Math]::Floor($context * 3 / 4)) }
    [pscustomobject]@{ Spec = $spec; MaxTokens = $limit }
}
