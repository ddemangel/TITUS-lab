# From the project root on Windows x64.
$ErrorActionPreference = 'Stop'
$OutputEncoding = [Console]::OutputEncoding = [System.Text.UTF8Encoding]::new($false)
$compiler = (Resolve-Path '.\platforms\windows-x86_64\bin\titus.exe').Path
$src = (Resolve-Path '.\titus\apps\stock\main.titus').Path
$expected = (Get-Content -Encoding UTF8 '.\selfhost\tests\expected\app-stock.txt') -join [Environment]::NewLine
function Invoke-TitusNative {
    $out = & $compiler @args
    if ($LASTEXITCODE -ne 0) { throw "TITUS failed ($LASTEXITCODE)" }
    return ($out -join [Environment]::NewLine)
}
$work = Join-Path ([System.IO.Path]::GetTempPath()) ([Guid]::NewGuid().ToString())
New-Item $work -ItemType Directory | Out-Null
try {
    if ((Invoke-TitusNative --version) -ne 'TITUS 0.15.0') { throw 'Unexpected version' }
    $spec = (Invoke-TitusNative spec --json) | ConvertFrom-Json
    if ($spec.version -ne '0.15.0') { throw 'Unexpected spec version' }
    $check = (Invoke-TitusNative check $src --json) | ConvertFrom-Json
    if ($check.ok -ne $true) { throw 'Stock program failed validation' }
    if ((Invoke-TitusNative demo stock) -ne $expected) { throw 'Demo result mismatch' }
    if ((Invoke-TitusNative run $src) -ne $expected) { throw 'VM result mismatch' }
    $program = Join-Path $work 'stock.exe'
    Invoke-TitusNative build $src -o $program
    $actual = & $program
    if ($LASTEXITCODE -ne 0 -or ($actual -join [Environment]::NewLine) -ne $expected) { throw 'Native result mismatch' }
    $decimals = (Resolve-Path './selfhost/tests/negative-decimal.titus').Path
    $expectedDecimals = (Get-Content -Encoding UTF8 './selfhost/tests/expected/negative-decimal.txt') -join [Environment]::NewLine
    if ((Invoke-TitusNative run $decimals) -ne $expectedDecimals) { throw 'Decimal VM result mismatch' }
    $program = Join-Path $work 'decimal.exe'
    Invoke-TitusNative build $decimals -o $program
    $actual = & $program
    if ($LASTEXITCODE -ne 0 -or ($actual -join [Environment]::NewLine) -ne $expectedDecimals) { throw 'Native decimal result mismatch' }
    Write-Output 'Decimal negation confirmed on Windows x64'
    Write-Output 'Local application and CLI passed on Windows x64'
    $guard = (Resolve-Path './selfhost/tests/guard.titus').Path
    $expectedGuard = (Get-Content -Encoding UTF8 './selfhost/tests/expected/guard.txt') -join [Environment]::NewLine
    if ((Invoke-TitusNative run $guard) -ne $expectedGuard) { throw 'Guard VM result mismatch' }
    $program = Join-Path $work 'guard.exe'
    Invoke-TitusNative build $guard -o $program
    $actual = & $program
    if ($LASTEXITCODE -ne 0 -or ($actual -join [Environment]::NewLine) -ne $expectedGuard) { throw 'Guard native result mismatch' }
    Write-Output 'Error recovery and rollback passed on Windows x64'
    foreach ($kind in @("products", "columns", "receipts", "dynamic", "propagate")) {
        $test = (Resolve-Path "./selfhost/tests/$kind.titus").Path
        $reference = (Get-Content -Encoding UTF8 "./selfhost/tests/expected/$kind.txt") -join [Environment]::NewLine
        if ((Invoke-TitusNative run $test) -ne $reference) { throw "$kind VM output mismatch" }
        $app = Join-Path $work "$kind.exe"
        Invoke-TitusNative build $test -o $app
        $actual = & $app
        if ($LASTEXITCODE -ne 0 -or ($actual -join [Environment]::NewLine) -ne $reference) { throw "$kind native output mismatch" }
    }
    Write-Output 'Numeric columns, dot products and receipts passed on Windows x64'
} finally {
    Remove-Item -Recurse -Force -LiteralPath $work
}
