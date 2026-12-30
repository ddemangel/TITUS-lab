# Extract the portable archive first. Copies to a new versioned folder only.
param([string]$Destination = (Join-Path $env:LOCALAPPDATA 'Programs\TITUS-lab\0.13.1-dev'))
$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
if (Test-Path -LiteralPath $Destination) { throw 'Choose a new installation directory.' }
$null = New-Item -ItemType Directory -Path $Destination
foreach ($Part in 'bin', 'lib', 'licenses', 'LICENSE') {
    Copy-Item -Recurse -LiteralPath (Join-Path $Root $Part) -Destination $Destination
}
if (Test-Path -LiteralPath (Join-Path $Root 'notices')) {
    Copy-Item -Recurse -LiteralPath (Join-Path $Root 'notices') -Destination $Destination
}
$Compiler = Join-Path $Destination 'bin\titus.exe'
if ((& $Compiler --version) -ne 'TITUS 0.13.1-dev' -or $LASTEXITCODE -ne 0) { throw 'Unexpected installation' }
& $Compiler demo stock
if ($LASTEXITCODE -ne 0) { throw 'Stock example failed' }
Write-Output $Compiler
