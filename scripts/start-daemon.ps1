#requires -Version 7.3
<# Start the squad daemon and its portal for run Name (state: out/runs/Name). The engine is not touched. SUB0SQUAD_PORTAL_PORT (default 8791; 0: any free port).
     ./scripts/start-daemon.ps1 [Name] [-Stop] #>
param([string]$Name = 'default', [switch]$Stop)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/squad-env.ps1"
if ($Stop) { & $Exe down; exit $LASTEXITCODE }
New-Item -ItemType Directory -Force $HomeDir | Out-Null
Push-Location $HomeDir
try {
    $port = if ($env:SUB0SQUAD_PORTAL_PORT) { $env:SUB0SQUAD_PORTAL_PORT } else { 8791 }
    & $Exe up --frontier off --portal-port $port
    if ($LASTEXITCODE) { exit $LASTEXITCODE }
} finally { Pop-Location }
"state: $HomeDir"
