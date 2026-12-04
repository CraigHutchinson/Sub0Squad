#requires -Version 7.3
<# Start a new squad iteration from a prompt file, taken verbatim (docs/requests/ holds the owner's).
     ./scripts/new-request.ps1 browser-os-1 docs/requests/browser-os.txt [-Wait SECONDS] [-Process NAME] [-DryRun]
   Name is new each time (state: out/runs/Name). Starts that state's daemon if needed; the engine's slots and context are read from the engine
   (squad-env.ps1). Without -Wait the run is left going and the script prints how to follow, cancel and stop it. -DryRun only prints what would be run. #>
param([Parameter(Mandatory)][string]$Name, [Parameter(Mandatory)][string]$PromptFile, [int]$Wait, [string]$Process = 'planned', [switch]$DryRun)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/squad-env.ps1"
if (-not (Test-Path -LiteralPath $PromptFile -PathType Leaf)) {
    if (Test-Path -LiteralPath (Join-Path $Repo $PromptFile) -PathType Leaf) { $PromptFile = Join-Path $Repo $PromptFile }
    elseif (Test-Path -LiteralPath (Join-Path $Repo "docs/requests/$PromptFile") -PathType Leaf) { $PromptFile = Join-Path $Repo "docs/requests/$PromptFile" }
    elseif (Test-Path -LiteralPath (Join-Path $Repo "docs/requests/$PromptFile.txt") -PathType Leaf) { $PromptFile = Join-Path $Repo "docs/requests/$PromptFile.txt" }
}
if (-not (Test-Path -LiteralPath $PromptFile -PathType Leaf)) {
    throw "prompt '$PromptFile' was not found. Give a file path or a request name from docs/requests."
}
$request = Get-Content -Raw -LiteralPath $PromptFile
if ($null -ne $request) { $request = $request.TrimEnd("`r", "`n") }
if (-not $request) { throw "no prompt in $PromptFile" }
$engine = Get-SquadEngine
"engine: $($engine.Spec)"
"reply limit: $($engine.MaxTokens)  process: $Process  state: $HomeDir"
if ($DryRun) { "dry run: nothing started; the request is $($request.Length) characters from $PromptFile"; exit 0 }
if (Test-Path "$HomeDir/state/workflows/*") { throw "out/runs/$Name already holds a run: choose a new name" }
cmake "-DBUILD_DIR=$Repo/out/build/latest" -P "$Repo/cmake/CheckBuildCurrent.cmake"
if ($LASTEXITCODE) { throw 'the build is not current: build it first' }
& "$PSScriptRoot/start-daemon.ps1" $Name
if ($LASTEXITCODE) { exit $LASTEXITCODE }
Push-Location $HomeDir
try {
    # preflight: this build's daemon, nothing running here, an idle engine slot
    & $Exe preflight --engine $engine.Spec
    if ($LASTEXITCODE) { throw 'preflight refused: see above; no run was started' }
    & $Exe do $request --agent llm --engine $engine.Spec --executor fork --process $Process --max-tokens $engine.MaxTokens --repair-turns 2
    if ($LASTEXITCODE) { throw 'do failed: no run was started' }
    $code = 0
    if ($Wait) { & $Exe project wait w-000001 --timeout $Wait; $code = $LASTEXITCODE }
} finally { Pop-Location }
"follow:  `$env:SUB0SQUAD_HOME='$HomeDir'; & '$Exe' project wait w-000001"
"cancel:  `$env:SUB0SQUAD_HOME='$HomeDir'; & '$Exe' project cancel w-000001"
"stop the daemon when done:  ./scripts/start-daemon.ps1 $Name -Stop"
exit $code
